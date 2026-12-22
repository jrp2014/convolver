#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build Ardour's newest release from source for the headless Ardour test (HOST-25).

  ardour_build.py newest [--github-output FILE]
  ardour_build.py build --prefix DIR [--jobs N]

No Linux distribution packages Ardour's newest release (Ubuntu 26.04 has
9.0, Debian and Fedora 9.8 on 22 December 2026), and fixes the test depends
on, such as the VST3 mono layout (Ardour 9.11), arrive only in new releases.
So CI builds the newest release tag of Ardour's repository, as the release
policy's test_sources.ardour names it, once per release, and caches the
installed prefix (.github/actions/ardour).

`newest` names that release (version, tag, commit) without cloning it: the
cache key. `build` clones it, adds what the tag is known to lack (FIXES),
configures it with the Dummy backend that Ardour's headless tools need,
builds, installs into --prefix and records there what it built
(convolver-build.json) and the Ubuntu packages whose libraries the installed
programs load (runtime-packages.txt), which a job that restores the prefix
from its cache installs.

Building needs Ardour's build dependencies (Ubuntu: apt-get build-dep
ardour, with deb-src enabled) and takes about 20 minutes on four cores.
"""

import argparse
import json
import os
import pathlib
import re
import subprocess
import sys

sys.dont_write_bytecode = True
REPOSITORY = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPOSITORY / 'scripts' / 'release'))
import resolve  # noqa: E402
import upstream  # noqa: E402
from helpers import git  # noqa: E402

NAME = 'ardour'
# Files a release tag lacks, taken from the Ardour commit that has them. Each
# applies to its tag only; once a newer release is out, its entry is dead
# and `build` says to delete it.
FIXES = {
    # The 9.12 release commits (17a0b48, 7689071) put back the include of
    # pbd/serializable_list.h in libs/ardour/ardour/types.h but not the
    # header, which master added in 531e02a: the tag does not compile.
    '9.12': [('libs/pbd/pbd/serializable_list.h', '531e02a5e1f8519651730d84114a9a1a29943f6a')],
}
CONFIGURE = [
    '--with-backends=dummy,alsa',  # The headless tools run on the Dummy backend.
    '--libjack=weak',
    '--optimize',
    '--no-phone-home',
    '--no-nls',
    '--no-lxvst',
]


def rule():
    return resolve.load_policy(resolve.POLICY)['test_sources'][NAME]


def newest(lister=upstream.ls_remote):
    """(version, tag, commit) of Ardour's newest release."""
    tags = upstream.parse_ls_remote(lister(rule()['upstream']))
    return upstream.newest(rule(), tags)


def stale_fixes(version, fixes=FIXES):
    """The fixes for releases older than this one, which no build uses again."""
    key = upstream.version_key(version)
    return sorted(tag for tag in fixes if upstream.version_key(tag) < key)


def apply_fixes(source, version, fixes=FIXES):
    """Adds the files the tag lacks from the commits that have them; returns what was added."""
    added = []
    for path, commit in fixes.get(version, []):
        target = pathlib.Path(source) / path
        if target.exists():
            raise SystemExit(f'Ardour {version} already has {path}: delete its entry from FIXES in {__file__}')
        git('fetch', '--quiet', '--depth', '1', 'origin', commit, cwd=source, timeout=600)
        target.write_bytes(git('show', f'{commit}:{path}', cwd=source, timeout=60, binary=True))
        added.append(f'{path} from {commit[:12]}')
    return added


def runtime_packages(prefix, run=subprocess.run):
    """The Ubuntu packages whose libraries the installed programs and libraries load."""
    prefix = pathlib.Path(prefix).resolve()
    built = {path.name for path in prefix.rglob('*')}
    libraries = set()
    for path in sorted(prefix.rglob('*')):
        if path.is_symlink() or not path.is_file() or path.read_bytes()[:4] != b'\x7fELF':
            continue
        output = run(['ldd', str(path)], capture_output=True, text=True, check=False).stdout
        for line in output.splitlines():
            found = re.search(r'=>\s+(/\S+)', line)
            if found and not pathlib.Path(found[1]).resolve().is_relative_to(prefix):
                libraries.add(str(pathlib.Path(found[1]).resolve()))
            elif 'not found' in line:
                name = line.split('=>')[0].strip()
                # Ardour's own libraries are found through the wrapper scripts' LD_LIBRARY_PATH.
                if name not in built:
                    raise SystemExit(f'{path}: needs {name}, which is neither installed nor built')
    if not libraries:
        return []
    output = run(['dpkg', '-S', *sorted(libraries)], capture_output=True, text=True, check=False).stdout
    packages = set()
    for line in output.splitlines():
        # "libfoo1:amd64, libfoo1:i386: /path"; "diversion by ... from: /path" names no package.
        names, separator, _ = line.partition(': /')
        if separator and 'diversion' not in names:
            packages.update(name.strip() for name in names.split(','))
    return sorted(packages)


def build(prefix, jobs=None):
    prefix = pathlib.Path(prefix).resolve()
    destination = pathlib.Path(os.environ.get('RUNNER_TEMP', '/tmp')) / 'ardour-source'
    record = resolve.checkout(resolve.load_policy(resolve.POLICY), destination, [NAME], releases=True)[NAME]
    source, version = destination / NAME, record['version']
    for old in stale_fixes(version):
        message = f'Ardour {old} is no longer the newest release: delete its entry from FIXES in {__file__}'
        print(f'::notice title=Ardour build::{message}' if os.environ.get('GITHUB_ACTIONS') == 'true' else message)
    added = apply_fixes(source, version)
    waf = [sys.executable, 'waf']
    subprocess.run([*waf, 'configure', f'--prefix={prefix}', *CONFIGURE], cwd=source, check=True)
    subprocess.run([*waf, 'build', f'-j{jobs or os.cpu_count() or 2}'], cwd=source, check=True)
    subprocess.run([*waf, 'install'], cwd=source, check=True)
    packages = runtime_packages(prefix)
    (prefix / 'runtime-packages.txt').write_text(''.join(f'{name}\n' for name in packages), encoding='utf-8')
    record = {key: record[key] for key in ('version', 'tag', 'revision', 'url')}
    record.update(added=added, configure=CONFIGURE)
    (prefix / 'convolver-build.json').write_text(json.dumps(record, indent=2) + '\n', encoding='utf-8')
    print(
        f'Built Ardour {version} ({record["revision"][:12]}) into {prefix}'
        + (f', adding {"; ".join(added)}' if added else '')
    )


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    commands = parser.add_subparsers(dest='command', required=True)
    found = commands.add_parser('newest', help="name Ardour's newest release")
    found.add_argument('--github-output', type=pathlib.Path, help='append version=, tag= and revision= here')
    making = commands.add_parser('build', help='build and install it')
    making.add_argument('--prefix', type=pathlib.Path, required=True)
    making.add_argument('--jobs', type=int)
    args = parser.parse_args(argv)
    if args.command == 'newest':
        version, tag, commit = newest()
        print(f'Ardour {version}: tag {tag}, commit {commit}')
        if args.github_output:
            with args.github_output.open('a', encoding='utf-8') as output:
                output.write(f'version={version}\ntag={tag}\nrevision={commit}\n')
    else:
        build(args.prefix, args.jobs)


if __name__ == '__main__':
    main()
