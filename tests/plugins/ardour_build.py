#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build Ardour's newest release from source for the headless Ardour test (HOST-25).

  ardour_build.py newest [--github-output FILE]
  ardour_build.py build --prefix DIR [--tag TAG --revision COMMIT] [--jobs N]

No Linux distribution packages Ardour's newest release (Ubuntu 26.04 has
9.0, Debian and Fedora 9.8 on 22 December 2026), and fixes the test depends
on, such as the VST3 mono layout (Ardour 9.11), arrive only in new releases.
So CI builds the newest release tag of Ardour's repository, as the release
policy's test_sources.ardour names it, and caches the installed prefix
(.github/actions/ardour), so a job builds only when no cache entry has
that release and this script.

`newest` names that release (version, tag, commit) without cloning it: the
cache key. `build` clones a release tag: the one --tag and --revision name,
which CI takes from `newest` so that the build matches its cache key, or
else the newest. It adds what the tag is known to lack (FIXES), configures
it with the Dummy backend that Ardour's headless tools need, builds,
installs into --prefix and records there what it built
(convolver-build.json) and the Ubuntu packages whose libraries the
installed programs load (runtime-packages.txt), which a job that restores
the prefix from its cache installs.

Building needs Ardour's build dependencies (Ubuntu: apt-get build-dep
ardour, with deb-src enabled, and libjpeg-dev for Ardour's bundled
toolkit) and dpkg, and takes 20 to 33 minutes on four cores.
"""

import argparse
import json
import os
import pathlib
import re
import shutil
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
    """The Ubuntu packages whose libraries the installed programs and libraries load.

    Every such library must belong to a package: one that dpkg cannot place
    would be missing when a job restores the build, so it stops the build.
    """
    prefix = pathlib.Path(prefix).resolve()
    built = {path.name for path in prefix.rglob('*')}
    libraries = {}  # The path ldd names, and the file it leads to: dpkg may know either (usrmerge).
    for path in sorted(prefix.rglob('*')):
        if path.is_symlink() or not path.is_file() or path.read_bytes()[:4] != b'\x7fELF':
            continue
        output = run(['ldd', str(path)], capture_output=True, text=True, check=False).stdout
        for line in output.splitlines():
            found = re.search(r'=>\s+(/\S+)', line)
            if found and not pathlib.Path(found[1]).resolve().is_relative_to(prefix):
                libraries[found[1]] = {found[1], str(pathlib.Path(found[1]).resolve())}
            elif 'not found' in line:
                name = line.split('=>')[0].strip()
                # Ardour's own libraries are found through the wrapper scripts' LD_LIBRARY_PATH.
                if name not in built:
                    raise SystemExit(f'{path}: needs {name}, which is neither installed nor built')
    if not libraries:
        return []
    paths = sorted(set().union(*libraries.values()))
    # dpkg -S fails when any path is unowned, and still names the rest: each is checked below.
    output = run(['dpkg', '-S', *paths], capture_output=True, text=True, check=False).stdout
    owners = {}
    for line in output.splitlines():
        # "libfoo1:amd64, libfoo1:i386: /path"; "diversion by ... from: /path" names no package.
        names, separator, path = line.partition(': /')
        if separator and 'diversion' not in names:
            owners.setdefault('/' + path, set()).update(name.strip() for name in names.split(','))
    unowned = sorted(name for name, forms in libraries.items() if not any(form in owners for form in forms))
    if unowned:
        raise SystemExit('no Ubuntu package owns ' + ', '.join(unowned) + ', so a restored build could not load it')
    return sorted(set().union(*owners.values()))


def clone(remote, tag, directory):
    """A shallow clone of the tag; returns the commit it checked out."""
    git(
        '-c',
        'advice.detachedHead=false',
        'clone',
        '--quiet',
        '--depth',
        '1',
        '--branch',
        tag,
        remote,
        str(directory),
        timeout=600,
    )
    return git('rev-parse', 'HEAD', cwd=directory, timeout=60).strip()


def build(prefix, tag=None, revision=None, jobs=None):
    """Builds the release `tag` at `revision`, the newest release when neither is given."""
    if (tag is None) != (revision is None):
        raise SystemExit('name both --tag and --revision, or neither for the newest release')
    # The package list is made after the build: check for its tools first.
    missing = [name for name in ('ldd', 'dpkg') if shutil.which(name) is None]
    if missing:
        raise SystemExit(
            f'{" and ".join(missing)} not on PATH: the build records the Ubuntu packages its programs load, '
            'so it runs on Ubuntu or Debian'
        )
    if tag is None:
        _, tag, revision = newest()
    version = upstream.tag_version(rule(), tag)
    if version is None:
        raise SystemExit(f'{tag} names no Ardour release')
    prefix = pathlib.Path(prefix).resolve()
    source = pathlib.Path(os.environ.get('RUNNER_TEMP', '/tmp')) / 'ardour-source'
    shutil.rmtree(source, ignore_errors=True)  # This script's own checkout, from an earlier build.
    commit = clone(rule()['upstream'], tag, source)
    if commit != revision:
        raise SystemExit(f'Ardour {tag} is at {commit} now, not {revision}: the tag moved; build again')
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
    record = {'version': version, 'tag': tag, 'revision': revision, 'url': rule()['upstream']}
    record.update(added=added, configure=CONFIGURE)
    (prefix / 'convolver-build.json').write_text(json.dumps(record, indent=2) + '\n', encoding='utf-8')
    print(f'Built Ardour {version} ({revision[:12]}) into {prefix}' + (f', adding {"; ".join(added)}' if added else ''))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    commands = parser.add_subparsers(dest='command', required=True)
    found = commands.add_parser('newest', help="name Ardour's newest release")
    found.add_argument('--github-output', type=pathlib.Path, help='append version=, tag= and revision= here')
    making = commands.add_parser('build', help='build and install it')
    making.add_argument('--prefix', type=pathlib.Path, required=True)
    making.add_argument('--tag', help='the release tag to build, as `newest` named it (default: the newest)')
    making.add_argument('--revision', help='the commit the tag must be at, as `newest` named it')
    making.add_argument('--jobs', type=int)
    args = parser.parse_args(argv)
    if args.command == 'newest':
        version, tag, commit = newest()
        print(f'Ardour {version}: tag {tag}, commit {commit}')
        if args.github_output:
            with args.github_output.open('a', encoding='utf-8') as output:
                output.write(f'version={version}\ntag={tag}\nrevision={commit}\n')
    else:
        build(args.prefix, args.tag, args.revision, args.jobs)


if __name__ == '__main__':
    main()
