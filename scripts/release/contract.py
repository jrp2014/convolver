# SPDX-License-Identifier: GPL-2.0-or-later
"""Shared release contracts. No third-party Python packages are required."""

import json
import re
import sys
from pathlib import Path
from platform import system

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
# The release scripts import sha256 from here.
from helpers import sha256  # noqa: F401

# The release policy's channel for previews (REL-23): never a production one.
PREVIEW_CHANNEL = 'developer-preview'

# The checkout, or the source archive, these scripts belong to.
ROOT = Path(__file__).resolve().parents[2]


def macos_target(source=ROOT):
    """The oldest macOS the packages run on, such as '15.0': the default
    deployment target in a source tree's CMakeLists.txt, its one home
    (CI-114). The dependencies are built for it too, and the installer's
    Distribution.xml is held to it by a test."""
    text = (Path(source) / 'CMakeLists.txt').read_text(encoding='utf-8')
    found = re.findall(r'^\s*set\(CMAKE_OSX_DEPLOYMENT_TARGET "(\d+\.\d+)" CACHE STRING ', text, re.MULTILINE)
    if len(found) != 1:
        raise ValueError(f'CMakeLists.txt must set CMAKE_OSX_DEPLOYMENT_TARGET once, as "15.0"; found {found}')
    return found[0]


def version_lines(version, channel):
    """REL-26: the lines of a package's VERSION.txt, which
    cmake/ConvolverVersionText.cmake writes (release.artifact holds the two
    to the same text): a developer preview says so, any other channel's
    package says it is a release."""
    if channel == PREVIEW_CHANNEL:
        return [f'Convolver {version}', 'Developer preview; production qualification incomplete.']
    return [f'Convolver {version}', 'Release.']


# REL-1 (jrp, 5 December 2026): libsndfile's Apple ALAC code is Apache-2.0,
# which is compatible with GPLv3 but not GPLv2, so the programs built with
# libsndfile are distributed as GPL-3.0-or-later. Every package holds the
# command-line tools, so every package holds these licences, each with these
# words in it.
LIBSNDFILE_LICENCES = {
    'licenses/libsndfile.txt': 'GNU LESSER GENERAL PUBLIC LICENSE',
    'licenses/GPL-3.0.txt': 'Version 3, 29 June 2007',
    'licenses/Apache-2.0.txt': 'Version 2.0, January 2004',
    'licenses/Convolver-libsndfile.txt': 'ALAC code: Copyright (c) 2011 Apple Inc.',
}
VST3_NOTICE = 'VST3/Convolver.vst3/Contents/Resources/NOTICE.txt'


def libsndfile_licence_problems(where, macos, *, dependencies=True):
    """What a package lacks of the licences above, and whether the plug-ins'
    own licence statements say GPL-3.0-or-later where they contain
    libsndfile: the VST3 plug-in outside macOS (macOS reads sound files with
    AudioToolbox) and the LV2 bundle wherever it is packaged. where is the
    package's folder, or a mapping from its files' names to where an installer
    put them. dependencies=False passes over libsndfile.txt, for a test's
    package staged without the dependency notices (DEPENDENCIES.json) that
    build_dependencies.py writes for candidates."""

    def text(name):
        path = where.get(name) if isinstance(where, dict) else Path(where) / name
        path = Path(path) if path else None
        return path.read_text(encoding='utf-8', errors='replace') if path and path.is_file() else None

    problems = []
    for name, words in LIBSNDFILE_LICENCES.items():
        if name == 'licenses/libsndfile.txt' and not dependencies:
            continue
        found = text(name)
        if found is None:
            problems.append(f'missing licence: {name}')
        elif words not in found:
            problems.append(f'{name} lacks "{words}"')
    notice = text(VST3_NOTICE)
    if notice is not None and ('GPL-3.0-or-later' in notice) == macos:
        problems.append(
            f'{VST3_NOTICE} should {"not " if macos else ""}say GPL-3.0-or-later {"on" if macos else "outside"} macOS'
        )
    turtle = text('LV2/convolver.lv2/convolver.ttl')
    if turtle is not None and 'spdx.org/licenses/GPL-3.0-or-later>' not in turtle:
        problems.append('the LV2 bundle does not give GPL-3.0-or-later as its licence')
    return problems


# Every supporting library builds may use. Entries with 'formats' are used only
# by builds of those plug-in formats; FFT dependencies follow the selected
# backend. The policy says where each comes from; resolve.py picks the newest
# release and records it (CI-6).
REQUIRED_DEPENDENCIES = {
    'vst3sdk',
    'vst3-base',
    'vst3-cmake',
    'vst3-pluginterfaces',
    'vst3-public-sdk',
    'lv2',
    'audiounitsdk',
    'fftw',
    'pffft',
    'libsndfile',
}
PLUGIN_FORMATS = {'vst3', 'lv2', 'au'}


def used_dependencies(policy, formats=('vst3',), backend='AUTO'):
    """Names of the dependencies a build of these formats compiles.

    AUTO selects Accelerate on macOS and PFFFT on other plug-in targets."""
    unknown = set(formats) - PLUGIN_FORMATS
    if unknown:
        raise ValueError(f'unknown plug-in formats: {sorted(unknown)}')
    if backend == 'AUTO':
        backend = 'ACCELERATE' if system() == 'Darwin' else 'PFFFT'
    return {
        name
        for name, dep in policy['dependencies'].items()
        if (name not in ('fftw', 'pffft') or backend == name.upper())
        and (dep.get('formats') is None or set(dep['formats']) & set(formats))
    }


def load_policy(path):
    path = Path(path)
    policy = json.loads(path.read_text(encoding='utf-8'))
    source = path.resolve().parents[1]
    policy['version'] = (source / 'VERSION').read_text(encoding='utf-8').strip()
    validate_policy(policy, source)
    return policy


def validate_policy(policy, source=None):
    if policy.get('schema') not in (2, 3):
        raise ValueError('unsupported policy schema')
    if not re.fullmatch(r'\d+\.\d+\.\d+', policy.get('version', '')):
        raise ValueError('invalid version')
    if source:
        version = (Path(source) / 'VERSION').read_text(encoding='utf-8').strip()
        if version != policy['version']:
            raise ValueError('policy version conflicts with VERSION')
    if not re.fullmatch(r'[0-9a-f]{40}', policy.get('base_commit', '')):
        raise ValueError('base_commit must be an immutable revision')
    # prepare_release also reads older tags, where PFFFT was vendored.
    required = REQUIRED_DEPENDENCIES if policy['schema'] == 3 else REQUIRED_DEPENDENCIES - {'pffft'}
    if set(policy.get('dependencies', {})) != required:
        raise ValueError('missing or unexpected dependencies')
    for name, rule in policy['dependencies'].items():
        _validate_rule(name, rule, policy['dependencies'])
    for section in ('release_tools', 'test_tools'):
        for name, rule in policy.get(section, {}).items():
            _validate_source(f'{section}.{name}', rule)
    # Git sources that only advisory CI jobs build (a checkout, no archive).
    for name, rule in policy.get('test_sources', {}).items():
        _validate_source(f'test_sources.{name}', rule, archive=False)
    if not policy.get('vcpkg'):
        raise ValueError('missing vcpkg settings')
    if policy['vcpkg'].get('triplet') != 'x64-windows-static-md':
        raise ValueError('Windows requires static dependencies and dynamic MSVC runtime')
    # REL-15 (jrp's first-pass review of 0.18.27 to 0.18.34): the production
    # switch is a JSON boolean ("false" in quotes would read as on), and the
    # evidence production asks for is a list of names. Every tag's policy
    # has both; the gate and prepare_release.py read them directly.
    if type(policy.get('production_enabled')) is not bool:
        raise ValueError('production_enabled must be true or false')
    # REL-21: the artifact manifest records it.
    if not isinstance(policy.get('channel'), str) or not policy['channel']:
        raise ValueError('channel must name the release channel ("developer-preview", for example)')
    kinds = policy.get('required_production_evidence')
    if (
        not isinstance(kinds, list)
        or not kinds
        or not all(isinstance(kind, str) and kind for kind in kinds)
        or len(set(kinds)) != len(kinds)
    ):
        raise ValueError('required_production_evidence must be a list of distinct evidence names')
    names, ids = set(), set()
    if not policy.get('platforms'):
        raise ValueError('missing platform artifacts')
    for platform in policy['platforms']:
        name = platform.get('artifact', '')
        if not name or '/' in name or '\\' in name or '{version}' not in name:
            raise ValueError('missing/invalid artifact name')
        if name in names or platform.get('id') in ids:
            raise ValueError('duplicate artifact or platform')
        names.add(name)
        ids.add(platform.get('id'))
        if not platform.get('architecture') or platform.get('backend') not in ('FFTW', 'ACCELERATE', 'PFFFT', 'OOURA'):
            raise ValueError('missing architecture/backend')
        if platform.get('status') not in ('tested', 'build-only', 'unverified'):
            raise ValueError('invalid support status')
        if platform['status'] == 'tested' and not platform.get('evidence'):
            raise ValueError('tested platform requires evidence')
        # What each platform's package ships (PLUG-5): VST3 everywhere, the
        # Audio Unit only on macOS, LV2 on Linux (LV2-5).
        formats = platform.get('formats')
        if not isinstance(formats, list) or 'vst3' not in formats or not set(formats) <= PLUGIN_FORMATS:
            raise ValueError(f'{name}: formats must list the plug-in formats shipped, VST3 included')
        if 'au' in formats and platform.get('os') != 'Darwin':
            raise ValueError(f'{name}: only macOS packages can hold the Audio Unit')
        # VST3-13: the window programs a Linux package holds beside its VST3
        # library, each with the desktop libraries it may need besides the
        # system's (its toolkit's, which the package does not hold).
        programs = platform.get('window_programs', {})
        if (
            not isinstance(programs, dict)
            or (programs and platform.get('os') != 'Linux')
            or not all(
                re.fullmatch(r'convolver-window-[a-z0-9]+', program)
                and isinstance(libraries, list)
                and libraries
                and all(isinstance(library, str) and library for library in libraries)
                for program, libraries in programs.items()
            )
        ):
            raise ValueError(
                f'{name}: window_programs must give each Linux window program '
                '(convolver-window-NAME) the desktop libraries it may need'
            )
        # What a production release needs of this platform (REL-1, jrp's
        # decision of 26 November 2026): whether its packages are signed (on
        # macOS also notarized), and which kinds of production evidence it
        # ships without, listed in the release notes as not verified. A tag
        # made before these rules existed has none, so they are optional
        # here; the production gate refuses a platform without them.
        if 'production' not in platform:
            continue
        production = platform['production']
        if (
            not isinstance(production, dict)
            or not {'signed', 'unverified'} <= set(production) <= {'signed', 'unverified', 'host_execution'}
            or not isinstance(production['signed'], bool)
            or not isinstance(production['unverified'], list)
        ):
            raise ValueError(
                f'{platform["id"]}: production must give "signed" (true or false) and an "unverified" list'
            )
        if 'host_execution' in production:
            modes = production['host_execution']
            if (
                platform['id'] != 'macos-x86_64'
                or not isinstance(modes, list)
                or not modes
                or any(mode not in ('native-intel', 'rosetta') for mode in modes)
            ):
                raise ValueError('host_execution must list supported Intel Mac host modes (native-intel, rosetta)')
        unknown = set(production['unverified']) - set(policy['required_production_evidence'])
        if unknown:
            raise ValueError(
                f'{platform["id"]}: unverified names evidence that production does not ask for: {sorted(unknown)}'
            )


def _validate_source(name, rule, *, archive=True):
    """Where a dependency or tool comes from: its repository, how its tags name
    releases, and its archive's URL."""
    if not str(rule.get('upstream', '')).startswith('https://'):
        raise ValueError(f'{name}: missing https upstream repository')
    if archive and not str(rule.get('url', '')).startswith('https://'):
        raise ValueError(f'{name}: missing https archive URL template')
    if 'tag_pattern' in rule:
        try:
            re.compile(rule['tag_pattern'])
        except re.error as error:
            raise ValueError(f'{name}: invalid tag_pattern: {error}') from error
    elif 'tag_prefix' not in rule and 'submodule_of' not in rule:
        raise ValueError(f'{name}: missing tag_prefix or tag_pattern')
    for key in ('sha256', 'revision', 'version'):
        if key in rule:
            raise ValueError(
                f'{name}: the policy does not pin a {key}; builds resolve the newest release '
                '(scripts/release/resolve.py)'
            )


def _validate_rule(name, rule, rules):
    _validate_source(name, rule)
    if not rule.get('license') or not rule.get('archive') or not rule.get('directory'):
        raise ValueError(f'{name}: missing license, archive or directory')
    formats = rule.get('formats')
    if formats is not None and (not formats or not set(formats) <= PLUGIN_FORMATS):
        raise ValueError(f'{name}: formats must name plug-in formats from {sorted(PLUGIN_FORMATS)}')
    parent = rule.get('submodule_of')
    if parent is not None:
        if parent not in rules or 'submodule_of' in rules[parent] or not rule.get('path'):
            raise ValueError(f'{name}: submodule_of must name a top-level dependency, with a path')
        if '{revision}' not in rule['url']:
            raise ValueError(f'{name}: a submodule archive is fetched by commit ({{revision}})')


def validate_records(records):
    """Resolved dependencies (a lock file, or a source manifest's) name an exact
    release: its version, the commit its tag points at, an https archive URL
    and the archive's checksum."""
    for name, record in records.items():
        if not re.fullmatch(r'[0-9a-f]{64}', record.get('sha256', '')):
            raise ValueError(f'{name}: missing/invalid sha256')
        if not record.get('url', '').startswith('https://') or not record.get('license') or not record.get('version'):
            raise ValueError(f'{name}: missing URL, version or license')
        if not re.fullmatch(r'[0-9a-f]{40}', record.get('revision', '')):
            raise ValueError(f'{name}: missing immutable revision')
        if not record.get('archive') or not record.get('directory'):
            raise ValueError(f'{name}: missing archive or directory')
        formats = record.get('formats')
        if formats is not None and (not formats or not set(formats) <= PLUGIN_FORMATS):
            raise ValueError(f'{name}: formats must name plug-in formats from {sorted(PLUGIN_FORMATS)}')


def with_records(policy, records):
    """The policy, with its dependency rules replaced by resolved records."""
    missing = set(policy['dependencies']) - set(records)
    if missing:
        raise ValueError(f'no record for dependencies: {sorted(missing)}')
    validate_records(records)
    # A newer pre-release is noted at resolution time only; it is not part of
    # what a build used, so it stays out of manifests.
    return dict(
        policy,
        dependencies={
            name: {
                key: value
                for key, value in records[name].items()
                if key not in ('newer_prerelease', 'prerelease_tried')
            }
            for name in policy['dependencies']
        },
    )


def platform_policy(policy, identifier):
    return next(p for p in policy['platforms'] if p['id'] == identifier)


def system_formats(policy, system):
    """The plug-in formats the policy ships for an operating system (for example
    VST3 and the Audio Unit on Darwin), so a rebuild of the corresponding source
    makes the same plug-ins as the candidate."""
    formats = {f for p in policy['platforms'] if p['os'] == system for f in p['formats']}
    if not formats:
        raise ValueError(f'the release policy ships no packages for {system}')
    return sorted(formats, key=lambda f: (f != 'vst3', f))


def system_window(policy, system):
    """Whether the policy's packages for an operating system hold the VST3
    plug-in's window programs (VST3-13: Linux), so a rebuild of the
    corresponding source builds them as the candidate does."""
    return any(p.get('window_programs') for p in policy['platforms'] if p['os'] == system)
