# SPDX-License-Identifier: GPL-2.0-or-later
"""The user-guide website's staging (DOC-64), without MkDocs: the nav lists
every page of docs/use/ once, links that leave docs/use/ point at the
repository, README.md becomes the index, and each run of macOS, Windows and
Linux sections is wrapped for the tab script while its headings stay
ordinary Markdown headings."""

import os
import sys
import tempfile
import unittest
import unittest.mock
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
import build_user_site as site  # noqa: E402

BASE = 'https://github.com/jrp2014/convolver/blob/main'


class Nav(unittest.TestCase):
    def test_the_nav_lists_every_page_once(self):
        pages = sorted(p.name for p in (ROOT / 'docs/use').glob('*.md'))
        self.assertEqual(site.check_nav(site.CONFIG.read_text(encoding='utf-8'), pages), [])

    def test_a_missing_extra_or_repeated_page_is_named(self):
        config = 'nav:\n  - Using Convolver: index.md\n  - A: a.md\n  - Again: a.md\n  - Gone: gone.md\n'
        self.assertEqual(
            site.check_nav(config, ['README.md', 'a.md', 'b.md']),
            [
                'the nav lists a.md twice',
                'the nav leaves out b.md',
                'the nav lists gone.md, which docs/use/ does not hold',
            ],
        )


class Tabs(unittest.TestCase):
    def test_a_run_of_system_sections_becomes_tabs(self):
        text = (
            '# Install\n'
            '<a id="installers"></a>\n'
            '\n'
            '## macOS\n'
            'mac\n'
            '### Older copies on macOS\n'
            'old\n'
            '## Windows\n'
            'win\n'
            '## Linux\n'
            'lin\n'
            '\n'
            '<a id="where"></a>\n'
            '\n'
            '## Copy a plug-in by hand\n'
            'copy'
        )
        out = site.platform_tabs(text).split('\n')
        self.assertEqual(out.count('<div class="platform-tabs" markdown="1">'), 1)
        tabs = [line for line in out if line.startswith('<div class="platform-tab" ')]
        self.assertEqual([t.split('"')[3] for t in tabs], ['macOS', 'Windows', 'Linux'])
        # The headings, the subsection and the old anchors are untouched.
        for line in ('## macOS', '### Older copies on macOS', '## Windows', '## Linux', '<a id="installers"></a>'):
            self.assertIn(line, out)
        # The block opens after the anchor before it and closes before the
        # anchor that belongs to the next section.
        self.assertLess(out.index('<a id="installers"></a>'), out.index('<div class="platform-tabs" markdown="1">'))
        self.assertLess(out.index('lin'), len(out) - out[::-1].index('</div>') - 1)
        self.assertLess(len(out) - out[::-1].index('</div>') - 1, out.index('<a id="where"></a>'))
        self.assertEqual(out.count('</div>'), 4)
        self.assertEqual(out.index('## Copy a plug-in by hand') - out.index('<a id="where"></a>'), 2)

    def test_a_lone_system_section_or_one_in_code_stays_as_it_is(self):
        lone = '# Page\n\n## macOS\n\nonly\n\n## Other\n'
        self.assertEqual(site.platform_tabs(lone), lone)
        fenced = '# Page\n\n```text\n## macOS\n## Windows\n```\n'
        self.assertEqual(site.platform_tabs(fenced), fenced)
        # A longer fence holds a shorter one; only its own length closes it.
        nested = '# Page\n\n````markdown\n```sh\n```\n## macOS\n## Windows\n````\n'
        self.assertEqual(site.platform_tabs(nested), nested)

    def test_first_sound_pairs_each_system_with_its_own_controls(self):
        guide = ROOT / 'docs/use'
        text = site.platform_tabs((guide / 'first-sound-in-a-host.md').read_text(encoding='utf-8'))
        for system, shot, action in (
            ('macOS', 'start-mac', 'Try an Example'),
            ('Windows', 'start-win', 'Try an Example'),
            ('Linux', 'linux', 'examples/try/echo.txt'),
        ):
            with self.subTest(system=system):
                panel = text.split(f'data-system="{system}"', 1)[1].split('</div>', 1)[0]
                image = f'images/window-{shot}.png'
                self.assertIn(image, panel)
                self.assertTrue((guide / image).is_file())
                self.assertIn(action, panel)
                if system != 'macOS':
                    self.assertNotIn('GarageBand', panel)
                if system == 'Linux':
                    self.assertNotIn('Try an Example', panel)
                    self.assertIn('LV2', panel)

    def test_each_platform_choice_covers_all_three_systems(self):
        groups = {
            'install.md': 4,
            'first-sound-in-a-host.md': 1,
            'presets.md': 1,
            'plugin-status.md': 1,
            'troubleshooting.md': 1,
            'report-a-problem.md': 1,
        }
        for page, count in groups.items():
            with self.subTest(page=page):
                text = site.platform_tabs((ROOT / 'docs/use' / page).read_text(encoding='utf-8'))
                blocks = text.split('<div class="platform-tabs" markdown="1">')[1:]
                self.assertEqual(len(blocks), count)
                for block in blocks:
                    for system in site.SYSTEMS:
                        self.assertEqual(block.count(f'data-system="{system}"'), 1, system)


class Staging(unittest.TestCase):
    def test_links_leaving_the_guides_point_at_the_repository(self):
        with tempfile.TemporaryDirectory() as temporary:
            target = Path(temporary)
            pages = site.stage(ROOT, target, BASE)
            self.assertIn('README.md', pages)
            self.assertFalse((target / 'README.md').exists())
            index = (target / 'index.md').read_text(encoding='utf-8')
            self.assertIn(f']({BASE}/docs/develop/build.md)', index)
            install = (target / 'install.md').read_text(encoding='utf-8')
            self.assertIn('](index.md)', install)
            self.assertNotIn('](README.md', install)
            self.assertNotIn('](../', install)
            for asset in site.ASSETS:
                self.assertTrue((target / 'site-assets' / asset).is_file(), asset)
            self.assertTrue(any((target / 'images').iterdir()))


class Output(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.source = self.root / 'source'
        guides = self.source / site.PAGES
        guides.mkdir(parents=True)
        (guides / 'README.md').write_text('# Guide', encoding='utf-8')
        self.config = self.source / 'mkdocs.yml'
        self.config.write_text('nav:\n  - Guide: index.md\n', encoding='utf-8')
        self.output = self.source / 'site'
        self.files = {'index.html': 'first', 'old.html': 'obsolete'}

    def build(self, *args):
        def mkdocs(command, **kwargs):
            built = Path(command[-1]).parent / 'site'
            built.mkdir()
            for name, data in self.files.items():
                (built / name).write_text(data, encoding='utf-8')

        with unittest.mock.patch.multiple(site, ROOT=self.source, CONFIG=self.config), unittest.mock.patch.object(
            sys, 'argv', ['build_user_site.py', *args]
        ), unittest.mock.patch.object(site.subprocess, 'run', mkdocs):
            site.main()

    def test_output_cannot_replace_the_source_or_an_unrelated_directory(self):
        self.addCleanup(os.chdir, Path.cwd())
        os.chdir(self.source)
        self.output.mkdir()
        sentinel = self.output / 'notes'
        sentinel.write_text('keep', encoding='utf-8')
        for target in ('.', site.PAGES, 'site'):
            with self.subTest(target=target), self.assertRaises(SystemExit):
                self.build('--output', target)
            self.assertEqual(sentinel.read_text(encoding='utf-8'), 'keep')

    def test_output_cannot_follow_a_symlink_even_to_a_previous_build(self):
        self.build()
        link = self.root / 'link'
        link.symlink_to(self.output, target_is_directory=True)
        self.files = {'index.html': 'replacement'}
        with self.assertRaises(SystemExit):
            self.build('--output', str(link))
        self.assertTrue(link.is_symlink())
        self.assertEqual((self.output / 'index.html').read_text(encoding='utf-8'), 'first')

    def test_docs_itself_is_protected_before_manifest_checks(self):
        with self.assertRaisesRegex(SystemExit, 'documentation sources'):
            self.build('--output', str(self.source / 'docs'))

    def test_an_absolute_output_can_use_a_system_or_workspace_alias(self):
        alias = self.root / 'alias'
        alias.symlink_to(self.source, target_is_directory=True)
        self.build('--output', str(alias / 'site'))
        self.assertTrue((self.output / 'index.html').is_file())

    def test_a_link_inside_the_checkout_cannot_redirect_output(self):
        self.addCleanup(os.chdir, Path.cwd())
        os.chdir(self.source)
        link = self.source / 'redirect'
        link.symlink_to(self.root, target_is_directory=True)
        for target in ('redirect/site', str(link / 'site')):
            with self.subTest(target=target), self.assertRaisesRegex(SystemExit, 'symbolic links'):
                self.build('--output', target)
        self.assertFalse((self.root / 'site').exists())

    def test_a_repeat_build_replaces_only_unchanged_output(self):
        self.build('--output', str(self.output))
        self.files = {'index.html': 'second'}
        self.build()
        self.assertFalse((self.output / 'old.html').exists())
        page = self.output / 'index.html'
        self.assertEqual(page.read_text(encoding='utf-8'), 'second')
        for name in ('notes', 'index.html'):
            local = self.output / name
            local.write_text('local work', encoding='utf-8')
            self.build('--check')
            with self.assertRaises(SystemExit):
                self.build()
            self.assertEqual(local.read_text(encoding='utf-8'), 'local work')
            local.unlink()


if __name__ == '__main__':
    unittest.main()
