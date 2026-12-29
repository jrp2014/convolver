#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The upgrade a user of the Linux package makes, played in REAPER by script.

The Mac packages have the release smoke test (scripts/mac_smoke.sh): a
person installs the published release, saves a REAPER project with it,
installs the candidate over it and opens the project again. No person
does that with the Linux package, so this does those parts by script
alone (HOST-31, step 6 of
docs/project/plans/2026-12-28-unattended-smoke-test.md), with the
scenarios the Mac smoke test plays in REAPER (scripts/smoke/reaper_part.py):

  1. The published release before the package, installed as the install
     guide says: its ZIP unpacked with unzip and Convolver.vst3 copied into
     ~/.vst3. REAPER loads the echo preset, takes Gain at -3 dB, renders
     and saves a project (B1, B1.window, script.previous-version).
  2. That bundle removed and the package's own copied in its place, as the
     guide says to replace one. REAPER opens the project (E1.version, E1,
     E1.window), plays the plug-in's own estimate of the gain and plays
     bypassed (E2), and keeps a preset of two filters through a save and a
     reopening (N.pair).
  3. REAPER shows Convolver's window, which on Linux is a program of its
     own inside the bundle: that program runs from the installed bundle, a
     picture of the screen is kept for a person to look at
     (FOLDER/window/window.png, where ImageMagick's import is installed),
     and the program ends when the window is closed (script.window.shown,
     script.window.closed). The window needs Qt 6 or GTK 4 on the machine,
     as the install guide says.

Sound is compared with the render of the package's own command-line tool,
and the version with what the plug-in itself wrote in the Convolver log
for the REAPER this started. The LV2 plug-in is not played here: Jalv,
Carla and Ardour play it in CI.

Everything is in FOLDER, which this makes and which must not exist yet. A
home folder of its own (FOLDER/home) holds the installed plug-in, the
Convolver log and what Convolver keeps between sessions, and REAPER runs
with settings of its own and no sound device. So nothing of the person's
is read or changed, and this can be run on a desktop as well as on a CI
machine. REAPER needs a display: where there is none, run this under
xvfb-run.

FOLDER/results.tsv holds every finding, a line each: the part, the key,
then pass, fail, skip or info, then the detail; FOLDER/convolver-log.txt
is the plug-in's own log of the run. The exit status is 0 when
every finding that must pass did, 1 when one failed, was skipped or is
missing, and 2 when the run could not start.

Usage: package_upgrade.py PACKAGE FOLDER --reaper PROGRAM
           [--previous VERSION | --previous-package ZIP]

PACKAGE is the Linux ZIP under test, or the folder of a CI run's candidate
that holds it. Without --previous-package the published release is
downloaded from GitHub: the one --previous names, or else the newest
published release older than the package (asked of GitHub with gh).
"""

import argparse
import contextlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from rehearsal import REPOSITORY, previous_release

REAPER_PART = Path(__file__).resolve().parent / 'reaper_part.py'
PLATFORM = 'linux-x86_64'
BUNDLE = Path('VST3/Convolver.vst3')
# Where the install guide has a Linux user copy the VST3 bundle, in the home folder.
INSTALLED = Path('.vst3')
# Where the plug-in keeps its log on Linux when nothing says otherwise.
LOG = Path('.local/state/convolver/convolver.log')
# REAPER on a machine with no sound device: its dummy device, at the rate
# the scenarios' projects use.
NO_SOUND_DEVICE = ('linux_audio_mode=2', 'linux_audio_srate=48000')
# The findings each part must end with as "pass" for the upgrade to count
# as played: the keys of the Mac smoke test's questions that
# reaper_part.py answers, and its own checks of the version.
NEEDED = {
    'previous': ('B1', 'B1.window', 'script.previous-version'),
    'upgrade': ('E1.version', 'E1', 'E1.window', 'E2', 'N.pair'),
    'window': ('script.window.shown', 'script.window.closed'),
}
# Seconds for one part: REAPER's start, a few renders of the 21-second clip and a save.
PART_LIMIT = 15 * 60
# The folders a program on Linux may be told to use in place of the home
# folder's own: left out, so that everything stays in FOLDER/home.
ELSEWHERE = ('XDG_STATE_HOME', 'XDG_CONFIG_HOME', 'XDG_DATA_HOME', 'XDG_CACHE_HOME')
# What lets this ask GitHub for the published releases on a CI machine:
# not passed on to REAPER, the plug-in or the package's tools.
TOKENS = ('GH_TOKEN', 'GITHUB_TOKEN')


def say(text):
    print(text, flush=True)


def command(*words, **options):
    """(exit status, output) of a program; 127 with the reason when it cannot be started."""
    try:
        finished = subprocess.run(
            list(map(str, words)), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False, **options
        )
    except OSError as error:
        return 127, f'{words[0]} did not start: {error}'
    except subprocess.TimeoutExpired:
        return 124, f'{words[0]} did not finish within {options.get("timeout")} s'
    return finished.returncode, finished.stdout.decode('utf-8', errors='replace').strip()


class CannotStartError(Exception):
    """The run cannot begin: a file is missing or is not what was expected."""


def find_package(given):
    """The Linux ZIP: `given` itself, or the one such ZIP in that folder."""
    if given.is_file():
        return given
    found = sorted(given.glob(f'Convolver-*-{PLATFORM}.zip')) if given.is_dir() else []
    if len(found) != 1:
        raise CannotStartError(
            f'{given} is not a ZIP and holds {len(found)} files named Convolver-VERSION-{PLATFORM}.zip'
        )
    return found[0]


def unpack(archive, folder):
    """The ZIP unpacked as the install guide says, into `folder`: the
    version its VERSION.txt gives. A build between releases says so on
    that file's later lines, which are returned too."""
    status, text = command('unzip', '-q', archive, '-d', folder, timeout=300)
    if status != 0:
        raise CannotStartError(f'unzip of {archive} ended with status {status}: {text}')
    try:
        lines = (folder / 'VERSION.txt').read_text(encoding='utf-8').splitlines()
    except OSError as error:
        raise CannotStartError(f'{archive} has no VERSION.txt at its top: {error}') from error
    found = re.fullmatch(r'Convolver (\d+\.\d+\.\d+)', lines[0].strip() if lines else '')
    if not found:
        raise CannotStartError(f'{archive}: VERSION.txt begins {lines[:1]}, not "Convolver X.Y.Z"')
    if not (folder / BUNDLE).is_dir():
        raise CannotStartError(f'{archive} has no {BUNDLE}')
    return found.group(1), ' '.join(lines[1:]).strip()


def choose_previous(version):
    """The newest published release older than `version`, asked of GitHub."""
    status, text = command('gh', 'api', f'repos/{REPOSITORY}/releases?per_page=30', timeout=120)
    if status != 0:
        raise CannotStartError(f'gh could not list the published releases (status {status}): {text}')
    try:
        return previous_release(version, json.loads(text))
    except ValueError as error:
        raise CannotStartError(f'cannot choose the release before {version}: {error}') from error


def download(version, folder):
    """The published release's Linux ZIP, fetched into `folder`."""
    name = f'Convolver-{version}-{PLATFORM}.zip'
    target = folder / name
    address = f'https://github.com/{REPOSITORY}/releases/download/v{version}/{name}'
    status, text = command('curl', '-fsSL', '--retry', '3', '-o', target, address, timeout=600)
    if status != 0:
        raise CannotStartError(f'curl could not fetch {address} (status {status}): {text}')
    return target


def install(unpacked, home):
    """The install guide's steps for one account: an older copy removed
    first, then the bundle copied into ~/.vst3. Returns what went wrong, or
    an empty string."""
    plug_ins = home / INSTALLED
    for words in (
        ('rm', '-rf', plug_ins / BUNDLE.name),
        ('mkdir', '-p', plug_ins),
        ('cp', '-R', unpacked / BUNDLE, plug_ins),
    ):
        status, text = command(*words, timeout=120)
        if status != 0:
            return f'{" ".join(map(str, words))} ended with status {status}: {text}'
    return ''


def environment(home):
    """What REAPER, the plug-in and reaper_part.py are started with: the
    run's own home folder, and the plug-in's log where it keeps it there."""
    kept = {key: value for key, value in os.environ.items() if key not in ELSEWHERE + TOKENS}
    return dict(kept, HOME=str(home), CONVOLVER_LOG=str(home / LOG), PYTHONUNBUFFERED='1')


def play(part, *, package, folder, version, project, reaper, home):
    """One part of reaper_part.py: its findings as (key, result, detail),
    and what it printed."""
    out = folder / part
    words = [sys.executable, REAPER_PART, part, '--package', package, '--folder', out]
    words += ['--version', version, '--project', project, '--reaper', reaper]
    for setting in NO_SOUND_DEVICE:
        words += ['--reaper-setting', setting]
    say(f'$ reaper_part.py {part} --version {version} (REAPER starts by itself, works for a minute and quits)')
    status, text = command(*words, env=environment(home), timeout=PART_LIMIT)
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
    parser.add_argument('package', type=Path, help="the Linux ZIP under test, or a CI candidate's folder holding it")
    parser.add_argument('folder', type=Path, help='a new folder for everything this writes')
    parser.add_argument('--reaper', required=True, help='the REAPER program (the file named reaper in its folder)')
    parser.add_argument('--previous', default='', help='the published release to upgrade from, as X.Y.Z')
    parser.add_argument('--previous-package', type=Path, help="that release's Linux ZIP, when it is here already")
    args = parser.parse_args(argv)
    if not sys.platform.startswith('linux'):
        parser.error('this plays the Linux package; the Mac packages have scripts/mac_smoke.sh')
    if not os.environ.get('DISPLAY') and not os.environ.get('WAYLAND_DISPLAY'):
        parser.error('REAPER needs a display: run this under xvfb-run where there is none')
    if not Path(args.reaper).is_file():
        parser.error(f'there is no REAPER at {args.reaper}')
    folder = args.folder.resolve()
    try:
        folder.mkdir(parents=True)
    except FileExistsError:
        parser.error(f'{folder} exists already: name a folder that does not, and this makes it')
    home, work = folder / 'home', folder / 'packages'
    home.mkdir()
    work.mkdir()
    try:
        archive = find_package(args.package.resolve())
        version, build = unpack(archive, work / 'candidate')
        if args.previous_package:
            old_archive = args.previous_package.resolve()
        else:
            old_archive = download(args.previous or choose_previous(version), work)
        old_version, _ = unpack(old_archive, work / 'previous')
        if args.previous and old_version != args.previous:
            raise CannotStartError(f'{old_archive} is Convolver {old_version}, not the {args.previous} asked for')
    except CannotStartError as error:
        say(f'package_upgrade: {error}')
        return 2
    say(f'The upgrade from Convolver {old_version} to {version}{f" ({build})" if build else ""} in REAPER,')
    say(f'for {archive.name}; everything is in {folder}.')
    project = folder / f'saved-with-{old_version}.rpp'
    results = folder / 'results.tsv'
    problems = []
    parts = (
        ('previous', work / 'previous', old_version),
        ('upgrade', work / 'candidate', version),
        # The candidate stays installed for its window.
        ('window', None, version),
    )
    for part, unpacked, plays in parts:
        failed = install(unpacked, home) if unpacked else ''
        if failed:
            problems.append(f'{part}: Convolver {plays} could not be installed: {failed}')
            break
        if unpacked:
            say(f'Installed Convolver {plays} as the install guide says: {home / INSTALLED / BUNDLE.name}')
        status, findings, text = play(
            part,
            package=work / 'candidate',
            folder=folder,
            version=plays,
            project=project,
            reaper=args.reaper,
            home=home,
        )
        say(text)
        with results.open('a', encoding='utf-8') as file:
            for finding in findings:
                file.write('\t'.join((part, *finding)) + '\n')
        found = judge(part, status, findings)
        problems += found
        if found and part == 'previous':
            # Without the saved project the upgrade has nothing to open.
            problems.append('upgrade and window: not played, since the published release did not save its project')
            break
    # Beside the results, for whoever reads them: the plug-in's own account of every part.
    with contextlib.suppress(OSError):
        shutil.copyfile(home / LOG, folder / 'convolver-log.txt')
    if problems:
        say(f'The upgrade in REAPER found {len(problems)} problem(s):')
        for problem in problems:
            say(f'::error::Linux package in REAPER: {problem}' if os.environ.get('GITHUB_ACTIONS') else f'  {problem}')
        return 1
    say(f'The upgrade in REAPER passed: Convolver {version} opened the project of {old_version} and played it right.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
