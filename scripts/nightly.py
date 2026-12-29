#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Overnight full CI on main, with an owner, alerts and a watchdog (CI-98).

jrp's arrangements of 11 December 2026: every night after main has changed,
every gated workflow runs in full on main; a failure opens, or adds to, a
GitHub issue assigned to the named owner (jrp, initially), with the failed
jobs, their logs and artifacts, the last commit that passed and the changes
since; the next full pass closes it; and a watchdog, outside the overnight
workflow, opens an issue when the expected run did not start or finish.

Subcommands, each run by a workflow with the run's token:

- decide: whether tonight's run tests main (the nightly workflow's first
  step). A scheduled night tests nothing when main has had no commit since
  the previous overnight run that saw a commit through, by deciding it had
  nothing to test or by running every workflow to the end on it (jrp,
  12 December 2026). Otherwise it tests
  main when anything but documentation changed since the last night that
  passed in full, when there is no such night, or when an incident is open,
  so that a fix closes it.
- run: starts every workflow in ci_scope.WORKFLOWS by hand on main, waits
  for them, and reports: an incident on any failure, or closing the open
  ones on a full pass. It exits 1 when a workflow failed, so the nightly run
  shows the failure too.
- watch: the watchdog (its own workflow, on a schedule and on every push to
  main). It opens an incident when the newest scheduled nightly run is
  missing or older than MISSING_HOURS, when one has run for longer than
  STUCK_HOURS, or when one failed without opening or adding to an incident
  and no newer night has passed in full; it fails only when it opens one.
  Its scheduled run checks nothing when main has had no commit since the
  previous scheduled check and the newest night, at that commit, finished
  with nothing to test.

A night is a full pass only when every workflow passed on one commit: when
main moves while they start, those that test the older commit are started
again on the newer one; if they still differ, the night passes nothing.

An incident is an open issue whose body holds MARKER; KIND_FAILED and
KIND_MISSING tell the two apart. See docs/develop/ci.md#overnight-full-ci.
"""

import argparse
import os
import re
import sys
import time
import urllib.error
import urllib.parse
from datetime import datetime, timedelta, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ci_scope
from helpers import github, step_outputs

NIGHTLY = 'nightly.yml'
WATCHDOG = 'nightly-watchdog.yml'
# The nightly workflow's step that runs every workflow. A night is a full
# pass only when that step passed and recorded, as a notice titled
# FULL_RUN_NOTICE, the one commit every workflow tested; later nights compare
# main with that commit.
TESTING_STEP = 'Nightly: every workflow in full on main'
FULL_RUN_NOTICE = 'Nightly full pass'
# A notice of this title records the one commit every workflow ran to the
# end on, passed or failed: that night tested it, and a scheduled night
# with no newer commit tests nothing (CI-103). A night cancelled, timed out
# or unable to start its workflows records none, so the next night tests.
TESTED_NOTICE = 'Nightly tested'
# Times the workflows that tested an older commit than the others are
# started again when main moves while they start.
REALIGN_ROUNDS = 2
MARKER = '<!-- nightly-ci -->'
# Each report names the overnight run it reports, so that the watchdog
# knows that run was reported and an unrelated edit to an incident does not
# pass for a report.
RUN_MARKER = '<!-- nightly-run: {} -->'
KIND_FAILED = '<!-- nightly-ci: failed -->'
KIND_MISSING = '<!-- nightly-ci: missing -->'
BOT = 'github-actions[bot]'
# Inputs for each run the night starts. Every job a merge runs keeps its
# everyday length: the fuzz targets' smoke run is 60 seconds each, as after a
# merge, not the 600 of a manual campaign; Monday's scheduled run keeps the
# longer ones. `overnight` adds the night's own jobs (jrp, 15 December 2026):
# the soaks and the newest GCC and next Clang (CI-108, CI-111), 15-minute fuzz
# campaigns that keep their corpus (CI-109) and the night's packages on the
# release's clean machines (CI-110).
INPUTS = {
    'regression': {'overnight': 'true'},
    'fuzz': {'seconds': '60', 'overnight': 'true'},
    'release': {'overnight': 'true'},
}
# The nightly runs at 03:17 UTC; the watchdog allows a day and some delay.
MISSING_HOURS = 27
STUCK_HOURS = 6
POLL_SECONDS = 60
# A workflow run that failed only outside the project is started again,
# its failed jobs only, up to this many times in the night; if it still has
# no verdict the night records none, so the next night tests the commit
# again (jrp, 12 December 2026).
RERUN_ROUNDS = 2
# A job failed outside the project when GitHub cancelled it with an error
# of its own or lost its runner, or when it failed in GitHub's own step or
# in another party's action (outside_steps()). A job stopped at its time
# limit, or failed in a step the project runs, has the project's verdict:
# a hang is the project's to fix (docs/develop/ci.md#intermittent-failures).
GITHUB_STEPS = ('Set up job', 'Complete job')
TIME_LIMIT = 'exceeded the maximum execution time'
# An artifact upload that fails because a project step wrote no file
# (if-no-files-found: error) is the project's failure, not the action's.
NO_FILES = 'No files were found with the provided path'
GITHUB_ROOT = Path(__file__).resolve().parent.parent / '.github'
RUNS_LOOKED_AT = 30
CHANGES_LISTED = 50


def changed_paths(api, repository, old, new):
    """Files changed on main from old to new (both names of a rename), or
    None when GitHub cannot list them (not an ancestor, too many files)."""
    paths = ci_scope.changed_between(repository, old, new, api=api)
    return None if isinstance(paths, str) else paths


def code_changed(paths):
    """Whether anything but documentation changed. The version bot's VERSION
    commit follows every merge and is left out, as on main (ci_scope.py)."""
    return any(ci_scope.classify(path) != 'documentation' for path in paths if path != 'VERSION')


def workflow_steps(path):
    """The steps of a workflow or action file, as dicts of their top-level
    keys, read by indentation (no YAML library on the runner's Python)."""
    steps, step, indent, block_indent = [], None, 0, None

    def value(text):
        text = text.strip()
        if text and text[0] in ('"', "'"):
            quote = text[0]
            end = text.find(quote, 1)
            if end != -1:
                return text[1:end]
        return re.sub(r'\s+#.*$', '', text).strip()

    for line in path.read_text(encoding='utf-8').splitlines():
        if not line.strip():
            continue
        depth = len(line) - len(line.lstrip())
        if block_indent is not None:
            if depth > block_indent:
                continue
            block_indent = None
        if line.lstrip().startswith('#'):
            continue
        start = re.match(r'^(\s*)- ([\w-]+): ?(.*)$', line)
        if start:
            raw = value(start[3])
            step, indent = {start[2]: raw}, len(start[1])
            steps.append(step)
            if re.match(r'^[|>][+-]?\d*$', raw):
                block_indent = indent + 2
            continue
        key = re.match(r'^\s*([\w-]+): ?(.*)$', line)
        if step is not None and depth == indent + 2 and key:
            raw = value(key[2])
            step[key[1]] = raw
            if re.match(r'^[|>][+-]?\d*$', raw):
                block_indent = depth
        elif depth <= indent:
            step = None
    return [step for step in steps if 'uses' in step or 'run' in step]


def outside_steps(root=GITHUB_ROOT):
    """The names GitHub gives the workflows' steps that run another party's
    action, or a local action that only runs others' (no run: step), with
    their Post steps: a failure there is not the project's."""
    wrappers = {
        f'./.github/actions/{path.parent.name}'
        for path in sorted((root / 'actions').glob('*/action.yml'))
        if all('run' not in step for step in workflow_steps(path))
    }
    names = set()
    for path in sorted((root / 'workflows').glob('*.yml')):
        for step in workflow_steps(path):
            uses = step.get('uses', '')
            if uses and (not uses.startswith('./') or uses in wrappers):
                name = step.get('name') or f'Run {uses}'
                names |= {name, f'Post {name}'}
    return names


def failed_outside(api, repository, job, outside):
    """Whether a failed job failed outside the project (see GITHUB_STEPS)."""
    if job.get('conclusion') in ('cancelled', 'timed_out'):
        notes = api(f'/repos/{repository}/check-runs/{job["id"]}/annotations?per_page=100')
        return not any(TIME_LIMIT in (note.get('message') or '') for note in notes)
    failed = next((step for step in job.get('steps') or [] if step.get('conclusion') == 'failure'), None)
    if failed is None:
        return True
    name = failed.get('name', '')
    if name in GITHUB_STEPS:
        return True
    if name not in outside:
        return False
    notes = api(f'/repos/{repository}/check-runs/{job["id"]}/annotations?per_page=100')
    return not any(NO_FILES in (note.get('message') or '') for note in notes)


def no_verdict(api, repository, run, outside):
    """Whether a finished workflow run that did not pass failed only outside
    the project, so it says nothing about the commit."""
    if run.get('conclusion') in ('startup_failure', 'stale'):
        return True
    return all(failed_outside(api, repository, job, outside) for job in failed_jobs(api, repository, run))


def nightly_runs(api, repository):
    """The nightly workflow's newest runs on main, newest first."""
    query = urllib.parse.urlencode({'branch': 'main', 'per_page': RUNS_LOOKED_AT})
    return api(f'/repos/{repository}/actions/workflows/{NIGHTLY}/runs?{query}')['workflow_runs']


def unchanged_since(runs, head, this_run):
    """The newest of runs other than this_run (its id), when it started with
    main already at head: no commit has come since. None otherwise."""
    earlier = next((run for run in runs if str(run.get('id')) != str(this_run)), None)
    return earlier if earlier and earlier.get('head_sha') == head else None


def testing_step(api, repository, run):
    """The nightly run's job and the conclusion of its testing step, or (None, None)."""
    jobs = api(f'/repos/{repository}/actions/runs/{run["id"]}/jobs?filter=latest&per_page=100')['jobs']
    for job in jobs:
        for step in job.get('steps') or []:
            if step.get('name') == TESTING_STEP:
                return job, step.get('conclusion')
    return None, None


def notice_commit(api, repository, job, title):
    """The commit a notice of that title on the job names, or None."""
    notes = api(f'/repos/{repository}/check-runs/{job["id"]}/annotations?per_page=100')
    found = (note.get('message', '').strip() for note in notes if note.get('title') == title)
    return next((commit for commit in found if re.fullmatch(r'[0-9a-f]{40}', commit)), None)


def night_considered(api, repository, run):
    """The commit a finished nightly run dealt with, or None: the one it
    started at when it decided there was nothing to test, or the one its
    workflows all ran to the end on (TESTED_NOTICE). A night that started
    workflows but did not see them through considered nothing."""
    if run.get('status') != 'completed':
        return None
    job, conclusion = testing_step(api, repository, run)
    if conclusion == 'skipped' and run.get('conclusion') == 'success':
        return run.get('head_sha')
    if job is not None and conclusion in ('success', 'failure'):
        return notice_commit(api, repository, job, TESTED_NOTICE)
    return None


def previous_night(api, repository, runs, this_run):
    """The newest nightly run other than this_run that dealt with a commit,
    as (run, that commit), or None."""
    for run in runs:
        if str(run.get('id')) != str(this_run):
            commit = night_considered(api, repository, run)
            if commit:
                return run, commit
    return None


def full_pass_commit(api, repository, run):
    """The commit a nightly run passed in full on: the FULL_RUN_NOTICE notice of
    the job whose testing step passed, or None. A night whose workflows
    tested different commits records none (jrp, 12 December 2026)."""
    job, conclusion = testing_step(api, repository, run)
    return notice_commit(api, repository, job, FULL_RUN_NOTICE) if conclusion == 'success' else None


def last_full_pass(api, repository, runs):
    """The newest completed nightly run that passed in full, as (run, the
    commit it tested), or None."""
    for run in runs:
        if run.get('status') == 'completed':
            commit = full_pass_commit(api, repository, run)
            if commit:
                return run, commit
    return None


def incidents(api, repository, kind=None):
    """Open incident issues, oldest first, of one kind or of either."""
    query = urllib.parse.urlencode({'state': 'open', 'creator': BOT, 'per_page': 100, 'direction': 'asc'})
    found = []
    for issue in api(f'/repos/{repository}/issues?{query}'):
        body = issue.get('body') or ''
        if 'pull_request' in issue or MARKER not in body:
            continue
        if kind is None or kind in body:
            found.append(issue)
    return found


def decide(api, repository, head, *, scheduled=False, this_run=None):
    """Whether tonight tests main at head: (run, why, the commit of the last
    full pass or None). A scheduled night (scheduled) tests nothing when the
    newest earlier night that dealt with a commit (previous_night()), other
    than this_run, dealt with head."""
    runs = nightly_runs(api, repository)
    if scheduled:
        earlier = previous_night(api, repository, runs, this_run)
        if earlier and earlier[1] == head:
            return (
                False,
                f'main has had no commit since the previous overnight run, {earlier[0]["html_url"]}, at {head[:12]}',
                None,
            )
    last = last_full_pass(api, repository, runs)
    if incidents(api, repository):
        return True, 'an overnight CI incident is open; a full pass closes it', last and last[1]
    if last is None:
        return True, 'no earlier night passed in full', None
    run, commit = last
    if commit == head:
        return False, f'main is still at {head[:12]}, which passed in full in run {run["id"]}', commit
    paths = changed_paths(api, repository, commit, head)
    if paths is None:
        return True, f'the changes since {commit[:12]} cannot be listed', commit
    if code_changed(paths):
        return True, f'code or tests changed on main since {commit[:12]}', commit
    return False, f'only documentation changed on main since {commit[:12]}', commit


def dispatch(api, repository, workflows=ci_scope.WORKFLOWS):
    """Start each workflow by hand on main; returns their run ids by name."""
    started = {}
    for name in workflows:
        body = {'ref': 'main', 'return_run_details': True}
        if name in INPUTS:
            body['inputs'] = INPUTS[name]
        answer = api(f'/repos/{repository}/actions/workflows/{name}.yml/dispatches', body=body) or {}
        run = answer.get('workflow_run_id')
        if not run:
            raise RuntimeError(f'GitHub started {name}.yml but did not say which run it is: {answer!r}')
        started[name] = run
    return started


def realign(api, repository, started):
    """Start again, on main as it is now, the workflows whose runs test an
    older commit than main's when main moved while they started, cancelling
    those runs; up to REALIGN_ROUNDS times. Returns the runs by name and the
    one commit they all test, or None when they still differ."""
    for round_number in range(REALIGN_ROUNDS + 1):
        try:
            commits = {
                name: api(f'/repos/{repository}/actions/runs/{number}')['head_sha'] for name, number in started.items()
            }
        except (OSError, KeyError, ValueError) as error:
            # The runs go on and are reported; the night just cannot count as a full pass.
            print(f'::warning::Could not read which commit each run tests ({error}).')
            return started, None
        if len(set(commits.values())) == 1:
            return started, next(iter(commits.values()))
        if round_number == REALIGN_ROUNDS:
            break
        newest = api(f'/repos/{repository}/commits/main')['sha']
        stale = [name for name, commit in commits.items() if commit != newest]
        listed = ', '.join(f'{name} ({commits[name][:12]})' for name in stale)
        print(f'main moved to {newest[:12]} while the workflows started; starting again: {listed}.')

        def _cancel(name, run_id):
            try:
                api(f'/repos/{repository}/actions/runs/{run_id}/cancel', body={})
            except urllib.error.HTTPError as error:
                if error.code != 409:
                    raise
                print(f'Run {run_id} ({name}) already finished before cancel.')

        for name in stale:
            _cancel(name, started[name])
        started = dict(started, **dispatch(api, repository, stale))
    return started, None


def wait(api, repository, started, *, limit_hours=4.5, sleep=time.sleep, clock=time.monotonic, after=None):
    """Each started run once it has finished, by workflow name; a run still
    going when the time is up is returned as it stands. after: for a run
    started again, the attempt it must have passed before it counts."""
    deadline = clock() + limit_hours * 3600
    after = after or {}
    runs = {}

    def finished(name):
        run = runs.get(name, {})
        return run.get('status') == 'completed' and run.get('run_attempt', 1) > after.get(name, 0)

    while True:
        for name, number in started.items():
            if not finished(name):
                try:
                    runs[name] = api(f'/repos/{repository}/actions/runs/{number}')
                except (OSError, ValueError) as error:  # HTTPError and URLError are OSErrors.
                    # One failed poll in hours of them must not lose the
                    # night's report: ask again next time.
                    print(f'::warning::Could not read run {number} ({name}): {error}; asking again.')
                    runs.setdefault(name, {'id': number, 'status': 'unknown'})
        if all(finished(name) for name in started) or clock() >= deadline:
            return runs
        sleep(POLL_SECONDS)


def failed_jobs(api, repository, run):
    """The jobs of a run that did not pass or get skipped, with their links."""
    jobs = api(f'/repos/{repository}/actions/runs/{run["id"]}/jobs?filter=latest&per_page=100')['jobs']
    return [job for job in jobs if job.get('conclusion') not in ('success', 'skipped', 'neutral')]


def artifacts(api, repository, run):
    answer = api(f'/repos/{repository}/actions/runs/{run["id"]}/artifacts?per_page=100')
    return [item for item in answer.get('artifacts', []) if not item.get('expired')]


def changes(api, repository, since, head):
    """The commits on main from since to head, as Markdown lines."""
    if not since:
        return ['- No earlier night passed in full, so there is nothing to compare with.']
    if since == head:
        return [f'- None: main is still at `{head[:12]}`.']
    comparison = api(f'/repos/{repository}/compare/{since}...{head}')
    commits = comparison.get('commits') or []
    lines = [
        f'- [`{commit["sha"][:12]}`]({commit["html_url"]}) {commit["commit"]["message"].splitlines()[0]}'
        for commit in commits[-CHANGES_LISTED:]
    ]
    if len(commits) > CHANGES_LISTED:
        lines.insert(0, f'- … {len(commits) - CHANGES_LISTED} older commits not listed')
    url = f'https://github.com/{repository}/compare/{since[:12]}...{head[:12]}'
    lines.append(f'- All changes: {url}')
    return lines


def report(api, repository, runs, since, head, *, nightly_url=''):
    """The incident text for this night's runs: (passed, Markdown)."""
    failed = {name: run for name, run in runs.items() if run.get('conclusion') != 'success'}
    lines = [f'Overnight CI on main at `{head[:12]}`' + (f' ({nightly_url})' if nightly_url else '') + ':', '']
    for name, run in sorted(runs.items()):
        state = run.get('conclusion') or f'still {run.get("status", "unknown")}'
        lines.append(f'- {name}: **{state}**, [run {run["id"]}]({run.get("html_url", "")})')
        if run.get('head_sha') and run['head_sha'] != head:
            lines.append(f'  (tested `{run["head_sha"][:12]}`: main moved while the runs started)')
    for name, run in sorted(failed.items()):
        if run.get('status') != 'completed':
            continue
        lines += ['', f'### {name}', '']
        jobs = failed_jobs(api, repository, run)
        lines += [f'- Job [{job["name"]}]({job["html_url"]}): {job.get("conclusion")}' for job in jobs]
        if not jobs:
            lines.append('- No job failed: the run itself did not pass; open it for the reason.')
        kept = artifacts(api, repository, run)
        if kept:
            listed = ', '.join(f'[{item["name"]}]({run["html_url"]}/artifacts/{item["id"]})' for item in kept)
            lines.append(f'- Artifacts: {listed}')
    lines += [
        '',
        '### Since the last night that passed in full',
        '',
        f'Last full pass: `{since[:12]}`.' if since else 'Last full pass: none recorded.',
        '',
    ]
    lines += changes(api, repository, since, head)
    return not failed, '\n'.join(lines)


def open_or_add(api, repository, kind, title, text, owner, *, run_id=''):
    """Add text to the open incident of this kind, or open one assigned to
    owner. Returns the issue's address. run_id: the overnight run reported,
    named in the text (RUN_MARKER)."""
    if run_id:
        text = f'{text}\n\n{RUN_MARKER.format(run_id)}'
    found = incidents(api, repository, kind)
    if found:
        issue = found[0]
        api(f'/repos/{repository}/issues/{issue["number"]}/comments', body={'body': text})
        return issue['html_url']
    body = '\n'.join(
        [
            MARKER,
            kind,
            text,
            '',
            (
                f'Owner: @{owner}. Investigate before merging further unrelated work; the next overnight run '
                'that passes in full closes this issue (docs/develop/ci.md#overnight-full-ci).'
            ),
        ]
    )
    issue = api(f'/repos/{repository}/issues', body={'title': title, 'body': body, 'assignees': [owner]})
    return issue['html_url']


def close(api, repository, issues, text):
    for issue in issues:
        api(f'/repos/{repository}/issues/{issue["number"]}/comments', body={'body': text})
        api(
            f'/repos/{repository}/issues/{issue["number"]}',
            body={'state': 'closed', 'state_reason': 'completed'},
            method='PATCH',
        )


def run_again(api, repository, runs, waiting, deadline, clock):
    """Start again, up to RERUN_ROUNDS times, the failed jobs of each run
    that failed only outside the project, and wait for them. Returns the
    runs, the names of those still without a verdict, and a line for each
    run started again."""
    outside_names = outside_steps()
    again_lines = []

    def outside():
        return [
            name
            for name, run in runs.items()
            if run.get('status') == 'completed'
            and run.get('conclusion') != 'success'
            and no_verdict(api, repository, run, outside_names)
        ]

    for _ in range(RERUN_ROUNDS):
        again = {}
        for name in outside():
            run = runs[name]
            try:
                api(f'/repos/{repository}/actions/runs/{run["id"]}/rerun-failed-jobs', body={})
            except (OSError, ValueError) as error:
                print(
                    f'::warning::{name} run {run["id"]} failed outside the project and could not start again: {error}'
                )
                continue
            print(f'::warning::{name} run {run["id"]} failed outside the project; starting its failed jobs again.')
            again_lines.append(
                f'- {name}: attempt {run.get("run_attempt", 1)} of [run {run["id"]}]({run.get("html_url", "")}) '
                f'ended "{run.get("conclusion")}" outside the project; its failed jobs were started again.'
            )
            again[name] = run
        if not again:
            break
        hours = max(0.0, (deadline - clock()) / 3600)
        attempts = {name: run.get('run_attempt', 1) for name, run in again.items()}
        started = {name: run['id'] for name, run in again.items()}
        runs.update(wait(api, repository, started, **{**waiting, 'limit_hours': hours}, after=attempts))
    return runs, outside(), again_lines


def run_nightly(api, repository, head, since, owner, *, nightly_url='', run_id='', **waiting):
    """Start, wait for and report tonight's runs. Returns the exit status."""
    clock = waiting.get('clock', time.monotonic)
    deadline = clock() + waiting.get('limit_hours', 4.5) * 3600
    marked = {'run_id': run_id}
    try:
        started = dispatch(api, repository)
    except (OSError, RuntimeError, KeyError, ValueError) as error:
        text = f'The overnight run could not start every workflow on main at `{head[:12]}`: {error}'
        url = open_or_add(
            api, repository, KIND_FAILED, f'Overnight CI could not start on {head[:12]}', text, owner, **marked
        )
        print(f'::error::{text} Incident: {url}')
        return 1
    print('Started: ' + ', '.join(f'{name} run {number}' for name, number in started.items()))
    try:
        started, commit = realign(api, repository, started)
    except (OSError, RuntimeError, KeyError, ValueError) as error:
        text = (
            f'main moved while the overnight workflows started, and starting them again on it failed: {error}. '
            'Runs: ' + ', '.join(f'{name} {number}' for name, number in started.items())
        )
        url = open_or_add(
            api, repository, KIND_FAILED, f'Overnight CI could not start on {head[:12]}', text, owner, **marked
        )
        print(f'::error::{text} Incident: {url}')
        return 1
    runs = wait(api, repository, started, **{**waiting, 'limit_hours': max(0.0, (deadline - clock()) / 3600)})
    runs, unsettled, again = run_again(api, repository, runs, waiting, deadline, clock)
    passed, text = report(api, repository, runs, since, commit or head, nightly_url=nightly_url)
    if again:
        text += '\n\n### Started again\n\n' + '\n'.join(again)
    if unsettled:
        text += (
            '\n\nNo verdict: ' + ', '.join(sorted(unsettled)) + " failed only outside the project (GitHub's own "
            "steps, another party's action, a cancellation other than a time limit, or a lost runner), also when "
            'started again. The next night tests this commit again.'
        )
    print(text)
    # Tested, passed or failed, and reported: a later scheduled night with
    # main still here tests nothing (night_considered()). Printed only once
    # the report is made, so a night whose report failed is tested again.
    verdict = commit and not unsettled and all(run.get('status') == 'completed' for run in runs.values())
    if passed and commit:
        # The record later nights compare with (full_pass_commit()).
        print(f'::notice title={FULL_RUN_NOTICE}::{commit}')
        close(api, repository, incidents(api, repository), text + '\n\nEvery workflow passed in full: closing.')
        print(f'::notice title={TESTED_NOTICE}::{commit}')
        return 0
    if passed:
        # Every workflow passed, but not on one commit: no full pass is
        # recorded and no incident closed, so the next night runs again.
        print(
            '::warning::Every workflow passed, but main kept moving while they started, so they tested '
            'different commits: this night is not a full pass, and the next one runs again.'
        )
        return 0
    url = open_or_add(
        api, repository, KIND_FAILED, f'Overnight CI failed on main at {(commit or head)[:12]}', text, owner, **marked
    )
    print(f'::error::Overnight CI failed; incident {url}')
    if verdict:
        print(f'::notice title={TESTED_NOTICE}::{commit}')
    return 1


def parse_time(text):
    return datetime.fromisoformat(text.replace('Z', '+00:00'))


def reported(api, repository, run, runs):
    """Whether a failed nightly run has been answered: an incident names it
    (RUN_MARKER), in the text it was opened with or in a comment the bot
    added, or a newer night, scheduled or started by hand, passed in full.
    Any other edit to an incident is no report (review, 12 December 2026)."""
    started = parse_time(run['created_at'])
    marker = RUN_MARKER.format(run['id'])
    query = urllib.parse.urlencode({'state': 'all', 'creator': BOT, 'since': run['created_at'], 'per_page': 100})
    for issue in api(f'/repos/{repository}/issues?{query}'):
        body = issue.get('body') or ''
        if 'pull_request' in issue or KIND_FAILED not in body or parse_time(issue['updated_at']) < started:
            continue
        if marker in body:
            return True
        # A failure added to the incident already open counts (jrp,
        # 12 December 2026).
        comments = urllib.parse.urlencode({'since': run['created_at'], 'per_page': 100})
        for comment in api(f'/repos/{repository}/issues/{issue["number"]}/comments?{comments}'):
            if marker in (comment.get('body') or '') and (comment.get('user') or {}).get('login') == BOT:
                return True
    newer = [other for other in runs if parse_time(other['created_at']) > started]
    return last_full_pass(api, repository, newer) is not None


def quiet(api, repository, run):
    """Whether a nightly run finished having had nothing to test."""
    return run.get('conclusion') == 'success' and testing_step(api, repository, run)[1] == 'skipped'


def unreported_night(api, repository, scheduled, runs):
    """The newest scheduled night that did more than decide there was
    nothing to test, when it failed and nothing reported it; else None.
    Later quiet nights do not hide it (a review of 12 December 2026)."""
    for run in scheduled:
        if run.get('status') == 'completed' and quiet(api, repository, run):
            continue
        if run.get('status') == 'completed' and run.get('conclusion') != 'success':
            return None if reported(api, repository, run, runs) else run
        return None
    return None


def watchdog_unchanged(api, repository, head, this_run):
    """The previous scheduled watchdog run, other than this_run, when main
    has had no commit since it and the newest overnight run, at head,
    finished having had nothing to test; None otherwise. A night that
    tested something, failed, is still going or never ran since main last
    moved is still checked."""
    query = urllib.parse.urlencode({'event': 'schedule', 'per_page': 5})
    runs = api(f'/repos/{repository}/actions/workflows/{WATCHDOG}/runs?{query}')['workflow_runs']
    earlier = unchanged_since(runs, head, this_run)
    if earlier is None:
        return None
    # Scheduled nights only, as watch() checks: a night started by hand in
    # the morning must not hide the scheduled one before it.
    runs = nightly_runs(api, repository)
    nights = [run for run in runs if run.get('event') == 'schedule']
    if not nights or nights[0].get('head_sha') != head or not quiet(api, repository, nights[0]):
        return None
    if unreported_night(api, repository, nights, runs):
        return None
    return earlier


def watch(api, repository, owner, now=None):
    """The watchdog's finding, or None when the nightly is in order; opens
    an incident for it unless one of that kind is open. Returns (finding or
    None, whether it opened an incident)."""
    now = now or datetime.now(timezone.utc)
    runs = nightly_runs(api, repository)
    scheduled = [run for run in runs if run.get('event') == 'schedule']
    finding = None
    if not scheduled:
        workflow = api(f'/repos/{repository}/actions/workflows/{NIGHTLY}')
        if now - parse_time(workflow['created_at']) > timedelta(hours=MISSING_HOURS):
            finding = f'the overnight workflow has never run on its schedule since {workflow["created_at"]}'
    else:
        newest = scheduled[0]
        age = now - parse_time(newest['created_at'])
        if age > timedelta(hours=MISSING_HOURS):
            finding = f'the newest scheduled overnight run, {newest["html_url"]}, started {age} ago'
        elif newest.get('status') != 'completed' and age > timedelta(hours=STUCK_HOURS):
            finding = f'the overnight run {newest["html_url"]} has not finished after {age}'
        else:
            failed = unreported_night(api, repository, scheduled, runs)
            if failed:
                finding = (
                    f'the overnight run {failed["html_url"]} ended "{failed["conclusion"]}" without opening an incident'
                )
    if finding is None:
        return None, False
    text = f'Watchdog: {finding}.'
    if incidents(api, repository, KIND_MISSING):
        # Already reported and assigned: a red run on every push adds nothing.
        print(f'::warning::{text} An incident is already open.')
        return finding, False
    url = open_or_add(api, repository, KIND_MISSING, 'Overnight CI did not run as expected', text, owner)
    print(f'::error::{text} Incident: {url}')
    return finding, True


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n', 1)[0])
    parser.add_argument('command', choices=('decide', 'run', 'watch'))
    parser.add_argument('--repository', default=os.environ.get('GITHUB_REPOSITORY', ''))
    parser.add_argument('--head', default=os.environ.get('GITHUB_SHA', ''), help='the main commit tested')
    parser.add_argument('--since', default='', help='for run: the last full pass, from decide')
    parser.add_argument('--owner', default=os.environ.get('NIGHTLY_OWNER', ''), help='who incidents are assigned to')
    parser.add_argument('--github-output', help='for decide: append run=, why= and since= here')
    parser.add_argument(
        '--event',
        default=os.environ.get('GITHUB_EVENT_NAME', ''),
        help='what started the run: a schedule skips when main has had no commit since the previous run',
    )
    parser.add_argument('--run-id', default=os.environ.get('GITHUB_RUN_ID', ''), help='this run, left out of that')
    args = parser.parse_args(argv)
    if not args.repository:
        parser.error('no repository: give --repository or set GITHUB_REPOSITORY')
    if args.command != 'decide' and not args.owner:
        parser.error('no owner: give --owner or set NIGHTLY_OWNER')
    try:
        if args.command == 'decide':
            scheduled = args.event == 'schedule'
            run, why, since = decide(github, args.repository, args.head, scheduled=scheduled, this_run=args.run_id)
            print(f'Overnight CI {"runs" if run else "is skipped"}: {why}.')
            if args.github_output:
                step_outputs(args.github_output, {'run': str(run).lower(), 'why': why, 'since': since or ''})
            return 0
        if args.command == 'run':
            server = os.environ.get('GITHUB_SERVER_URL', 'https://github.com')
            run_id = args.run_id
            url = f'{server}/{args.repository}/actions/runs/{run_id}' if run_id else ''
            return run_nightly(
                github, args.repository, args.head, args.since, args.owner, nightly_url=url, run_id=run_id or ''
            )
        if args.event == 'schedule':
            earlier = watchdog_unchanged(github, args.repository, args.head, args.run_id)
            if earlier:
                print(
                    f'Watchdog skipped: main has had no commit since the previous scheduled check, '
                    f'{earlier["html_url"]}, at {args.head[:12]}.'
                )
                return 0
        return 1 if watch(github, args.repository, args.owner)[1] else 0
    except (OSError, urllib.error.URLError, KeyError, ValueError, RuntimeError) as error:
        print(f'::error::Overnight CI {args.command}: GitHub could not be read or written ({error}).')
        return 1


if __name__ == '__main__':
    sys.exit(main())
