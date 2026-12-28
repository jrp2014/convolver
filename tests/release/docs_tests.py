# SPDX-License-Identifier: GPL-2.0-or-later
"""Packaged guide copies keep shipped links relative and send the rest online."""

import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
import package_docs  # noqa: E402

BASE = 'https://github.com/jrp2014/convolver/blob/v1.2.3'


class PackagedDocsTests(unittest.TestCase):
    def rewrite(self, text, page='docs/use/presets.md'):
        shipped = {'docs/use/presets.md', 'docs/use/equalizer-apo.md'}
        return package_docs.rewrite(text, page, shipped, BASE, ['docs/use/images'])

    def test_links(self):
        self.assertEqual(
            self.rewrite('[a](equalizer-apo.md#install) [b](images/x.png)'),
            '[a](equalizer-apo.md#install) [b](images/x.png)',
        )
        self.assertEqual(self.rewrite('[a](images-old.md)'), f'[a]({BASE}/docs/use/images-old.md)')
        self.assertEqual(
            self.rewrite('[a](../develop/build.md#vst3) [b](../../TODO.md)'),
            f'[a]({BASE}/docs/develop/build.md#vst3) [b]({BASE}/TODO.md)',
        )
        self.assertEqual(
            self.rewrite('[a](#make-a-preset) [b](https://example.org/x.md)'),
            '[a](#make-a-preset) [b](https://example.org/x.md)',
        )
        # A link text may wrap onto the next line, as the guides' do.
        self.assertEqual(
            self.rewrite('[the\nguide\n](configuration.md)'), f'[the\nguide\n]({BASE}/docs/use/configuration.md)'
        )
        with self.assertRaises(ValueError):
            self.rewrite('[a](../../../outside.md)')
        fenced = '```powershell\n[IO.File]::WriteAllBytes("unit.pcm", [byte[]](0,0,0x80,0x3f))\n```'
        self.assertEqual(self.rewrite(fenced), fenced)

    def test_images_must_ship(self):
        # The VST Compatible logo (PLUG-5): kept relative when its folder ships.
        logo = '<img src="images/logo.png" alt="logo" width="120">'
        self.assertEqual(self.rewrite(logo), logo)
        # CI-114: every form image_files() reads also comes through unchanged.
        for text in (
            '![a](<images/logo.png>)',
            '![a](<images/a logo.png>)',
            '![a](images/logo.png "A title")',
            '![a](images/logo(1).png)',
        ):
            with self.subTest(text=text):
                self.assertEqual(self.rewrite(text), text)
        self.assertEqual(self.rewrite('[a](<my page.md>)'), f'[a](<{BASE}/docs/use/my page.md>)')
        for text in (
            '![a](logo.png)',
            '<img src="../images/x.png">',
            '![a](https://example.org/x.png)',
            '<img\n  src="../images/x.png">',
            '![two\nlines](logo.png)',
            # CI-114: an address with a title or spaces round it was missed.
            '![a](logo.png "A title")',
            "![a]( logo.png 'A title' )",
        ):
            with self.subTest(text=text), self.assertRaisesRegex(ValueError, 'image docs/use/logo.png|image .*x.png'):
                self.rewrite(text)
        # An image in a form the script cannot read is refused, not passed over.
        for text in ('![a][logo]\n\n[logo]: images/logo.png', '<img src=images/logo.png>', '![a](logo.png'):
            with self.subTest(text=text), self.assertRaisesRegex(ValueError, 'cannot read'):
                self.rewrite(text)
        self.assertEqual(self.rewrite('```sh\necho "![a][b]"\n```'), '```sh\necho "![a][b]"\n```')
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary)
            (source / 'docs/use').mkdir(parents=True)
            (source / 'docs/use/plugins.md').write_text('# Plug-ins\n\n' + logo + '\n', encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'does not exist'):
                package_docs.package(source, ['docs/use/plugins.md'], ['docs/use/images'], source / 'out', '1.2.3')

    def test_package(self):
        with tempfile.TemporaryDirectory() as temporary:
            source, output = Path(temporary) / 'source', Path(temporary) / 'docs'
            (source / 'docs/use').mkdir(parents=True)
            (source / 'docs/use/presets.md').write_text(
                '<!-- SPDX -->\n# Presets\n\nSee [build](../develop/build.md) and [install](install.md).\n',
                encoding='utf-8',
            )
            (source / 'docs/use/install.md').write_text('<!-- SPDX -->\n# Install\n', encoding='utf-8')
            pages = ['docs/use/presets.md', 'docs/use/install.md']
            package_docs.package(source, pages, [], output, '1.2.3')
            text = (output / 'use/presets.md').read_text(encoding='utf-8')
            self.assertIn('# Presets\n\n> The copy of `docs/use/presets.md` from Convolver 1.2.3.', text)
            self.assertIn('(https://github.com/jrp2014/convolver/tree/v1.2.3)', text)
            self.assertIn(f'See [build]({BASE}/docs/develop/build.md) and [install](install.md).', text)
            self.assertTrue((output / 'use/install.md').is_file())
            # The packaged commit, when known, is more exact than the tag.
            package_docs.package(source, pages, [], output, '1.2.3', 'abc123')
            text = (output / 'use/presets.md').read_text(encoding='utf-8')
            self.assertIn('(https://github.com/jrp2014/convolver/tree/abc123)', text)
            self.assertIn('See [build](https://github.com/jrp2014/convolver/blob/abc123/docs/develop/build.md)', text)

    def test_inline_code_root_paths_and_missing_heading(self):
        # Inline code links are left untouched while real links are rewritten.
        self.assertEqual(
            self.rewrite('Write `[a](../develop/build.md)` or [b](../develop/build.md).'),
            f'Write `[a](../develop/build.md)` or [b]({BASE}/docs/develop/build.md).',
        )
        # Leading-slash targets are outside relative guide links and refused.
        with self.assertRaises(ValueError):
            self.rewrite('[root](/etc/passwd)')
        # A page without a level-1 heading is refused instead of silently dropping the notice.
        with tempfile.TemporaryDirectory() as temporary:
            source, output = Path(temporary) / 'source', Path(temporary) / 'docs'
            (source / 'docs/use').mkdir(parents=True)
            (source / 'docs/use/plain.md').write_text('<!-- SPDX -->\n\nPlain body.\n', encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'missing top-level'):
                package_docs.package(source, ['docs/use/plain.md'], [], output, '1.2.3')


if __name__ == '__main__':
    unittest.main()
