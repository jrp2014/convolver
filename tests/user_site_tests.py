# SPDX-License-Identifier: GPL-2.0-or-later
"""The user-guide website's staging (DOC-64), without MkDocs: the nav lists
every page of docs/use/ once, links that leave docs/use/ point at the
repository, README.md becomes the index, and each run of macOS, Windows and
Linux sections is wrapped for the tab script while its headings stay
ordinary Markdown headings."""

import sys
import tempfile
import unittest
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

    def test_install_and_report_a_problem_have_tabs(self):
        for page in ('install.md', 'report-a-problem.md'):
            text = site.platform_tabs((ROOT / 'docs/use' / page).read_text(encoding='utf-8'))
            self.assertEqual(text.count('<div class="platform-tab" '), 3, page)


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


if __name__ == '__main__':
    unittest.main()
