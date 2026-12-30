#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check change fragments, or fold them into the shared records and delete them.

Each pull request adds its own file under changes/ (changes/README.md shows
the form) instead of editing the top of CHANGELOG.md, TODO.md's done list or
docs/project/decisions.md, so that two pull requests never edit the same
lines. Folding moves every fragment's entries into those pages and
deletes the fragments (DOC-20, docs/develop/workflow.md#change-fragments).
A pull request leaves TODO.md's open items alone as well (DOC-113): folding
a finished item's line takes its open item out of TODO.md, and says which
mentions of it, and which items a fragment only advanced, are left to bring
up to date by hand. A change that alters what a plug-in host shows also
says what a person should look at in a real host (HOST-31): folding gathers
those lines in docs/project/host-look.md, which the release smoke test asks.

    python3 scripts/fold_changes.py --check   # validate only (pre-commit)
    python3 scripts/fold_changes.py           # fold, then delete the fragments

Uses only the standard library. Run from anywhere; --root names the checkout.
"""

import argparse
import os
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from helpers import GitError, git, markdown_lines

FRAGMENTS = 'changes'
CHANGELOG = 'CHANGELOG.md'
TODO = 'TODO.md'
DECISIONS = 'docs/project/decisions.md'
LOOK = 'docs/project/host-look.md'

# CHANGELOG groups under [Unreleased], in the order the changelog keeps them.
GROUPS = ('Added', 'Changed', 'Deprecated', 'Removed', 'Fixed', 'Security', 'For contributors')
DONE = 'Done'
DECISION_PREFIX = 'Decisions: '
# What to look at in a real host at the next release: the page's section the
# entries fold into, oldest first, and what an entry may be. The smoke test
# prints each entry in a terminal and asks ok, fail or skip, so an entry is
# plain text that starts with its TODO ID and ends with a question.
HOST_LOOK = 'Host look'
LOOK_SECTION = 'To look at'
LOOK_ENTRY = re.compile(r'^- [A-Z][A-Z0-9]*-\d+(?:, [A-Z][A-Z0-9]*-\d+)*: \S')
LOOK_LONGEST = 600
LOOK_MOST = 10
# An entry that has the smoke test work one of its deeper checks in place of
# asking the entry: "ID: Deeper check NAME: what changed. Question?", NAME
# being one the smoke test has in its DEEPER list. Anything else that sets
# out to name one would be asked as an ordinary question, which nobody meant.
LOOK_DEEPER = re.compile(r'^- [^:]+: deeper checks?\b', re.IGNORECASE)
LOOK_DEEPER_NAMED = re.compile(r'^- [^:]+: Deeper check ([a-z][a-z-]*): \S')
SMOKE_TEST = Path(__file__).resolve().parent / 'mac_smoke.sh'
# decisions.md runs each section oldest first, except this one, newest first.
NEWEST_FIRST_DECISIONS = {'Releases'}
# The paragraph that opens TODO's list of items finished since the last move
# to docs/archive/todo/; new lines go at the top of the list after it.
DONE_LIST_LEAD = 'Items finished since then are listed here'

DONE_LINE = re.compile(r'^- \[[xX]\] \*\*([A-Z][A-Z0-9]*-\d+) — ')
OPEN_LINE = re.compile(r'^- \[ \] \*\*([A-Z][A-Z0-9]*-\d+) — ')
# Any TODO item line, ticked or not: allowed only under Done.
TODO_LINE = re.compile(r'^- \[[ xX]\] \*\*[A-Z][A-Z0-9]*-\d+ — ')
INLINE_LINK = re.compile(r'(\]\()(\s*<?)([^\s()<>]+)')
CODE_SPAN = re.compile(r'(`+).*?\1')
FRAGMENT_NAME = re.compile(r'^([A-Z][A-Z0-9]*-\d+)(?:-[a-z0-9]+)*\.md$')


class FragmentError(ValueError):
    pass


def fragment_paths(root):
    folder = root / FRAGMENTS
    if not folder.is_dir():
        return []
    return sorted(path for path in folder.glob('*.md') if path.name != 'README.md')


def parse(path):
    """Return [(section, [lines])] for one fragment, or raise FragmentError."""
    name = f'{FRAGMENTS}/{path.name}'
    if not FRAGMENT_NAME.match(path.name):
        raise FragmentError(
            f'{name}: name a fragment after its TODO ID, with an optional lower-case suffix '
            '(PLUG-40.md, PLUG-39-step6.md), so that each pull request adds its own file'
        )
    sections, current, title = [], None, False
    for number, line in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
        stripped = line.strip()
        if current is None and (not stripped or (stripped.startswith('<!--') and stripped.endswith('-->'))):
            continue
        if line.startswith('# ') and not title and current is None:
            title = True
            continue
        heading = re.match(r'^##\s+(.+?)\s*$', line)
        if heading:
            section = heading.group(1)
            if not (section in (*GROUPS, DONE, HOST_LOOK) or section.startswith(DECISION_PREFIX)):
                allowed = ', '.join((*GROUPS, DONE, HOST_LOOK, DECISION_PREFIX + '<section of decisions.md>'))
                raise FragmentError(f'{name}:{number}: unknown section "{section}"; use one of: {allowed}')
            if any(section == seen for seen, _ in sections):
                raise FragmentError(f'{name}:{number}: section "{section}" appears twice; merge them')
            current = (section, [])
            sections.append(current)
            continue
        if current is None:
            raise FragmentError(
                f'{name}:{number}: text before the first "## " section; start with "# <ID>" then sections'
            )
        if line.startswith('#'):
            raise FragmentError(f'{name}:{number}: only "## " sections are allowed in a fragment')
        if not stripped:
            continue  # The records keep tight lists: blank lines are dropped.
        if not line.startswith(('- ', '  ')):
            raise FragmentError(
                f'{name}:{number}: only list entries ("- ") and their indented continuation lines '
                'are folded; put notes for reviewers in the pull request instead'
            )
        if re.match(r'^\s*\[[^\]]+\]:', line):
            raise FragmentError(f'{name}:{number}: use inline links; reference definitions are not rewritten')
        current[1].append(line.rstrip())
    if not title:
        raise FragmentError(f'{name}: start with a "# " title, such as "# PLUG-40"')
    if not sections:
        raise FragmentError(f'{name}: no sections; add at least one, such as "## Changed"')
    for section, lines in sections:
        if not lines:
            raise FragmentError(f'{name}: section "{section}" is empty')
        if not lines[0].startswith('- '):
            raise FragmentError(f'{name}: section "{section}" must be a list; start each entry with "- "')
        if section != DONE:
            for line in lines:
                if TODO_LINE.match(line):
                    raise FragmentError(
                        f'{name}: "{line[:40]}…" is a TODO line under "{section}"; it would be folded '
                        'there and the item would vanish from TODO, so put it under "## Done"'
                    )
        if section == DONE:
            for line in lines:
                if line.startswith('- ') and not DONE_LINE.match(line):
                    raise FragmentError(
                        f'{name}: "{line[:40]}…" in Done is not a ticked TODO line, '
                        'such as "- [x] **DOC-20 — Title.** 21 November 2026, PR #257 (…)."'
                    )
        if section == HOST_LOOK:
            for entry in look_entries(lines):
                problem = look_problem(entry)
                if problem:
                    raise FragmentError(f'{name}: "{entry[:40]}…" in {HOST_LOOK} {problem}')
    return sections


def look_entries(lines):
    """Each list entry among these lines as one line of text, "- " included,
    as scripts/mac_smoke.sh reads the page (its look_entries; a test holds
    the two to each other): an entry starts with "- ", goes on through lines
    indented by two spaces or more, and ends at any other line."""
    entries, inside = [], False
    for line in lines:
        if line.startswith('- '):
            entries.append(line.rstrip())
            inside = True
        elif inside and re.match(r'^ {2,}\S', line):
            entries[-1] += ' ' + line.strip()
        else:
            inside = False
    return entries


def deeper_checks():
    """The names of the smoke test's deeper checks, from its DEEPER list."""
    text = SMOKE_TEST.read_text(encoding='utf-8') if SMOKE_TEST.is_file() else ''
    found = re.search(r'^DEEPER="([a-z -]+)"$', text, re.MULTILINE)
    if not found:
        raise FragmentError(f'{SMOKE_TEST.name} has no DEEPER="…" line naming its deeper checks')
    return found[1].split()


def look_problem(entry):
    """Why the smoke test could not ask this entry of a person, or ''."""
    text = entry[2:]
    if not LOOK_ENTRY.match(entry):
        return 'must start with its TODO ID and a colon, such as "- PLUG-40: In REAPER, …"'
    if not text.endswith('?'):
        return 'must end with the question a person answers ok, fail or skip, such as "… Does the echo play on?"'
    if any(mark in text for mark in ('](', '`', '*', '<')):
        return (
            'is shown in a terminal as it is written: use plain text, with no link or code span '
            'and neither * nor < (write "below" or "less than")'
        )
    if len(text) > LOOK_LONGEST:
        return f'is {len(text)} characters long; say what to do and what to see in {LOOK_LONGEST} at most'
    if LOOK_DEEPER.match(entry):
        named = LOOK_DEEPER_NAMED.match(entry)
        if not named or named[1] not in deeper_checks():
            return (
                'names no deeper check of the smoke test: write "ID: Deeper check NAME: what changed. Question?" '
                f'with NAME one of {", ".join(deeper_checks())}'
            )
    return ''


def page_look_entries(lines):
    """The entries of the page's list, or None where it has no such section."""
    bounds = section_bounds(lines, LOOK_SECTION, 2)
    return None if bounds is None else look_entries(lines[slice(*bounds)])


def rewrite_links(lines, page):
    """Fragment links are relative to the fragment, as in any page, so they
    work where the fragment is read; make them relative to the page they are
    folded into instead."""
    base = str(Path(page).parent)

    def relative(match):
        target = match.group(3)
        if re.match(r'^[a-z][a-z0-9+.-]*:', target, re.IGNORECASE) or target.startswith(('#', '/')):
            return match.group(0)
        path, hash_mark, fragment = target.partition('#')
        if path:
            from_root = os.path.normpath(f'{FRAGMENTS}/{path}')
            path = os.path.relpath(from_root, base).replace(os.sep, '/')
        return match.group(1) + match.group(2) + path + hash_mark + fragment

    def outside_code(line):
        # A link written inside inline code is an example, kept as written
        # (as check_doc_links.py does, one line at a time).
        parts, last = [], 0
        for span in CODE_SPAN.finditer(line):
            parts += [INLINE_LINK.sub(relative, line[last : span.start()]), span.group(0)]
            last = span.end()
        return ''.join([*parts, INLINE_LINK.sub(relative, line[last:])])

    return [outside_code(line) for line in lines]


def section_bounds(lines, heading, level, start=0, end=None):
    """(first line after the heading, end of the section) or None."""
    end = len(lines) if end is None else end
    marker = '#' * level + ' '
    fenced = [in_fence for _, in_fence in markdown_lines('\n'.join(lines))]
    for index in range(start, end):
        if not fenced[index] and lines[index].rstrip() == marker + heading:
            stop = index + 1
            while stop < end and (fenced[stop] or not re.match(rf'^#{{1,{level}}} ', lines[stop])):
                stop += 1
            return index + 1, stop
    return None


def insert_top(lines, body_start, body_end, entries):
    """Insert entries before a section's first list item, or after its prose
    when it has no list yet."""
    for index in range(body_start, body_end):
        if lines[index].startswith('- '):
            lines[index:index] = entries
            return
    insert_bottom(lines, body_start, body_end, entries)


def insert_bottom(lines, body_start, body_end, entries):
    """Insert entries after a section's last non-blank line, keeping one blank
    line between a list and the prose or heading around it."""
    index = body_end
    while index > body_start and not lines[index - 1].strip():
        index -= 1
    block = list(entries)
    if index == body_start or not lines[index - 1].startswith(('- ', '  ')):
        block.insert(0, '')
    if index < len(lines) and lines[index].strip():
        block.append('')
    lines[index:index] = block


def fold_changelog(lines, section, entries):
    unreleased = section_bounds(lines, '[Unreleased]', 2)
    if unreleased is None:
        raise FragmentError(f'{CHANGELOG}: no "## [Unreleased]" section to fold into')
    group = section_bounds(lines, section, 3, *unreleased)
    if group is None:
        # Create the group in its place among the others.
        later = GROUPS[GROUPS.index(section) + 1 :]
        index = unreleased[1]
        for name in later:
            found = section_bounds(lines, name, 3, *unreleased)
            if found:
                index = found[0] - 1
                break
        while index > unreleased[0] and not lines[index - 1].strip():
            index -= 1
        lines[index:index] = ['', '### ' + section, '', *entries]
        return
    insert_top(lines, group[0], group[1], entries)


def fold_done(lines, entries):
    done = section_bounds(lines, 'Done', 2)
    if done is None:
        raise FragmentError(f'{TODO}: no "## Done" section to fold into')
    start = done[0]
    for index in range(done[0], done[1]):
        if lines[index].startswith(DONE_LIST_LEAD):
            start = index
            break
    insert_top(lines, start, done[1], entries)


def open_part(lines):
    """Where TODO's open items end: the line of its "## Done" heading."""
    done = section_bounds(lines, 'Done', 2)
    return done[0] - 1 if done else len(lines)


def remove_open_item(lines, identifier):
    """Take a finished item's open entry, with its continuation lines, out of
    TODO.md. Pull requests no longer do this themselves (DOC-113), so that
    they never edit the same lines of TODO.md. True when one was removed."""
    end = open_part(lines)
    for index in range(end):
        match = OPEN_LINE.match(lines[index])
        if not match or match.group(1) != identifier:
            continue
        stop = index + 1
        while stop < end and lines[stop].startswith('  ') and lines[stop].strip():
            stop += 1
        del lines[index:stop]
        # The last item of a list leaves two blank lines behind: keep one.
        if 0 < index < len(lines) and not lines[index].strip() and not lines[index - 1].strip():
            del lines[index]
        return True
    return False


def mentions(lines, identifier):
    """Line numbers of TODO's open part that still name the item."""
    named = re.compile(rf'(?<![A-Za-z0-9_-]){re.escape(identifier)}(?![0-9])')
    return [index + 1 for index in range(open_part(lines)) if named.search(lines[index])]


def by_hand(todo, finished, advanced):
    """What folding leaves for a person: mentions of the items it took out
    (rows of the execution priorities, other items' text), and the open items
    that a fragment advanced without finishing."""
    notes = [
        f'{TODO}:{number} still names {identifier}, which is finished: rewrite or remove the mention'
        for identifier in finished
        for number in mentions(todo, identifier)
    ]
    still_open = {match.group(1) for line in todo[: open_part(todo)] if (match := OPEN_LINE.match(line))}
    notes += [
        f'{FRAGMENTS}/{name} advanced {identifier}, which stays open: '
        f'check that its Remains in {TODO} says what is left'
        for name, identifier in advanced
        if identifier in still_open and identifier not in finished
    ]
    return notes


def fold_decision(lines, section, entries):
    bounds = section_bounds(lines, section, 2)
    if bounds is None:
        raise FragmentError(f'{DECISIONS}: no "## {section}" section; use one of its existing sections')
    if section in NEWEST_FIRST_DECISIONS:
        insert_top(lines, bounds[0], bounds[1], entries)
    else:
        insert_bottom(lines, bounds[0], bounds[1], entries)


def git_output(root, *args):
    """What git prints, or '' when it fails or cannot run."""
    try:
        return git(*args, cwd=root).strip()
    except (OSError, GitError):
        return ''


def main_line(root):
    """The history that says when fragments reached main: origin/main when
    the checkout has it, so that a branch which merged main in (the
    release-notes pull request, refreshed) still dates each fragment by its
    own arrival on main rather than by that merge; otherwise HEAD."""
    return 'origin/main' if git_output(root, 'rev-parse', '--verify', '--quiet', 'origin/main') else 'HEAD'


def added_time(root, path, line):
    """When the fragment reached the main line (seconds), so entries keep the
    order their pull requests merged in: --first-parent dates a fragment from
    a merged branch by its merge, not by the branch's own commit. A fragment
    not on that line yet (added on this branch) counts from this branch's
    history, and an uncommitted one comes last."""
    name = path.relative_to(root).as_posix()
    for ref in dict.fromkeys((line, 'HEAD')):
        stamp = git_output(root, 'log', '--first-parent', '--diff-filter=A', '--format=%ct', '-1', ref, '--', name)
        if stamp:
            return int(stamp)
    return sys.maxsize


def read_page(root, name):
    path = root / name
    if not path.exists():
        raise FragmentError(f'{name}: missing; fragments fold into it')
    return path.read_text(encoding='utf-8').splitlines()


def check(root):
    """Parse every fragment and make sure each section has somewhere to go.
    The list of what to look at in a host is edited by hand before a release,
    so its entries are checked where it stands too."""
    parsed = [(path, parse(path)) for path in fragment_paths(root)]
    decisions = None
    listed = page_look_entries(read_page(root, LOOK)) if (root / LOOK).exists() else None
    if listed is None and (root / LOOK).exists():
        raise FragmentError(f'{LOOK}: no "## {LOOK_SECTION}" section, which the release smoke test reads')
    for entry in listed or ():
        problem = look_problem(entry)
        if problem:
            raise FragmentError(f'{LOOK}: "{entry[:40]}…" {problem}')
    for path, sections in parsed:
        for section, _ in sections:
            if section == HOST_LOOK and listed is None:
                read_page(root, LOOK)  # Says that the page is missing.
            if section.startswith(DECISION_PREFIX):
                decisions = decisions if decisions is not None else read_page(root, DECISIONS)
                target = section[len(DECISION_PREFIX) :]
                if section_bounds(decisions, target, 2) is None:
                    raise FragmentError(
                        f'{FRAGMENTS}/{path.name}: "{section}" names no "## {target}" section in {DECISIONS}'
                    )
    return parsed


def shallow(root):
    # Outside a Git checkout every fragment counts as uncommitted.
    return git_output(root, 'rev-parse', '--is-shallow-repository') == 'true'


def fold(root):
    """Fold every fragment. Returns the fragments folded, the notes on what
    is left to edit by hand, and how many entries the list of what to look
    at in a host then has, or None when no fragment added to it."""
    parsed = check(root)
    if not parsed:
        return [], [], None
    if shallow(root):
        raise FragmentError(
            'this is a shallow clone, which cannot tell when older fragments reached main, so entries '
            'would fold out of order; run "git fetch --unshallow" and fold from an up-to-date main'
        )
    line = main_line(root)
    parsed.sort(key=lambda item: (added_time(root, item[0], line), item[0].name))
    pages = {name: read_page(root, name) for name in (CHANGELOG, TODO, DECISIONS)}
    if any(section == HOST_LOOK for _, sections in parsed for section, _ in sections):
        pages[LOOK] = read_page(root, LOOK)
    originals = {name: list(lines) for name, lines in pages.items()}
    # Oldest first: newest-first lists insert at the top, so the newest ends up
    # there; oldest-first decision sections append.
    finished, advanced = [], []
    for path, sections in parsed:
        advanced.append((path.name, FRAGMENT_NAME.match(path.name).group(1)))
        for section, entries in sections:
            if section in GROUPS:
                fold_changelog(pages[CHANGELOG], section, rewrite_links(entries, CHANGELOG))
            elif section == DONE:
                for entry in entries:
                    done = DONE_LINE.match(entry)
                    if done:
                        remove_open_item(pages[TODO], done.group(1))
                        finished.append(done.group(1))
                fold_done(pages[TODO], rewrite_links(entries, TODO))
            elif section == HOST_LOOK:
                # No links to rewrite: an entry has none.
                insert_bottom(pages[LOOK], *section_bounds(pages[LOOK], LOOK_SECTION, 2), entries)
            else:
                target = section[len(DECISION_PREFIX) :]
                fold_decision(pages[DECISIONS], target, rewrite_links(entries, DECISIONS))
    for name, lines in pages.items():
        if lines != originals[name]:
            (root / name).write_text('\n'.join(lines) + '\n', encoding='utf-8')
    for path, _ in parsed:
        path.unlink()
    listed = len(page_look_entries(pages[LOOK])) if LOOK in pages else None
    return [path for path, _ in parsed], by_hand(pages[TODO], finished, advanced), listed


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--check', action='store_true', help='validate the fragments; change nothing')
    args = parser.parse_args()
    root = args.root.resolve()
    try:
        if args.check:
            count = len(check(root))
            print(f'{count} change fragment(s) are well formed')
            return 0
        folded, notes, listed = fold(root)
    except FragmentError as error:
        print(f'Change fragments: {error}. See {FRAGMENTS}/README.md', file=sys.stderr)
        return 1
    if not folded:
        print('No change fragments to fold')
        return 0
    for path in folded:
        print(f'Folded and deleted {FRAGMENTS}/{path.name}')
    pages = f'{CHANGELOG}, {TODO} and {DECISIONS}' if listed is None else f'{CHANGELOG}, {TODO}, {DECISIONS} and {LOOK}'
    print(f'Folded {len(folded)} fragment(s) into {pages}; review and commit the result')
    if listed is not None and listed > LOOK_MOST:
        # Not for this fold to change: entries move as they were written.
        print(
            f'{LOOK} now has {listed} entries; the release-notes pull request brings it to {LOOK_MOST} at most, '
            'the common journeys first'
        )
    if notes:
        print('Left to edit by hand before committing:')
        for note in notes:
            print(f'  {note}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
