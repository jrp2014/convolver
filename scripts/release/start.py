# SPDX-License-Identifier: GPL-2.0-or-later
"""Start a release's runs on its tag, and show where they stand (REL-49).

    python3 scripts/release/start.py start vX.Y.Z     # once the notes pull request made the tag
    python3 scripts/release/start.py status vX.Y.Z    # any time, and just before Publish

`start` checks the tag first: its changes/ folder holds no unfolded
fragment, no newer tag has superseded it (a merge after the notes pull
request makes one), and it has no manual runs yet. It lists any other tag's
candidate run still waiting or running, with the command that cancels it,
then starts the candidate workflow (signed, unless --unsigned), the six
required CI workflows and the workloads budget, as the releasing guide's
step 1 does by hand.

`status` shows one table: the newest manual run of each workflow on the
tag, the candidate run's signing approval when it waits for one, other
tags' candidate runs still open, and commits on main since the tag. When a
draft release exists for the tag, it is the final check before Publish:
the required runs still passed on their latest attempts, the candidate run
too, and every file attached to the draft has the SHA-256 its candidate
record gives (from the collect job's log, REL-47). It ends with one verdict.

Neither command changes anything but `start`'s dispatches; nothing is
cancelled, approved or published. Both need an authenticated `gh`.
See docs/develop/releasing.md#publishing-an-unsigned-preview.
"""

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from evidence import candidate_from_log
from tag_ci import REPORTED_WORKFLOWS, REQUIRED_WORKFLOWS, latest_tag_runs, run_problem

TAG = re.compile(r'v(\d+)\.(\d+)\.(\d+)')
OPEN = ('waiting', 'queued', 'in_progress', 'requested', 'pending')
# The version bot's commit on main (docs/develop/versioning.md).
BOT_COMMIT = re.compile(r'chore: version source as v\d+\.\d+\.\d+')


def gh_api(endpoint):
    return json.loads(subprocess.check_output(['gh', 'api', endpoint], text=True))


def gh_text(endpoint):
    return subprocess.check_output(['gh', 'api', endpoint], text=True)


def version(tag):
    m = TAG.fullmatch(tag)
    return tuple(int(part) for part in m.groups()) if m else None


def tag_commit(repository, tag, api):
    ref = api(f'repos/{repository}/git/ref/tags/{tag}')['object']
    while ref['type'] == 'tag':
        ref = api(f'repos/{repository}/git/tags/{ref["sha"]}')['object']
    return ref['sha']


def newer_tags(repository, tag, api):
    newer = []
    for page in range(1, 51):
        refs = api(f'repos/{repository}/tags?per_page=100&page={page}')
        newer += [ref['name'] for ref in refs if version(ref['name']) and version(ref['name']) > version(tag)]
        if len(refs) < 100:
            break
    return sorted(newer, key=version)


def unfolded(repository, tag, api):
    """Fragments the tag's changes/ folder still holds (the notes pull
    request folds them all, docs/develop/workflow.md#change-fragments)."""
    entries = api(f'repos/{repository}/contents/changes?ref={tag}')
    return [entry['name'] for entry in entries if entry['name'] != 'README.md']


def open_candidate_runs(repository, api, *, besides):
    """Manual candidate runs on another vX.Y.Z tag that are still open."""
    runs = []
    for status in ('waiting', 'queued', 'in_progress'):
        reply = api(
            f'repos/{repository}/actions/workflows/release.yml/runs?event=workflow_dispatch&status={status}&per_page=50'
        )
        runs += [r for r in reply['workflow_runs'] if version(r['head_branch'] or '') and r['head_branch'] != besides]
    return sorted(runs, key=lambda run: run['id'])


def main_since(repository, tag, api):
    """Commits on main after the tag, the version bot's left out."""
    compare = api(f'repos/{repository}/compare/{tag}...main')
    return [c for c in compare.get('commits', []) if not BOT_COMMIT.fullmatch(c['commit']['message'].splitlines()[0])]


def draft_problems(repository, tag, candidate_run, api, text):
    """None when there is no draft for the tag; otherwise what keeps its
    files from being the candidate's (an empty list when nothing does)."""
    releases = []
    for page in range(1, 11):
        reply = api(f'repos/{repository}/releases?per_page=100&page={page}')
        releases += [release for release in reply if release['tag_name'] == tag]
        if len(reply) < 100:
            break
    if not releases:
        return None
    if len(releases) > 1:
        return [f'{len(releases)} releases or drafts exist for {tag}; keep one']
    release = releases[0]
    problems = [] if release['draft'] else [f'the release for {tag} is already published']
    if candidate_run is None:
        return [*problems, 'there is no candidate run to compare the draft with']
    jobs = api(f'repos/{repository}/actions/runs/{candidate_run["id"]}/jobs?filter=latest&per_page=100')['jobs']
    collect = [job for job in jobs if job['name'] == 'collect']
    if not collect:
        return [*problems, f'candidate run {candidate_run["id"]} has no collect job']
    try:
        candidate = candidate_from_log(text(f'repos/{repository}/actions/jobs/{collect[0]["id"]}/logs'))
    except ValueError as error:
        return [*problems, f'the draft could not be compared with the candidate: {error}']
    expected = {asset['name']: asset['sha256'] for asset in candidate['assets'] if asset.get('kind') != 'manifest'}
    attached = {asset['name']: (asset.get('digest') or '').split('sha256:')[-1] for asset in release['assets']}
    for name in sorted(set(expected) | set(attached)):
        if name not in attached:
            problems.append(f'the draft lacks {name}')
        elif name not in expected:
            problems.append(f'the draft holds {name}, which the candidate does not')
        elif attached[name] != expected[name]:
            problems.append(f"the draft's {name} has SHA-256 {attached[name] or 'unknown'}, not the candidate's")
    return problems


def status(repository, tag, api=gh_api, text=gh_text, out=print):
    """Print where the tag's runs stand; return the problems that stop a
    Publish (an empty list when nothing does)."""
    sha = tag_commit(repository, tag, api)
    runs = latest_tag_runs(repository, tag, sha, ('release', *REQUIRED_WORKFLOWS, *REPORTED_WORKFLOWS))
    out(f'{tag} at {sha[:8]}')
    out('')
    out(f'| {"Workflow":<11} | Run | Attempt | Result |')
    out('| --- | --- | --- | --- |')
    for workflow, run in runs.items():
        name = 'candidates' if workflow == 'release' else workflow
        if run is None:
            out(f'| {name:<11} | none | | not started |')
        else:
            result = run['conclusion'] or run['status']
            out(f'| {name:<11} | {run["html_url"]} | {run["run_attempt"]} | {result} |')
    problems = [
        p
        for w in ('release', *REQUIRED_WORKFLOWS)
        if (p := run_problem('candidates' if w == 'release' else w, runs[w]))
    ]
    candidate = runs['release']
    out('')
    if candidate is not None and candidate['status'] == 'waiting':
        waiting = api(f'repos/{repository}/actions/runs/{candidate["id"]}/pending_deployments')
        names = ', '.join(d['environment']['name'] for d in waiting) or 'an environment'
        out(f'The candidate run waits for your approval ({names}): {candidate["html_url"]}')
        out('Open it, choose Review deployments, and approve once the checks above have passed.')
    workloads = run_problem('workloads', runs['workloads'])
    if workloads is not None:
        out(f'Workloads: {workloads}. Not required; investigate it before Publish (releasing.md step 1).')
    others = open_candidate_runs(repository, api, besides=tag)
    for run in others:
        out(f"Another tag's candidate run is still {run['status']}: {run['head_branch']}, {run['html_url']}")
        out(f'  If it is superseded, cancel it: gh run cancel {run["id"]} -R {repository}')
    since = main_since(repository, tag, api)
    if since:
        out(f"main has {len(since)} commit(s) since {tag} besides the version bot's; the next release takes them:")
        for commit in since:
            out(f'  {commit["sha"][:8]} {commit["commit"]["message"].splitlines()[0]}')
    draft = draft_problems(repository, tag, candidate, api, text)
    out('')
    if draft is None:
        out(f'No draft for {tag} yet.')
        verdict = problems
    else:
        verdict = problems + draft
        out(f'Draft for {tag}: ' + ('every file matches the candidate.' if not draft else '; '.join(draft) + '.'))
    if verdict:
        out('Not ready to publish: ' + '; '.join(verdict) + '.')
    elif draft is None:
        out('Every required run passed. Next: the smoke test, the evidence and the draft (releasing.md).')
    elif workloads is not None:
        out(
            'Ready to publish once the workloads result above is investigated and recorded: every required run '
            'passed on its latest attempt and the draft holds the candidate.'
        )
    else:
        out('Ready to publish: every required run passed on its latest attempt and the draft holds the candidate.')
    return verdict


def start(repository, tag, *, sign=True, api=gh_api, dispatch=None, out=print):
    """Check the tag, then start its runs; return the problems that stopped
    it (an empty list once started)."""
    dispatch = dispatch or (lambda command: subprocess.run(command, check=True))
    sha = tag_commit(repository, tag, api)
    problems = []
    if fragments := unfolded(repository, tag, api):
        problems.append(f'{tag} holds unfolded fragments ({", ".join(fragments)}): fold them in the notes pull request')
    if newer := newer_tags(repository, tag, api):
        problems.append(
            f'{", ".join(newer)} came after {tag}: a merge after the notes pull request superseded it, '
            'so release the newest tag instead (merge main into the notes branch and fold again)'
        )
    started = latest_tag_runs(repository, tag, sha, ('release', *REQUIRED_WORKFLOWS))
    if any(run is not None for run in started.values()):
        problems.append(f'{tag} already has manual runs: see `start.py status {tag}`, and rerun a failed one there')
    for run in open_candidate_runs(repository, api, besides=tag):
        out(f"Another tag's candidate run is still {run['status']}: {run['head_branch']}, {run['html_url']}")
        out(f'  If it is superseded, cancel it: gh run cancel {run["id"]} -R {repository}')
    if problems:
        for problem in problems:
            out(f'Not started: {problem}.')
        return problems
    release = ['gh', 'workflow', 'run', 'release.yml', '-R', repository, '--ref', tag]
    dispatch(release + (['-f', 'sign_macos=true'] if sign else []))
    for workflow in REQUIRED_WORKFLOWS:
        dispatch(['gh', 'workflow', 'run', f'{workflow}.yml', '-R', repository, '--ref', tag])
    dispatch(['gh', 'workflow', 'run', 'workloads.yml', '-R', repository, '--ref', tag, '-f', 'budget=true'])
    signed = ' (signed)' if sign else ''
    out(f'Started the candidates{signed}, the six required workflows and the workloads budget on {tag}.')
    out(f'Follow them with: python3 scripts/release/start.py status {tag}')
    return []


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('command', choices=('start', 'status'))
    parser.add_argument('tag', help='the release tag, such as v1.4.14')
    parser.add_argument('--unsigned', action='store_true', help='start: an unsigned preview (no Mac signing)')
    parser.add_argument('--repository', default='jrp2014/convolver')
    args = parser.parse_args(argv)
    if version(args.tag) is None:
        parser.error(f'{args.tag!r} is not a vX.Y.Z tag')
    if args.command == 'start':
        return 1 if start(args.repository, args.tag, sign=not args.unsigned) else 0
    return 1 if status(args.repository, args.tag) else 0


if __name__ == '__main__':
    sys.exit(main())
