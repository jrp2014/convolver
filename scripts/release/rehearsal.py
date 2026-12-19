# SPDX-License-Identifier: GPL-2.0-or-later
"""Choose what a pull request's publish dry run rehearses (REL-48).

publish.yml's dry run used to run every clean machine on the newest tagged
candidate whatever the pull request changed: a release-notes wording change
ran nine installations of an older release (about 14 minutes). Now:

- A change only to the release notes, the evidence files or the scripts that
  only the prepare job runs (prepare_release.py, tag_ci.py) rehearses the
  prepare job alone: the notes, both forms of them, the evidence against the
  gate, and the tag CI check. The files these change are checked on clean
  machines by the tag's own candidate run (REL-47) and again by the real
  release run.
- A change to an evidence file is rehearsed against that version's own
  candidate, the newest passed manual candidate run on its tag, not the
  newest of any version.
- Anything else among the workflow's trigger paths (the workflow, the
  release policy, the installer and package checks) runs the clean machines,
  as before.

Reads the pull request's changed files, one "STATUS PATH" line each (the
pulls API's status and filename), on standard input.
"""

import argparse
import re
import sys
from fnmatch import fnmatchcase
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORKFLOW = ROOT / '.github/workflows/publish.yml'
LIGHT = (
    'packaging/release-notes.md',
    'packaging/evidence/*.json',
    'scripts/release/prepare_release.py',
    'scripts/release/tag_ci.py',
)
EVIDENCE = re.compile(r'packaging/evidence/(\d+)\.(\d+)\.(\d+)\.json')


def trigger_paths(text):
    """The pull_request paths of publish.yml."""
    block = text.split('  pull_request:\n', 1)[1].split('    paths:\n', 1)[1]
    paths = []
    for line in block.splitlines():
        if not line.startswith('      - '):
            break
        paths.append(line[len('      - ') :].strip())
    return paths


def matches(path, patterns):
    # fnmatch's * also matches /, so packaging/evidence/** holds every file below.
    return any(fnmatchcase(path, pattern) for pattern in patterns)


def plan(changes, triggers):
    """{'light': whether no clean machine is needed, 'evidence': the newest
    evidence version the pull request adds or changes, or ''}, and the
    changed files that need the clean machines."""
    heavy = [path for _, path in changes if matches(path, triggers) and not matches(path, LIGHT)]
    versions = [
        tuple(int(part) for part in m.groups())
        for status, path in changes
        if status != 'removed' and (m := EVIDENCE.fullmatch(path))
    ]
    newest = '.'.join(map(str, max(versions))) if versions else ''
    return {'light': 'false' if heavy else 'true', 'evidence': newest}, heavy


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--github-output', type=Path, help='append light=... and evidence=... to this file')
    args = parser.parse_args(argv)
    changes = []
    for line in sys.stdin.read().splitlines():
        if line.strip():
            status, _, path = line.partition(' ')
            changes.append((status, path))
    outputs, heavy = plan(changes, trigger_paths(WORKFLOW.read_text(encoding='utf-8')))
    if heavy:
        print('The clean machines run: this pull request changes ' + ', '.join(heavy) + '.')
    else:
        print('Only the release notes, evidence or prepare-only scripts changed: no clean machine runs (REL-48).')
    if outputs['evidence']:
        print(f'The dry run takes the candidate of v{outputs["evidence"]}, whose evidence file changed.')
    if args.github_output:
        with args.github_output.open('a', encoding='utf-8') as output:
            output.writelines(f'{key}={value}\n' for key, value in outputs.items())
    return 0


if __name__ == '__main__':
    sys.exit(main())
