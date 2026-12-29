#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Suggest an unclaimed fragment or the place for a change record. Never reserves or writes anything."""

import argparse
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_repository import base_ids, claims, open_pulls, pull_records
from helpers import GitError, git, github

ROOT = Path(__file__).resolve().parents[1]
REPO = 'jrp2014/convolver'
ACTIONS = {
    'allocate': 'choose a new ID only (reads GitHub)',
    'new': 'choose a new ID in a group (reads GitHub)',
    'done': 'finish an item',
    'progress': 'say what remains on an existing item',
    'decision': 'record an owner decision',
    'changelog': 'add a changelog entry',
    'open': 'add a new open item for later',
    'correct': 'correct an existing changelog entry',
}


def plan(action, item, *, files=(), known=(), pulls=()):
    if action not in ACTIONS:
        raise ValueError('Unknown record type')
    if action in ('new', 'allocate'):
        if not re.fullmatch('[A-Z][A-Z0-9]*', item):
            raise ValueError('Give a group such as DOC')
        reserved = set(known)
        for pull in pulls:
            reserved.update(claims(pull['title'], pull['records'], reserved))
        reserved.update(claims('', dict.fromkeys(files, ''), reserved))
        numbers = [int(key.split('-')[1]) for key in reserved if key.startswith(item + '-')]
        item = f'{item}-{max(numbers, default=0) + 1}'
        if action == 'allocate':
            return item
    elif not re.fullmatch('[A-Z][A-Z0-9]*-[0-9]+', item):
        raise ValueError('Give an item such as DOC-10')
    if action == 'open':
        return 'TODO.md'
    if action == 'correct':
        return 'CHANGELOG.md'
    if action == 'progress':
        return 'PR description'
    pattern = re.compile(rf'changes/{item}(?:-step([0-9]+))?\.md')
    last = max((int(m[1] or 1) for path in files if (m := pattern.fullmatch(path))), default=0)
    return f'changes/{item}-step{last + 1}.md' if last else f'changes/{item}.md'


def snapshot():
    """Refuse stale or incomplete advice. The draft is still the claim."""
    main = github(f'/repos/{REPO}/git/ref/heads/main')['object']['sha']
    if git('rev-parse', 'origin/main', cwd=ROOT).strip() != main:
        raise ValueError('Refresh with git fetch origin main and retry')
    known = base_ids(ROOT, main)
    pulls = [
        {'number': pr['number'], 'title': pr['title'], 'records': pull_records(REPO, pr['number'])}
        for pr in open_pulls(REPO)
    ]
    return {'known': known, 'pulls': pulls}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=ACTIONS, help=', '.join(f'{key}: {value}' for key, value in ACTIONS.items()))
    parser.add_argument('item', help='group for new or allocate, otherwise the item ID')
    args = parser.parse_args()
    try:
        files = {p.relative_to(ROOT).as_posix() for p in (ROOT / 'changes').glob('*.md')}
        context = snapshot() if args.action in ('new', 'allocate') else {}
        print(plan(args.action, args.item, files=files, **context))
    except (GitError, OSError, ValueError, KeyError, TypeError) as error:
        print(f'No recommendation: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
