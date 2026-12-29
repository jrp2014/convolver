# SPDX-License-Identifier: GPL-2.0-or-later
"""Load a packaged LV2 bundle's library as a host does and check its plug-ins (LV2-5).

Usage: lv2_bundle.py BUNDLE [VERSION]

The bundle must hold exactly the library, manifest.ttl and convolver.ttl.
The library is opened with ctypes, not lilv, so that a clean machine needs
nothing beyond Python: `lv2_descriptor(i)` must return one plug-in per fixed
layout in plugins/identities.json, under the URIs that manifest.ttl lists,
and then NULL. This finds a library that the machine cannot load (a missing
or too new system library) and a manifest that names plug-ins the library
does not have, and that each plug-in declares the LV2 version that VERSION
maps to: VERSION if given, otherwise the package's own VERSION.txt beside
LV2/, never the checkout's (a publish dry run checks an older tag's
package). A package older than the checkout may list only the layouts
released by then: the registry's first ones, as layouts are only ever
appended (tests/identities_tests.py). lilv's own reading of the Turtle is checked by lv2.adapter,
and lv2lint and pluginval check the bundle in the LV2 workflow.
"""

import ctypes
import json
import re
import sys
from pathlib import Path

import needs_assertions  # noqa: F401

ROOT = Path(__file__).resolve().parents[2]


class Descriptor(ctypes.Structure):
    # Only the first member is read; the rest of LV2_Descriptor is function pointers.
    _fields_ = [('URI', ctypes.c_char_p)]


def package_version_at(root):
    """X.Y.Z from the package's VERSION.txt (\"Convolver X.Y.Z\" on its first line)."""
    first = (Path(root) / 'VERSION.txt').read_text(encoding='utf-8').splitlines()[0]
    match = re.fullmatch(r'Convolver (\d+\.\d+\.\d+)', first.strip())
    assert match, f'VERSION.txt does not start with "Convolver X.Y.Z": {first!r}'
    return match.group(1)


def as_numbers(version):
    return tuple(int(part) for part in version.split('.'))


def checkout_version():
    """The checkout's VERSION, which a package built from it carries."""
    return (ROOT / 'VERSION').read_text(encoding='utf-8').strip()


def declared_versions(turtle):
    """Each subject of the bundle's Turtle that names an LV2 version, with every
    line that does, whole, so that nothing else on the line goes unseen:
    {URI: ['lv2:minorVersion 212 ;', 'lv2:microVersion 30 ;']}.
    generate_ttl.py starts each subject on a line of its own, unindented."""
    declared = {}
    subject = None
    for line in turtle.splitlines():
        if start := re.match(r'<([^>]*)>', line):
            subject = start.group(1)
        if re.search('(minor|micro)Version', line):
            declared.setdefault(subject, []).append(line.strip())
    return declared


def check(bundle, version=None):
    bundle = Path(bundle).resolve()
    identities = json.loads((ROOT / 'plugins/identities.json').read_text(encoding='utf-8'))
    base = identities['lv2']['base_uri']
    expected = [base + layout['id'] for layout in identities['fixed_layouts']]
    assert bundle.name == identities['lv2']['bundle'], (
        f'the LV2 bundle is {bundle.name}, not {identities["lv2"]["bundle"]}'
    )
    libraries = [p for p in bundle.iterdir() if p.suffix in ('.so', '.dylib', '.dll')]
    names = sorted(p.name for p in bundle.iterdir())
    assert len(libraries) == 1, f'{bundle}: expected one plug-in library, found {names}'
    assert names == sorted([libraries[0].name, 'convolver.ttl', 'manifest.ttl']), f'{bundle}: unexpected files {names}'
    manifest = (bundle / 'manifest.ttl').read_text(encoding='utf-8')
    listed = re.findall(r'^<(https:[^>]*)>$', manifest, re.MULTILINE)
    version = version or package_version_at(bundle.parents[1])
    if as_numbers(version) < as_numbers(checkout_version()) and listed and listed == expected[: len(listed)]:
        # LV2-16: a publish dry run checks a package built before layouts were added.
        expected = listed
    assert listed == expected, f'manifest.ttl lists {listed}, not the fixed layouts {expected}'
    assert f'lv2:binary <{libraries[0].name}>' in manifest, f'manifest.ttl does not name {libraries[0].name}'
    # The version every plug-in declares (generate_ttl.lv2_version).
    sys.path.insert(0, str((ROOT / 'plugins/lv2/generate_ttl.py').parent))
    from generate_ttl import lv2_version

    minor, micro = lv2_version(*(int(part) for part in version.split('.')))
    described = (bundle / 'convolver.ttl').read_text(encoding='utf-8')
    # Plug-in by plug-in: one without a version and one with two add up to the right total (REL-66).
    declared = declared_versions(described)
    once = [f'lv2:minorVersion {minor} ;', f'lv2:microVersion {micro} ;']
    wrong = {
        uri: declared.get(uri, []) for uri in [*expected, *declared] if uri not in expected or declared.get(uri) != once
    }
    assert not wrong, (
        f'convolver.ttl must declare the version of {version} once for each plug-in, as {once}; it declares {wrong}'
    )
    library = ctypes.CDLL(str(libraries[0]))
    lv2_descriptor = library.lv2_descriptor
    lv2_descriptor.argtypes = [ctypes.c_uint32]
    lv2_descriptor.restype = ctypes.POINTER(Descriptor)
    found = []
    while len(found) <= len(expected):
        descriptor = lv2_descriptor(len(found))
        if not descriptor:
            break
        found.append(descriptor.contents.URI.decode('utf-8'))
    assert found == expected, f'{libraries[0].name} describes {found}, not {expected}'
    print(
        f'Loaded {libraries[0]}: its {len(found)} plug-ins match manifest.ttl and plugins/identities.json, '
        f'version {minor}.{micro} for {version}'
    )


if __name__ == '__main__':
    if len(sys.argv) not in (2, 3):
        raise SystemExit(__doc__)
    check(*sys.argv[1:])
