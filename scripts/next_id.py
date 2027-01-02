#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Print the next free TODO ID in a group, such as TEST, counting origin/main,
this branch's fragments and the open pull requests, drafts included. It reads
GitHub and reserves nothing: opening the draft pull request claims the ID."""

import argparse
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_repository import base_ids, claims, open_pulls, pull_records
from helpers import GitError, git, github

ROOT = Path(__file__).resolve().parents[1]
REPO = 'jrp2014/convolver'


def next_id(group, taken):
    if not re.fullmatch('[A-Z][A-Z0-9]*', group):
        raise ValueError('give a group such as TEST')
    numbers = [int(number) for name, number in (key.split('-') for key in taken) if name == group]
    return f'{group}-{max(numbers, default=0) + 1}'


def taken_ids(root=ROOT):
    """Refuses an old origin/main, which would miss IDs merged since."""
    main = github(f'/repos/{REPO}/git/ref/heads/main')['object']['sha']
    if git('rev-parse', 'origin/main', cwd=root).strip() != main:
        raise ValueError('origin/main is out of date: run git fetch origin main, then try again')
    taken = base_ids(root, main)
    fragments = [path.relative_to(root).as_posix() for path in (root / 'changes').glob('*.md')]
    taken |= claims('', dict.fromkeys(fragments, ''), taken)
    for number, title in [(pull['number'], pull['title']) for pull in open_pulls(REPO)]:
        taken |= claims(title, pull_records(REPO, number), taken)
    return taken


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('group', help='the letters before the number, such as TEST')
    args = parser.parse_args(argv)
    try:
        print(next_id(args.group, taken_ids()))
    except (GitError, OSError, ValueError, KeyError, TypeError) as error:
        print(f'No ID suggested: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
