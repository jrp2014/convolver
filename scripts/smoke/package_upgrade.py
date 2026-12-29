#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The upgrade a user of the Linux or Windows package makes, played in REAPER by script.

The Mac packages have the release smoke test (scripts/mac_smoke.sh): a
person installs the published release, saves a REAPER project with it,
installs the candidate over it and opens the project again. No person
does that with the Linux and Windows packages, so this does those parts
by script alone (HOST-31, step 6 of
docs/project/plans/2026-12-28-unattended-smoke-test.md), with the
scenarios the Mac smoke test plays in REAPER (scripts/smoke/reaper_part.py):

  1. The published release before the package, installed as the install
     guide says. On Linux its ZIP is unpacked with unzip and
     Convolver.vst3 copied into ~/.vst3; on Windows its installer runs
     silently and keeps its choices. REAPER loads the echo preset, takes
     Gain at -3 dB, renders and saves a project (B1, B1.window,
     script.previous-version).
  2. The package in its place, as the guide says to replace one: on Linux
     the old bundle removed and the new one copied, on Windows the
     package's installer run over the installed release. REAPER opens the
     project (E1.version, E1, E1.window), plays the plug-in's own estimate
     of the gain and plays bypassed (E2), and keeps a preset of two
     filters through a save and a reopening (N.pair).
  3. On Linux, REAPER shows Convolver's window, which there is a program
     of its own inside the bundle: that program runs from the installed
     bundle, a picture of the screen is kept for a person to look at
     (FOLDER/window/window.png, where ImageMagick's import is installed),
     and the program ends when the window is closed (script.window.shown,
     script.window.closed). The window needs Qt 6 or GTK 4 on the machine,
     as the install guide says.

Sound is compared with the render of the package's own command-line tool,
and the version with what the plug-in itself wrote in the Convolver log
for the REAPER this started. The LV2 plug-in is not played here: Jalv,
Carla and Ardour play it in CI.

Everything this writes is in FOLDER, which it makes and which must not
exist yet, and REAPER runs with settings of its own and no sound device.
On Linux a home folder of the run's own (FOLDER/home) also holds the
installed plug-in, the Convolver log and what Convolver keeps between
sessions, so nothing of the person's is read or changed and this can be
run on a desktop as well as on a CI machine; REAPER needs a display
there, so where there is none, run this under xvfb-run. On Windows the
installers put Convolver where they put it for everyone who uses the
computer, so there this runs on a GitHub Actions machine only.

FOLDER/results.tsv holds every finding, a line each: the part, the key,
then pass, fail, skip or info, then the detail; FOLDER/convolver-log.txt
is the plug-in's own log of the run. The exit status is 0 when every
finding that must pass did, 1 when one failed, was skipped or is missing,
and 2 when the run could not start.

Usage: package_upgrade.py PACKAGE FOLDER --reaper PROGRAM
           [--previous VERSION | --previous-package FILE]

PACKAGE is the folder of a CI run's candidate, which holds the package's
ZIP and, on Windows, its installer; on Linux the ZIP itself will do.
Without --previous-package (the published release's ZIP on Linux, its
installer on Windows) that file is downloaded from GitHub: of the release
--previous names, or else of the newest published release older than the
package (asked of GitHub with gh).
"""

import argparse
import contextlib
import json
import os
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from rehearsal import REPOSITORY, previous_release

REAPER_PART = Path(__file__).resolve().parent / 'reaper_part.py'
BUNDLE = Path('VST3/Convolver.vst3')
# The findings each part must end with as "pass" for the upgrade to count
# as played: the keys of the Mac smoke test's questions that
# reaper_part.py answers, and its own checks of the version and the window.
NEEDED = {
    'previous': ('B1', 'B1.window', 'script.previous-version'),
    'upgrade': ('E1.version', 'E1', 'E1.window', 'E2', 'N.pair'),
    'window': ('script.window.shown', 'script.window.closed'),
}
# Seconds for one part: REAPER's start, a few renders of the 21-second clip and a save.
PART_LIMIT = 15 * 60
# Seconds for an installer that asks nothing.
INSTALL_LIMIT = 5 * 60
# Seconds a program that ran out of time gets to stop what it started.
STOP_LIMIT = 30
# What lets this ask GitHub for the published releases on a CI machine:
# not passed on to REAPER, the plug-in or the package's tools.
TOKENS = ('GH_TOKEN', 'GITHUB_TOKEN')


def say(text):
    print(text, flush=True)


WINDOWS = os.name == 'nt'


def stop(process):
    """Ends a program that ran out of time, and what it started. It is
    asked first, so that reaper_part.py stops the REAPER it started as it
    does for Control-C; Windows has no such request for a program without
    a window, so there the program and all it started are ended at once."""
    if WINDOWS:
        subprocess.run(['taskkill', '/T', '/F', '/PID', str(process.pid)], capture_output=True, check=False)
    else:
        process.terminate()
    try:
        return process.communicate(timeout=STOP_LIMIT)[0]
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()
        return b''


def command(*words, timeout, **options):
    """(exit status, output) of a program: 127 with the reason when it
    cannot be started, and 124 when it did not finish in `timeout` seconds
    and was stopped."""
    try:
        process = subprocess.Popen(list(map(str, words)), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **options)
    except OSError as error:
        return 127, f'{words[0]} did not start: {error}'
    try:
        output, status = process.communicate(timeout=timeout)[0], process.returncode
    except subprocess.TimeoutExpired:
        output, status = stop(process), 124
    text = output.decode('utf-8', errors='replace').strip()
    if status == 124:
        text = f'{text}\n{words[0]} did not finish within {timeout} s and was stopped'.strip()
    return status, text


class CannotStartError(Exception):
    """The run cannot begin: a file is missing or is not what was expected."""


def version_in(folder, source):
    """The version that an unpacked package's VERSION.txt gives, and its
    later lines, on which a build between releases says so."""
    try:
        lines = (folder / 'VERSION.txt').read_text(encoding='utf-8').splitlines()
    except OSError as error:
        raise CannotStartError(f'{source} has no VERSION.txt at its top: {error}') from error
    found = re.fullmatch(r'Convolver (\d+\.\d+\.\d+)', lines[0].strip() if lines else '')
    if not found:
        raise CannotStartError(f'{source}: VERSION.txt begins {lines[:1]}, not "Convolver X.Y.Z"')
    if not (folder / BUNDLE).is_dir():
        raise CannotStartError(f'{source} has no {BUNDLE}')
    return found.group(1), ' '.join(lines[1:]).strip()


def number(version):
    return tuple(map(int, version.split('.')))


def one_file(folder, pattern):
    found = sorted(folder.glob(pattern)) if folder.is_dir() else []
    if len(found) != 1:
        raise CannotStartError(f'{folder} holds {len(found)} files named {pattern}')
    return found[0]


def choose_previous(version):
    """The newest published release older than `version`, asked of GitHub."""
    status, text = command('gh', 'api', f'repos/{REPOSITORY}/releases?per_page=30', timeout=120)
    if status != 0:
        raise CannotStartError(f'gh could not list the published releases (status {status}): {text}')
    try:
        return previous_release(version, json.loads(text))
    except ValueError as error:
        raise CannotStartError(f'cannot choose the release before {version}: {error}') from error


def download(name, version, folder):
    """A published release's file, fetched into `folder`."""
    target = folder / name
    address = f'https://github.com/{REPOSITORY}/releases/download/v{version}/{name}'
    status, text = command('curl', '-fsSL', '--retry', '3', '-o', target, address, timeout=600)
    if status != 0:
        raise CannotStartError(f'curl could not fetch {address} (status {status}): {text}')
    return target


class Linux:
    """The Linux package: a ZIP, installed by copying its bundle into the
    home folder, which here is the run's own."""

    platform = 'linux-x86_64'
    parts = ('previous', 'upgrade', 'window')
    # REAPER's dummy device, at the rate the scenarios' projects use.
    no_sound_device = ('linux_audio_mode=2', 'linux_audio_srate=48000')
    # Where the plug-in keeps its log on Linux when nothing says otherwise.
    log = Path('.local/state/convolver/convolver.log')
    # The folders a program on Linux may be told to use in place of the home
    # folder's own: left out, so that everything stays in FOLDER/home.
    elsewhere = ('XDG_STATE_HOME', 'XDG_CONFIG_HOME', 'XDG_DATA_HOME', 'XDG_CACHE_HOME')

    def __init__(self, folder):
        self.folder = folder
        self.home = folder / 'home'
        self.installed = self.home / '.vst3' / BUNDLE.name

    @staticmethod
    def refusal():
        if not os.environ.get('DISPLAY') and not os.environ.get('WAYLAND_DISPLAY'):
            return 'REAPER needs a display: run this under xvfb-run where there is none'
        return ''

    def unpack(self, archive, folder):
        """The ZIP unpacked as the install guide says: (version, what else VERSION.txt says)."""
        status, text = command('unzip', '-q', archive, '-d', folder, timeout=300)
        if status != 0:
            raise CannotStartError(f'unzip of {archive} ended with status {status}: {text}')
        return version_in(folder, archive)

    def candidate(self, given, work):
        """(the file under test, version, build, what install() takes) and the package unpacked in work/candidate."""
        archive = given if given.is_file() else one_file(given, f'Convolver-*-{self.platform}.zip')
        version, build = self.unpack(archive, work / 'candidate')
        return archive, version, build, work / 'candidate'

    def previous(self, given, version, work):
        """(version, what install() takes) of the published release, from `given` or from GitHub."""
        archive = given or download(f'Convolver-{version}-{self.platform}.zip', version, work)
        return self.unpack(archive, work / 'previous')[0], work / 'previous'

    def install(self, unpacked):
        """The install guide's steps for one account: an older copy removed
        first, then the bundle copied into ~/.vst3. Returns what went
        wrong, or an empty string."""
        for words in (
            ('rm', '-rf', self.installed),
            ('mkdir', '-p', self.installed.parent),
            ('cp', '-R', unpacked / BUNDLE, self.installed.parent),
        ):
            status, text = command(*words, timeout=120)
            if status != 0:
                return f'{" ".join(map(str, words))} ended with status {status}: {text}'
        return ''

    def environment(self):
        """What REAPER, the plug-in and reaper_part.py are started with: the
        run's own home folder, and the plug-in's log where it keeps it there."""
        kept = {key: value for key, value in os.environ.items() if key not in self.elsewhere + TOKENS}
        return dict(kept, HOME=str(self.home), CONVOLVER_LOG=str(self.home / self.log), PYTHONUNBUFFERED='1')

    def finish(self):
        # Beside the results, for whoever reads them: the plug-in's own account of every part.
        with contextlib.suppress(OSError):
            shutil.copyfile(self.home / self.log, self.folder / 'convolver-log.txt')


class Windows:
    """The Windows x64 package: its ZIP for the tools and examples, and its
    installer, run silently, for the plug-in."""

    platform = 'windows-x86_64'
    # No window part: on Windows the plug-in draws its window itself, with
    # no program of its own to look for, and the build's window test
    # (vst3.editor) covers what it shows.
    parts = ('previous', 'upgrade')
    # REAPER's "Dummy Audio" (mode 4 of its [audioconfig], read with 7.86),
    # at the rate the scenarios' projects use. Without a section that names
    # a device, REAPER asks for one before it runs any script.
    no_sound_device = ('[audioconfig]', 'mode=4', 'dummy_srate=48000', 'dummy_blocksize=512')
    installer = re.compile(r'Convolver-(\d+\.\d+\.\d+)-windows-x86_64(?:-unsigned)?-setup\.exe')

    def __init__(self, folder):
        self.folder = folder
        # Where the installer puts the plug-in, as a 64-bit and a 32-bit program both name it.
        self.installed = Path(os.environ.get('COMMONPROGRAMW6432', '')) / 'VST3' / BUNDLE.name

    @staticmethod
    def refusal():
        if os.environ.get('GITHUB_ACTIONS') != 'true':
            return (
                'on Windows this runs on a GitHub Actions machine only: it installs the published release and '
                'then the package for everyone who uses the computer'
            )
        return ''

    def candidate(self, given, work):
        archive = one_file(given, f'Convolver-*-{self.platform}.zip')
        setup = one_file(given, f'Convolver-*-{self.platform}*-setup.exe')
        try:
            with zipfile.ZipFile(archive) as file:
                file.extractall(work / 'candidate')
        except (OSError, zipfile.BadZipFile) as error:
            raise CannotStartError(f'{archive} could not be unpacked: {error}') from error
        version, build = version_in(work / 'candidate', archive)
        named = self.installer.fullmatch(setup.name)
        if not named or named.group(1) != version:
            raise CannotStartError(f'{setup.name} is not the installer of Convolver {version}, which {archive.name} is')
        return setup, version, build, setup

    def previous(self, given, version, work):
        # Unsigned until Windows packages are signed (REL-42).
        setup = given or download(f'Convolver-{version}-{self.platform}-unsigned-setup.exe', version, work)
        named = self.installer.fullmatch(setup.name)
        if not named:
            raise CannotStartError(f'{setup.name} is not named as a Convolver installer for {self.platform} is named')
        return named.group(1), setup

    def install(self, setup):
        """The installer, silently and to its own folders, as a user who
        keeps its choices. Returns what went wrong, or an empty string."""
        status, text = command(setup, '/S', timeout=INSTALL_LIMIT)
        if status != 0:
            return f'{setup.name} /S ended with status {status}: {text}'
        if not self.installed.is_dir():
            return f'{setup.name} /S ended well and left no {self.installed}'
        return ''

    def environment(self):
        """What REAPER, the plug-in and reaper_part.py are started with: the
        plug-in's log in the run's folder."""
        kept = {key: value for key, value in os.environ.items() if key not in TOKENS}
        return dict(kept, CONVOLVER_LOG=str(self.folder / 'convolver-log.txt'), PYTHONUNBUFFERED='1')

    def finish(self):
        pass


def system_for(platform):
    """The class for the system this runs on, or None for one it does not play."""
    return Linux if platform.startswith('linux') else Windows if platform == 'win32' else None


def play(part, system, *, package, version, project, reaper):
    """One part of reaper_part.py: its status, its findings as (key,
    result, detail), and what it printed."""
    folder = system.folder
    out = folder / part
    words = [sys.executable, REAPER_PART, part, '--package', package, '--folder', out]
    words += ['--version', version, '--reaper', reaper]
    if part != 'window':
        words += ['--project', project]
    for setting in system.no_sound_device:
        words += ['--reaper-setting', setting]
    say(f'$ reaper_part.py {part} --version {version} (REAPER starts by itself, works for a minute and quits)')
    status, text = command(*words, env=system.environment(), timeout=PART_LIMIT)
    (folder / f'{part}-output.txt').write_text(text + '\n', encoding='utf-8')
    findings = []
    try:
        lines = (out / 'results.tsv').read_text(encoding='utf-8').splitlines()
    except OSError:
        lines = []
    for line in lines:
        fields = line.split('\t')
        if len(fields) == 3:
            findings.append(tuple(fields))
    return status, findings, text


def judge(part, status, findings):
    """What is wrong with one part's findings: a list, empty when the part
    passed. Every finding that failed counts, and so does a needed one that
    was skipped or is not there."""
    problems = []
    if status != 0:
        problems.append(f'{part}: reaper_part.py ended with status {status}')
    last = {}
    for key, result, detail in findings:
        last[key] = (result, detail)
        if result == 'fail':
            problems.append(f'{part}: {key} failed: {detail}')
    for key in NEEDED[part]:
        result, detail = last.get(key, ('missing', ''))
        if result == 'skip':
            problems.append(f'{part}: {key} was skipped: {detail}')
        elif result not in ('pass', 'fail'):
            # A part that could not go on says why in a skip of its own.
            why = [f'{other} was skipped: {said}' for other, (state, said) in last.items() if state == 'skip']
            problems.append(f'{part}: {key} was not answered' + (f' ({"; ".join(why)})' if why else ''))
    return problems


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('package', type=Path, help="a CI candidate's folder that holds the package, or the Linux ZIP")
    parser.add_argument('folder', type=Path, help='a new folder for everything this writes')
    parser.add_argument('--reaper', required=True, help='the REAPER program (reaper, or reaper.exe)')
    parser.add_argument('--previous', default='', help='the published release to upgrade from, as X.Y.Z')
    parser.add_argument(
        '--previous-package', type=Path, help="that release's Linux ZIP or Windows installer, when it is here already"
    )
    args = parser.parse_args(argv)
    kind = system_for(sys.platform)
    if not kind:
        parser.error('this plays the Linux and Windows packages; the Mac packages have scripts/mac_smoke.sh')
    refusal = kind.refusal()
    if refusal:
        parser.error(refusal)
    if not Path(args.reaper).is_file():
        parser.error(f'there is no REAPER at {args.reaper}')
    folder = args.folder.resolve()
    try:
        folder.mkdir(parents=True)
    except FileExistsError:
        parser.error(f'{folder} exists already: name a folder that does not, and this makes it')
    system, work = kind(folder), folder / 'packages'
    work.mkdir()
    try:
        tested, version, build, new = system.candidate(args.package.resolve(), work)
        given = args.previous_package.resolve() if args.previous_package else None
        asked = args.previous or ('' if given else choose_previous(version))
        old_version, old = system.previous(given, asked, work)
        if given and args.previous and old_version != args.previous:
            raise CannotStartError(f'{given.name} is Convolver {old_version}, not the {args.previous} asked for')
        if number(old_version) >= number(version):
            # The version each part reads could then not tell the package from what it replaced.
            raise CannotStartError(
                f'the release to upgrade from is Convolver {old_version}, which is not older than '
                f'the package, {version}'
            )
    except CannotStartError as error:
        say(f'package_upgrade: {error}')
        return 2
    say(f'The upgrade from Convolver {old_version} to {version}{f" ({build})" if build else ""} in REAPER,')
    say(f'for {tested.name}; everything is in {folder}.')
    project = folder / f'saved-with-{old_version}.rpp'
    results = folder / 'results.tsv'
    problems = []
    # The candidate stays installed for the parts after the upgrade.
    installs = {'previous': (old, old_version), 'upgrade': (new, version)}
    for part in system.parts:
        thing, plays = installs.get(part, (None, version))
        failed = system.install(thing) if thing else ''
        if failed:
            problems.append(f'{part}: Convolver {plays} could not be installed: {failed}')
            break
        if thing:
            say(f'Installed Convolver {plays} as the install guide says: {system.installed}')
        status, findings, text = play(
            part, system, package=work / 'candidate', version=plays, project=project, reaper=args.reaper
        )
        say(text)
        with results.open('a', encoding='utf-8') as file:
            for finding in findings:
                file.write('\t'.join((part, *finding)) + '\n')
        found = judge(part, status, findings)
        problems += found
        if found and part == 'previous':
            # The package is judged against what the release before it saved and played.
            problems.append("the package: not played, since the published release's own part did not pass")
            break
    system.finish()
    name = f'{"Windows" if kind is Windows else "Linux"} package in REAPER'
    if problems:
        say(f'The upgrade in REAPER found {len(problems)} problem(s):')
        for problem in problems:
            say(f'::error::{name}: {problem}' if os.environ.get('GITHUB_ACTIONS') else f'  {problem}')
        return 1
    say(f'The upgrade in REAPER passed: Convolver {version} opened the project of {old_version} and played it right.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
