# SPDX-License-Identifier: GPL-2.0-or-later
"""Build an unsigned candidate from an exact source archive, then test its ZIP.

Two phases, run as two workflow steps (REL-1): `--phase build` builds the
dependencies and Convolver from the archive, runs CTest, stages the package
and keeps its debugging symbols; `--phase package` then seals the staged
files, makes and checks the ZIP, and makes the installers. When requested,
a separate job signs these tested files (sign_candidate.py).
"""

import argparse
import json
import platform
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path, PurePosixPath

import resolve
from build_dependencies import add_jobs_option, parallel, windows_platform
from build_dependencies import build as build_dependencies
from contract import load_policy, macos_target, platform_policy, sha256, with_records
from installers import install_probe, moduleinfo_reader
from sources import extract
from symbols import check as check_symbols
from verify_artifact import request_compile_options

# DIAG-51: Convolver Doctor in the packages, and as its own release file.
DOCTOR_FILE = 'bin/convolver-doctor.exe'
DOCTOR_ASSET = 'Convolver-Doctor-{version}-windows-x86-unsigned.exe'


def run(command, **kwargs):
    subprocess.run([str(arg) for arg in command], check=True, **kwargs)


def extract_zip(archive, destination):
    """Unpacks a ZIP's regular files and directories under destination. Member
    names are POSIX paths, so a name starting with / counts as absolute on
    Windows too; links are written as plain files."""
    root = destination.resolve()
    with zipfile.ZipFile(archive) as package:
        for info in package.infolist():
            path = PurePosixPath(info.filename)
            if path.is_absolute() or '..' in path.parts or '\\' in info.filename or ':' in info.filename:
                raise ValueError(f'unsafe ZIP member: {info.filename}')
            target = destination / Path(*path.parts)
            try:
                target.resolve().relative_to(root)
            except ValueError as error:
                raise ValueError(f'unsafe ZIP member outside {destination}: {info.filename}') from error
            if info.is_dir():
                target.mkdir(parents=True, exist_ok=True)
            else:
                target.parent.mkdir(parents=True, exist_ok=True)
                with package.open(info) as source, target.open('wb') as output:
                    shutil.copyfileobj(source, output)
                target.chmod((info.external_attr >> 16) & 0o777 or 0o644)


def keep_symbols(build_dir, stage, symbols, identifier, commit, version, system=None):
    """Copies the packaged binaries' debugging symbols (CONVOLVER_DEBUG_SYMBOLS)
    to `symbols`, which the workflow keeps as its own artifact, never in the
    package. Every packaged binary in `stage` must have symbols that hold
    debugging information and match it (symbols.py)."""
    kept = build_dir / 'symbols'
    identities = check_symbols(kept, stage, system or platform.system())
    shutil.copytree(kept, symbols)
    listing = ''.join(f'  {name}: {identity}\n' for name, identity in sorted(identities.items()))
    (symbols / 'README.txt').write_text(
        f'Debugging symbols for Convolver {version}, {identifier}, built from {commit}.\n'
        'They match only the binaries of the same candidate run, checked when it was built:\n'
        f'{listing}'
        'See docs/develop/releasing.md#debugging-symbols.\n',
        encoding='utf-8',
    )


# What the build phase leaves for the package phase, in the work directory.
BUILT = 'built.json'


def source_policy(bundle, manifest):
    """The release policy the archive carries, with the exact releases it holds (CI-6)."""
    return with_records(load_policy(bundle / 'convolver/packaging/release-policy.json'), manifest['dependencies'])


def checked_manifest(bundle):
    """The source bundle's manifest, once every file matches it."""
    manifest = json.loads((bundle / 'source-manifest.json').read_text(encoding='utf-8'))
    actual = {
        p.relative_to(bundle).as_posix(): sha256(p)
        for p in bundle.rglob('*')
        if p.is_file() and p != bundle / 'source-manifest.json'
    }
    if actual != manifest['files']:
        differ = sorted(
            set(actual) ^ set(manifest['files']) | {n for n in actual if manifest['files'].get(n) != actual[n]}
        )
        raise ValueError(f'source archive inventory/hash mismatch: {", ".join(differ[:10])}')
    return manifest


def configure_command(cmake, source, build_dir, sdk, prefix, deps, policy, candidate):
    """The candidate's CMake configure command (REL-26: tested apart from a build)."""
    formats = candidate['formats']
    configure = [
        cmake,
        '-S',
        source,
        '-B',
        build_dir,
        '-DCMAKE_BUILD_TYPE=Release',
        '-DCONVOLVER_BUILD_VST3=ON',
        '-DCONVOLVER_PACKAGE_PLUGINS=ON',
        '-DCONVOLVER_VST3_SDK=' + str(sdk),
        '-DCMAKE_PREFIX_PATH=' + str(prefix),
        '-DCONVOLVER_DISTRIBUTION_LICENSE_DIR=' + str(deps / 'licenses'),
        '-DCONVOLVER_FFT_BACKEND=' + candidate['backend'],
        # REL-26: VERSION.txt names the release channel.
        '-DCONVOLVER_RELEASE_CHANNEL=' + policy['channel'],
        '-DCONVOLVER_LEGACY_TESTS=OFF',
        '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL',
        '-DCMAKE_OSX_DEPLOYMENT_TARGET=' + macos_target(source),
        # DIAG-1: matching debugging symbols, kept outside the package.
        '-DCONVOLVER_DEBUG_SYMBOLS=ON',
        # Everything comes from the archive; nothing may be downloaded.
        '-DFETCHCONTENT_FULLY_DISCONNECTED=ON',
    ]
    if candidate['backend'] == 'PFFFT' and 'pffft' in policy['dependencies']:
        pffft = deps / 'sources' / policy['dependencies']['pffft']['directory']
        configure.append('-DCONVOLVER_PFFFT_SOURCE_DIR=' + str(pffft))
    if 'au' in formats:
        # The Audio Unit reads filter files with AudioToolbox and uses
        # Accelerate (the defaults), so it links nothing beyond macOS.
        au_sdk = deps / 'sources' / policy['dependencies']['audiounitsdk']['directory']
        configure += ['-DCONVOLVER_BUILD_AU=ON', '-DCONVOLVER_AU_SDK=' + str(au_sdk)]
    if 'lv2' in formats:
        # The lv2 headers from the source archive (LV2-5), not the system's;
        # the LV2 tests' host, lilv, is the build machine's (release.yml).
        lv2_sdk = deps / 'sources' / policy['dependencies']['lv2']['directory']
        configure += ['-DCONVOLVER_BUILD_LV2=ON', '-DCONVOLVER_LV2_SDK=' + str(lv2_sdk)]
    if candidate.get('window_programs'):
        # VST3-13: the VST3 plug-in's window programs, built against the
        # build machine's Qt 6 and GTK 4 (release.yml), which the package
        # does not hold. verify_artifact.py refuses a package without them.
        configure.append('-DCONVOLVER_BUILD_LINUX_WINDOW=ON')
    # Linux keeps CMake's default generator (Unix Makefiles), which someone
    # building the corresponding source gets; macOS uses Ninja, so the
    # candidates cover both (CI-10).
    if platform.system() == 'Windows':
        # REL-28: x64, or Win32 for the 32-bit package.
        configure += ['-A', windows_platform(candidate['architecture'])]
    elif platform.system() == 'Darwin':
        configure += ['-G', 'Ninja']
    return configure


def configured(archive, identifier, work, cmake, jobs=None):
    """Unpacks the archive into the new folder `work`, builds its dependencies
    and configures Convolver as the candidate is configured. Returns the build
    folder, the archive's manifest and its policy (the release qualification
    of responsiveness.py builds from this too, REL-44)."""
    if work.exists():
        raise ValueError('the candidate work directory must be new')
    work.mkdir(parents=True)
    extract(archive, work)
    bundle = work / 'Convolver-source'
    manifest = checked_manifest(bundle)
    if manifest.get('schema') != 2:
        raise ValueError(
            'source manifest schema 2 (resolved dependency records) required; build an older '
            'source archive with the scripts it contains'
        )
    source = bundle / 'convolver'
    # The exact releases the source archive carries (CI-6), not a fresh resolution.
    policy = source_policy(bundle, manifest)
    resolve.report(resolve.markdown(policy['dependencies'], f'Dependencies of the {identifier} candidate'))
    candidate = platform_policy(policy, identifier)
    if platform.system() != candidate['os']:
        raise ValueError('candidate must be built on its target OS')
    deps = work / 'deps'
    # The plug-in formats this platform ships (the policy's "formats"): VST3
    # everywhere, the Audio Unit on macOS (AU-5) and LV2 on Linux (LV2-5).
    formats = candidate['formats']
    sdk, prefix = build_dependencies(
        policy,
        bundle / 'dependencies',
        deps,
        cmake,
        architecture=candidate['architecture'],
        backend=candidate['backend'],
        formats=formats,
        jobs=jobs,
        target=macos_target(source),
    )
    build_dir = work / 'build'
    configure = configure_command(cmake, source, build_dir, sdk, prefix, deps, policy, candidate)
    # REL-29: the compile options verify_artifact.py checks.
    request_compile_options(build_dir)
    run(configure)
    return build_dir, manifest, policy


def build(archive, identifier, work, cmake, jobs=None):
    """The build phase: everything up to the staged package and its symbols."""
    build_dir, manifest, policy = configured(archive, identifier, work, cmake, jobs)
    run([cmake, '--build', build_dir, '--config', 'Release', *parallel(jobs)])
    ctest = str(Path(cmake).with_name('ctest')) if Path(cmake).is_absolute() else 'ctest'
    # The CMake development package is not shipped: its consumers run in the native
    # workflow (docs/develop/ci.md#which-configurations-run-which-tests).
    # The load timings (label timing) judge a quiet machine, not one running
    # the other tests alongside: they run in the VST3 and Audio Unit workflows.
    # The versioning tests build disposable Git repositories, which nothing
    # in the source archive changes: the native jobs and pre-commit run them (CI-86).
    run(
        [
            ctest,
            '--test-dir',
            build_dir,
            '-C',
            'Release',
            '--output-on-failure',
            *parallel(jobs),
            '-LE',
            'consumer|timing|versioning',
        ]
    )
    stage = work / 'stage'
    run([cmake, '--install', build_dir, '--config', 'Release', '--prefix', stage, '--component', 'PluginDistribution'])
    keep_symbols(build_dir, stage, work / 'symbols', identifier, manifest['source_commit'], policy['version'])
    (work / BUILT).write_text(
        json.dumps({'platform': identifier, 'archive_sha256': sha256(archive)}, indent=2) + '\n', encoding='utf-8'
    )


def installer_sources(source, stage, generated, system, architecture='x86_64', reader=None, probe=None):
    """REL-51: the installer's generated sources (installers.prepare()), made
    by the source archive's own installers.py, so the identities, scripts
    and policy they read are the archive's, as every other file of the
    package phase is, not this checkout's."""
    command = [
        sys.executable,
        source / 'scripts/release/installers.py',
        '--stage',
        stage,
        '--output',
        generated,
        '--system',
        system,
        '--architecture',
        architecture,
        '--policy',
        source / 'packaging/release-policy.json',
    ]
    run(command + (['--reader', reader] if reader else []) + (['--probe', probe] if probe else []))


def macos_installer(stage, generated, source, policy, formats, installer):
    """Assemble the product package from exactly the files in the staged ZIP."""
    # Installer receipts are permanent identities (PLUG-4): read them from the registry.
    registry = json.loads((source / 'plugins/identities.json').read_text(encoding='utf-8'))
    identities = registry['macos_installer']
    installer_sources(source, stage, generated, 'Darwin')
    run(
        [
            'pkgbuild',
            '--root',
            generated / 'plugin-payload',
            '--component-plist',
            generated / 'component.plist',
            '--identifier',
            identities['vst3_package_id'],
            '--version',
            policy['version'],
            '--install-location',
            '/Library/Audio/Plug-Ins/VST3',
            generated / 'Convolver-vst3.pkg',
        ]
    )
    if 'au' in formats:
        run(
            [
                'pkgbuild',
                '--root',
                generated / 'au-payload',
                '--component-plist',
                generated / 'au-component.plist',
                '--identifier',
                identities['au_package_id'],
                '--version',
                policy['version'],
                '--install-location',
                '/Library/Audio/Plug-Ins/Components',
                generated / 'Convolver-au.pkg',
            ]
        )
    run(
        [
            'pkgbuild',
            '--root',
            generated / 'tools-payload',
            # REL-32: removes the examples an earlier version put in presets/.
            '--scripts',
            generated / 'tools-scripts',
            '--identifier',
            identities['tools_package_id'],
            '--version',
            policy['version'],
            '--install-location',
            '/Library/Application Support/Convolver',
            generated / 'Convolver-tools.pkg',
        ]
    )
    # REL-46: either plug-in can upgrade independently of the tools.
    run(
        [
            'pkgbuild',
            '--root',
            generated / 'examples-payload',
            '--identifier',
            identities['examples_package_id'],
            '--version',
            policy['version'],
            '--install-location',
            '/Library/Application Support/Convolver',
            generated / 'Convolver-examples.pkg',
        ]
    )
    # REL-30: the choice that moves older copies in the account's own Library
    # is a script without files, run after the plug-ins and tools install.
    run(
        [
            'pkgbuild',
            '--nopayload',
            '--scripts',
            generated / 'tidy-scripts',
            '--identifier',
            registry['macos_installer_scripts']['tidy_package_id'],
            '--version',
            policy['version'],
            generated / 'Convolver-tidy.pkg',
        ]
    )
    distribution = generated / 'Distribution.xml'
    template = (source / 'packaging/macos/Distribution.xml').read_text(encoding='utf-8')
    distribution.write_text(template.replace('@VERSION@', policy['version']), encoding='utf-8')
    run(
        [
            'productbuild',
            '--distribution',
            distribution,
            '--resources',
            source / 'packaging/macos/resources',
            '--package-path',
            generated,
            installer,
        ]
    )


def package(archive, identifier, work, output, nsis=None):
    """The package phase: seal, zip and check what the build phase staged, then
    make the installers and the candidate record."""
    built = work / BUILT
    if not built.is_file():
        raise ValueError(f'{work} holds no finished build phase ({BUILT}); run --phase build first')
    built_for = json.loads(built.read_text(encoding='utf-8'))
    if built_for != {'platform': identifier, 'archive_sha256': sha256(archive)}:
        raise ValueError(f'{work} was built for {built_for}, not {identifier} from this archive')
    stage = work / 'stage'
    artifact_manifest = stage / 'artifact-manifest.json'
    # The scripts and installer sources this phase runs come from a fresh
    # copy of the archive, whose hash the build phase recorded: the build and
    # its tests write into their own copy (Python caches, for one), and ran
    # as the same user.
    unpacked = work / 'package-source'
    if artifact_manifest.exists() or unpacked.exists():
        raise ValueError(f'{work} has already been packaged; build again from a new work directory')
    if output.exists():
        raise ValueError('the candidate output directory must be new')
    output.mkdir(parents=True)
    extract(archive, unpacked)
    bundle = unpacked / 'Convolver-source'
    manifest = checked_manifest(bundle)
    source = bundle / 'convolver'
    policy = source_policy(bundle, manifest)
    candidate = platform_policy(policy, identifier)
    if platform.system() != candidate['os']:
        raise ValueError('candidate must be packaged on its target OS')
    formats = candidate['formats']
    build_dir = work / 'build'
    nsis_version = None
    if nsis:
        # The newest NSIS release, from fetch_nsis.py; the candidate record names it.
        nsis_version = subprocess.check_output([str(nsis), '/VERSION'], text=True).strip()
        if not nsis_version.startswith('v3.'):
            raise ValueError(f'unexpected NSIS version {nsis_version!r}; the installer script needs NSIS 3')
        for notice in ('COPYING', 'COPYING.txt'):
            if (nsis.parent / notice).is_file():
                shutil.copyfile(nsis.parent / notice, stage / 'licenses/NSIS.txt')
                break
        else:
            raise ValueError('NSIS licence notice missing')
    source_archive = output / archive.name
    shutil.copyfile(archive, source_archive)
    run(
        [
            sys.executable,
            source / 'scripts/release/verify_artifact.py',
            '--root',
            stage,
            '--manifest',
            artifact_manifest,
            '--source-archive',
            source_archive,
            '--platform',
            identifier,
            '--build-info',
            build_dir / 'release-build-info-Release.json',
            '--write',
        ]
    )
    filename = candidate['artifact'].format(version=policy['version'])
    zip_path = Path(shutil.make_archive(str(output / filename[:-4]), 'zip', root_dir=stage))
    relocated = work / 'final ZIP ü'
    extract_zip(zip_path, relocated)
    run(
        [
            sys.executable,
            source / 'scripts/release/verify_artifact.py',
            '--root',
            relocated,
            '--manifest',
            relocated / 'artifact-manifest.json',
            '--source-archive',
            source_archive,
        ]
    )
    executable = '.exe' if platform.system() == 'Windows' else ''
    probe_candidates = list(build_dir.glob('plugins/vst3/**/convolver_vst3_package_probe' + executable))
    validator = build_dir / 'bin/Release' / ('validator' + executable)
    if len(probe_candidates) != 1:
        raise ValueError('ambiguous/missing package probe')
    run(
        [
            sys.executable,
            source / 'tests/release/package_smoke.py',
            '--root',
            relocated,
            '--validator',
            validator,
            '--probe',
            probe_candidates[0],
        ]
    )
    installer = None
    if nsis:
        generated = work / 'installer'
        installer_sources(
            source,
            stage,
            generated,
            'Windows',
            candidate['architecture'],
            moduleinfo_reader(build_dir),
            install_probe(build_dir),
        )
        installer = output / filename.replace('.zip', '-unsigned-setup.exe')
        run(
            [
                nsis,
                '/DGENERATED=' + str(generated),
                '/DOUTPUT=' + str(installer),
                source / 'packaging/windows/installer.nsi',
            ]
        )
    elif platform.system() == 'Darwin':
        installer = output / filename.replace('.zip', '-unsigned.pkg')
        macos_installer(stage, work / 'installer', source, policy, formats, installer)
    # DIAG-51: Convolver Doctor also on its own, for a computer where
    # Convolver will not install or load: the 32-bit build, which runs on
    # every Windows computer, copied from the checked final ZIP, so it is
    # the file of that name in the package (promotion_gate.py checks this).
    tools = {}
    if candidate['os'] == 'Windows' and candidate['architecture'] == 'x86':
        doctor = output / DOCTOR_ASSET.format(version=policy['version'])
        shutil.copyfile(relocated / DOCTOR_FILE, doctor)
        tools[doctor] = DOCTOR_FILE
    # Keep manifests outside archives too, for review without executing anything.
    sidecar = output / (identifier + '-artifact-manifest.json')
    shutil.copyfile(artifact_manifest, sidecar)
    assets = [
        {'name': p.name, 'sha256': sha256(p), 'kind': kind}
        for p, kind in [(zip_path, 'binary'), (source_archive, 'source'), (sidecar, 'manifest')]
        + ([(installer, 'installer')] if installer else [])
        + [(tool, 'tool') for tool in tools]
    ]
    sealed = json.loads(artifact_manifest.read_text(encoding='utf-8'))
    record = {
        'id': identifier,
        'artifact': zip_path.name,
        'formats': formats,
        'source_commit': manifest['source_commit'],
        'source': source_archive.name,
        # REL-23: the channel its files were built for; production requires
        # the release's own.
        'channel': sealed['channel'],
        'notices': True,
        'signed': False,
        'notarized': False,
        'evidence': {},
        'automated': 'passed',
        'source_rebuild': 'passed',
        'final_archive': 'passed',
        'installers': [installer.name] if installer else [],
        # Each program attached on its own, and the file in the ZIP it is.
        'tools': {tool.name: packaged for tool, packaged in tools.items()},
        'installer_evidence': {},
        'dependencies': {
            name: {key: dep[key] for key in ('version', 'revision', 'sha256')}
            for name, dep in sealed['dependencies'].items()
        },
    }
    if nsis_version:
        record['installer_compiler'] = {'reported': 'NSIS ' + nsis_version}
        # fetch_nsis.py's record: release, URL and checksum of the archive.
        fetched = nsis.parent.parent / 'nsis.json'
        if fetched.is_file():
            record['installer_compiler'].update(json.loads(fetched.read_text(encoding='utf-8')))
    (output / (identifier + '-candidate.json')).write_text(
        json.dumps(
            {
                'schema': 1,
                'version': policy['version'],
                'source_commit': manifest['source_commit'],
                'assets': assets,
                'platform': record,
            },
            indent=2,
        )
        + '\n',
        encoding='utf-8',
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--phase', choices=('build', 'package'), required=True)
    parser.add_argument('--archive', type=Path, required=True)
    parser.add_argument('--platform', required=True)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--output', type=Path, help='package phase: where the files to publish go')
    parser.add_argument('--cmake', default='cmake', help='build phase: the CMake to use')
    parser.add_argument('--nsis', type=Path, help='package phase on Windows: makensis')
    add_jobs_option(parser)
    args = parser.parse_args()
    if args.phase == 'build':
        if args.output or args.nsis:
            parser.error('--output and --nsis belong to --phase package')
        build(args.archive.resolve(), args.platform, args.work.resolve(), args.cmake, args.jobs)
    else:
        if not args.output:
            parser.error('--phase package needs --output')
        package(
            args.archive.resolve(),
            args.platform,
            args.work.resolve(),
            args.output.resolve(),
            args.nsis.resolve() if args.nsis else None,
        )


if __name__ == '__main__':
    main()
