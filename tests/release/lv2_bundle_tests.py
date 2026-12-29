# SPDX-License-Identifier: GPL-2.0-or-later
"""The packaged LV2 bundle's check (LV2-5) on bundles made here: the Turtle
is generate_ttl.py's own, and a stand-in for the library describes plug-ins."""

import contextlib
import ctypes
import io
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tests/release'))
sys.path.insert(0, str((ROOT / 'plugins/lv2/generate_ttl.py').parent))
import generate_ttl  # noqa: E402
import lv2_bundle  # noqa: E402

IDENTITIES = json.loads((ROOT / 'plugins/identities.json').read_text(encoding='utf-8'))
URIS = [IDENTITIES['lv2']['base_uri'] + layout['id'] for layout in IDENTITIES['fixed_layouts']]
VERSION = lv2_bundle.checkout_version()
DECLARATION = re.compile(r'\tlv2:minorVersion \d+ ;\n\tlv2:microVersion \d+ ;\n')


def library(uris):
    """What ctypes.CDLL gives for a library that describes `uris`, then ends."""
    descriptors = [lv2_bundle.Descriptor(uri.encode()) for uri in uris]

    def lv2_descriptor(index):
        return ctypes.pointer(descriptors[index]) if index < len(descriptors) else None

    return mock.Mock(lv2_descriptor=lv2_descriptor)


class Lv2BundleTests(unittest.TestCase):
    def setUp(self):
        self.bundle = Path(self.enterContext(tempfile.TemporaryDirectory())) / 'LV2' / IDENTITIES['lv2']['bundle']
        generate_ttl.main(['', ROOT / 'plugins/identities.json', ROOT / 'VERSION', 'convolver.so', self.bundle])
        (self.bundle / 'convolver.so').touch()
        self.turtle = self.bundle / 'convolver.ttl'

    def check(self, uris=URIS):
        described = mock.patch.object(ctypes, 'CDLL', return_value=library(uris))
        with described, contextlib.redirect_stdout(io.StringIO()) as printed:
            lv2_bundle.check(self.bundle, VERSION)
        return printed.getvalue()

    def edit_plugins(self, edit):
        """Rewrites convolver.ttl with `edit` applied to the list of its
        plug-ins' version declarations, one for each plug-in."""
        text = self.turtle.read_text(encoding='utf-8')
        declarations = DECLARATION.findall(text)
        self.assertEqual(len(declarations), len(URIS))
        edit(declarations)
        self.turtle.write_text(DECLARATION.sub(lambda _: declarations.pop(0), text), encoding='utf-8')

    def refused(self, *named):
        """The check fails and its message names just these plug-ins."""
        with self.assertRaisesRegex(AssertionError, 'must declare the version') as caught:
            self.check()
        self.assertEqual([uri for uri in URIS if f"'{uri}'" in str(caught.exception)], list(named))

    def test_the_generated_bundle_passes(self):
        self.assertIn(f'its {len(URIS)} plug-ins match', self.check())

    def test_a_library_without_a_listed_plugin_fails(self):
        for uris in ([], URIS[:-1], [*URIS, URIS[0]]):
            with self.subTest(described=len(uris)), self.assertRaisesRegex(AssertionError, 'convolver.so describes'):
                self.check(uris)

    def test_a_second_version_does_not_stand_in_for_a_missing_one(self):
        # REL-66: the file still holds the right number of declarations.
        def move(declarations):
            declarations[0] += declarations[1]
            declarations[1] = ''

        self.edit_plugins(move)
        self.refused(URIS[0], URIS[1])

    def test_another_version_fails(self):
        def change(declarations):
            declarations[2] = re.sub(r'microVersion \d+', 'microVersion 99999', declarations[2])

        self.edit_plugins(change)
        self.refused(URIS[2])

    def test_a_version_on_anything_but_a_plugin_fails(self):
        with self.turtle.open('a', encoding='utf-8') as turtle:
            turtle.write('\n<https://example.org/other>\n\tlv2:minorVersion 2 .\n')
        with self.assertRaisesRegex(AssertionError, 'https://example.org/other'):
            self.check()


if __name__ == '__main__':
    unittest.main()
