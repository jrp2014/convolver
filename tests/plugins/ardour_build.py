#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build Ardour's newest release from source for the headless Ardour test (HOST-25).

  ardour_build.py newest [--github-output FILE]
  ardour_build.py build --prefix DIR [--tag TAG --revision COMMIT] [--jobs N] [--cache DIR]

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

With --cache, a machine without the Actions cache, such as a cloud session,
reuses a build: `build` first looks in that folder for an archive of the
same release, commit, system, prefix and build script (cache_name) and
unpacks it into --prefix instead of building, which takes seconds; after a
build it adds the archive there. The installed wrapper scripts name the
prefix, so an archive serves only the prefix it was built into.

Building needs Ardour's build dependencies (Ubuntu: apt-get build-dep
ardour, with deb-src enabled, and libjpeg-dev for Ardour's bundled
toolkit) and dpkg, and takes 20 to 33 minutes on four cores.
"""

import argparse
import contextlib
import hashlib
import json
import os
import pathlib
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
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


def _is_within(path, root):
    try:
        path.relative_to(root)
    except ValueError:
        return False
    return True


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
            if found and not _is_within(pathlib.Path(found[1]).resolve(), prefix):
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


def system():
    """The system a build runs on, such as ubuntu-24.04-x86_64: its libraries are what the build links."""
    fields = {}
    with contextlib.suppress(OSError):
        for line in pathlib.Path('/etc/os-release').read_text(encoding='utf-8').splitlines():
            key, separator, value = line.partition('=')
            if separator:
                fields[key] = value.strip().strip('"')
    return f'{fields.get("ID", "unknown")}-{fields.get("VERSION_ID", "unknown")}-{platform.machine()}'


def cache_name(version, revision, prefix):
    """The archive name for a build: the release, its commit, the system, the prefix and this script.

    As CI's cache key, a change to this script makes a new entry; the prefix
    is in the name because the installed wrapper scripts name it.
    """
    script = hashlib.sha256(pathlib.Path(__file__).read_bytes()).hexdigest()[:12]
    place = hashlib.sha256(str(pathlib.Path(prefix).resolve()).encode()).hexdigest()[:8]
    return f'ardour-{version}-{revision[:12]}-{system()}-prefix-{place}-script-{script}.tar.gz'


def restore(archive, prefix, run=None):
    """Unpacks a cached build into `prefix`, replacing what is there, and names the packages it still needs."""
    prefix = pathlib.Path(prefix).resolve()
    prefix.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=prefix.parent) as folder:
        with tarfile.open(archive) as bundle:
            if hasattr(tarfile, 'tar_filter'):
                bundle.extractall(folder, filter='tar')
            else:
                bundle.extractall(folder)  # noqa: S202
        shutil.rmtree(prefix, ignore_errors=True)
        (pathlib.Path(folder) / 'prefix').rename(prefix)
    packages = (prefix / 'runtime-packages.txt').read_text(encoding='utf-8').split()
    print(f'Restored {prefix} from {archive}')
    # dpkg-query names each installed package's state, and fails on any it does not know.
    # Given no package it would list every installed one, so an empty list asks nothing.
    states = (
        (run or subprocess.run)(
            ['dpkg-query', '-W', '-f=${binary:Package} ${db:Status-Status}\n', *packages],
            capture_output=True,
            text=True,
            check=False,
        ).stdout
        if packages
        else ''
    )
    installed = {line.split()[0] for line in states.splitlines() if line.endswith(' installed')}
    # dpkg-query names a package of the machine's own architecture without its ":amd64".
    missing = [name for name in packages if name not in installed and name.split(':')[0] not in installed]
    if missing:
        print('Its programs load Ubuntu packages that are not installed; install them first:')
        print('sudo apt-get install --no-install-recommends ' + ' '.join(missing))
    else:
        print('Every Ubuntu package its programs load is installed.')


def keep(prefix, archive):
    """Adds a build to the cache folder, whole or not at all, as a concurrent reader may look."""
    archive = pathlib.Path(archive)
    archive.parent.mkdir(parents=True, exist_ok=True)
    # A name of its own: containers sharing one cache folder can have the same process IDs.
    handle, name = tempfile.mkstemp(prefix=f'.{archive.name}.', suffix='.partial', dir=archive.parent)
    os.close(handle)
    partial = pathlib.Path(name)
    try:
        with tarfile.open(partial, 'w:gz', compresslevel=6) as bundle:
            bundle.add(prefix, arcname='prefix')
        partial.chmod(0o644)  # mkstemp makes it readable by its owner only.
        partial.replace(archive)
    finally:
        partial.unlink(missing_ok=True)
    print(f'Kept the build as {archive} ({archive.stat().st_size // 2**20} MiB)')


def build(prefix, tag=None, revision=None, jobs=None, cache=None):
    """Builds the release `tag` at `revision`, the newest release when neither is given.

    With `cache`, a folder, unpacks an archive of the same build from there
    instead when it has one, and adds the archive after a build.
    """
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
    archive = pathlib.Path(cache).resolve() / cache_name(version, revision, prefix) if cache else None
    if archive and archive.is_file():
        restore(archive, prefix)
        return
    with tempfile.TemporaryDirectory(prefix='ardour-source-', dir=os.environ.get('RUNNER_TEMP')) as checkout:
        source = pathlib.Path(checkout) / 'ardour'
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
    if archive:
        keep(prefix, archive)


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
    making.add_argument(
        '--cache', type=pathlib.Path, help='reuse a build archived in this folder, and archive a new build there'
    )
    args = parser.parse_args(argv)
    if args.command == 'newest':
        version, tag, commit = newest()
        print(f'Ardour {version}: tag {tag}, commit {commit}')
        if args.github_output:
            with args.github_output.open('a', encoding='utf-8') as output:
                output.write(f'version={version}\ntag={tag}\nrevision={commit}\n')
    else:
        build(args.prefix, args.tag, args.revision, args.jobs, args.cache)


if __name__ == '__main__':
    main()
