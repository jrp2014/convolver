# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the latest full CI runs on a candidate's tag before drafting its release."""

import argparse
import json
import os
import subprocess
import sys
from urllib.parse import urlencode

REQUIRED_WORKFLOWS = ('regression', 'vst3', 'lv2', 'au', 'fuzz', 'lint')
# REL-48: run on the tag by the release steps but not required, because its
# budget is measured on shared runners whose CPUs differ from run to run; a
# failure or a missing run is reported for a person to investigate and
# record (docs/develop/releasing.md#publishing-an-unsigned-preview, step 1).
REPORTED_WORKFLOWS = ('workloads',)


def latest_tag_runs(repository, tag, sha, workflows):
    """The newest manual run of each workflow on the tag at that commit, or
    None where there is none: {workflow: run}."""
    query = urlencode({'branch': tag, 'head_sha': sha, 'event': 'workflow_dispatch', 'per_page': 100})
    latest = {}
    for workflow in workflows:
        endpoint = f'repos/{repository}/actions/workflows/{workflow}.yml/runs?{query}'
        pages = json.loads(subprocess.check_output(['gh', 'api', '--paginate', '--slurp', endpoint], text=True))
        runs = (
            run
            for page in pages
            for run in page['workflow_runs']
            if run['event'] == 'workflow_dispatch' and run['head_branch'] == tag and run['head_sha'] == sha
        )
        latest[workflow] = max(runs, key=lambda run: (run['run_number'], run['run_attempt']), default=None)
    return latest


def run_problem(workflow, run):
    """What keeps a workflow's newest tag run from counting as passed, or None."""
    if run is None:
        return f'{workflow}: no manual run'
    if run['status'] != 'completed' or run['conclusion'] != 'success':
        return (
            f'{workflow}: run {run["id"]} attempt {run["run_attempt"]} '
            f'({run["status"]}, {run["conclusion"] or "no conclusion"})'
        )
    return None


def check_tag_ci(repository, tag, sha, *, rehearsal=False):
    latest = latest_tag_runs(repository, tag, sha, REQUIRED_WORKFLOWS + REPORTED_WORKFLOWS)
    problems = [p for w in REQUIRED_WORKFLOWS if (p := run_problem(w, latest[w]))]
    for workflow in REPORTED_WORKFLOWS:
        problem = run_problem(workflow, latest[workflow])
        if problem:
            print(
                f'::warning::{problem} on {tag}. It does not block the draft, but investigate it before '
                'Publish and record what you found in the release evidence '
                '(docs/develop/releasing.md#publishing-an-unsigned-preview, step 1).'
            )
        else:
            print(f'{workflow}: run {latest[workflow]["id"]} passed on {tag}.')
    if problems:
        severity = 'warning' if rehearsal else 'error'
        print(
            f'::{severity}::Full CI on {tag} ({sha}): {"; ".join(problems)}. '
            'Wait for pending runs. For a failed run, rerun the listed run ID or start a new dispatch on the tag. '
            'Start a manual run on the tag for any missing workflow.'
        )
        return rehearsal
    print(f'The latest manual run of every required CI workflow passed on {tag} ({sha}).')
    return True


def check_candidate_run(repository, run_id):
    # This is the same immutable run ID that prepare_release checked against
    # the tag and source. A rerun can still change its latest result.
    endpoint = f'repos/{repository}/actions/runs/{run_id}'
    run = json.loads(subprocess.check_output(['gh', 'api', endpoint], text=True))
    if run['status'] == 'completed' and run['conclusion'] == 'success':
        return True
    print(f'::error::Candidate run {run_id} is {run["status"]} ({run["conclusion"] or "no conclusion"}).')
    return False


def main(argv=None):
    parser = argparse.ArgumentParser(
        description=__doc__,
        epilog='Reads GITHUB_REPOSITORY (owner/name) and calls the GitHub API through gh. On a pull request '
        "(GITHUB_EVENT_NAME=pull_request, the publish workflow's rehearsal) missing or failed tag runs are "
        'warnings, not errors.',
    )
    parser.add_argument('tag', help="the candidate's tag, such as v0.22.18")
    parser.add_argument('sha', help='the commit the tag names')
    parser.add_argument('run_id', help='the candidate workflow run whose packages the release uses')
    args = parser.parse_args(argv)
    repository = os.environ.get('GITHUB_REPOSITORY')
    if not repository:
        parser.error('GITHUB_REPOSITORY is not set (owner/name)')
    rehearsal = os.environ.get('GITHUB_EVENT_NAME') == 'pull_request'
    passed = check_tag_ci(repository, args.tag, args.sha, rehearsal=rehearsal)
    return 0 if passed and check_candidate_run(repository, args.run_id) else 1


if __name__ == '__main__':
    sys.exit(main())
