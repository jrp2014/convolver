# SPDX-License-Identifier: GPL-2.0-or-later
"""Assemble committed Convolver plus the complete source archives of its dependencies.

Each dependency is resolved to its newest release (resolve.py), or taken from
--lock (a lock file or an earlier source manifest) to assemble the same
sources again. source-manifest.json records exactly what went in: version,
tag, commit, URL and checksum of each archive."""

import argparse
import gzip
import json
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import resolve
from contract import load_policy, sha256, with_records
from helpers import GitError, git
from sources import acquire, extract


def assemble(policy_path, cache, output, *, fetch=False, revision='HEAD', lock=None, wanted=None, resolver=None):
    root = policy_path.resolve().parents[1]
    policy = load_policy(policy_path)
    commit = git('rev-parse', revision + '^{commit}', cwd=root).strip()
    committed_policy = json.loads(git('show', commit + ':packaging/release-policy.json', cwd=root, binary=True))
    committed_policy['version'] = git('show', commit + ':VERSION', cwd=root).strip()
    if committed_policy != policy:
        raise ValueError(
            f'the release policy or VERSION differs from source commit {commit}; commit them first, '
            'or name the commit that holds them with --revision'
        )
    if output.exists():
        raise ValueError('source archive output already exists')
    if lock:
        if wanted:
            raise ValueError('--version chooses releases to resolve; with --lock the records decide')
        records = resolve.load_records(lock)
        resolved_at = json.loads(Path(lock).read_text(encoding='utf-8')).get('resolved_at', 'not recorded')
    else:
        if not fetch:
            raise ValueError('resolving the newest releases downloads them; use --fetch, or --lock')
        records = (resolver or resolve.resolve)(policy, cache, wanted=wanted)
        resolved_at = resolve.lock(records)['resolved_at']
    policy = with_records(policy, records)
    with tempfile.TemporaryDirectory(prefix='convolver-source-') as temporary:
        work = Path(temporary)
        source = work / 'Convolver-source'
        source.mkdir()
        snapshot = work / 'snapshot.tar'
        with snapshot.open('wb') as stream:
            # Line endings as .gitattributes sets them, the same on every
            # machine: otherwise the local Git settings decide, and Git for
            # Windows' default makes every text file CRLF.
            subprocess.run(
                [
                    'git',
                    '-C',
                    str(root),
                    '-c',
                    'core.autocrlf=false',
                    '-c',
                    'core.eol=lf',
                    'archive',
                    '--format=tar',
                    commit,
                ],
                stdout=stream,
                check=True,
            )
        extract(snapshot, source / 'convolver')
        (source / 'convolver/SOURCE_COMMIT').write_bytes(commit.encode() + b'\n')
        archives = source / 'dependencies'
        archives.mkdir()
        inventory = policy['dependencies']
        for dependency in inventory.values():
            archive = acquire(dependency, cache, fetch=fetch)
            target = archives / dependency['archive']
            shutil.copyfile(archive, target)
        files = {p.relative_to(source).as_posix(): sha256(p) for p in sorted(source.rglob('*')) if p.is_file()}
        for name, dependency in inventory.items():
            target = archives / dependency['archive']
            if files[target.relative_to(source).as_posix()] != dependency['sha256']:
                raise ValueError(f'{name}: archive changed while being copied')
        manifest = {
            'schema': 2,
            'source_commit': commit,
            'version': policy['version'],
            'resolved_at': resolved_at,
            'dependencies': inventory,
            'files': files,
        }
        (source / 'source-manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
        output.parent.mkdir(parents=True, exist_ok=True)
        if output.exists():
            raise FileExistsError(f'output already exists: {output}')
        tmp = output.parent / f'.{output.name}.tmp-{os.getpid()}'
        try:
            with tmp.open('xb') as raw, gzip.GzipFile(
                fileobj=raw, mode='wb', mtime=0, filename=''
            ) as compressed, tarfile.open(fileobj=compressed, mode='w') as tar:
                for path in sorted(source.rglob('*')):
                    info = tar.gettarinfo(str(path), arcname='Convolver-source/' + path.relative_to(source).as_posix())
                    info.uid = info.gid = info.mtime = 0
                    info.uname = info.gname = ''
                    if path.is_file():
                        with path.open('rb') as stream:
                            tar.addfile(info, stream)
                    else:
                        tar.addfile(info)
            tmp.replace(output)
        except BaseException:
            if tmp.exists():
                tmp.unlink()
            raise
    resolve.report(resolve.markdown(policy['dependencies'], 'Dependencies in the corresponding source'))
    print(json.dumps({'archive': output.name, 'sha256': sha256(output), 'source_commit': commit}))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        '--policy', type=Path, default=Path(__file__).resolve().parents[2] / 'packaging/release-policy.json'
    )
    parser.add_argument('--cache', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--fetch', action='store_true', help='Explicitly allow downloads')
    parser.add_argument('--revision', default='HEAD')
    which = parser.add_mutually_exclusive_group(required=True)
    which.add_argument('--latest', action='store_true', help='Resolve each dependency to its newest release')
    which.add_argument('--lock', type=Path, help='A lock file or source manifest to assemble exactly')
    parser.add_argument(
        '--version',
        action='append',
        metavar='NAME=VERSION',
        help='With --latest: use this release instead of the newest (repeatable)',
    )
    args = parser.parse_args()
    try:
        assemble(
            args.policy,
            args.cache.resolve(),
            args.output.resolve(),
            fetch=args.fetch,
            revision=args.revision,
            lock=args.lock,
            wanted=resolve.parse_wanted(args.version),
        )
    except (ValueError, GitError) as error:
        sys.exit(f'error: {error}')
