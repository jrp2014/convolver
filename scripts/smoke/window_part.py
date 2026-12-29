#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Convolver's window in the release smoke test's own host, by script.

scripts/mac_smoke.sh runs this once the new release is installed (HOST-31,
step 3 of docs/project/plans/2026-12-28-unattended-smoke-test.md). The
installed Audio Unit is loaded by scripts/smoke/trial_host.m in that
program's own process, where its window can be read and worked without
any macOS permission: nothing is sent to another program. The host plays
a clip through the unit, as a host does, so the window shows what it
shows while music plays; no sound device is opened and nothing is heard.

What it does, and the findings it writes, each key beginning "window.":

  the window opens, and the unit gives the expected version and says it
  was loaded from the installed component (opened, version);
  the echo dropped on the window loads and plays, and its render is the
  command-line tool's (drop.loaded, plays, render);
  each view of the Show bar and Technical details, in light and in dark
  (show.*, technical-details.*, appearance.*);
  Gain typed in its box: Return sets it and Escape puts the old value
  back, and the render with that gain is the command-line tool's with
  the same (keys.*, gain-render, gain-back);
  a filter for another sample rate dropped on the window is refused and
  the echo plays on, by its render (refusal.*);
  the window small and large (size.*); every other picture is drawn at
  one size, 560 by 580 points, whatever size the window opened at;
  a list of filters at each sample rate it names (list.*).

Each state is drawn into FOLDER/pictures and what accessibility says of
it is written to FOLDER/trees, for comparison with the last release's.
Each finding is one line of FOLDER/results.tsv: a key, then pass, fail,
skip or info, then the detail. The unit is given a Convolver log of its
own, FOLDER/convolver-log.txt, and keeps its per-user files (the Recent
Filters list, the Response view's choices and size) beside it, so the
person's are neither read nor written; they are put back only where the
unit did not take that log. A host that gives no answer is stopped and
asked nothing more, and that is a failed finding (window.stopped) so that
it is looked at.

With --zip, the findings, the pictures, the accessibility text and that
log, and nothing else in FOLDER, are also written to that ZIP, the one
file to send for the review (scripts/smoke/window_compare.py compares its
text with the last release's).

Usage: window_part.py --package FOLDER --folder NEW_FOLDER --version V
           --host-tool PROGRAM [--zip FILE]
"""

import argparse
import re
import signal
import subprocess
import sys
import time
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import reaper_check
from trial import (
    CLI,
    CLIP,
    ECHO,
    ECHO_44,
    REPEAT,
    KeptSettings,
    OutOfSightError,
    OwnHost,
    RefusedError,
    Results,
    StoppedError,
    run,
    say,
    undisturbed,
)

AU_BUNDLE = Path.home() / 'Library/Audio/Plug-Ins/Components/Convolver.component'
RATE = 48000
# Seconds of the clip and its tail that are rendered, as REAPER's renders are.
SECONDS = 21
VIEWS = ('Response', 'Speakers', 'Reverb', 'Details')
APPEARANCES = ('light', 'dark')
# The large one is as large as the screen allows, so only the small one must be exact.
SIZES = (('small', 560, 420, True), ('large', 1400, 900, False))
# The size every other picture is drawn at, in points: a window opens at the
# size its last user left it, which differs from Mac to Mac, and pictures are
# compared from release to release.
USUAL = (560, 580)
DETAILS = 'Technical details'
# A row that only Technical details holds (portable/host_report_text.cpp).
DETAILS_HOLDS = 'Processing time'
# What the window's appearance is named when it is dark. With Increase
# Contrast on, macOS names the two NSAppearanceNameAccessibilityHighContrastAqua
# and ...HighContrastDarkAqua, so the name is searched and not matched whole.
DARK_IN_NAME = 'Dark'
LOG_NAME = 'convolver-log.txt'
FINISHED = 'window.finished'


class WindowPart:
    def __init__(self, args):
        self.package = Path(args.package).resolve()
        self.folder = Path(args.folder).resolve()
        self.version = args.version
        self.host_tool = args.host_tool
        self.results = Results(self.folder / 'results.tsv')
        self.cli = self.package / CLI
        self.host = None
        # A Convolver log of this run's own. Convolver keeps its Recent
        # Filters list and the Response view's choices and size beside the
        # log that CONVOLVER_LOG names, so the unit in this host starts as a
        # new installation does and writes nothing among the person's files.
        self.log = self.folder / LOG_NAME

    # -- the Convolver log -----------------------------------------------

    def version_check(self):
        """The version the unit gave itself in this host, and the file it
        says it was loaded from."""
        try:
            data = self.log.read_bytes()
        except OSError:
            data = b''
        wanted = re.compile(
            r'Convolver (\S+) Audio Unit #\d+ in [^(]+ \(process ' + str(self.host.process.pid) + r'\): Session: (.*)'
        )
        lines = data.decode('utf-8', errors='replace').splitlines()
        sessions = [found.groups() for line in lines if (found := wanted.search(line))]
        if not sessions:
            return self.results.add(
                'window.version',
                'fail',
                f'{self.log.name}, the Convolver log this host was told to use, has no Session line from the '
                'Audio Unit in it',
            )
        version, message = sessions[-1]
        loaded = message.rsplit(' loaded from ', 1)[-1].rstrip('.') if ' loaded from ' in message else ''
        here = bool(loaded) and AU_BUNDLE.resolve() in Path(loaded).resolve().parents
        expected = version == self.version or version.startswith(f'{self.version}+g')
        return self.results.check(
            'window.version',
            expected and here,
            f'the Audio Unit in this host says it is Convolver {version} (expected {self.version}), loaded from '
            f'{loaded or "a file it does not name"}' + ('' if here else f', which is not in {AU_BUNDLE}'),
        )

    def faults(self):
        """No Audio fault in what the unit wrote of this run."""
        try:
            lines = self.log.read_bytes().decode('utf-8', errors='replace').splitlines()
        except OSError as error:
            return self.results.add('window.no-audio-fault', 'fail', f'{self.log.name} could not be read: {error}')
        found = [line for line in lines if 'audio fault' in line.lower()]
        return self.results.check(
            'window.no-audio-fault',
            not found,
            f'{len(lines)} lines in {self.log.name}'
            + (f'; with Audio fault: {" | ".join(found)[:600]}' if found else ''),
        )

    # -- sound -----------------------------------------------------------

    def expected(self, name, *options):
        output = self.folder / f'{name}.wav'
        status, text = run(
            [
                self.cli,
                '--filter',
                self.package / ECHO / 'filter.cfg',
                '--input',
                self.package / CLIP,
                '--output',
                output,
                *options,
            ]
        )
        return output if status == 0 else text

    def rendered(self, key, name, expected, what):
        """The host's render of the clip against the command-line tool's."""
        output = self.folder / f'{name}.wav'
        try:
            said = ' '.join(self.host.call('render', output, SECONDS))
        except OutOfSightError:
            raise
        except RefusedError as error:
            return self.results.add(key, 'fail', f'{what}: the host wrote no render: {error}')
        if not isinstance(expected, Path):
            return self.results.add(key, 'fail', f'{what}: nothing to compare with: {expected}')
        try:
            outcome = reaper_check.compare(self.cli, output, expected, timeout=120)
        except subprocess.TimeoutExpired:
            return self.results.add(key, 'fail', f'{what}: {said}; the comparison gave no answer in 120 seconds')
        return self.results.check(key, outcome['match'], f'{what}: {said}; {outcome["output"]}')

    def plays(self):
        """Whether sound goes in and comes out, and the unit refuses no block."""
        host = self.host
        host.call('levels')
        time.sleep(2)
        said = ' '.join(host.call('levels'))
        found = re.search(r'playing: yes; in: ([^;]+); out: ([^;]+); blocks: (\d+); refused: (\d+)', said)
        return self.results.check(
            'window.plays',
            bool(found) and 'silence' not in found.group(1, 2) and int(found.group(3)) > 0 and int(found.group(4)) == 0,
            said,
        )

    # -- the window ------------------------------------------------------

    def look(self, name, *, tree):
        """The state's picture and, with `tree`, what accessibility says of it."""
        self.host.picture(name)
        return self.host.tree(name) if tree else ''

    def appearance(self, key, name):
        """Sets Light or Dark, and judges by what the window then reports."""
        try:
            said = ' '.join(self.host.call('appearance', name))
        except OutOfSightError:
            raise
        except RefusedError as error:
            return self.results.add(f'window.{key}', 'fail', str(error))
        named = said.rpartition(' ')[2]
        fits = 'Aqua' in named and (DARK_IN_NAME in named) == (name == 'dark')
        return self.results.check(f'window.{key}', fits, f'{said} (asked for {name})')

    def shown(self, key, *names):
        """Chooses a view in the Show bar, and reads the bar to see that it is chosen."""
        host = self.host
        if not host.act(key, 'choose', 'Show', *names):
            return False
        time.sleep(0.5)
        now = host.value('Show')
        return self.results.check(f'window.{key}.chosen', now in names, f'the Show bar now has {now!r} chosen')

    def resized(self, key, width, height, *, exact=True):
        """Sets the window's size; with `exact`, a size that did not take is a failed finding."""
        return self.host.act(key, 'resize', width, height, wants=f'content now {width} by {height}' if exact else None)

    def technical_details(self, appearance, *, tree, details_text):
        """Opens Technical details, looks, and closes it again. Where the
        text is read, what it holds must be there now and not before."""
        host, results = self.host, self.results
        key = f'technical-details.{appearance}'
        if not host.act(key, 'disclose', DETAILS, wants=f'{DETAILS} is now open'):
            return
        time.sleep(0.5)
        text = self.look(f'{appearance}-technical-details', tree=tree)
        if tree:
            results.check(
                f'window.{key}.says',
                DETAILS_HOLDS in text and DETAILS_HOLDS not in details_text,
                f'"{DETAILS_HOLDS}" is in the text with {DETAILS} open: {DETAILS_HOLDS in text}; '
                f'and with it closed: {DETAILS_HOLDS in details_text}',
            )
        host.act(f'{key}.closed', 'disclose', DETAILS, wants=f'{DETAILS} is now closed')

    def views(self):
        """Each view and Technical details, in light and in dark."""
        for appearance in APPEARANCES:
            if not self.appearance(f'appearance.{appearance}', appearance):
                continue
            first = appearance == APPEARANCES[0]
            for view in VIEWS:
                names = (view, 'Outputs') if view == 'Speakers' else (view,)
                if not self.shown(f'show.{appearance}.{view}', *names):
                    continue
                text = self.look(f'{appearance}-{view.lower()}', tree=first)
                if view == 'Details':
                    self.technical_details(appearance, tree=first, details_text=text)
        self.appearance('appearance.light-again', APPEARANCES[0])
        self.shown('show.Response-again', 'Response')

    def gain(self, echo):
        """Gain typed in its box, by the keys and by the sound."""
        host, results = self.host, self.results
        typed = host.gain_keys()
        if typed is None:
            # The keys' own findings failed above; there is no Gain to judge by its sound.
            return results.add('window.gain-render', 'skip', 'the keys did not set Gain, so no render at it was made')
        # The command-line tool is given the Gain that was typed, not what the
        # unit then reads: a unit that took another value must not agree with itself.
        self.rendered(
            'window.gain-render',
            'gain',
            self.expected('gain-expected', '--gain-db', typed),
            f'the render with Gain at {typed} dB typed in the window against the command-line tool at the same',
        )
        # Back to 0 dB by the same keys, and the first render again.
        done = True
        try:
            host.call('focus', 'Gain (dB)')
            host.call('type', '0')
            host.call('key', 'return')
        except OutOfSightError:
            raise
        except RefusedError as error:
            done = False
            results.add('window.gain-back', 'fail', f'Gain could not be typed back to 0: {error}')
        time.sleep(0.3)
        if done:
            after = host.parameters().get('Gain', '(not read)')
            results.check('window.gain-back', after in ('0', '-0'), f'after 0 and Return the unit reads {after!r}')
        return self.rendered('window.gain-back-render', 'gain-back', echo, 'the render with Gain back at 0 dB')

    def refusal(self, echo):
        """A filter for another rate dropped while the echo plays: what the
        window says, and that the echo plays on."""
        host, results = self.host, self.results
        before = set(host.tree('before-refusal').splitlines())
        wrong = self.package / ECHO_44 / 'filter.cfg'
        if not host.act('refusal.drop', 'drop', wrong):
            return
        status = host.settled()
        after = host.tree('refusal')
        new = [line.strip() for line in after.splitlines() if line not in before]
        # The window's words for it, each in a line that was not there
        # before: the file it could not load, by name, and "Still playing"
        # with the name of the filter before it. Any other words about
        # playing, "not playing" among them, are no such line.
        names_refused = any('could not load' in line.lower() and ECHO_44.name in line for line in new)
        says_still = any('still playing' in line.lower() and ECHO.name in line for line in new)
        results.check(
            'window.refusal.said',
            names_refused and says_still,
            f'names the file it could not load: {names_refused}; says the echo is still playing: {says_still}; '
            f'Status: {status}; Filter: {host.value("Filter")}; the window now also says: {" | ".join(new)[:600]}',
        )
        for appearance in reversed(APPEARANCES):
            if self.appearance(f'refusal.appearance.{appearance}', appearance):
                time.sleep(0.3)
                host.picture(f'{appearance}-refusal')
        self.rendered('window.refusal.plays-on', 'refusal', echo, 'the render after the refused file against the echo')

    def sizes(self):
        host = self.host
        for label, width, height, exact in SIZES:
            if self.resized(f'size.{label}', width, height, exact=exact):
                time.sleep(0.5)
                host.picture(f'size-{label}')
        self.resized('size.back', *USUAL)

    def all_of_it(self):
        host, results = self.host, self.results
        text = host.ready()
        if 'READY' not in text:
            status = host.process.poll()
            ended = 'it is still running' if status is None else f'it ended with status {status}'
            results.add(
                'window.opened',
                'fail',
                f'the host did not bring the window up: {ended}; it wrote: {" ".join(text.split()) or "nothing"}; '
                f'and as errors: {host.said_last() or "nothing"}',
            )
            return
        results.add('window.opened', 'pass', ' '.join(text.split()))
        results.add('window.sight', 'info', ' '.join(host.call('sight')))
        self.version_check()
        self.resized('size.usual', *USUAL)
        self.appearance('appearance.start', APPEARANCES[0])
        if not host.act('rate.48000', 'rate', RATE):
            return
        if not host.act('play', 'play', self.package / CLIP):
            return
        time.sleep(0.5)
        self.look('no-filter', tree=True)

        echo_filter = self.package / ECHO / 'filter.cfg'
        if not host.act('drop', 'drop', echo_filter):
            return
        if not host.loaded('drop.loaded', f'{echo_filter} dropped on the window', echo_filter.name):
            host.tree('not-loaded')
            return
        self.plays()
        echo = self.expected('echo-expected')
        self.rendered('window.render', 'echo', echo, 'the render of the dropped echo against the command-line tool')
        self.views()
        self.gain(echo)
        self.refusal(echo)
        self.sizes()
        # Its own tone from here: a clip from a file is at one sample rate.
        if host.act('play.tone', 'play'):
            host.list_at_rates(self.package)
        host.act('stop', 'stop')
        results.add('window.parameters', 'info', str(host.parameters()))
        self.faults()
        # The last finding, and only of a run that came this far: without it
        # the smoke test does not count the window as looked at.
        results.add(FINISHED, 'pass', 'the script reached its end')

    def settings_check(self, kept):
        """Convolver's own per-user files, which this host should not have
        touched: it was told to keep its lists beside this run's log. Where
        the unit wrote that log, a file that changed meanwhile is another
        program's doing and is left alone. Where it did not, the unit did
        not take the log's place from this host, and the files are put back."""
        results = self.results
        took = self.log.is_file() and self.log.stat().st_size > 0
        if took:
            changed = kept.differing()
            if changed:
                results.add(
                    'window.settings',
                    'info',
                    f'changed during this part, by another program, and left as they are: {"; ".join(changed)}',
                )
            return
        changed, failed = kept.restore()
        if changed or failed:
            results.add(
                'window.settings-restored',
                'fail' if failed else 'info',
                f"the unit did not write {self.log.name}, so Convolver's own files were put back: "
                f'{"; ".join(changed) or "nothing"}' + (f'; could not put back: {"; ".join(failed)}' if failed else ''),
            )

    def main(self):
        results = self.results
        kept = KeptSettings()
        try:
            self.host = OwnHost(
                self.host_tool, results, self.folder, 'window', environment={'CONVOLVER_LOG': str(self.log)}
            )
        except OSError as error:
            results.add('window.not-started', 'skip', f'the host could not be started: {error}')
            return 0
        finished = False
        try:
            self.all_of_it()
            finished = True
        except OutOfSightError as error:
            # The host answers; its window cannot be read. The rest would read old text.
            finished = True
            results.add(
                'window.out-of-sight',
                'skip',
                f'the rest was not run; leave the small window in sight and run this again: {error}',
            )
        except StoppedError as error:
            results.add(
                'window.stopped',
                'fail',
                f'the host gave no answer and was stopped: {error}; its last errors: {self.host.said_last() or "none"}',
            )
        except RefusedError as error:
            finished = True
            results.add('window.refused', 'skip', f'the host refused a command, and the part ended there: {error}')
        finally:
            # Nothing ends this before the person's files are looked at, a second Control-C included.
            with undisturbed():
                try:
                    self.host.close(ask=finished)
                finally:
                    self.settings_check(kept)
        return 0


def zipped(folder, target):
    """The findings, pictures and accessibility text of FOLDER in one ZIP, by name."""
    named = [(folder / 'results.tsv', 'window-look/findings.tsv')]
    named += [(path, f'window-look/pictures/{path.name}') for path in sorted(folder.glob('pictures/window-*.png'))]
    named += [(path, f'window-look/trees/{path.name}') for path in sorted(folder.glob('trees/window-*.txt'))]
    named += [(folder / LOG_NAME, f'window-look/{LOG_NAME}')]
    partial = target.with_name(target.name + '.partial')
    try:
        with zipfile.ZipFile(partial, 'w', zipfile.ZIP_DEFLATED) as archive:
            for path, name in named:
                if path.is_file() and not path.is_symlink():
                    archive.write(path, name)
        partial.replace(target)
    except OSError as error:
        partial.unlink(missing_ok=True)
        say(f'window_part: could not write {target}: {error}; what it found is in {folder}')
        return False
    return True


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n', maxsplit=1)[0])
    parser.add_argument('--package', required=True, help='the unzipped package folder, holding bin/ and examples/')
    parser.add_argument('--folder', required=True, help='the folder for what this writes; it must not exist yet')
    parser.add_argument('--version', required=True, help='the version the installed Audio Unit should give itself')
    parser.add_argument('--host-tool', required=True, help='the compiled scripts/smoke/trial_host.m')
    parser.add_argument('--zip', type=Path, help='also write the findings, pictures and accessibility text to this ZIP')
    args = parser.parse_args(argv)
    package = Path(args.package)
    needed = (CLI, CLIP, ECHO / 'filter.cfg', ECHO_44 / 'filter.cfg', REPEAT / 'filter.cfg')
    missing = [str(path) for path in needed if not (package / path).exists()]
    if missing:
        print(f'window_part: {package} is not an unzipped package folder; missing: {", ".join(missing)}')
        return 2
    folder = Path(args.folder)
    try:
        # Made here and new, so that nothing in it is anyone else's.
        folder.mkdir(parents=True)
    except FileExistsError:
        print(f'window_part: {folder} exists already; name a folder that does not, and this makes it')
        return 2
    except OSError as error:
        print(f'window_part: could not make {folder}: {error}')
        return 2

    signals = [getattr(signal, name) for name in ('SIGINT', 'SIGTERM', 'SIGHUP') if hasattr(signal, name)]

    def interrupted(number, _frame):
        # The clean-up runs (the host stopped, Convolver's files put back), and a
        # second signal, as a closing terminal sends, does not cut it short.
        for later in signals:
            signal.signal(later, signal.SIG_IGN)
        raise KeyboardInterrupt('Control-C' if number == signal.SIGINT else f'signal {number}')

    for number in signals:
        signal.signal(number, interrupted)
    try:
        return WindowPart(args).main()
    except KeyboardInterrupt as error:
        say(f'window_part: interrupted ({error}); what it had found is in {folder}')
        return 130
    finally:
        if args.zip:
            zipped(folder, args.zip)


if __name__ == '__main__':
    sys.exit(main())
