#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Delete the GitHub branches whose pull requests have merged (CI-56).

A dry run unless given --apply. Run it from a clone of the repository:

    python3 scripts/maintenance/delete_merged_branches.py            # look
    python3 scripts/maintenance/delete_merged_branches.py --apply    # delete

A branch is deleted only when a merged pull request recorded its current
commit as the pull request's head and no pull request from it is open, so
nothing is lost: GitHub keeps that commit as refs/pull/N/head and shows
"Restore branch" on the pull request. A branch whose closed, unmerged pull
request recorded its current commit is deleted only with --closed. Every
other branch is kept and listed: the default branch, open pull requests,
commits pushed after the last pull request, and branches with none.

Pull requests are read from GitHub's public API (GITHUB_TOKEN or GH_TOKEN is
used when set, for a higher rate limit); branches are deleted with git push,
using your own credentials, and only if each is still at the commit checked
(--force-with-lease). Before deleting, it checks that origin's push URL names
the same GitHub repository as the one it read, and prints both. Each
deletion and its restore command are printed and appended to
.git/deleted-branches.log.

With --merged-heads it prints, for workspace.sh tidy, one line per merged
pull request from this repository: branch, head commit and number.
With --merged-into-main BRANCH TIP it prints the matching pull request
number for workspace.sh update-main, or nothing if it cannot confirm it.
"""

import argparse
import datetime as dt
import json
import os
import re
import sys
import urllib.error
import urllib.parse
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from helpers import GitError, git, github

MAX_PAGES = 50


def repo_slug(url):
    """Return 'owner/name' for a GitHub remote URL, or None."""
    match = re.search(r'github\.com[:/]+([^/]+)/([^/]+?)(?:\.git)?/?$', url.strip())
    return f'{match.group(1)}/{match.group(2)}' if match else None


def remote_branches():
    out = git('for-each-ref', '--format=%(refname:strip=3) %(objectname)', 'refs/remotes/origin')
    branches = {}
    for line in out.splitlines():
        name, sha = line.split(' ', 1)
        if name != 'HEAD':
            branches[name] = sha
    return branches


def checked_out_upstreams():
    """Map an origin branch to the local branches and worktrees that pull from it."""
    fmt = '%(refname)%09%(upstream:remotename)%09%(upstream:remoteref)'
    upstreams = {}
    for line in git('for-each-ref', f'--format={fmt}', 'refs/heads').splitlines():
        ref, remote, upstream = line.split('\t')
        if remote == 'origin' and upstream.startswith('refs/heads/'):
            upstreams[ref] = upstream[len('refs/heads/') :]

    checkouts = {}
    for record in git('worktree', 'list', '--porcelain', '-z').split('\0\0'):
        fields = dict(field.split(' ', 1) for field in record.split('\0') if ' ' in field)
        ref = fields.get('branch')
        if ref in upstreams and 'prunable' not in fields:
            checkouts.setdefault(upstreams[ref], []).append((ref[len('refs/heads/') :], fields['worktree']))
    return checkouts


def api(path):
    try:
        return github(path)
    except urllib.error.HTTPError as error:
        hint = ' (rate limit: set GITHUB_TOKEN or wait an hour)' if error.code in (403, 429) else ''
        raise SystemExit(f'GitHub answered {error.code} for {path}{hint}; nothing deleted') from None
    except OSError as error:
        raise SystemExit(f'could not reach GitHub ({error}); nothing deleted') from None


def default_branch(slug):
    if stand_in():
        return stand_in().get('default_branch', 'main')
    return api(f'/repos/{slug}')['default_branch']


def stand_in():
    """The tests' stand-in for GitHub, or None.

    CONVOLVER_PULLS_JSON names a file holding {"repository": "owner/name",
    "pulls": [...]} and optionally "default_branch" (main when left out),
    used instead of origin's URL and GitHub's API in every mode, deleting
    included; never set it outside the tests.
    """
    path = os.environ.get('CONVOLVER_PULLS_JSON')
    return json.loads(Path(path).read_text(encoding='utf-8')) if path else None


def fetch_pulls(slug, *, into_main_from=None):
    """Pull requests newest first, optionally just one branch into main."""
    if stand_in():
        return stand_in()['pulls']
    query = 'state=all'
    if into_main_from is not None:
        owner = slug.split('/')[0]
        query = urllib.parse.urlencode({'state': 'closed', 'base': 'main', 'head': f'{owner}:{into_main_from}'})
    pulls = []
    for page in range(1, MAX_PAGES + 1):
        batch = api(f'/repos/{slug}/pulls?{query}&sort=created&direction=desc&per_page=100&page={page}')
        pulls.extend(batch)
        if len(batch) < 100:
            return pulls
    raise SystemExit(f'more than {MAX_PAGES * 100} pull requests; raise MAX_PAGES')


def classify(branches, pulls, slug, protected):
    """Decide each branch: ('delete' | 'closed' | 'keep', pull request number or None, reason)."""
    by_branch = {}
    # A branch an open pull request merges into: deleting it would close that pull request.
    bases = {}
    for pull in pulls:
        if pull.get('state') == 'open':
            bases.setdefault((pull.get('base') or {}).get('ref'), pull['number'])
    for pull in pulls:
        head = pull.get('head') or {}
        repo = head.get('repo') or {}
        if repo.get('full_name') == slug:
            by_branch.setdefault(head.get('ref'), []).append(pull)
    verdicts = {}
    for name, sha in sorted(branches.items()):
        own = sorted(by_branch.get(name, []), key=lambda p: p['number'], reverse=True)
        open_pulls = [p['number'] for p in own if p.get('state') == 'open']
        at_tip = [p for p in own if (p.get('head') or {}).get('sha') == sha]
        merged = [p for p in at_tip if p.get('merged_at')]
        closed = [p for p in at_tip if p.get('state') == 'closed' and not p.get('merged_at')]
        if name in protected:
            verdicts[name] = ('keep', None, 'the default branch')
        elif open_pulls:
            verdicts[name] = ('keep', open_pulls[0], f'open pull request #{open_pulls[0]}')
        elif name in bases:
            verdicts[name] = ('keep', bases[name], f'the base of open pull request #{bases[name]}')
        elif merged:
            verdicts[name] = ('delete', merged[0]['number'], f'merged in #{merged[0]["number"]}')
        elif closed:
            number = closed[0]['number']
            verdicts[name] = ('closed', number, f'#{number} closed without merging')
        elif own:
            verdicts[name] = ('keep', own[0]['number'], f'has commits pushed after #{own[0]["number"]}')
        else:
            verdicts[name] = ('keep', None, 'no pull request')
    return verdicts


def merged_here(pull, slug):
    head = pull.get('head') or {}
    return pull.get('merged_at') and (head.get('repo') or {}).get('full_name') == slug


def merged_heads(pulls, slug):
    """(branch, head commit, number) for each merged pull request from the repository itself."""
    heads = []
    for pull in pulls:
        head = pull.get('head') or {}
        if merged_here(pull, slug):
            heads.append((head.get('ref'), head.get('sha'), pull['number']))
    return heads


def merged_into_main(slug, branch, tip):
    """A squash has a new ID. Verify both the original tip and the commit that landed."""
    for pull in fetch_pulls(slug, into_main_from=branch):
        if not merged_here(pull, slug) or (pull.get('base') or {}).get('ref') != 'main':
            continue
        head = pull['head']
        merge = pull.get('merge_commit_sha')
        if head.get('ref') != branch or head.get('sha') != tip or not merge:
            continue
        try:
            git('merge-base', '--is-ancestor', merge, 'refs/remotes/origin/main')
        except GitError:
            raise SystemExit(
                f'#{pull["number"]} merged {branch} into main as {merge[:9]}, '
                'but that commit is not in the fetched origin/main'
            ) from None
        return pull['number']
    return None


def push_repository(slug):
    """origin's push URLs, refusing any that names another repository than the one read.

    git push origin pushes to every remote.origin.pushurl, so each one is checked.
    """
    urls = git('remote', 'get-url', '--push', '--all', 'origin').split()
    others = [url for url in urls if repo_slug(url) != slug]
    if not urls or others:
        raise SystemExit(
            f'origin pushes to {", ".join(others) or "nowhere"}, not only {slug}, the repository whose pull requests'
            ' were read; nothing deleted'
        )
    return ', '.join(urls)


def delete(name, sha, number, log):
    try:
        git('push', '--quiet', 'origin', f'--force-with-lease=refs/heads/{name}:{sha}', f':refs/heads/{name}')
    except GitError:
        print(f'  SKIPPED {name}: it moved since the check, or the push was refused')
        return False
    restore = f'git fetch origin pull/{number}/head && git push origin {sha}:refs/heads/{name}'
    print(f'  deleted {name} at {sha[:9]} (#{number})\n    restore: {restore}')
    stamp = dt.datetime.now(dt.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
    with log.open('a', encoding='utf-8') as out:
        out.write(f'{stamp} {name} {sha} #{number}  restore: {restore}\n')
    return True


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n', 1)[0])
    parser.add_argument('--apply', action='store_true', help='delete the branches (default: only list them)')
    parser.add_argument('--closed', action='store_true', help='also delete branches of closed, unmerged pull requests')
    parser.add_argument(
        '--merged-heads', action='store_true', help='print each merged pull request: branch, head commit, number'
    )
    parser.add_argument(
        '--merged-into-main', nargs=2, metavar=('BRANCH', 'TIP'), help='print the merged PR for this tip on origin/main'
    )
    args = parser.parse_args(argv)
    try:
        return run(args)
    except GitError as error:
        raise SystemExit(str(error)) from None


def run(args):
    try:
        top = git('rev-parse', '--show-toplevel')
    except GitError:
        raise SystemExit('run this inside a clone of the repository') from None
    os.chdir(top.strip())
    fetch_url = git('remote', 'get-url', 'origin').strip()
    slug = stand_in()['repository'] if stand_in() else repo_slug(fetch_url)
    if not slug:
        raise SystemExit('origin is not a GitHub repository')
    if args.merged_into_main:
        number = merged_into_main(slug, *args.merged_into_main)
        if number is not None:
            print(number)
        return 0
    if args.merged_heads:
        for name, sha, number in merged_heads(fetch_pulls(slug), slug):
            print(f'{name}\t{sha}\t{number}')
        return 0
    push_url = push_repository(slug)
    print(f'Checkout: {Path.cwd()}')
    print(f'Reads {slug} from {fetch_url}; deletes with git push to {push_url}')
    git('fetch', '--quiet', '--prune', 'origin')
    branches = remote_branches()
    verdicts = classify(branches, fetch_pulls(slug), slug, {default_branch(slug)})

    targets = [n for n, v in verdicts.items() if v[0] == 'delete' or (args.closed and v[0] == 'closed')]
    checkouts = checked_out_upstreams() if targets else {}
    groups = (
        ('delete', 'Merged, at the head their pull request recorded:'),
        ('closed', 'Closed without merging (deleted only with --closed):'),
        ('keep', 'Kept:'),
    )
    for kind, title in groups:
        names = [n for n, v in verdicts.items() if v[0] == kind]
        if names:
            print(f'\n{title}')
            for name in names:
                print(f'  {name:48} {branches[name][:9]}  {verdicts[name][2]}')

                if name in targets:
                    for branch, path in checkouts.get(name, []):
                        print(f'    Warning: {branch} in {path} tracks origin/{name}.')
                        print(
                            '    After deletion, git pull there will fail. Switch to a maintained branch for updates.'
                        )

    print()
    if not targets:
        print('Nothing to delete.')
    elif not args.apply:
        print(f'Dry run: nothing deleted. Add --apply to delete {len(targets)} branch(es).')
    else:
        log = Path(git('rev-parse', '--git-common-dir').strip()).resolve() / 'deleted-branches.log'
        print(f'Deleting {len(targets)} branch(es):')
        done = sum(delete(n, branches[n], verdicts[n][1], log) for n in targets)
        print(f'\nDeleted {done}; restore commands appended to {log}')
        git('fetch', '--quiet', '--prune', 'origin')

    gone = [line for line in git('branch', '-vv').splitlines() if ': gone]' in line]
    if gone:
        print(
            '\nLocal branches whose GitHub branch is gone (preview cleanup with scripts/maintenance/workspace.sh tidy):'
        )
        print('\n'.join(gone))
    return 0


if __name__ == '__main__':
    sys.exit(main())
