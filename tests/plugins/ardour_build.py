#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build Ardour's newest release from source for the headless Ardour test (HOST-25).

  ardour_build.py newest [--github-output FILE]
  ardour_build.py build --prefix DIR [--tag TAG --revision COMMIT] [--jobs N]

Ubuntu, which CI runs on, packages Ardour 9.0, and fixes the test depends
on, such as the VST3 mono layout (Ardour 9.11), arrive only in new
releases. So CI builds Ardour's newest release from its tag in Ardour's
own repository and caches the installed prefix (.github/actions/ardour),
so a job builds only when no cache entry has that release and this script.

A tag is not a release: 9.12 was tagged on 20 December 2026 and withdrawn,
and on 22 December both git.ardour.org and the GitHub mirror still listed
it. The release is the one Ardour's release page announces in its title:
RELEASE_PAGE, the page Ardour's update notice links to (its updates-url
preference, libs/ardour/ardour/rc_configuration_vars.inc.h).

`newest` names that release (version, tag, commit) without cloning it: the
cache key. It fails, saying why, when the page names no release or names
one that has no tag. `build` clones a release tag: the one --tag and
--revision name, which CI takes from `newest` so that the build matches its
cache key, or else the newest. It configures it with the Dummy backend that
Ardour's headless tools need, builds, installs into --prefix and records
there what it built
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
import time
import urllib.request

sys.dont_write_bytecode = True
REPOSITORY = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPOSITORY / 'scripts' / 'release'))
import upstream  # noqa: E402
from helpers import git  # noqa: E402

UPSTREAM = 'https://git.ardour.org/ardour/ardour.git'
RELEASE_PAGE = 'https://ardour.org/whatsnew.html'
# Ardour's release tags are bare versions, among a few old names that are not.
TAGS = {'upstream': UPSTREAM, 'tag_pattern': r'(\d+\.\d+(?:\.\d+)?)'}
CONFIGURE = [
    '--with-backends=dummy,alsa',  # The headless tools run on the Dummy backend.
    '--libjack=weak',
    '--optimize',
    '--no-phone-home',
    '--no-nls',
    '--no-lxvst',
]


def fetch_page(url=RELEASE_PAGE, attempts=3, wait=time.sleep):
    """The page's text, retrying a flaky host twice (after 5 s, then 10 s), as upstream.ls_remote does."""
    for attempt in range(attempts):
        try:
            # The URL is the fixed https page above.
            with urllib.request.urlopen(url, timeout=60) as response:  # noqa: S310
                return response.read().decode('utf-8', 'replace')
        except OSError as failure:
            error = failure
        if attempt + 1 < attempts:
            wait(5 * 2**attempt)
    raise SystemExit(f'could not read {url}, which names the Ardour release to test: {error}')


def released(page):
    """The version the release page announces, from its title "Ardour 9.11 — What's new"."""
    title = re.search(r'<title>\s*Ardour (\d+\.\d+(?:\.\d+)?)\b', page)
    if not title:
        raise SystemExit(f'{RELEASE_PAGE} names no Ardour release in its title; read it and update released()')
    return title[1]


def newest(lister=upstream.ls_remote, fetch=fetch_page):
    """(version, tag, commit) of Ardour's newest release: the one RELEASE_PAGE announces."""
    version = released(fetch())
    tags = upstream.parse_ls_remote(lister(UPSTREAM))
    try:
        found = upstream.newest(TAGS, tags, wanted=version)
    except ValueError as error:
        raise SystemExit(f'{RELEASE_PAGE} announces Ardour {version}, but: {error}') from error
    versions = (upstream.tag_version(TAGS, tag) for tag in tags)
    later = sorted(
        (other for other in versions if other and upstream.version_key(other) > upstream.version_key(version)),
        key=upstream.version_key,
    )
    if later:
        message = f'Not announced as released, so not built: tags {", ".join(later)}'
        print(f'::notice title=Ardour release::{message}' if os.environ.get('GITHUB_ACTIONS') == 'true' else message)
    return found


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
    version = upstream.tag_version(TAGS, tag)
    if version is None:
        raise SystemExit(f'{tag} names no Ardour release')
    prefix = pathlib.Path(prefix).resolve()
    source = pathlib.Path(os.environ.get('RUNNER_TEMP', '/tmp')) / 'ardour-source'
    shutil.rmtree(source, ignore_errors=True)  # This script's own checkout, from an earlier build.
    commit = clone(UPSTREAM, tag, source)
    if commit != revision:
        raise SystemExit(f'Ardour {tag} is at {commit} now, not {revision}: the tag moved; build again')
    waf = [sys.executable, 'waf']
    subprocess.run([*waf, 'configure', f'--prefix={prefix}', *CONFIGURE], cwd=source, check=True)
    subprocess.run([*waf, 'build', f'-j{jobs or os.cpu_count() or 2}'], cwd=source, check=True)
    subprocess.run([*waf, 'install'], cwd=source, check=True)
    packages = runtime_packages(prefix)
    (prefix / 'runtime-packages.txt').write_text(''.join(f'{name}\n' for name in packages), encoding='utf-8')
    record = {'version': version, 'tag': tag, 'revision': revision, 'url': UPSTREAM}
    record['configure'] = CONFIGURE
    (prefix / 'convolver-build.json').write_text(json.dumps(record, indent=2) + '\n', encoding='utf-8')
    print(f'Built Ardour {version} ({revision[:12]}) into {prefix}')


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
