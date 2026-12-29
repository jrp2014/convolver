#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Behavior tests for maintained documentation's local-link checker."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

CHECKER = Path(__file__).resolve().parents[1] / 'scripts' / 'check_doc_links.py'


class DocumentationLinks(unittest.TestCase):
    def run_check(self, files):
        with tempfile.TemporaryDirectory(prefix='convolver-doc-links-') as tmp:
            root = Path(tmp)
            for name, content in files.items():
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(content, encoding='utf-8')
            return subprocess.run(
                [sys.executable, str(CHECKER), '--root', str(root)], capture_output=True, text=True, check=False
            )

    def test_links_anchors_and_ignored_examples(self):
        result = self.run_check(
            {
                'README.md': '# Home\n[Guide](docs/guide.md#api-foo)\n'
                '[Repeat](docs/guide.md#again-1)\n'
                '[Unicode](docs/guide.md#café)\n'
                '[Space](<docs/a b.md>)\n[Source](src/a.cpp)\n'
                '[HTML](old.html#kept)\n[Web](https://example.invalid)\n'
                '`[not a link](missing-inline)`\n'
                '```md\n[not a link](missing-fenced)\n```\n',
                'docs/guide.md': '# API `foo`\n## Again\n## Again\n## Café\n',
                'docs/a b.md': '# Space\n',
                'src/a.cpp': '// source\n',
                'old.html': '<a name="kept"></a>',
            }
        )
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_only_a_bare_marker_closes_a_fence(self):
        text = '# Home\n```md\n```sh\n[example](missing-example)\n```\n[Missing](absent.md)\n'
        result = self.run_check({'README.md': text})
        self.assertEqual(result.returncode, 1)
        self.assertIn('README.md:6', result.stderr)
        self.assertNotIn('missing-example', result.stderr)

    def test_backtick_in_info_string_does_not_open_a_fence(self):
        # CommonMark: a backtick code fence's info string cannot hold backticks,
        # so an inline triple-backtick code span on a line is not an unclosed fence.
        text = '# Home\n```inline code```\n[Missing](absent.md)\n'
        result = self.run_check({'README.md': text})
        self.assertEqual(result.returncode, 1)
        self.assertIn('README.md:3', result.stderr)
        self.assertIn('absent.md', result.stderr)

    def test_list_indented_fenced_code_block_is_ignored(self):
        text = '# Home\n1. Step:\n\n    ```sh\n    [Not a link](absent.md)\n    ```\n'
        result = self.run_check({'README.md': text})
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_missing_target_and_fragment_are_both_reported(self):
        result = self.run_check(
            {
                'README.md': '# Home\n[Missing](absent.md)\n[Wrong](docs/a.md#missing)\n',
                'docs/a.md': '# Exists\n',
            }
        )
        self.assertEqual(result.returncode, 1)
        self.assertIn('README.md:2', result.stderr)
        self.assertIn('absent.md', result.stderr)
        self.assertIn('README.md:3', result.stderr)
        self.assertIn('missing', result.stderr)

    def test_reference_links_and_same_page_fragments(self):
        result = self.run_check(
            {
                'README.md': '# Home\n[Target][ref]\n[Local](#home)\n\n[ref]: docs/target.md#section\n',
                'docs/target.md': '# Section\n',
            }
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        result = self.run_check({'README.md': '# Home\n[X][ref]\n\n[ref]: missing.md\n'})
        self.assertEqual(result.returncode, 1)
        self.assertIn('missing.md', result.stderr)

    def test_dated_records_excluded_but_linked_targets_checked(self):
        result = self.run_check(
            {
                'README.md': '# Home\n[Old](docs/archive/old.md#record)\n',
                'docs/archive/old.md': '# Record\n[Past](absent.md)\n',
                'docs/historical/old.md': '[Past](absent.md)\n',
                'docs/review-2026-10/old.md': '[Past](absent.md)\n',
            }
        )
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_repository_skills_are_checked(self):
        skill = '.claude/skills/todo-item/SKILL.md'
        files = {
            'README.md': '# Home\n',
            'docs/develop/workflow.md': '# Workflow\n## Before you start\n',
            skill: '---\nname: todo-item\n---\n# Skill\n[Start](../../../docs/develop/workflow.md#before-you-start)\n',
        }
        result = self.run_check(files)
        self.assertEqual(result.returncode, 0, result.stderr)
        files[skill] += '[Renamed](../../../docs/develop/workflow.md#starting)\n'
        result = self.run_check(files)
        self.assertEqual(result.returncode, 1)
        self.assertIn(f'{skill}:6: missing anchor', result.stderr)

    def test_change_fragments_are_checked_from_their_folder(self):
        files = {
            'README.md': '# Home\n',
            'docs/use/guide.md': '# Guide\n## Loading\n',
            'changes/README.md': '# Fragments\n[Guide](../docs/use/guide.md#loading)\n',
            'changes/PLUG-1.md': '# PLUG-1\n## Changed\n- [Guide](../docs/use/guide.md#loading).\n',
        }
        result = self.run_check(files)
        self.assertEqual(result.returncode, 0, result.stderr)
        files['changes/PLUG-1.md'] += '- [From the root](docs/use/guide.md).\n'
        result = self.run_check(files)
        self.assertEqual(result.returncode, 1)
        self.assertIn('changes/PLUG-1.md:4: missing target: docs/use/guide.md', result.stderr)

    def test_example_script_and_test_area_readmes_are_checked(self):
        # DOC-43: a broken link in the first-use examples' README once passed.
        broken = '# Readme\n[Gone](../../README.md#gone)\n'
        for readme in (
            'examples/first-use/README.md',
            'scripts/maintenance/README.md',
            'portable/third_party/pffft/README.md',
            'tests/area/README.md',
        ):
            with self.subTest(readme=readme):
                result = self.run_check(
                    {'README.md': '# Home\n', readme: broken.replace('../../', '../' * readme.count('/'))}
                )
                self.assertEqual(result.returncode, 1)
                self.assertIn(f'{readme}:2: missing anchor', result.stderr)
        # Files kept deeper in a test area (from published releases) are not instructions.
        result = self.run_check({'README.md': '# Home\n', 'tests/area/0.1.0/package/README.md': broken})
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_html_anchors_in_markdown_code_are_not_destinations(self):
        result = self.run_check(
            {
                'README.md': '# Home\n[Fenced](docs/target.md#fenced)\n'
                '[Inline](docs/target.md#inline)\n'
                '[Real](docs/target.md#real)\n'
                '[HTML](page.html#html)\n',
                'docs/target.md': '# Target\n```html\n<a id="fenced"></a>\n```\n'
                '`<a id="inline"></a>`\n<a id="real"></a>\n',
                'page.html': '<div id="html"></div>',
            }
        )
        self.assertEqual(result.returncode, 1)
        self.assertIn('missing anchor: docs/target.md#fenced', result.stderr)
        self.assertIn('missing anchor: docs/target.md#inline', result.stderr)
        self.assertNotIn('missing anchor: docs/target.md#real', result.stderr)
        self.assertNotIn('missing anchor: page.html#html', result.stderr)


if __name__ == '__main__':
    unittest.main()
