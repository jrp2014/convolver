# SPDX-License-Identifier: GPL-2.0-or-later
"""Build static baseline libraries and materialize the SDK from resolved sources, explicitly.

The policy passed in carries resolved records (contract.with_records): the
exact releases resolve.py chose, or a source manifest recorded."""

import argparse
import json
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path

import resolve
from contract import PLUGIN_FORMATS, load_policy, macos_target, used_dependencies, with_records
from sources import unpack_dependencies


def parallel(jobs=None):
    """The `--parallel` arguments of a build or test run: `jobs` at once, or
    by default every CPU the machine has (CI-14). The release scripts' `--jobs`
    sets a lower limit for a machine with less memory (CI-16)."""
    return ['--parallel', str(jobs or os.cpu_count() or 2)]


def jobs_argument(text):
    """argparse type of `--jobs`: a whole number, 1 or more."""
    try:
        value = int(text)
    except ValueError:
        value = 0
    if value < 1:
        raise argparse.ArgumentTypeError(f'must be a whole number, 1 or more, not {text!r}')
    return value


def add_jobs_option(parser):
    parser.add_argument(
        '--jobs',
        type=jobs_argument,
        metavar='N',
        help='Build and test with at most N jobs at once (default: every CPU)',
    )


# REL-28: the Visual Studio generator platform (-A) for each Windows architecture.
WINDOWS_PLATFORMS = {'x86_64': 'x64', 'x86': 'Win32'}


def windows_platform(architecture):
    """The -A value for a Windows package of this architecture."""
    try:
        return WINDOWS_PLATFORMS[architecture]
    except KeyError:
        raise ValueError(f'no Windows build for architecture {architecture!r}') from None


def build(
    policy,
    cache,
    work,
    cmake='cmake',
    *,
    fetch=False,
    architecture=None,
    backend='FFTW',
    formats=('vst3',),
    jobs=None,
    target=None,
):
    """Only the dependencies of the given plug-in formats are unpacked and their
    notices shipped; FFTW only when the FFT backend is FFTW. `jobs` limits the
    parallel build (default: every CPU). `target` is the oldest macOS to build
    for, macos_target() of the source they are for (default: this checkout)."""
    work = work.resolve()
    source = work / 'sources'
    source.mkdir(parents=True, exist_ok=True)
    used = used_dependencies(policy, formats, backend)
    unpack_dependencies(policy, cache.resolve(), source, fetch=fetch, names=used)
    prefix = work / 'prefix'
    common = [
        '-DCMAKE_BUILD_TYPE=Release',
        '-DBUILD_SHARED_LIBS=OFF',
        '-DCMAKE_POSITION_INDEPENDENT_CODE=ON',
        '-DCMAKE_INSTALL_LIBDIR=lib',
        '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL',
        '-DCMAKE_POLICY_VERSION_MINIMUM=3.5',
        '-DCMAKE_INSTALL_PREFIX=' + str(prefix),
    ]
    generator = []
    if platform.system() == 'Darwin':
        common += ['-DCMAKE_OSX_DEPLOYMENT_TARGET=' + (target or macos_target())]
        if architecture:
            common += ['-DCMAKE_OSX_ARCHITECTURES=' + architecture]
    elif platform.system() == 'Windows' and architecture:
        # REL-28: the Visual Studio generator's platform; 32-bit packages
        # link 32-bit libraries.
        generator = ['-A', windows_platform(architecture)]
    libraries = (
        (
            'fftw',
            [
                '-DENABLE_FLOAT=ON',
                '-DBUILD_TESTS=OFF',
                '-DENABLE_SSE=OFF',
                '-DENABLE_SSE2=OFF',
                '-DENABLE_AVX=OFF',
                '-DENABLE_AVX2=OFF',
                '-DENABLE_OPENMP=OFF',
                '-DENABLE_THREADS=OFF',
            ],
        ),
        (
            'libsndfile',
            [
                '-DBUILD_TESTING=OFF',
                '-DBUILD_PROGRAMS=OFF',
                '-DBUILD_EXAMPLES=OFF',
                '-DENABLE_EXTERNAL_LIBS=OFF',
                '-DENABLE_MPEG=OFF',
                '-DENABLE_CPACK=OFF',
            ],
        ),
    )
    for name, options in libraries:
        if name not in used:
            continue
        output = work / ('build-' + name)
        subprocess.run([cmake, '-S', str(source / name), '-B', str(output), *generator, *common, *options], check=True)
        subprocess.run([cmake, '--build', str(output), '--config', 'Release', *parallel(jobs)], check=True)
        subprocess.run([cmake, '--install', str(output), '--config', 'Release'], check=True)
    inventory = {
        name: {
            key: value
            for key, value in dep.items()
            if key in ('version', 'tag', 'revision', 'url', 'sha256', 'license')
        }
        for name, dep in policy['dependencies'].items()
        if name in used
    }
    licenses = work / 'licenses'
    licenses.mkdir(exist_ok=True)
    for name, dep in policy['dependencies'].items():
        if name not in used:
            continue
        dep_root = source / dep['directory']
        notice = dep_root / dep.get('notice', 'LICENSE.txt' if name.startswith('vst3') else 'COPYING')
        # CMake installs the compiled float sources' combined PFFFT.txt.
        if name != 'pffft':
            shutil.copyfile(notice, licenses / (name + '.txt'))
        # Preserve additional upstream notices alongside the main licence.
        for path in dep_root.rglob('*'):
            if path.is_file() and path.name.lower().startswith(('copying', 'license', 'copyright', 'authors')):
                target = licenses / 'upstream' / name / path.relative_to(dep_root)
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(path, target)
    (licenses / 'DEPENDENCIES.json').write_text(json.dumps(inventory, indent=2) + '\n', encoding='utf-8')
    (work / 'dependency-inventory.json').write_text(json.dumps(inventory, indent=2) + '\n', encoding='utf-8')
    return source / 'vst3sdk', prefix


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        '--policy', type=Path, default=Path(__file__).resolve().parents[2] / 'packaging/release-policy.json'
    )
    parser.add_argument('--cache', type=Path, required=True)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--fetch', action='store_true', help='Explicitly allow downloads of missing archives')
    which = parser.add_mutually_exclusive_group(required=True)
    which.add_argument('--latest', action='store_true', help='Resolve each to its newest release (needs --fetch)')
    which.add_argument('--lock', type=Path, help='A lock file or source manifest to rebuild exactly')
    parser.add_argument('--cmake', default='cmake')
    parser.add_argument('--architecture', choices=['arm64', 'x86_64', 'x86'])
    parser.add_argument(
        '--backend',
        choices=['AUTO', 'FFTW', 'ACCELERATE', 'PFFFT', 'OOURA'],
        default='AUTO',
        help='CONVOLVER_FFT_BACKEND of the build that follows; FFTW is built only for FFTW',
    )
    parser.add_argument(
        '--formats',
        nargs='+',
        choices=sorted(PLUGIN_FORMATS),
        default=['vst3'],
        help='Plug-in formats of the build that follows; only their SDKs are unpacked',
    )
    add_jobs_option(parser)
    args = parser.parse_args()
    policy = load_policy(args.policy)
    if args.latest:
        if not args.fetch:
            parser.error('--latest downloads the archives; add --fetch')
        try:
            # Only what this build uses, so an unused host cannot fail it.
            records = resolve.resolve(
                policy, args.cache.resolve(), used_dependencies(policy, args.formats, args.backend)
            )
        except resolve.ResolveError as error:
            sys.exit(f'error: {error}')
    else:
        records = resolve.load_records(args.lock)
    resolve.report(resolve.markdown(records))
    resolve.warn_prereleases(records)
    used = used_dependencies(policy, args.formats, args.backend)
    policy = dict(policy, dependencies={name: rule for name, rule in policy['dependencies'].items() if name in used})
    build(
        with_records(policy, records),
        args.cache,
        args.work,
        args.cmake,
        fetch=args.fetch,
        architecture=args.architecture,
        backend=args.backend,
        formats=args.formats,
        jobs=args.jobs,
    )
