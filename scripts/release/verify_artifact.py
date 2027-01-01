# SPDX-License-Identifier: GPL-2.0-or-later
"""Inspect native binaries and seal/verify a staged release file inventory."""

import argparse
import json
import os
import platform
import re
import subprocess
import tarfile
from pathlib import Path

from contract import (
    libsndfile_licence_problems,
    load_policy,
    macos_target,
    platform_policy,
    sha256,
    used_dependencies,
    version_lines,
    with_records,
)

# REL-29: what a release must not ask of every processor. Any processor
# target (-march, -mcpu, clang's -target-cpu, Apple's x86_64h), an
# instruction set beyond the x86-64 baseline (AVX in any width, FMA, and the
# x86-64-v2 to v4 and other extensions newer processors add, as -m flags or
# clang's -target-feature) and MSVC's /arch:AVX* (or -arch:AVX*), however
# the name goes on (-mavx10.2-512). A token starts the flags or follows a
# space, a quote or the colon of clang-cl's /clang: prefix.
NONPORTABLE_FLAG = re.compile(
    r'(?:^|(?<=[\s:"\']))(?:-march=|-mcpu=|[-/]arch:AVX|-target-feature|-target-cpu'
    r'|-m(?:avx[\w.-]*|fma4?|f16c|bmi2?|lzcnt|movbe|popcnt|abm|tbm|sse3|ssse3|sse4[\w.-]*|amx[\w-]*|xop'
    r'|apx[\w=,-]*|evex512|crc32|pku|prfchw'
    r'|cx16|sahf|adx|rdrnd|rdseed|xsave\w*|sha|sha512|aes|pclmul|vaes|vpclmulqdq|gfni)(?![\w.-]))'
    r'|\bx86_64h\b',
    re.IGNORECASE,
)
# The AVX2 kernels' one file, compiled for AVX2 and FMA alone and chosen at
# run time (portable/kernels.cpp, PERF-4), and the only options it may add.
DISPATCHED_KERNELS = 'convolver_core portable/kernels_avx2.cpp'
DISPATCHED_FLAG = re.compile(r'(?:^|(?<=[\s:]))(?:-mavx2|-mfma|/arch:AVX2|/clang:-mfma)(?=\s|$)')
# The report candidate.py asks CMake's file API for before configuring.
FILE_API_CLIENT = 'client-convolver'


def request_compile_options(build_dir):
    """Ask CMake, before it configures build_dir, to report its code model."""
    query = Path(build_dir) / '.cmake/api/v1/query' / FILE_API_CLIENT / 'query.json'
    query.parent.mkdir(parents=True, exist_ok=True)
    query.write_text(json.dumps({'requests': [{'kind': 'codemodel', 'version': 2}]}) + '\n', encoding='utf-8')


def _normal(base, text):
    """A path as CMake writes it, made absolute against base, for comparing."""
    path = Path(text.strip().strip('"').replace('\\', '/'))
    return os.path.normcase(os.path.normpath(path if path.is_absolute() else Path(base) / path))


OBJECT_FILE = re.compile(r'\.(?:a|lib|o|obj)$', re.IGNORECASE)
LIBRARY_FILE = re.compile(r'\.(?:a|lib|so|dylib)$', re.IGNORECASE)
LIBRARY_STEM = re.compile(r'^lib|\.(?:a|lib|so|dylib)$', re.IGNORECASE)


def _link_words(fragment):
    """The file names and -l names in a link command fragment."""
    words = []
    for part in re.split(r'[\s,]+', fragment.strip()):
        # /WHOLEARCHIVE:x, --whole-archive=x
        word = re.sub(r'^/[A-Za-z]+:|^-[\w-]+=', '', part.strip('"\''))
        if word and (word.startswith('-l') or not word.startswith('-')):
            words.append(word)
    return words


def _owner(text, configuration, bases, owners, named):
    """The target that makes a link input or object file, if any."""
    # Visual Studio names an OBJECT library's objects for every configuration
    # at once (objects.dir/$(Configuration)/config.obj).
    text = text.replace('$(Configuration)', configuration)
    if text.startswith('-l'):
        library = text[2:]
        candidates = (f'lib{library}.a', f'{library}.lib', f'lib{library}.so', f'lib{library}.dylib')
        return next((named[os.path.normcase(c)] for c in candidates if os.path.normcase(c) in named), None)
    if '/' not in text and '\\' not in text:
        return named.get(os.path.normcase(text))
    return next((owners[path] for path in (_normal(base, text) for base in bases) if path in owners), None)


def recorded_compile_options(build_dir, configuration, targets):
    """What the compiler gets, for one configuration, for the code in the
    named targets (REL-29).

    CMake's file API reports each target's sources in groups that share one
    compile command, every condition resolved: the targets' and linked
    libraries' options, SHELL: groups, the directory's flags and definitions
    and each source's options. The code in a target is its own groups, the
    OBJECT libraries whose objects it takes and, for a binary, the libraries
    on its link line in that configuration (every word of it, so a library
    given in a linker flag or by -l name counts): a library linked only in
    Debug is not in Release's. A prebuilt object or archive among a target's
    sources, and a library on a link line that is in the build folder but
    that no target makes, are refused. The scope of a group is its target and
    its first source ("convolver_core portable/kernels_avx2.cpp"), with the
    number of the others.
    """
    reply = Path(build_dir) / '.cmake/api/v1/reply'
    indexes = sorted(reply.glob('index-*.json'))
    if not indexes:
        raise ValueError(f'CMake wrote no file API reply in {reply}; candidate.py asks for one before configuring')
    index = json.loads(indexes[-1].read_text(encoding='utf-8'))
    responses = index['reply'][FILE_API_CLIENT]['query.json']['responses']
    model = json.loads((reply / responses[0]['jsonFile']).read_text(encoding='utf-8'))
    found = [c for c in model['configurations'] if c['name'] == configuration]
    if not found:
        raise ValueError(f'no {configuration} configuration in the CMake code model')
    loaded = {
        entry['name']: json.loads((reply / entry['jsonFile']).read_text(encoding='utf-8'))
        for entry in found[0]['targets']
    }
    missing = [name for name in targets if name not in loaded]
    if missing:
        raise ValueError(f'packaged targets not in the CMake code model: {", ".join(missing)}')
    built = Path(model['paths']['build'])
    inside = os.path.normcase(os.path.normpath(built)) + os.sep
    # Each library and object file the build makes, and its target.
    owners = {
        _normal(built, artifact['path'].replace('$(Configuration)', configuration)): name
        for name, target in loaded.items()
        for artifact in target.get('artifacts', [])
    }
    # And by file name, for a library the linker finds by name (-lhidden,
    # libhidden.a after -L or target_link_directories).
    named = {Path(path).name: name for path, name in owners.items()}
    libraries = {file.lower(): name for file, name in named.items() if LIBRARY_FILE.search(file)}
    pending, seen, options = list(targets), set(), {}
    while pending:
        name = pending.pop()
        if name in seen:
            continue
        seen.add(name)
        target = loaded[name]
        bases = (built, built / target['paths']['build'])
        objects = [source['path'] for source in target['sources'] if 'compileGroupIndex' not in source]
        for text in objects:
            owner = _owner(text, configuration, bases, owners, named)
            if owner:
                pending.append(owner)
            elif OBJECT_FILE.search(text):
                # A prebuilt object or archive, anywhere, may hold any code.
                raise ValueError(f'{name}: no target makes {text}')
        # Every word of the link command (-Wl,-force_load lib.a,
        # /WHOLEARCHIVE:lib.lib, link options), not only its libraries.
        link = target.get('link', {}).get('commandFragments', []) if target['type'] != 'STATIC_LIBRARY' else []
        for fragment in link:
            for text in _link_words(fragment['fragment']):
                owner = _owner(text, configuration, bases, owners, named)
                if owner:
                    pending.append(owner)
                elif (
                    OBJECT_FILE.search(text)
                    and ('/' in text or '\\' in text)
                    and any(
                        _normal(base, text.replace('$(Configuration)', configuration)).startswith(inside)
                        for base in bases
                    )
                ):
                    # A bare name (kernel32.lib) or a file outside the build
                    # (the prebuilt FFTW and libsndfile) is not the build's.
                    raise ValueError(f'{name}: no target makes {text}, which is in the build folder')
            # However else a library is named to the linker (-l:libx.a,
            # --library=x, Apple's -weak-lx, MSVC's -WHOLEARCHIVE:x): any
            # library whose file name, or that name without lib and its
            # extension, is in the fragment. Following one too many can
            # only check code more.
            text = fragment['fragment'].lower()
            for file, owner in libraries.items():
                if file in text or re.search(rf'(?:^|[^\w.]|l){re.escape(LIBRARY_STEM.sub("", file))}(?![\w.])', text):
                    pending.append(owner)
        for group in target.get('compileGroups', []):
            sources = [target['sources'][i]['path'] for i in group['sourceIndexes']]
            scope = f'{name} {sources[0]}' + (f' and {len(sources) - 1} more' if len(sources) > 1 else '')
            fragments = ' '.join(fragment['fragment'] for fragment in group.get('compileCommandFragments', []))
            options[scope] = ' '.join(fragments.split())
    return options


def check_build_flags(build):
    """Refuse a candidate built for one machine's processor or not as Release.

    The C flags count too: the PFFFT backend's FFT is C (FFT-2). So do the
    compile options of everything the packaged targets are built from
    (REL-29), as CMake resolved them for this configuration: only the AVX2
    kernels' file may add AVX2 and FMA, and nothing more.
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


def check_dependencies(system, dependencies, policy, also=()):
    """`also`: what this binary may need besides the system's libraries (a
    Linux window program's toolkit, VST3-13)."""
    allowed = {name.lower() for name in (*policy['system_libraries'].get(system, []), *also)}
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
    limit = tuple(map(int, maximum.split('.')))
    for version in versions:
        found = tuple(map(int, version.split('.')))
        width = max(len(found), len(limit))
        if found + (0,) * (width - len(found)) > limit + (0,) * (width - len(limit)):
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


def window_programs(candidate):
    """VST3-13: where a Linux package's window programs are, beside its VST3
    library, each with the desktop libraries it may need."""
    folder = f'VST3/Convolver.vst3/Contents/{candidate["architecture"]}-linux/'
    return {folder + program: libraries for program, libraries in candidate.get('window_programs', {}).items()}


def inspect_binary(path, candidate, policy, also=()):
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
        minimum = re.findall(r'\bminos (\S+)', loads) or re.findall(
            r'cmd LC_VERSION_MIN_MACOSX\s+cmdsize \d+\s+version (\S+)', loads
        )
        target = macos_target()
        # Two or three numbers each: 15.0 and 15.0.0 are the same version.
        highest = (*map(int, target.split('.')), 0)
        if not minimum or any(tuple(map(int, v.split('.'))) > highest for v in minimum):
            raise ValueError(f'macOS binary exceeds the {target} deployment target')
        record['minimum_os'] = minimum
    elif system == 'Linux':
        headers = output(['readelf', '-h', str(path)])
        # REL-68: x86-64 and 64-bit Arm packages, as readelf names each machine.
        machine = {'x86_64': 'Advanced Micro Devices X86-64', 'aarch64': 'AArch64'}.get(arch)
        if not machine or not re.search(rf'^\s*Machine:\s+{re.escape(machine)}\s*$', headers, re.MULTILINE):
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
    check_dependencies(system, libraries, policy, also)
    record.update(architecture=arch, dependencies=libraries)
    return record


def inspect(root, candidate, policy):
    if platform.system() != candidate['os']:
        raise ValueError('binary inspection must run on the target OS')
    records = {}
    programs = window_programs(candidate)
    magics = (b'\x7fELF', b'\xcf\xfa\xed\xfe', b'\xfe\xed\xfa\xcf', b'\xca\xfe\xba\xbe')
    for path in sorted(root.rglob('*')):
        if not path.is_file():
            continue
        with path.open('rb') as stream:
            magic = stream.read(4)
        if magic in magics or magic[:2] == b'MZ':
            name = path.relative_to(root).as_posix()
            # Only a window program may need its toolkit: the plug-in and the
            # tools load on a machine with no desktop.
            records[name] = inspect_binary(path, candidate, policy, programs.get(name, ()))
    plugin = [name for name in records if name.startswith('VST3/Convolver.vst3/') and name not in programs]
    if not plugin:
        raise ValueError('missing native plug-in binary')
    # VST3-13: the window programs are in the packages whose platform ships
    # them, each beside the VST3 library, and nothing else is.
    shipped = {name for name in records if name.rsplit('/', 1)[-1].startswith('convolver-window-')}
    if shipped != set(programs):
        raise ValueError(
            f'expected the window programs {sorted(programs)} beside the VST3 library, found {sorted(shipped)}'
        )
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
    # DIAG-51: Convolver Doctor is in Windows packages, and only there.
    if candidate['os'] == 'Windows' and 'bin/convolver-doctor.exe' not in records:
        raise ValueError('missing Convolver Doctor: bin/convolver-doctor.exe')
    if candidate['os'] != 'Windows' and any(name.startswith('bin/convolver-doctor') for name in records):
        raise ValueError('Convolver Doctor in a package whose platform does not ship it')
    return records


def check_try_examples(root, *, windows):
    """REL-46: only the Windows VST3 needs a private copy. Check new stages
    when sealing, so previously published packages still verify unchanged."""
    shared = root / 'examples/try'
    vst = root / 'VST3/Convolver.vst3/Contents/Resources/Examples'
    au = root / 'Components/Convolver.component/Contents/Resources/Examples'
    owner = vst if windows else shared
    for name in ('examples.json', 'echo.txt', 'reservoir.txt'):
        if not (owner / name).is_file():
            raise ValueError(f'missing Try an Example file: {owner / name}')
    for folder in (shared, vst, au):
        if folder != owner:
            for path in folder.rglob('*'):
                if path.is_file() and path != shared / 'README.md':
                    raise ValueError(f'duplicate Try an Example content: {path}')
    return owner


def check_version_text(root, version, channel):
    """REL-26: VERSION.txt is exactly what its version and channel give."""
    lines = (root / 'VERSION.txt').read_text(encoding='utf-8').splitlines()
    expected = version_lines(version, channel)
    if lines[:1] != expected[:1]:
        raise ValueError(f'VERSION.txt does not start with "{expected[0]}"')
    if lines != expected:
        raise ValueError(f'VERSION.txt does not suit the release channel {channel!r}: {lines[1:]!r}')


def verify(root, manifest, policy, source_archive, *, binaries=None, files=None):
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
    if files is None:
        verify_files(root, manifest['files'])
    elif files != manifest['files']:
        raise ValueError('file inventory mismatch')
    check_version_text(root, manifest['version'], manifest['channel'])
    actual_binaries = inspect(root, candidate, policy) if binaries is None else binaries
    if actual_binaries != manifest['binaries']:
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
        build = json.loads(args.build_info.read_text(encoding='utf-8'))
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
            args.build_info.parent, build['configuration'], build['packaged_targets']
        )
        # Kept with the build information for a failed run's diagnostics.
        record = args.build_info.with_name(f'release-compile-options-{build["configuration"]}.json')
        record.write_text(json.dumps(build['compile_options'], indent=2) + '\n', encoding='utf-8')
        check_build_flags(build)
        # FFT-2: the PFFFT backend compiles Ooura in too, for short
        # transforms; EDGE-2: every package's command line does, for its
        # response analysis.
        backend_notices = {
            'FFTW': ('licenses/fftw.txt',),
            'PFFFT': ('licenses/PFFFT.txt',),
        }.get(candidate['backend'], ())
        notices = (*backend_notices, 'licenses/Ooura.txt')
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
        check_try_examples(root, windows=args.platform.startswith('windows'))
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
            'examples/examples.json',
            'examples/first-use/stereo/first-use-stereo.vstpreset',
            'examples/first-use/stereo/input.wav',
            'examples/first-use/stereo/expected.wav',
            'examples/first-use/crossover/first-use-crossover.vstpreset',
            'examples/first-use/crossover/input.wav',
            'examples/first-use/crossover/expected.wav',
            # EDGE-1: one list for three formats, and its preset.
            'examples/first-use/formats/formats.txt',
            'examples/first-use/formats/stereo-96000.cfg',
            'examples/first-use/formats/room-96000.wav',
            'examples/first-use/formats/input.wav',
            'examples/first-use/formats/expected.wav',
            'examples/first-use/formats/first-use-formats.vstpreset',
            'examples/try/README.md',
            # REL-41: the listening clip at both rates.
            'examples/host-audio/transients-48000-stereo.wav',
            'examples/host-audio/transients-44100-stereo.wav',
            # EDGE-5: the null test and the script that works out its reference.
            'examples/null-test/README.md',
            'examples/null-test/reference.py',
            'examples/null-test/input.wav',
            'examples/null-test/reverb.wav',
            'examples/null-test/expected.wav',
            'VST3/Convolver.vst3/Contents/Resources/moduleinfo.json',
            # PLUG-5: the plug-in's credits and the guides' VST Compatible logo.
            'VST3/Convolver.vst3/Contents/Resources/NOTICE.txt',
            'docs/use/images/VST_Compatible_Logo_Steinberg.png',
            'VERSION.txt',
        ):
            if not (root / required).is_file():
                raise ValueError(f'missing release content: {required}')
        # REL-1: the GPLv3, Apache-2.0 and libsndfile licences, Apple's ALAC
        # attribution, and GPL-3.0-or-later in the plug-ins built with
        # libsndfile. Only new candidates: an older one predates the decision.
        problems = libsndfile_licence_problems(root, macos=args.platform.startswith('macos'))
        if problems:
            raise ValueError('licence materials: ' + '; '.join(problems))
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
        verify(root, manifest, policy, args.source_archive, binaries=manifest['binaries'], files=manifest['files'])
    else:
        manifest = json.loads(args.manifest.read_text(encoding='utf-8'))
        verify(root, manifest, policy, args.source_archive)
    print('Artifact inventory, source identity, architecture and runtime dependencies verified')


if __name__ == '__main__':
    main()
