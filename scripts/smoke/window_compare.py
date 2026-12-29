#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What Convolver's window says in this release against the last one's.

The release smoke test leaves window-look.zip: the pictures the smoke
test's own host drew of Convolver's window in each state, and what
accessibility says of each (scripts/smoke/window_part.py; HOST-31, step 3
of docs/project/plans/2026-12-28-unattended-smoke-test.md). This compares
that text, and the pictures' names and sizes, with what was kept from the
last release in tests/smoke/window-text.txt, and prints every difference
for a reader to explain or report
(docs/develop/releasing.md#the-window-by-script). It judges nothing:
a difference is a new label as much as a lost one.

What changes at every run is left out before comparing, and is written
"N", "…" or "LEVEL" in the kept text: levels and peaks, the time
measured, Processing time's figures, the Software line, addresses,
Convolver's own version, and the folders in front of a file's name. Two
things a busy Mac or a taller text brings are left out whole: scroll
bars, and the notice that Convolver has run late, which is named under
the states that showed it.

Usage: window_compare.py BEFORE AFTER [--keep]

BEFORE and AFTER are each the file of kept text
(tests/smoke/window-text.txt), window-look.zip, or a folder holding trees/
and pictures/. With --keep, AFTER's text and picture sizes replace what
BEFORE, the file, holds, once the differences have been printed: the pull
request that drafts the release evidence then shows them as its own diff.

Exit status: 0 nothing differs, 1 something differs, 2 it could not
compare, or would not keep a run that lacks a state or a picture kept
before.
"""

import argparse
import difflib
import re
import struct
import sys
import zipfile
from pathlib import Path

PICTURES = 'pictures'
HEADING = '== '
VERSION = re.compile(r'\d+(?:\.\d+)+')


def software(found):
    """The Software row with its version numbers and process number left
    out; the processor it was built for, the FFT backend and the CPU
    kernels stay, since a change in those is one to see."""
    row = VERSION.sub('N', found.group(2))
    return found.group(1) + re.sub(r'\bprocess \d+', 'process N', row)


# (what changes at every run, what stands for it), applied in order.
STEADY = (
    (re.compile(r'0x[0-9a-fA-F]+'), '0x…'),
    # The folders in front of a name: a package unpacked somewhere, the log
    # of the run's own, a home folder. No folder's name begins or ends with
    # a space, so that the " / " between two rows is never taken for one.
    (re.compile(r'(?<![^\s"“(])/(?:[^/"“” ](?:[^/"“”]*[^/"“” ])?/)+?(?=examples/)'), '…/'),
    (re.compile(r'( / Log )/(?:[^/"“” ](?:[^/"“”]*[^/"“” ])?/)+'), r'\1…/'),
    (re.compile(r'/Users/[^/\s"“”]+'), '~'),
    (re.compile(r'\bConvolver \d+\.\d+\.\d+\b'), 'Convolver X.Y.Z'),
    (re.compile(r'_\d+_\d+_\d+\b'), '_X_Y_Z'),
    (re.compile(r'\(request \d+ in the log\)'), '(request N in the log)'),
    (re.compile(r'Audio Unit #\d+'), 'Audio Unit #N'),
    # Levels and how long they were measured for. The clip is clicks with
    # silence between them, so "no audio now" comes and goes with the moment
    # a state is read; whether sound comes out is the script's finding
    # window.plays. That a meter shows a peak is still compared, its figure
    # is not.
    (re.compile(r'(?:[\u2212-]?\d+(?:\.\d+)? dBFS|no audio) now'), 'LEVEL now'),
    (re.compile(r'[\u2212-]?\d+(?:\.\d+)? dBFS'), 'N dBFS'),
    (re.compile(r' in (?:\d+(?:\.\d+)? s|\d+ min \d+ s|\d+ h \d+ min)(?=[;,.]|$)'), ' in N s'),
    # Processing time, as portable/host_report_text.cpp writes it.
    (re.compile(r'\b\d+ blocks?, (?:\d+(?:\.\d+)? s|\d+ min \d+ s|\d+ h \d+ min) of audio'), 'N blocks, N s of audio'),
    (re.compile(r"Average block \d+(?:\.\d+)? ms(?: \(\d+(?:\.\d+)?% of the audio's time\))?"), 'Average block N ms'),
    (re.compile(r'Longest block \d+(?:\.\d+)? ms \(\d+(?:\.\d+)?% of'), 'Longest block N ms (N% of'),
    (re.compile(r'(Blocks over \d+(?:\.\d+)? ms) (?:none|\d+ of \d+)'), r'\1 N'),
    (re.compile(r' / Suggestion the longest block took more than half of [^/]*?per block\.'), ''),
    # The machine and its system.
    (re.compile(r'( / Software )(.*?)(?= / Log )'), software),
)


# portable/window_model.cpp's headline when a block took longer than its audio.
RAN_LATE = 'Convolver has run late'


class CannotCompareError(Exception):
    pass


def steady(line):
    for pattern, stands in STEADY:
        line = pattern.sub(stands, line)
    return line.rstrip()


def depth(line):
    return len(line) - len(line.lstrip(' '))


def pruned(lines):
    """The lines without scroll bars and without the notice that Convolver
    ran late, each with all it holds; and whether that notice was there."""
    kept, late, index = [], False, 0
    while index < len(lines):
        line = lines[index]
        end = index + 1
        while end < len(lines) and depth(lines[end]) > depth(line):
            end += 1
        element = line.strip()
        # The group that holds the notice itself, not one around it.
        inside = lines[index + 1 : end]
        nearest = min((depth(inner) for inner in inside), default=0)
        notice = element.startswith('AXGroup') and any(RAN_LATE in inner for inner in inside if depth(inner) == nearest)
        if notice or element.startswith('AXScrollBar'):
            late = late or notice
            index = end
        else:
            kept.append(line)
            index += 1
    return kept, late


def name_of(path):
    name = Path(path).stem
    return name[len('window-') :] if name.startswith('window-') else name


def png_size(data):
    if len(data) < 24 or data[:8] != b'\x89PNG\r\n\x1a\n' or data[12:16] != b'IHDR':
        return None
    return struct.unpack('>II', data[16:24])


def gathered(files):
    """The texts and picture sizes among (path in the source, bytes), and
    the states that showed the late notice."""
    texts, pictures, late = {}, {}, []
    for path, data in files:
        if path.endswith('.png'):
            size = png_size(data)
            pictures[name_of(path)] = f'{size[0]} by {size[1]}' if size else 'not a PNG'
        elif path.endswith('.txt') and Path(path).parts[-2:-1] == ('trees',):
            lines, was_late = pruned(data.decode('utf-8', 'replace').splitlines())
            texts[name_of(path)] = [steady(line) for line in lines]
            if was_late:
                late.append(name_of(path))
    return texts, pictures, sorted(late)


def kept_text(text):
    """What keep() wrote: "== pictures" with a name and a size a line, then
    "== STATE" and its text for each state."""
    texts, pictures, lines, section = {}, {}, None, None
    for line in text.splitlines():
        if line.startswith(HEADING):
            section = line[len(HEADING) :]
            lines = None if section == PICTURES else texts.setdefault(section, [])
        elif lines is not None:
            lines.append(steady(line))
        elif section == PICTURES and '\t' in line:
            name, _, size = line.partition('\t')
            pictures[name] = size
        else:
            raise CannotCompareError('it is not text this script kept')
    return {name: pruned(lines)[0] for name, lines in texts.items()}, pictures, []


def read(source):
    """The texts by state, the pictures' sizes by state, and the states
    that showed the late notice."""
    source = Path(source)
    if source.is_dir():
        found = [*source.glob('trees/*.txt'), *source.glob('pictures/*.png')]
        files = [(str(path.relative_to(source)), path.read_bytes()) for path in sorted(found)]
        texts, pictures, late = gathered(files)
    elif source.is_file() and zipfile.is_zipfile(source):
        with zipfile.ZipFile(source) as archive:
            files = [(name, archive.read(name)) for name in archive.namelist() if not name.endswith('/')]
        texts, pictures, late = gathered(files)
    elif source.is_file():
        try:
            texts, pictures, late = kept_text(source.read_text(encoding='utf-8'))
        except (CannotCompareError, UnicodeDecodeError) as error:
            raise CannotCompareError(f'{source}: it is not text this script kept, nor a ZIP') from error
    else:
        raise CannotCompareError(f'{source} is not there')
    if not texts:
        raise CannotCompareError(f'{source} holds no accessibility text')
    return texts, pictures, late


def compared(before, after):
    """The report's lines, and how many things differ."""
    (old_texts, old_pictures, _), (new_texts, new_pictures, late) = before, after
    lines, differ = [], 0
    for name in sorted(old_texts.keys() | new_texts.keys()):
        if name not in new_texts:
            differ += 1
            lines.append(f'== {name}: kept from before, and not in this run')
        elif name not in old_texts:
            differ += 1
            lines.append(f'== {name}: new in this run ({len(new_texts[name])} lines), nothing kept to compare it with')
        elif old_texts[name] == new_texts[name]:
            lines.append(f'== {name}: the same')
        else:
            differ += 1
            changes = [
                line
                for line in difflib.unified_diff(old_texts[name], new_texts[name], lineterm='', n=1)
                if not line.startswith(('---', '+++'))
            ]
            marked = sum(line.startswith(('+', '-')) for line in changes)
            lines.append(f'== {name}: {marked} line(s) differ, - before and + now')
            lines.extend(changes)
    picture_lines = []
    for name in sorted(old_pictures.keys() | new_pictures.keys()):
        old, new = old_pictures.get(name), new_pictures.get(name)
        if old == new:
            continue
        differ += 1
        if new is None:
            picture_lines.append(f'{name}: {old} before, and not drawn in this run')
        elif old is None:
            picture_lines.append(f'{name}: new in this run, {new}')
        else:
            picture_lines.append(f'{name}: {old} before, {new} now')
    lines.append(
        f'== pictures: {len(new_pictures)} in this run' + (', names and sizes as before' if not picture_lines else '')
    )
    lines.extend(picture_lines)
    if late:
        lines.append(
            f'== the notice that Convolver has run late showed in: {", ".join(late)}. It is left out of the '
            "comparison: a busy Mac brings it, and Technical details' figures say how late."
        )
    return lines, differ


def keep(target, after):
    texts, pictures = after[:2]
    parts = [HEADING + PICTURES, *(f'{name}\t{size}' for name, size in sorted(pictures.items()))]
    for name, lines in sorted(texts.items()):
        parts += [HEADING + name, *lines]
    partial = target.with_name(target.name + '.partial')
    target.parent.mkdir(parents=True, exist_ok=True)
    partial.write_text('\n'.join(parts) + '\n', encoding='utf-8')
    partial.replace(target)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n', 1)[0])
    parser.add_argument('before', type=Path, help='the text kept from the last release, or an earlier ZIP')
    parser.add_argument('after', type=Path, help="this run's window-look.zip or folder")
    parser.add_argument('--keep', action='store_true', help="replace BEFORE's text with AFTER's afterwards")
    args = parser.parse_args(argv)
    try:
        after = read(args.after)
        if args.keep and (args.before.is_dir() or (args.before.is_file() and zipfile.is_zipfile(args.before))):
            raise CannotCompareError(f'--keep writes the text file it keeps, and {args.before} is a folder or a ZIP')
        if args.keep and not args.before.exists():
            before, first = ({}, {}, []), True
        else:
            before, first = read(args.before), False
    except (CannotCompareError, OSError, zipfile.BadZipFile) as error:
        print(f'window_compare: {error}', file=sys.stderr)
        return 2
    if first:
        print(f"Nothing was kept in {args.before} yet: this run's text is the first.")
        differ = 0
    else:
        lines, differ = compared(before, after)
        print(f"Convolver's window: {args.before} (before) against {args.after} (now)")
        print('\n'.join(lines))
        print(f'{differ} thing(s) differ.' if differ else 'Nothing differs.')
    if args.keep:
        # A run that ended early would shrink what is kept, and the next release would be compared with less.
        gone = sorted((before[0].keys() - after[0].keys()) | (before[1].keys() - after[1].keys()))
        if gone:
            print(
                f'Not kept: this run lacks {", ".join(gone)}, which {args.before} holds. If the script no longer '
                f'draws or reads them, delete {args.before} and keep this run as the first.'
            )
            return 2
        keep(args.before, after)
        print(f"Kept this run's text and picture sizes in {args.before}.")
    return 1 if differ else 0


if __name__ == '__main__':
    sys.exit(main())
