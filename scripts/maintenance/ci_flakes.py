#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""List CI's intermittent failures: jobs that failed and passed on the same commit (TEST-12).

A job that failed on a commit and passed on the same commit, in a re-run or
another run of the same workflow, failed for a reason the change did not
decide: a race, a time limit a busy runner missed, or the runner or a
service outside the project. Each such pair is listed with the failing
job's signature, read from its log: the CTest tests and cases that failed,
the first error lines, or GitHub's own note when the runner died and left
no log. A failure that nobody re-ran is not listed, however likely a flake:
the next commit may have fixed it, and only the same commit proves it did
not. Two separate pull_request runs of one commit, not a re-run, build
GitHub's merge commit with main as it was then, so a pair of those may
differ in main's changes: check before calling it a flake. Workflows that
failed on a commit of main or a tag and never passed on it, once or after
any number of re-runs, are listed apart: a defect until shown otherwise.

Needs the GitHub CLI, signed in: `gh api` reads the runs, jobs and logs.
Run it from the root of a checkout; it changes nothing.

    python3 scripts/maintenance/ci_flakes.py --days 7 --output flakes.tsv
"""

import argparse
import collections
import concurrent.futures
import csv
import datetime as dt
import json
import pathlib
import re
import subprocess
import sys

REPOSITORY = 'jrp2014/convolver'
# The runs API answers at most 1,000 runs for one query, so each query
# covers a window short enough to stay below it.
WINDOW = dt.timedelta(hours=6)
# A job that GitHub stopped at its time limit can conclude timed_out.
FAILED = {'failure', 'timed_out'}
# Lines of a job's log that say what failed. A step's own commands, echoed
# with an ANSI colour before they run, are left out.
SIGNATURE = re.compile(
    r'\*\*\*(Failed|Timeout|Exception)|Subprocess aborted|Exit code 0x|^\s*FAIL\b|FAILED[: ]|'
    r'exit code -\d|not rethrown|pure virtual|Segmentation fault|timed out|Traceback|Error: |^E: |'
    r'##\[error\]|SUMMARY: |did not |\bfailed: |: (fatal )?error\b|error C\d{4}|error LNK\d{4}|^curl: \('
)
TIMESTAMP = re.compile(r'^\d{4}-\d\d-\d\dT[\d:.]+Z ')
COLOUR = re.compile(r'\x1b\[[0-9;]*m')
# The load-timing harness's deliberately slow mock loader fails in every
# run, and says so (tests/native/load_timing_harness_tests.cpp).
EXPECTED = re.compile(r'^(tiny|mock) |^run \d+ FAILED: (first load|3 errors)')


def gh(path):
    """The answer of `gh api path`, as JSON; None when GitHub has none (a
    job whose runner died has no log)."""
    result = subprocess.run(['gh', 'api', path], capture_output=True, text=True, check=False)
    if result.returncode != 0:
        if 'HTTP 404' in result.stderr or 'HTTP 410' in result.stderr:
            return None
        raise RuntimeError(f'gh api {path} failed: {result.stderr.strip()}')
    return json.loads(result.stdout) if result.stdout.strip() else None


def gh_text(path):
    result = subprocess.run(['gh', 'api', path], capture_output=True, text=True, check=False, errors='replace')
    return result.stdout if result.returncode == 0 else None


def windows(start, end):
    """Consecutive [from, to) query windows covering start to end."""
    while start < end:
        yield start, min(start + WINDOW, end)
        start += WINDOW


def runs_between(repository, start, end):
    """Every workflow run created from start to end."""

    def window(span):
        low, high = span
        created = f'{low:%Y-%m-%dT%H:%M:%SZ}..{high:%Y-%m-%dT%H:%M:%SZ}'
        found, page = [], 1
        while True:
            answer = gh(f'repos/{repository}/actions/runs?created={created}&per_page=100&page={page}') or {}
            if answer.get('total_count', 0) > 1000:
                raise RuntimeError(f'more than 1,000 runs from {low} to {high}: shorten WINDOW')
            batch = answer.get('workflow_runs', [])
            found += batch
            if len(batch) < 100:
                return found
            page += 1

    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        batches = pool.map(window, list(windows(start, end)))
        # GitHub's created=a..b includes both ends, so a run created on the
        # second two windows share is listed by both.
        return list({run['id']: run for batch in batches for run in batch}.values())


def worth_reading(runs):
    """The runs whose jobs may hold a pair: those of a (workflow, commit) that
    ran more than once or was re-run, and that failed at least once."""
    groups = collections.defaultdict(list)
    for run in runs:
        groups[(run['name'], run['head_sha'])].append(run)
    chosen = []
    for group in groups.values():
        rerun = any(run['run_attempt'] > 1 for run in group)
        failed = any(run['conclusion'] in FAILED for run in group)
        if rerun or (failed and len(group) > 1):
            chosen += group
    return chosen


def failed_steps(job):
    """The steps that failed; for a job stopped at its time limit, which can
    leave no step failed, the step it was in."""
    steps = job.get('steps', [])
    named = [step['name'] for step in steps if step.get('conclusion') in FAILED]
    if not named:
        unfinished = [step['name'] for step in steps if step.get('conclusion') in {None, 'cancelled'}]
        named = [f'{name} (unfinished)' for name in unfinished[:1]]
    return '; '.join(named) or '(none named)'


def passed_once(repository, runs, reader=None):
    """The ids of runs with an earlier attempt that passed: a run's
    conclusion is its latest attempt's, so a pass that a failed re-run
    followed shows only in that attempt's own conclusion (a job allowed to
    fail does not fail its attempt, so the jobs cannot say)."""
    reader = reader or gh
    passed = set()
    for run in runs:
        for attempt in range(1, run['run_attempt']):
            answer = reader(f'repos/{repository}/actions/runs/{run["id"]}/attempts/{attempt}') or {}
            if answer.get('conclusion') == 'success':
                passed.add(run['id'])
                break
    return passed


def never_passed(runs, passed=frozenset()):
    """For each workflow and commit on main or a tag that failed and never
    passed, its latest run and how many runs failed: not a flake as far as CI
    shows, so a defect until shown otherwise. A pass of the same commit under
    any branch name counts, as does an earlier attempt of a run in `passed`."""
    groups = collections.defaultdict(list)
    for run in runs:
        groups[(run['name'], run['head_sha'])].append(run)
    found = []
    for group in groups.values():
        failed = [run for run in group if run['conclusion'] in FAILED and on_main_or_tag(run['head_branch'] or '')]
        if failed and all(run['conclusion'] != 'success' and run['id'] not in passed for run in group):
            found.append((max(failed, key=lambda run: run['created_at']), len(failed)))
    return sorted(found, key=lambda pair: pair[0]['created_at'])


def jobs_of(repository, run):
    """(attempt, job) for every attempt of a run."""
    found = []
    for attempt in range(1, run['run_attempt'] + 1):
        page = 1
        while True:
            answer = gh(f'repos/{repository}/actions/runs/{run["id"]}/attempts/{attempt}/jobs?per_page=100&page={page}')
            batch = (answer or {}).get('jobs', [])
            found += [(attempt, job) for job in batch]
            if len(batch) < 100:
                break
            page += 1
    return found


def pairs(runs_with_jobs):
    """The jobs that failed and passed on one commit: for each (workflow, job
    name, commit), the earliest failed attempt and how many failed."""
    seen = collections.defaultdict(list)
    for run, attempt, job in runs_with_jobs:
        seen[(run['name'], job['name'], run['head_sha'])].append((run, attempt, job))
    found = []
    for (workflow, name, sha), tries in seen.items():
        outcomes = {job['conclusion'] for _, _, job in tries}
        if outcomes & FAILED and 'success' in outcomes:
            failed = [t for t in tries if t[2]['conclusion'] in FAILED]
            run, attempt, job = min(failed, key=lambda t: t[2].get('started_at') or t[0]['created_at'])
            found.append(
                {
                    'first_failure': job.get('started_at') or run['created_at'],
                    'workflow': workflow,
                    'job': name,
                    'sha': sha,
                    'branch': run['head_branch'],
                    'event': run['event'],
                    'failed_attempts': len(failed),
                    'failed_steps': failed_steps(job),
                    'job_id': job['id'],
                    'job_url': job['html_url'],
                }
            )
    return sorted(found, key=lambda p: p['first_failure'])


def signature(log, limit=8):
    """What a job's log says failed: the CTest tests and cases that failed and
    the first error lines, without timestamps, at most `limit` lines."""
    if log is None:
        return []
    lines = []
    for line in log.splitlines():
        if '\x1b[36;1m' in line[:40]:  # A command the step echoes before it runs.
            continue
        text = COLOUR.sub('', TIMESTAMP.sub('', line)).strip()
        if not text or not SIGNATURE.search(text) or EXPECTED.search(text):
            continue
        text = text[:240]
        if text not in lines:
            lines.append(text)
        if len(lines) == limit:
            break
    return lines


def on_main_or_tag(branch):
    """Whether a run's branch is main or a version tag (a release's runs)."""
    return branch == 'main' or re.fullmatch(r'v\d+\.\d+\.\d+', branch) is not None


def explain(repository, row):
    """The failing job's signature, or GitHub's notes when it has no log."""
    lines = signature(gh_text(f'repos/{repository}/actions/jobs/{row["job_id"]}/logs'))
    if not lines:
        notes = gh(f'repos/{repository}/check-runs/{row["job_id"]}/annotations') or []
        lines = [note.get('message', '').splitlines()[0][:240] for note in notes if note.get('message')]
        lines = lines or ['no log and no note']
    return lines


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('--days', type=float, default=7, help='how far back to look (default: 7)')
    parser.add_argument('--repository', default=REPOSITORY, help=f'OWNER/NAME (default: {REPOSITORY})')
    parser.add_argument('--output', help='also write the pairs as tab-separated values here')
    args = parser.parse_args(argv)
    end = dt.datetime.now(dt.timezone.utc).replace(tzinfo=None)
    start = end - dt.timedelta(days=args.days)
    print(f'{args.repository}: runs created from {start:%Y-%m-%d %H:%M} to {end:%Y-%m-%d %H:%M} UTC')
    runs = runs_between(args.repository, start, end)
    chosen = worth_reading(runs)
    print(f'{len(runs)} runs; {len(chosen)} of them ran a commit more than once or were re-run')
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        listed = list(pool.map(lambda run: (run, jobs_of(args.repository, run)), chosen))
    found = pairs([(run, attempt, job) for run, jobs in listed for attempt, job in jobs])
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        for row, lines in zip(found, pool.map(lambda row: explain(args.repository, row), found)):
            row['signature'] = ' | '.join(lines)
    print(f'\n{len(found)} jobs failed and passed on the same commit:\n')
    for row in found:
        print(f'{row["first_failure"][:16]}  {row["workflow"]} / {row["job"]}  ({row["branch"]}, {row["sha"][:10]})')
        print(f'    {row["job_url"]}')
        for line in row['signature'].split(' | '):
            print(f'    {line}')
    rerun = [run for run in runs if run['run_attempt'] > 1 and run['conclusion'] in FAILED]
    failing = never_passed(runs, passed_once(args.repository, rerun))
    print(f'\n{len(failing)} workflows that failed on a commit of main or a tag and never passed on it:\n')
    for run, failures in failing:
        where = f'({run["head_branch"]}, {run["head_sha"][:10]}, {failures} failed)'
        print(f'{run["created_at"][:16]}  {run["name"]}  {where}  {run["html_url"]}')
    if args.output:
        with pathlib.Path(args.output).open('w', newline='', encoding='utf-8') as stream:
            fields = [
                'first_failure',
                'workflow',
                'job',
                'sha',
                'branch',
                'event',
                'failed_attempts',
                'failed_steps',
                'job_url',
                'signature',
            ]
            writer = csv.DictWriter(stream, fields, delimiter='\t', extrasaction='ignore')
            writer.writeheader()
            writer.writerows(found)
        print(f'\nWrote {args.output}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
