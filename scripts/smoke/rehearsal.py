#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Rehearse the release smoke test on a CI Mac, with stand-ins for the person (HOST-31).

`scripts/mac_smoke.sh` is what a person runs for an hour on a release's signed
candidates. This runs that same script, unchanged, on the unsigned candidates
of a CI run on one of GitHub's Mac runners, so that a fault in the script, in
what it fetches or in what it checks shows the night it is merged and not in
the person's hour (docs/develop/host-testing.md#rehearsal-on-a-ci-mac).

    python3 scripts/smoke/rehearsal.py CANDIDATES FOLDER [--previous VERSION] [--reaper]

CANDIDATES holds the two Mac candidates as the candidates workflow uploads
them (`macos-arm64-candidate.json` and `macos-x86_64-candidate.json`, each
with its `.pkg` and `.zip`, in the folder itself or one folder down). FOLDER
is a new folder for the run. Part B installs the newest published release
older than the candidates; the smoke test would choose the latest release,
which on the night after a release is the version under test. With
--reaper, REAPER is on the runner and its parts must have run. What a
runner lacks gets a stand-in, each made in FOLDER and nowhere else:

- **Signing.** An unsigned candidate is copied under the names a signed one
  has, with a receipt that says signed, so that the smoke test goes past
  part A. Gatekeeper still refuses the packages, which the verdict allows.
- **The person.** Every question is answered "skip" from a file; `open` of a
  package installs it for this user with `installer`, as the installer's
  window would when told "Install for me only"; `screencapture` takes nothing.

Then it judges what the smoke test recorded (`judge`): the results must be
readable by `scripts/release/evidence.py`, the session must have reached its
end, and every automatic check must have passed, but for those a runner
cannot pass, each named below with its reason. A check that was skipped
without such a reason fails the rehearsal too, since a part that silently
did not run rehearses nothing.

It refuses to run outside GitHub Actions: it installs Convolver for the
user, answers for them and stops REAPER, which is the smoke test's own
business on a person's Mac. A rehearsal's results are no host evidence:
every answer is a skip, and the packages' hashes are not a release's.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
import evidence  # noqa: E402

RECEIPTS = ('macos-arm64-candidate.json', 'macos-x86_64-candidate.json')
# The repository whose releases the smoke test installs, as mac_smoke.sh has it.
REPOSITORY = 'jrp2014/convolver'
UNSIGNED = '-unsigned.pkg'
# More answers than the longest walkthrough has questions and pauses.
ANSWERS = 3000
TIME_LIMIT = 40 * 60

OPEN = """#!/bin/sh
# Stand-in for the person at the installer's window (scripts/smoke/rehearsal.py).
case "$1" in *.pkg) exec installer -pkg "$1" -target CurrentUserHomeDirectory ;; esac
exec /usr/bin/open "$@"
"""
SCREENCAPTURE = """#!/bin/sh
# Stand-in for a picture a person would take (scripts/smoke/rehearsal.py).
exit 0
"""

# Checks that a runner cannot pass, as (pattern of the key, result, when, reason).
# `when` names the condition under which the allowance holds: "unsigned" for
# candidates without a Developer ID signature, "no-reaper" for a runner
# without REAPER, "no-person" for every rehearsal.
ALLOWED = (
    (r'A\.gatekeeper\..+', 'fail', 'unsigned', 'Gatekeeper accepts only a signed and notarized package'),
    (r'D\.render\d+', 'skip', 'no-reaper', 'REAPER is not installed'),
    (r'H\.render', 'skip', 'no-reaper', 'REAPER is not installed'),
    (
        r'(F[12]\.rate|G1\.version|G2\.rate)',
        'skip',
        'no-person',
        'it reads the Convolver log for a step by hand that was answered ok, and every answer here is a skip',
    ),
    (r'J\.log', 'fail', 'no-reaper', 'no host ran the installed plug-ins, so the Convolver log has no line of one'),
)
# Checks that must be there and have passed, or the part they belong to did
# not run: the installers, the window by script and the end of the session.
NEEDED = ('A.arm', 'A.intel', 'C.vst3', 'C.au', 'window.look', 'H.vst3', 'H.au', 'J.log')
# With REAPER, one finding of the script in each of its four parts.
NEEDED_WITH_REAPER = ('D.render1', 'B1', 'E1', 'script.ready.project', 'H2')


def find_receipt(candidates, name):
    found = [path for path in (candidates / name, *sorted(candidates.glob(f'*/{name}'))) if path.is_file()]
    if len(found) != 1:
        raise ValueError(f'expected one {name} in {candidates} or one folder down, found {len(found)}')
    return found[0]


def prepare(candidates, folder):
    """Copies both candidates into FOLDER as the smoke test expects a signed
    run's download, and writes the stand-ins and the answers beside them.
    Returns whether a candidate was unsigned, and the candidates' version."""
    folder.mkdir(parents=True)
    unsigned, versions = False, set()
    for name in RECEIPTS:
        receipt = find_receipt(candidates, name)
        text = receipt.read_text(encoding='utf-8')
        record = json.loads(text)
        versions.add(record['version'])
        target = folder / name.replace('-candidate.json', '')
        target.mkdir()
        for asset in record['assets']:
            source = receipt.parent / asset['name']
            if not source.is_file():
                raise ValueError(f'{receipt} lists {asset["name"]}, which is not beside it')
            shutil.copy2(source, target / asset['name'].replace(UNSIGNED, '.pkg'))
        if UNSIGNED in text or not (record['platform'].get('signed') and record['platform'].get('notarized')):
            unsigned = True
            record = json.loads(text.replace(UNSIGNED, '.pkg'))
            record['platform'].update(signed=True, notarized=True)
        (target / name).write_text(json.dumps(record), encoding='utf-8')
    tools = folder / 'stand-ins'
    tools.mkdir()
    for tool, script in (('open', OPEN), ('screencapture', SCREENCAPTURE)):
        (tools / tool).write_text(script, encoding='utf-8')
        (tools / tool).chmod(0o755)
    (folder / 'answers.txt').write_text('skip\n' * ANSWERS, encoding='utf-8')
    (folder / 'REHEARSAL.txt').write_text(
        'A rehearsal by scripts/smoke/rehearsal.py on a CI Mac, not a smoke test: every question was\n'
        'skipped and, where the candidates were unsigned, their receipts here say signed.\n',
        encoding='utf-8',
    )
    if len(versions) != 1:
        raise ValueError(f'the two candidates are of different versions: {", ".join(sorted(versions))}')
    return unsigned, versions.pop()


def number(version):
    """X.Y.Z as three numbers, to tell which of two versions is the older."""
    return tuple(int(part) for part in version.split('.'))


def previous_release(version, releases):
    """The release part B installs: the newest published full release older
    than the candidates. `releases` is GitHub's list. The smoke test's own
    choice is the latest release. It stops when that is the version under
    test, as it is on the night after a release until a merge moves the
    version on; and over a release newer than the candidates, which a
    branch behind `main` would meet, the installers rightly keep the newer
    plug-in and part C fails."""
    if not isinstance(releases, list):
        raise ValueError('GitHub did not answer with a list of releases')  # noqa: TRY004
    older = []
    for release in releases:
        published = isinstance(release, dict) and not release.get('draft') and not release.get('prerelease')
        tag = (release.get('tag_name') or '') if published else ''
        if re.fullmatch(r'v\d+\.\d+\.\d+', tag) and number(tag[1:]) < number(version):
            older.append(tag[1:])
    if not older:
        raise ValueError(f'GitHub lists no published release older than {version}')
    return max(older, key=number)


def allowed(key, result, conditions):
    """Why a runner may fail or skip this check, or None."""
    for pattern, allowed_result, when, reason in ALLOWED:
        if result == allowed_result and when in conditions and re.fullmatch(pattern, key):
            return reason
    return None


def judge(text, *, unsigned, reaper):
    """What the rehearsal makes of smoke-results.tsv: (problems, notes). No
    problem means the smoke test's own checks passed wherever a runner can
    pass them."""
    if not text:
        return ['the smoke test stopped before it recorded anything'], []
    try:
        smoke = evidence.smoke_results(text)
    except ValueError as error:
        return [f'scripts/release/evidence.py cannot read the results: {error}'], []
    conditions = {'no-person'} | {name for name, holds in (('unsigned', unsigned), ('no-reaper', not reaper)) if holds}
    problems, notes = [], []
    if not smoke['finished']:
        problems.append('the smoke test did not reach its end')
    checks = smoke['automatic']
    for key, check in checks.items():
        if check['result'] == 'pass':
            continue
        said = f'{key} ({check["label"]}): {check["result"]}' + (f', {check["note"]}' if check['note'] else '')
        reason = allowed(key, check['result'], conditions)
        if reason:
            notes.append(f'allowed on this runner, {reason}: {said}')
        else:
            problems.append(said)
    needed = NEEDED + (NEEDED_WITH_REAPER if reaper else ())
    problems += [f'{key} was not checked: its part did not run' for key in needed if key not in checks]
    spoken = [key for key, answer in smoke['answers'].items() if answer['result'] != 'skip']
    if spoken:
        problems.append(f'answers that no stand-in gave: {", ".join(spoken)}')
    by_script = [key for key, check in checks.items() if check['label'].startswith(evidence.BY_SCRIPT)]
    window = checks.get('window.look', {}).get('note', 'none')
    notes.append(
        f'{len(smoke["passed"])} checks passed and {len(smoke["failed"])} failed; '
        f'{len(smoke["answers"])} questions were asked and skipped; '
        f'{len(by_script)} findings by script in REAPER; the window by script: {window}'
    )
    return problems, notes


def run(script, folder, previous, *, time_limit=TIME_LIMIT):
    """Runs the smoke test with the stand-ins in front of the system's tools,
    its answers from a file and its output to one: a REAPER it leaves open
    for the person inherits both, and a pipe would never close. Returns its
    status, or None when it was stopped at the time limit."""
    environment = dict(os.environ, PATH=f'{folder / "stand-ins"}{os.pathsep}{os.environ["PATH"]}')
    # Given PREVIOUS, the smoke test asks GitHub nothing, and what it starts needs no token.
    environment.pop('GH_TOKEN', None)
    with (folder / 'answers.txt').open('rb') as answers, (folder / 'output.txt').open('wb') as output:
        try:
            status = subprocess.run(
                ['bash', str(script), str(folder), '', previous],
                stdin=answers,
                stdout=output,
                stderr=subprocess.STDOUT,
                env=environment,
                timeout=time_limit,
                check=False,
            ).returncode
        except subprocess.TimeoutExpired:
            status = None
    return status


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('candidates', type=Path, help='the folder with both Mac candidates of a CI run')
    parser.add_argument('folder', type=Path, help='a new folder for the run')
    parser.add_argument(
        '--previous',
        default='',
        help="the published release part B installs (default: the newest that is not the candidates' version)",
    )
    parser.add_argument(
        '--reaper', action='store_true', help='REAPER is installed on the runner: the parts that use it must have run'
    )
    parser.add_argument('--script', type=Path, default=ROOT / 'scripts/mac_smoke.sh', help='the smoke test to rehearse')
    args = parser.parse_args(argv)
    if os.environ.get('GITHUB_ACTIONS') != 'true':
        parser.error(
            'this rehearses the smoke test on a GitHub Actions runner only: it installs Convolver, answers for '
            'the person and stops REAPER. On your own Mac, run scripts/mac_smoke.sh itself.'
        )
    if args.folder.exists():
        parser.error(f'{args.folder} exists: give a new folder')
    try:
        unsigned, version = prepare(args.candidates, args.folder)
    except (OSError, ValueError, KeyError) as error:
        parser.error(f'cannot prepare the candidates: {error}')
    previous = args.previous
    if not previous:
        try:
            listed = subprocess.check_output(['gh', 'api', f'repos/{REPOSITORY}/releases?per_page=30'], text=True)
            previous = previous_release(version, json.loads(listed))
        except (OSError, subprocess.CalledProcessError, ValueError) as error:
            parser.error(f'cannot choose the release before {version}: {error}')
    folder = args.folder.resolve()
    print(f'Rehearsing {args.script} in {folder}: candidates {version}, ', end='')
    print(f'{"unsigned" if unsigned else "signed"}, over {previous}, ', end='')
    print('with REAPER.' if args.reaper else 'without REAPER, so parts B, D, E and H are installed and not played.')
    sys.stdout.flush()
    status = run(args.script.resolve(), folder, previous)
    # The smoke test leaves REAPER open for the person's next step. Only here,
    # past the refusal above: on a runner no other REAPER can be running.
    subprocess.run(['pkill', '-x', 'REAPER'], check=False)
    results = folder / 'smoke-results.tsv'
    if results.is_file():
        problems, notes = judge(results.read_text(encoding='utf-8'), unsigned=unsigned, reaper=args.reaper)
    else:
        problems, notes = ['the smoke test wrote no smoke-results.tsv'], []
    if status is None:
        problems.insert(0, f'the smoke test was stopped after {TIME_LIMIT // 60} minutes')
    for note in notes:
        print(note)
    if problems:
        print(f'The rehearsal found {len(problems)} problem(s) (the smoke test ended with status {status}):')
        for problem in problems:
            print(f'::error::Smoke rehearsal: {problem}')
        for name in ('output.txt', 'smoke-log.txt'):
            path = folder / name
            if path.is_file():
                print(f'== the last lines of {name}')
                print('\n'.join(path.read_text(encoding='utf-8', errors='replace').splitlines()[-60:]))
        return 1
    print('The rehearsal passed: the smoke test reached its end and every check a runner can pass did.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
