#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Evaluate one record-writing decision per task, offline by default."""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))


def verify_reference(case):
    """The old parser accepted both revisions. The PR check should warn only on the first."""
    from fold_changes import parse

    inputs = case['input']
    with tempfile.TemporaryDirectory() as tmp:
        if not re.fullmatch('[A-Z0-9]+-[0-9]+', inputs['item']):
            raise ValueError('Invalid ID')
        path = Path(tmp) / (inputs['item'] + '.md')
        for i, ref in enumerate(case['commits']):
            path.write_bytes(subprocess.check_output(['git', 'show', f'{ref}:changes/{path.name}'], cwd=ROOT))
            entry = '\n'.join(dict(parse(path))['Done'])
            if i == 0 and entry != inputs['entry']:
                raise ValueError(f'{path.name}: changed evidence')
            if i == 1 and candidate(dict(inputs, entry=entry)) != 'accept':
                raise ValueError(f'{path.name}: corrected entry flagged')


def verify(case, destination):
    """Replay the exact merge, then isolate the effect of the proposed record location."""
    refs = case['commits']
    if len(refs) != 2 or not all(re.fullmatch('[a-f0-9]{40}', ref) for ref in refs):
        raise ValueError('Expected two commit IDs')
    if case.get('reference'):
        verify_reference(case)
        return
    left, right = refs
    with tempfile.TemporaryDirectory() as tmp:
        objects = subprocess.check_output(['git', 'rev-parse', '--git-path', 'objects'], cwd=ROOT, text=True).strip()
        env = dict(
            os.environ,
            GIT_INDEX_FILE=str(Path(tmp) / 'index'),
            GIT_OBJECT_DIRECTORY=tmp,
            GIT_ALTERNATE_OBJECT_DIRECTORIES=str((ROOT / objects).resolve()),
            GIT_AUTHOR_NAME='Eval',
            GIT_AUTHOR_EMAIL='eval@example.invalid',
            GIT_COMMITTER_NAME='Eval',
            GIT_COMMITTER_EMAIL='eval@example.invalid',
        )

        def git(*args, data=None, status=0):
            run = subprocess.run(
                ['git', *args], env=env, cwd=ROOT, input=data, capture_output=True, text=True, check=False, timeout=30
            )
            if run.returncode != status:
                raise ValueError(f'{case["name"]}: git {args[0]} returned {run.returncode}: {run.stderr or run.stdout}')
            return run.stdout.rstrip('\n')

        merge = ('merge-tree', '--write-tree', '--name-only', '-z')
        old = case['observed']
        duplicate = case.get('duplicate')
        if duplicate:
            tree = git(*merge, left, right).split('\0')[0]
            definitions = git('grep', '-E', f'^- \\[[ xX]\\] \\*\\*{duplicate} — ', tree, '--', 'TODO.md', 'changes/')
            if len(definitions.splitlines()) != 2:
                raise ValueError(f'{case["name"]}: expected two definitions of {duplicate}')
        else:
            paths = git(*merge, left, right, status=1).partition('\0\0')[0].split('\0')[1:]
            if paths != [old]:
                raise ValueError(f'{case["name"]}: expected {old}, got {paths}')
        if destination == old or destination != case['expected']:
            return
        # Retain the rest of both branches. Use a disposable index and object
        # store, so neither the checkout nor the user's index can change.
        git('read-tree', left)
        if duplicate:
            todo = git('show', left + ':TODO.md')
            blob = git('hash-object', '-w', '--stdin', data=todo.replace(duplicate, destination) + '\n')
            git('update-index', '--add', '--cacheinfo', '100644', blob, 'TODO.md')
        else:
            base = git('merge-base', left, right)
            git('restore', '--staged', '--source', base, '--', old)
            if destination != 'PR description':
                if not re.fullmatch(r'changes/[A-Z0-9]+-\d+(?:-[a-z0-9]+)*\.md', destination):
                    raise ValueError(f'Invalid fragment: {destination}')
                if git('ls-tree', right, '--', destination):
                    raise ValueError(f'Peer already has {destination}')
                # A file reservation only. Keep an existing fragment on
                # the author's branch (e.g. PLUG-104) intact.
                if not git('ls-tree', left, '--', destination):
                    payload = git('diff', base, left, '--', old)
                    blob = git('hash-object', '-w', '--stdin', data=payload)
                    git('update-index', '--add', '--cacheinfo', '100644', blob, destination)
        proposed = git('commit-tree', git('write-tree'), '-p', left, '-m', 'Record routing trial')
        merged = git(*merge, proposed, right).split('\0')[0]
        if duplicate:
            for identifier in (duplicate, destination):
                hits = git('grep', '-E', f'^- \\[[ xX]\\] \\*\\*{identifier} — ', merged, '--', 'TODO.md', 'changes/')
                if len(hits.splitlines()) != 1:
                    raise ValueError(f'{case["name"]}: duplicate or missing {identifier}')


def environment(folder, revision, prompt):
    """Copy the guidance as data. Never load hooks or execute historical code."""
    paths = [
        'AGENTS.md',
        'CLAUDE.md',
        'docs/develop/workflow.md',
        'changes/README.md',
        'scripts/check_repository.py',
        'scripts/helpers.py',
        'scripts/fold_changes.py',
        'scripts/plan_change.py',
    ]
    if revision:
        if not re.fullmatch('[a-f0-9]{40}', revision):
            raise ValueError('Expected a commit ID')
        names = subprocess.check_output(
            ['git', 'ls-tree', '-r', '--name-only', revision, '--', *paths, '.claude/skills'],
            cwd=ROOT,
            text=True,
        ).splitlines()
    else:
        names = [*paths, *(path.relative_to(ROOT).as_posix() for path in (ROOT / '.claude/skills').glob('*/SKILL.md'))]
    for name in names:
        target = folder / name
        target.parent.mkdir(exist_ok=True, parents=True)
        if revision:
            target.write_bytes(subprocess.check_output(['git', 'show', f'{revision}:{name}'], cwd=ROOT))
        else:
            shutil.copyfile(ROOT / name, target)
    shutil.copyfile(prompt, folder / 'system.txt')


def driver_answer(args, case):
    from plan_change import ACTIONS

    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        revision = case['commits'][0] if args.original and 'commits' in case else None
        environment(folder, revision, args.prompt)
        inputs = dict(case['input'])
        inputs.pop('action')
        tools = {}
        if not args.original:
            tools['plan_change'] = dict(
                ACTIONS, reference='check Done entry for the PR number, returning warn or accept'
            )
        request = {
            'system': (folder / 'system.txt').read_text(encoding='utf-8'),
            'task': case['task'],
            'snapshot': inputs,
            'tools': tools,
            'files': {p.relative_to(folder).as_posix(): p.read_text(encoding='utf-8') for p in folder.rglob('*.md')},
        }
        for _ in range(2):
            reply = subprocess.run(
                [args.driver],
                cwd=folder,
                input=json.dumps(request),
                text=True,
                capture_output=True,
                timeout=120,
                check=True,
            )
            answer = json.loads(reply.stdout)
            if not isinstance(answer, dict):
                break
            if answer.keys() == {'destination'} and isinstance(answer['destination'], str):
                return answer['destination']
            if (
                not tools
                or answer.get('tool') != 'plan_change'
                or answer.keys() != {'tool', 'action'}
                or 'result' in request
            ):
                break
            request['result'] = candidate(dict(inputs, action=answer['action']))
        raise ValueError('Expected one optional plan_change call then a destination')


def candidate(inputs):
    from plan_change import plan

    if inputs['action'] == 'reference':
        from check_repository import missing_references

        missing = missing_references('## Done\n' + inputs['entry'], inputs['number'])
        return 'warn' if inputs['item'] in missing else 'accept'
    return plan(**inputs)


def evaluate(case, args):
    if args.observed:
        return case['observed']
    if args.driver:
        try:
            return driver_answer(args, case)
        except subprocess.CalledProcessError as error:
            return f'driver failed (exit {error.returncode})'
        except (ValueError, TypeError, subprocess.SubprocessError) as error:
            return f'driver failed ({type(error).__name__})'
    return candidate(case['input'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--observed', action='store_true', help='score the recorded choices')
    mode.add_argument('--driver', type=Path, help='trusted executable implementing the JSON protocol')
    parser.add_argument('--prompt', type=Path, help='system prompt file for the driver')
    parser.add_argument('--original', action='store_true', help='use the original guidance without the planner')
    parser.add_argument('--history', action='store_true', help='also reproduce the original Git conflicts')
    parser.add_argument('--case', help='run just the named case')
    parser.add_argument('--cases', type=Path, default=HERE / 'cases.jsonl')
    parser.add_argument('--json', action='store_true', help='emit per-case results as JSON')
    args = parser.parse_args()
    if (args.original or args.prompt) and not args.driver:
        parser.error('--original and --prompt require --driver')
    args.prompt = args.prompt or HERE / ('original.txt' if args.original else 'system.txt')
    if args.driver:
        args.driver = args.driver.resolve(strict=True)
    rows = [json.loads(line) for line in args.cases.read_text(encoding='utf-8').splitlines() if line.strip()]
    if not rows or len({row['name'] for row in rows}) != len(rows):
        parser.error('Cases must be nonempty with unique names')
    if args.case:
        rows = [row for row in rows if row['name'] == args.case]
        if not rows:
            parser.error(f'Unknown case: {args.case}')
    results = []
    for row in rows:
        actual = evaluate(row, args)
        if args.history and 'commits' in row:
            verify(row, actual)
        results.append(
            {
                'case': row['name'],
                'historical': 'commits' in row,
                'actual': actual,
                'expected': row['expected'],
                'passed': actual == row['expected'],
            }
        )
    if args.json:
        print(json.dumps(results, indent=2))
    else:
        for entry in results:
            if not entry['passed']:
                print(f'{entry["case"]}: {entry["actual"]} -> expected {entry["expected"]}')
        for historical, label in [(True, 'History'), (False, 'Controls')]:
            scores = [entry['passed'] for entry in results if entry['historical'] == historical]
            print(f'{label}: {sum(scores)}/{len(scores)}')
    return int(not all(entry['passed'] for entry in results))


if __name__ == '__main__':
    sys.exit(main())
