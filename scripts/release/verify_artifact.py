# SPDX-License-Identifier: GPL-2.0-or-later
"""Inspect native binaries and seal/verify a staged release file inventory."""

import argparse
import json
import platform
import re
import subprocess
import tarfile
from pathlib import Path

from contract import load_policy, platform_policy, sha256, used_dependencies, version_lines, with_records

# REL-29: what a release must not ask of every processor. Any processor
# target (-march, -mcpu), an instruction set beyond the x86-64 baseline
# (AVX in any width, FMA, and the x86-64-v2 to v4 and other extensions
# newer processors add, as -m flags or clang's -target-feature) and MSVC's
# /arch:AVX* (or -arch:AVX*), however the name goes on (-mavx10.2-512). A
# token starts the flags or follows a space or the colon of clang-cl's
# /clang: prefix or of SHELL:.
NONPORTABLE_FLAG = re.compile(
    r'(?:^|(?<=[\s:]))(?:-march=|-mcpu=|[-/]arch:AVX|-target-feature'
    r'|-m(?:avx[\w.-]*|fma4?|f16c|bmi2?|lzcnt|movbe|popcnt|sse3|ssse3|sse4[\w.-]*|amx[\w-]*|xop'
    r'|cx16|sahf|adx|rdrnd|rdseed|xsave\w*|sha|sha512|aes|pclmul|vaes|vpclmulqdq|gfni)(?![\w.-]))',
    re.IGNORECASE,
)
# The AVX2 kernels' one file, compiled for AVX2 and FMA alone and chosen at
# run time (portable/kernels.cpp, PERF-4), and the only options it may add.
DISPATCHED_KERNELS = 'convolver_core portable/kernels_avx2.cpp'
# A token may also be a SHELL: group's part.
DISPATCHED_FLAG = re.compile(r'(?:^|(?<=[\s:]))(?:-mavx2|-mfma|/arch:AVX2|/clang:-mfma)(?=\s|$)')


def recorded_compile_options(folder, configuration):
    """The compile options the build recorded for one configuration (REL-29).

    cmake/ConvolverCompileOptions.cmake writes, for every target in the
    package, one file a language under <folder>/<configuration>-<language>/,
    each line a scope and its options as the compiler gets them, a tab
    between. A scope's options in every language are kept together.
    """
    found = {}
    for path in sorted(Path(folder).glob(f'{configuration}-*/*.txt')):
        for line in path.read_text(encoding='utf-8').splitlines():
            scope, _, options = line.partition('\t')
            options = ' '.join(options.split())
            known = found.setdefault(scope, [])
            if options and options not in known:
                known.append(options)
    if not found:
        raise ValueError(f'no {configuration} compile options recorded in {folder}')
    return {scope: ' '.join(options) for scope, options in found.items()}


def check_build_flags(build):
    """Refuse a candidate built for one machine's processor or not as Release.

    The C flags count too: the PFFFT backend's FFT is C (FFT-2). So do the
    compile options of every target in the package and of each of their
    sources (REL-29), as the build resolved them for this configuration:
    only the AVX2 kernels' file may add AVX2 and FMA, and nothing more.
    """
    flags = f'{build["flags"]} {build.get("c_flags", "")}'
    if build['configuration'] != 'Release' or NONPORTABLE_FLAG.search(flags):
        raise ValueError('nonportable release build flags or configuration')
    refused = [
        f'{scope}: {options}'
        for scope, options in build['compile_options'].items()
        if NONPORTABLE_FLAG.search(DISPATCHED_FLAG.sub(' ', options) if scope == DISPATCHED_KERNELS else options)
    ]
    if refused:
        raise ValueError('nonportable compile options on ' + '; on '.join(refused))


def check_dependencies(system, dependencies, policy):
    allowed = {name.lower() for name in policy['system_libraries'].get(system, [])}
    for dependency in dependencies:
        if system == 'Darwin':
            accepted = dependency.startswith(('/usr/lib/', '/System/Library/Frameworks/'))
        elif system == 'Windows':
            accepted = dependency.lower() in allowed or bool(
                re.fullmatch(r'api-ms-win-[a-z0-9-]+\.dll', dependency.lower())
            )
        else:
            accepted = dependency.lower() in allowed
        if not accepted:
            raise ValueError(f'forbidden or unresolved runtime dependency: {dependency}')


def check_symbol_versions(text, maximum, prefix='GLIBC'):
    """Return the binary's `prefix`_N.N versions, refusing any above `maximum`.

    `prefix` is GLIBC for the C library and GLIBCXX or CXXABI for libstdc++,
    whose versions the C++ runtime on the oldest supported system must have.
    """
    versions = re.findall(rf'\b{prefix}_(\d+(?:\.\d+)+)', text)
    for version in versions:
        if tuple(map(int, version.split('.'))) > tuple(map(int, maximum.split('.'))):
            raise ValueError(f'{prefix}_{version} exceeds candidate baseline {prefix}_{maximum}')
    return sorted(set(versions))


def inventory(root):
    files = {}
    for path in sorted(root.rglob('*')):
        if path.is_symlink():
            raise ValueError('symlinks are not permitted in the sealed distribution')
        if path.is_file() and path != root / 'artifact-manifest.json':
            files[path.relative_to(root).as_posix()] = sha256(path)
    return files


def verify_files(root, expected):
    actual = inventory(root)
    if actual.keys() != expected.keys():
        raise ValueError('file inventory differs from manifest')
    for name, checksum in expected.items():
        if actual[name] != checksum:
            raise ValueError(f'file hash mismatch: {name}')


def source_manifest(archive):
    if not archive.is_file():
        raise ValueError('matching corresponding-source archive is required')
    with tarfile.open(archive) as tar:
        member = tar.getmember('Convolver-source/source-manifest.json')
        with tar.extractfile(member) as stream:
            source = json.load(stream)
    if not re.fullmatch(r'[0-9a-f]{40}', source.get('source_commit', '')):
        raise ValueError('invalid source archive commit')
    return source


def source_record(archive):
    source = source_manifest(archive)
    return {
        'name': archive.name,
        'sha256': sha256(archive),
        'source_commit': source['source_commit'],
        'version': source['version'],
    }


def used_records(policy, archive, candidate):
    """The exact dependency releases (CI-6) this build used, from the source archive."""
    resolved = with_records(policy, source_manifest(archive)['dependencies'])
    used = used_dependencies(resolved, candidate['formats'], candidate['backend'])
    return {name: dep for name, dep in resolved['dependencies'].items() if name in used}


def check_pffft_build(root, dependencies, build):
    """Check the compiled PFFFT release and the installed copy of its notice."""
    if 'pffft' in dependencies:
        record = dependencies['pffft']
        if build.get('pffft_revision') != record['revision'] or build.get('pffft_version') != record['version']:
            raise ValueError('compiled PFFFT does not match the corresponding source archive')
        notice = root / 'licenses/PFFFT.txt'
        if not notice.is_file() or sha256(notice) != build.get('pffft_notice_sha256'):
            raise ValueError('packaged PFFFT notice differs from the build')


def output(command):
    return subprocess.check_output(command, text=True, errors='replace')


def inspect_binary(path, candidate, policy):
    system = candidate['os']
    arch = candidate['architecture']
    record = {}
    if system == 'Darwin':
        slices = output(['lipo', '-archs', str(path)]).strip().split()
        if slices != [arch]:
            raise ValueError(f'incorrect architecture slices in {path.name}: {slices}')
        libraries = [
            line.strip().split(' (', 1)[0]
            for line in output(['otool', '-L', str(path)]).splitlines()[1:]
            if line.strip()
        ]
        loads = output(['otool', '-l', str(path)])
        rpaths = re.findall(r'cmd LC_RPATH\s+cmdsize \d+\s+path (.+?) \(offset', loads)
        if rpaths:
            raise ValueError(f'unexpected runtime search paths in {path.name}: {rpaths}')
        minimum = re.findall(r'\bminos (\S+)', loads) or re.findall(r'\bversion (\d+\.\d+)', loads)
        if not minimum or any(tuple(map(int, v.split('.'))) > (14, 0, 0) for v in minimum):
            raise ValueError('macOS binary exceeds the proposed 14.0 deployment target')
        record['minimum_os'] = minimum
    elif system == 'Linux':
        headers = output(['readelf', '-h', str(path)])
        if arch != 'x86_64' or 'Advanced Micro Devices X86-64' not in headers:
            raise ValueError(f'incorrect ELF architecture: {path.name}')
        dynamic = output(['readelf', '-d', str(path)])
        libraries = re.findall(r'\(NEEDED\).*?\[(.*?)\]', dynamic)
        if re.search(r'\((RPATH|RUNPATH)\)', dynamic):
            raise ValueError(f'unexpected runtime search path: {path.name}')
        versions = output(['readelf', '--version-info', str(path)])
        record['glibc_versions'] = check_symbol_versions(versions, candidate['max_glibc'])
        record['glibcxx_versions'] = check_symbol_versions(versions, candidate['max_glibcxx'], 'GLIBCXX')
        record['cxxabi_versions'] = check_symbol_versions(versions, candidate['max_cxxabi'], 'CXXABI')
    elif system == 'Windows':
        headers = output(['dumpbin', '/headers', str(path)])
        # REL-28: 64-bit packages hold x64 (8664) code and 32-bit ones x86 (14C).
        machine = {'x86_64': r'8664 machine', 'x86': r'14C machine \(x86\)'}.get(arch)
        if not machine or not re.search(machine, headers, re.IGNORECASE):
            raise ValueError(f'incorrect PE architecture: {path.name}')
        libraries = re.findall(
            r'^\s+([\w.\-]+\.dll)\s*$', output(['dumpbin', '/dependents', str(path)]), re.MULTILINE | re.IGNORECASE
        )
    else:
        raise ValueError('unsupported binary platform')
    check_dependencies(system, libraries, policy)
    record.update(architecture=arch, dependencies=libraries)
    return record


def inspect(root, candidate, policy):
    if platform.system() != candidate['os']:
        raise ValueError('binary inspection must run on the target OS')
    records = {}
    magics = (b'\x7fELF', b'\xcf\xfa\xed\xfe', b'\xfe\xed\xfa\xcf', b'\xca\xfe\xba\xbe')
    for path in sorted(root.rglob('*')):
        if not path.is_file():
            continue
        with path.open('rb') as stream:
            magic = stream.read(4)
        if magic in magics or magic[:2] == b'MZ':
            records[path.relative_to(root).as_posix()] = inspect_binary(path, candidate, policy)
    if not any(name.startswith('VST3/Convolver.vst3/') for name in records):
        raise ValueError('missing native plug-in binary')
    # AU-5: the Audio Unit is in macOS packages, and only there.
    component = 'Components/Convolver.component/Contents/MacOS/Convolver'
    if 'au' in candidate['formats'] and component not in records:
        raise ValueError('missing Audio Unit binary: ' + component)
    if 'au' not in candidate['formats'] and (root / 'Components').exists():
        raise ValueError('an Audio Unit in a package whose platform does not ship one')
    # LV2-5: the LV2 bundle is in the packages whose platform ships it, and only there.
    lv2 = [name for name in records if name.startswith('LV2/convolver.lv2/')]
    if 'lv2' in candidate['formats'] and len(lv2) != 1:
        raise ValueError(f'expected one LV2 plug-in library in LV2/convolver.lv2/, found {lv2}')
    if 'lv2' not in candidate['formats'] and (root / 'LV2').exists():
        raise ValueError('an LV2 bundle in a package whose platform does not ship one')
    for tool in ('bin/convolver', 'bin/convolver-preset', 'bin/convolver-equalizer-apo'):
        if tool not in records and tool + '.exe' not in records:
            raise ValueError('missing tool binary: ' + tool)
    return records


def check_version_text(root, version, channel):
    """REL-26: VERSION.txt is exactly what its version and channel give."""
    lines = (root / 'VERSION.txt').read_text(encoding='utf-8').splitlines()
    expected = version_lines(version, channel)
    if lines[:1] != expected[:1]:
        raise ValueError(f'VERSION.txt does not start with "{expected[0]}"')
    if lines != expected:
        raise ValueError(f'VERSION.txt does not suit the release channel {channel!r}: {lines[1:]!r}')


def verify(root, manifest, policy, source_archive):
    candidate = platform_policy(policy, manifest['platform'])
    if (
        manifest.get('schema') != 1
        or manifest['version'] != policy['version']
        or manifest['backend'] != candidate['backend']
        or manifest.get('formats') != candidate['formats']
    ):
        raise ValueError('artifact policy mismatch')
    # REL-26: the package was sealed for the policy's channel, so its
    # VERSION.txt, checked below against the manifest, says what this policy
    # releases.
    if manifest.get('channel') != policy['channel']:
        raise ValueError(
            f'the package was sealed for the release channel {manifest.get("channel")!r}, '
            f"not the policy's {policy['channel']!r}"
        )
    if source_record(source_archive) != manifest['source']:
        raise ValueError('source archive differs from artifact manifest')
    if manifest['source']['source_commit'] != manifest['source_commit']:
        raise ValueError('source commit mismatch')
    dependencies = used_records(policy, source_archive, candidate)
    if manifest['dependencies'] != dependencies:
        raise ValueError('artifact dependencies differ from the corresponding source archive')
    check_pffft_build(root, dependencies, manifest['build'])
    verify_files(root, manifest['files'])
    check_version_text(root, manifest['version'], manifest['channel'])
    if inspect(root, candidate, policy) != manifest['binaries']:
        raise ValueError('runtime binary inventory mismatch')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, required=True)
    parser.add_argument('--manifest', type=Path, required=True)
    parser.add_argument(
        '--policy', type=Path, default=Path(__file__).resolve().parents[2] / 'packaging/release-policy.json'
    )
    parser.add_argument('--source-archive', type=Path, required=True)
    parser.add_argument('--write', action='store_true', help='Inspect stage and create the artifact manifest')
    parser.add_argument('--platform')
    parser.add_argument('--build-info', type=Path)
    args = parser.parse_args()
    policy = load_policy(args.policy)
    root = args.root.resolve()
    if args.write:
        if not args.platform or not args.build_info:
            parser.error('--write requires --platform and --build-info')
        if args.manifest.exists():
            raise ValueError('manifest already exists; sealing never overwrites')
        candidate = platform_policy(policy, args.platform)
        build = json.loads(args.build_info.read_text())
        source = source_record(args.source_archive)
        if build.get('source_dirty', True):
            raise ValueError('cannot seal a build from a dirty source tree')
        if (
            build['version'] != policy['version']
            or build['backend'] != candidate['backend']
            or build['source_commit'] != source['source_commit']
        ):
            raise ValueError('actual build, source archive and policy disagree')
        build['compile_options'] = recorded_compile_options(
            args.build_info.parent / 'release-compile-options', build['configuration']
        )
        check_build_flags(build)
        # FFT-2: the PFFFT backend compiles Ooura in too, for short transforms.
        notices = {
            'FFTW': ('licenses/fftw.txt',),
            'PFFFT': ('licenses/PFFFT.txt', 'licenses/Ooura.txt'),
            'OOURA': ('licenses/Ooura.txt',),
        }.get(candidate['backend'], ())
        # The Audio Unit (AU-5): its bundle, its own notices inside it (it is
        # GPL-3.0-or-later with AudioUnitSDK's Apache-2.0 licence), and the
        # same notices beside the other licences.
        component = 'Components/Convolver.component/Contents/'
        if 'au' in candidate['formats']:
            notices += (
                'licenses/audiounitsdk.txt',
                'licenses/Convolver-AU.txt',
                'licenses/GPL-3.0.txt',
                component + 'Info.plist',
                component + 'Resources/licenses/NOTICE.txt',
                component + 'Resources/licenses/GPL-3.0.txt',
                component + 'Resources/licenses/AudioUnitSDK-LICENSE.txt',
                component + '_CodeSignature/CodeResources',
            )
        if 'lv2' in candidate['formats']:
            # LV2-5: the lv2 headers' ISC notice, and the bundle's Turtle files.
            notices += (
                'licenses/lv2.txt',
                'LV2/convolver.lv2/manifest.ttl',
                'LV2/convolver.lv2/convolver.ttl',
            )
        for required in (
            'licenses/Convolver.txt',
            'licenses/DEPENDENCIES.json',
            'licenses/libsndfile.txt',
            *notices,
            'licenses/vst3sdk.txt',
            'docs/use/README.md',
            'docs/use/first-sound-in-a-host.md',
            'docs/use/presets.md',
            'docs/use/equalizer-apo.md',
            'presets/examples.json',
            'examples/first-use/stereo/first-use-stereo.vstpreset',
            'examples/first-use/stereo/input.wav',
            'examples/first-use/stereo/expected.wav',
            'examples/first-use/crossover/first-use-crossover.vstpreset',
            'examples/first-use/crossover/input.wav',
            'examples/first-use/crossover/expected.wav',
            'VST3/Convolver.vst3/Contents/Resources/moduleinfo.json',
            # PLUG-5: the plug-in's credits and the guides' VST Compatible logo.
            'VST3/Convolver.vst3/Contents/Resources/NOTICE.txt',
            'docs/use/images/VST_Compatible_Logo_Steinberg.png',
            'VERSION.txt',
        ):
            if not (root / required).is_file():
                raise ValueError(f'missing release content: {required}')
        check_version_text(root, policy['version'], policy['channel'])
        dependencies = used_records(policy, args.source_archive, candidate)
        check_pffft_build(root, dependencies, build)
        manifest = {
            'schema': 1,
            'version': policy['version'],
            'platform': args.platform,
            'source_commit': build['source_commit'],
            'backend': candidate['backend'],
            # REL-21: the release policy's channel, not a fixed preview one.
            'channel': policy['channel'],
            'formats': candidate['formats'],
            'source': source,
            'build': build,
            'build_os': platform.platform(),
            'dependencies': dependencies,
            'binaries': inspect(root, candidate, policy),
            'files': inventory(root),
        }
        args.manifest.write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    else:
        manifest = json.loads(args.manifest.read_text(encoding='utf-8'))
    verify(root, manifest, policy, args.source_archive)
    print('Artifact inventory, source identity, architecture and runtime dependencies verified')


if __name__ == '__main__':
    main()
