#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Behaviour tests for scripts/fold_changes.py (DOC-20), on small synthetic trees."""

import contextlib
import importlib.util
import io
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

# A commit hook can point fixture Git commands at the caller's index or worktree.
for key in [key for key in os.environ if key.startswith('GIT_')]:
    del os.environ[key]

SCRIPT = Path(__file__).resolve().parents[1] / 'scripts' / 'fold_changes.py'
SPEC = importlib.util.spec_from_file_location('fold_changes', SCRIPT)
fold_changes = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(fold_changes)
SPDX_MD = '<!-- SPDX-License-Identifier: GPL-2.0-or-later -->\n'

CHANGELOG = SPDX_MD + (
    '# Changelog\n\n## [Unreleased]\n\n### Changed\n\n- Old change (PLUG-1).\n\n'
    '### For contributors\n\n- Old tooling (CI-1).\n\n## [0.1.0] - 2026-11-01\n\n### Fixed\n\n- Released fix.\n'
)
TODO = SPDX_MD + (
    '# TODO\n\n## Open\n\n- [ ] **PLUG-3 — Open.** Open.\n\n## Done\n\nFinished items move out.\n\n'
    'Items finished since then are listed here, one line each, until the next\nmove to the archive.\n\n'
    '- [x] **PLUG-1 — First.** 1 November 2026.\n'
)
DECISIONS = SPDX_MD + (
    '# Decisions\n\n## Direction\n\n- **1 November 2026.** Old direction.\n  Continued.\n\n'
    '## Releases\n\n- **1 November 2026.** Old release.\n\n## Documentation\n\n- **2 November 2026.** Old docs.\n'
)
LOOK = SPDX_MD + (
    '# What to look at in a host\n\nFor the tester.\n\n## To look at\n\nEach entry ends with a question.\n'
)


def fragment(title, body):
    return SPDX_MD + f'# {title}\n\n' + body


class FoldChanges(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._template_dir = tempfile.TemporaryDirectory(prefix='convolver-fold-template-')
        template = Path(cls._template_dir.name)
        for name, text in (
            ('CHANGELOG.md', CHANGELOG),
            ('TODO.md', TODO),
            ('docs/project/decisions.md', DECISIONS),
            ('docs/project/host-look.md', LOOK),
            ('changes/README.md', SPDX_MD + '# Change fragments\n'),
        ):
            path = template / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding='utf-8')
        stamp = {**os.environ, 'GIT_AUTHOR_DATE': '2026-11-01T00:00:00Z', 'GIT_COMMITTER_DATE': '2026-11-01T00:00:00Z'}
        for args in (
            ('init', '-b', 'main'),
            ('config', 'user.name', 'Fold test'),
            ('config', 'user.email', 'fold@example.invalid'),
            ('config', 'commit.gpgsign', 'false'),
            ('add', '.'),
            # Detached maintenance can remove its lock while setUp copies the template.
            ('-c', 'maintenance.auto=false', 'commit', '-m', 'Records'),
        ):
            subprocess.run(['git', *args], cwd=template, text=True, capture_output=True, check=True, env=stamp)
        cls._template = template

    @classmethod
    def tearDownClass(cls):
        cls._template_dir.cleanup()

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='convolver-fold-')
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / 'repo'
        shutil.copytree(self._template, self.root)

    def git(self, *args, env=None):
        return subprocess.run(['git', *args], cwd=self.root, text=True, capture_output=True, check=True, env=env)

    def commit(self, message, date):
        self.git('add', '.')
        stamp = {'GIT_AUTHOR_DATE': date, 'GIT_COMMITTER_DATE': date}
        self.git('commit', '-m', message, env={**os.environ, **stamp})

    def write(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8')

    def read(self, name):
        return (self.root / name).read_text(encoding='utf-8')

    def run_fold(self, *args, ok=True):
        stdout, stderr = io.StringIO(), io.StringIO()
        code = 0
        with contextlib.ExitStack() as stack:
            stack.enter_context(mock.patch.object(sys, 'argv', [str(SCRIPT), '--root', str(self.root), *args]))
            stack.enter_context(contextlib.redirect_stdout(stdout))
            stack.enter_context(contextlib.redirect_stderr(stderr))
            try:
                status = fold_changes.main()
                if isinstance(status, int):
                    code = status
            except SystemExit as stop:
                if isinstance(stop.code, int):
                    code = stop.code
                elif stop.code:
                    stderr.write(str(stop.code) + '\n')
                    code = 1
        result = subprocess.CompletedProcess([str(SCRIPT), *args], code, stdout.getvalue(), stderr.getvalue())
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        return result

    def test_cli_subprocess_entrypoint(self):
        result = subprocess.run(
            [sys.executable, str(SCRIPT), '--root', str(self.root), '--check'],
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_no_fragments_changes_nothing(self):
        self.run_fold('--check')
        self.assertIn('No change fragments', self.run_fold().stdout)
        self.assertEqual(self.read('CHANGELOG.md'), CHANGELOG)

    def test_fold_places_entries_in_merge_order_and_deletes_fragments(self):
        self.write(
            'changes/PLUG-3.md',
            fragment(
                'PLUG-3',
                '## Changed\n\n- Earlier change (PLUG-3), [guide](../docs/use/guide.md#a).\n  Continued.\n\n'
                '## Done\n\n- [x] **PLUG-3 — Open.** 20 November 2026, PR #3.\n\n'
                '## Decisions: Direction\n\n- **20 November 2026.** Earlier direction. See '
                '[workflow](../docs/develop/workflow.md#while-working), [web](https://example.invalid/x).\n',
            ),
        )
        self.commit('PLUG-3', '2026-11-20T00:00:00Z')
        self.write(
            'changes/CI-2-tools.md',
            fragment(
                'CI-2',
                '## For contributors\n\n- Later tooling (CI-2).\n\n## Fixed\n\n- New fix (CI-2).\n\n'
                '## Done\n\n- [x] **CI-2 — Tools.** 21 November 2026, PR #4.\n\n'
                '## Decisions: Releases\n\n- **21 November 2026.** Later release.\n\n'
                '## Decisions: Direction\n\n- **21 November 2026.** Later direction.\n',
            ),
        )
        self.commit('CI-2', '2026-11-21T00:00:00Z')
        self.run_fold('--check')
        self.run_fold()
        self.assertEqual(sorted(p.name for p in (self.root / 'changes').iterdir()), ['README.md'])
        changelog = self.read('CHANGELOG.md')
        self.assertIn(
            '### Changed\n\n- Earlier change (PLUG-3), [guide](docs/use/guide.md#a).\n  Continued.\n'
            '- Old change (PLUG-1).\n\n### Fixed\n\n- New fix (CI-2).\n\n'
            '### For contributors\n\n- Later tooling (CI-2).\n- Old tooling (CI-1).\n\n## [0.1.0]',
            changelog,
        )
        todo = self.read('TODO.md')
        self.assertIn(
            'move to the archive.\n\n- [x] **CI-2 — Tools.** 21 November 2026, PR #4.\n'
            '- [x] **PLUG-3 — Open.** 20 November 2026, PR #3.\n- [x] **PLUG-1 — First.**',
            todo,
        )
        decisions = self.read('docs/project/decisions.md')
        self.assertIn(
            '- **1 November 2026.** Old direction.\n  Continued.\n- **20 November 2026.** Earlier direction. See '
            '[workflow](../develop/workflow.md#while-working), [web](https://example.invalid/x).\n'
            '- **21 November 2026.** Later direction.\n\n## Releases\n\n'
            '- **21 November 2026.** Later release.\n- **1 November 2026.** Old release.\n',
            decisions,
        )
        # Each page still ends with exactly one newline.
        for text in (changelog, todo, decisions):
            self.assertTrue(text.endswith('\n') and not text.endswith('\n\n'))

    def test_fold_takes_finished_items_out_of_todo_and_says_what_is_left(self):
        # DOC-113: pull requests leave TODO.md alone, so folding removes the
        # open item a fragment finished and reports what only a person can edit.
        self.write(
            'TODO.md',
            SPDX_MD
            + (
                '# TODO\n\n## Order\n\n| Group | Items |\n| --- | --- |\n| Windows | **PLUG-3**, **PLUG-4** |\n'
                '| Later | **PLUG-30** |\n\n## Open\n\n'
                '- [ ] **PLUG-3 — Open.** Open,\n  on two lines.\n'
                '- [ ] **PLUG-4 — Half.** **Remains:** the window. Follows PLUG-3.\n'
                '- [ ] **PLUG-30 — Other.** Open.\n\n## Only one\n\n- [ ] **PLUG-5 — Alone.** Open.\n\n'
                '## Done\n\nItems finished since then are listed here, one line each.\n\n'
                '- [x] **PLUG-1 — First.** 1 November 2026. Before PLUG-3.\n'
            ),
        )
        self.commit('TODO', '2026-11-19T00:00:00Z')
        self.write('changes/PLUG-3.md', fragment('PLUG-3', '## Done\n\n- [x] **PLUG-3 — Open.** 20 November 2026.\n'))
        self.write('changes/PLUG-4-step2.md', fragment('PLUG-4', '## Changed\n\n- The engine half (PLUG-4).\n'))
        self.write(
            'changes/PLUG-5.md',
            fragment('PLUG-5', '## Done\n\n- [x] **PLUG-5 — Alone.** 20 November 2026.\n'),
        )
        # An item added and finished by one pull request was never open in TODO.
        self.write('changes/CI-9.md', fragment('CI-9', '## Done\n\n- [x] **CI-9 — New.** 20 November 2026.\n'))
        self.commit('Fragments', '2026-11-20T00:00:00Z')
        result = self.run_fold()
        todo = self.read('TODO.md')
        self.assertIn(
            '## Open\n\n- [ ] **PLUG-4 — Half.** **Remains:** the window. Follows PLUG-3.\n'
            '- [ ] **PLUG-30 — Other.** Open.\n\n## Only one\n\n## Done\n',
            todo,
        )
        for line in ('- [x] **PLUG-3 — Open.** 20 November', '- [x] **PLUG-5 — Alone.**', '- [x] **CI-9 — New.**'):
            self.assertIn(line, todo)
        self.assertNotIn('on two lines', todo)
        self.assertIn('Left to edit by hand before committing:', result.stdout)
        # The table row and the other item's text, not PLUG-30 and not the done list.
        self.assertIn('TODO.md:8 still names PLUG-3, which is finished: rewrite or remove the mention', result.stdout)
        self.assertIn('TODO.md:13 still names PLUG-3, which is finished', result.stdout)
        self.assertEqual(result.stdout.count('still names'), 2, result.stdout)
        self.assertIn(
            'changes/PLUG-4-step2.md advanced PLUG-4, which stays open: '
            'check that its Remains in TODO.md says what is left',
            result.stdout,
        )
        self.assertEqual(result.stdout.count('advanced'), 1, result.stdout)

    def test_fold_with_nothing_left_by_hand_says_so_by_omission(self):
        self.write('changes/CI-9.md', fragment('CI-9', '## Done\n\n- [x] **CI-9 — New.** 20 November 2026.\n'))
        self.commit('CI-9', '2026-11-20T00:00:00Z')
        self.assertNotIn('Left to edit by hand', self.run_fold().stdout)
        self.assertIn('- [ ] **PLUG-3 — Open.** Open.\n', self.read('TODO.md'))

    def test_links_inside_inline_code_are_kept_as_written(self):
        self.write(
            'changes/CI-3.md',
            fragment(
                'CI-3',
                '## For contributors\n\n- Write `[guide](../docs/use/guide.md)` in a fragment (CI-3); see '
                '[guide](../docs/use/guide.md#a), [`guide`](../docs/use/guide.md#b) and ``a `[b](../c.md)` d``.\n',
            ),
        )
        self.commit('CI-3', '2026-11-22T00:00:00Z')
        self.run_fold()
        self.assertIn(
            '- Write `[guide](../docs/use/guide.md)` in a fragment (CI-3); see [guide](docs/use/guide.md#a), '
            '[`guide`](docs/use/guide.md#b) and ``a `[b](../c.md)` d``.\n',
            self.read('CHANGELOG.md'),
        )

    def test_uncommitted_fragment_folds_last(self):
        self.write('changes/PLUG-5.md', fragment('PLUG-5', '## Changed\n\n- Uncommitted (PLUG-5).\n'))
        self.write('changes/PLUG-4.md', fragment('PLUG-4', '## Changed\n\n- Committed (PLUG-4).\n'))
        self.git('add', 'changes/PLUG-4.md')
        self.git('commit', '-m', 'PLUG-4')
        self.run_fold()
        self.assertIn('- Uncommitted (PLUG-5).\n- Committed (PLUG-4).\n- Old change', self.read('CHANGELOG.md'))

    def test_malformed_fragments_are_refused_before_anything_changes(self):
        cases = {
            'changes/plug-3.md': (fragment('PLUG-3', '## Changed\n\n- Entry.\n'), 'name a fragment after its TODO ID'),
            'changes/PLUG-6.md': (fragment('PLUG-6', '## Improved\n\n- Entry.\n'), 'unknown section "Improved"'),
            'changes/PLUG-7.md': (fragment('PLUG-7', '## Changed\n\n'), 'section "Changed" is empty'),
            'changes/PLUG-8.md': (fragment('PLUG-8', '## Changed\n\nProse.\n'), 'only list entries'),
            'changes/PLUG-12.md': (
                fragment('PLUG-12', '## Changed\n\n- Entry.\n<!-- note -->\n'),
                'only list entries',
            ),
            'changes/PLUG-13.md': (
                fragment('PLUG-13', '## Changed\n\n- [Entry][ref].\n  [ref]: docs/a.md\n'),
                'use inline links',
            ),
            'changes/PLUG-9.md': (fragment('PLUG-9', '## Done\n\n- PLUG-9 finished.\n'), 'not a ticked TODO line'),
            'changes/PLUG-14.md': (
                fragment('PLUG-14', '## Changed\n\n- [x] **PLUG-14 — Misplaced.** 21 November 2026.\n'),
                'is a TODO line under "Changed"',
            ),
            'changes/PLUG-10.md': (SPDX_MD + '## Changed\n\n- Entry.\n', 'start with a "# " title'),
            'changes/PLUG-15.md': (
                fragment('PLUG-15', '## Host look\n\n- In REAPER, open the window. Is it there?\n'),
                'must start with its TODO ID and a colon',
            ),
            'changes/PLUG-16.md': (
                fragment('PLUG-16', '## Host look\n\n- PLUG-16: In REAPER, open the window and look.\n'),
                'must end with the question',
            ),
            'changes/PLUG-17.md': (
                fragment('PLUG-17', '## Host look\n\n- PLUG-17: Open [the window](../docs/use/plugins.md). There?\n'),
                'use plain text',
            ),
            'changes/PLUG-18.md': (
                fragment('PLUG-18', '## Host look\n\n- PLUG-18: Choose `filter.cfg`. Does it load?\n'),
                'use plain text',
            ),
            'changes/PLUG-20.md': (
                fragment('PLUG-20', '## Host look\n\n- PLUG-20: Press **Space**. Does the other filter play?\n'),
                'use plain text',
            ),
            'changes/PLUG-21.md': (
                fragment('PLUG-21', '## Host look\n\n- PLUG-21: Press *Space*. Does the other filter play?\n'),
                'use plain text',
            ),
            'changes/PLUG-22.md': (
                fragment('PLUG-22', '## Host look\n\n- PLUG-22: Press <b>Space</b>. Does the other filter play?\n'),
                'use plain text',
            ),
            'changes/PLUG-19.md': (
                fragment('PLUG-19', '## Host look\n\n- PLUG-19: ' + 'Look again. ' * 60 + 'Is it so?\n'),
                'characters long',
            ),
            'changes/PLUG-23.md': (
                fragment('PLUG-23', '## Host look\n\n- PLUG-23: Deeper check voice-over: new names. Spoken?\n'),
                'names no deeper check of the smoke test',
            ),
            'changes/PLUG-24.md': (
                fragment(
                    'PLUG-24', '## Host look\n\n- PLUG-24: Deeper checks keyboard, voiceover: new row. Reached?\n'
                ),
                'with NAME one of manual-undo, list-rates',
            ),
            'changes/PLUG-25.md': (
                fragment('PLUG-25', '## Host look\n\n- PLUG-25: deeper check keyboard. Is the new row reached?\n'),
                'write "ID: Deeper check NAME: what changed. Question?"',
            ),
            'changes/PLUG-11.md': (
                fragment('PLUG-11', '## Decisions: Licences\n\n- **1 November 2026.** Entry.\n'),
                'names no "## Licences" section',
            ),
        }
        for name, (text, message) in cases.items():
            with self.subTest(name=name):
                self.write(name, text)
                for mode in (('--check',), ()):
                    result = self.run_fold(*mode, ok=False)
                    self.assertIn(message, result.stderr)
                self.assertEqual(self.read('CHANGELOG.md'), CHANGELOG)
                self.assertTrue((self.root / name).exists())
                (self.root / name).unlink()

    def test_merged_branch_fragment_is_dated_by_its_merge(self):
        # Written on a branch before PLUG-4 reached main, merged after it.
        self.git('checkout', '-q', '-b', 'branch')
        self.write('changes/PLUG-5.md', fragment('PLUG-5', '## Changed\n\n- Merged later (PLUG-5).\n'))
        self.commit('PLUG-5', '2026-11-10T00:00:00Z')
        self.git('checkout', '-q', 'main')
        self.write('changes/PLUG-4.md', fragment('PLUG-4', '## Changed\n\n- Merged first (PLUG-4).\n'))
        self.commit('PLUG-4', '2026-11-11T00:00:00Z')
        date = '2026-11-12T00:00:00Z'
        self.git(
            'merge',
            '-q',
            '--no-ff',
            '-m',
            'Merge PLUG-5',
            'branch',
            env={**os.environ, 'GIT_AUTHOR_DATE': date, 'GIT_COMMITTER_DATE': date},
        )
        self.run_fold()
        self.assertIn('- Merged later (PLUG-5).\n- Merged first (PLUG-4).\n- Old change', self.read('CHANGELOG.md'))

    def test_refreshed_branch_dates_fragments_by_their_arrival_on_main(self):
        # The release-notes branch starts before PLUG-9 and PLUG-4 reach
        # main, then merges main in: both arrive through that one merge.
        self.git('checkout', '-q', '-b', 'notes')
        self.write('notes.txt', 'release notes\n')
        self.commit('Notes', '2026-11-05T00:00:00Z')
        self.git('checkout', '-q', 'main')
        self.write('changes/PLUG-9.md', fragment('PLUG-9', '## Changed\n\n- Reached main first (PLUG-9).\n'))
        self.commit('PLUG-9', '2026-11-10T00:00:00Z')
        self.write('changes/PLUG-4.md', fragment('PLUG-4', '## Changed\n\n- Reached main second (PLUG-4).\n'))
        self.commit('PLUG-4', '2026-11-11T00:00:00Z')
        self.git('update-ref', 'refs/remotes/origin/main', 'main')
        self.git('checkout', '-q', 'notes')
        date = '2026-11-12T00:00:00Z'
        self.git(
            'merge',
            '-q',
            '--no-ff',
            '-m',
            'Merge main',
            'main',
            env={**os.environ, 'GIT_AUTHOR_DATE': date, 'GIT_COMMITTER_DATE': date},
        )
        self.run_fold()
        self.assertIn(
            '- Reached main second (PLUG-4).\n- Reached main first (PLUG-9).\n- Old change', self.read('CHANGELOG.md')
        )

    def test_shallow_clone_is_refused(self):
        self.write('changes/PLUG-4.md', fragment('PLUG-4', '## Changed\n\n- Entry (PLUG-4).\n'))
        self.commit('PLUG-4', '2026-11-11T00:00:00Z')
        self.write('later.txt', 'later\n')
        self.commit('Later', '2026-11-12T00:00:00Z')
        clone = Path(self.temp.name) / 'shallow'
        subprocess.run(
            ['git', 'clone', '-q', '--depth=1', self.root.as_uri(), str(clone)], check=True, capture_output=True
        )
        self.root = clone
        self.run_fold('--check')
        self.assertIn('shallow clone', self.run_fold(ok=False).stderr)
        self.assertTrue((clone / 'changes/PLUG-4.md').exists())
        self.assertEqual(self.read('CHANGELOG.md'), CHANGELOG)

    def test_host_look_entries_gather_in_merge_order_as_they_were_written(self):
        first = '- PLUG-3: In REAPER, drop a filter for another rate on the window.\n  Does the echo play on?\n'
        second = '- CI-2, PLUG-4: Reopen the project. Is the window the size you left it?\n'
        self.write(
            'changes/PLUG-3.md', fragment('PLUG-3', '## Changed\n\n- A change (PLUG-3).\n\n## Host look\n\n' + first)
        )
        self.commit('PLUG-3', '2026-11-20T00:00:00Z')
        self.write('changes/CI-2.md', fragment('CI-2', '## Host look\n\n' + second))
        self.commit('CI-2', '2026-11-21T00:00:00Z')
        self.assertIn('2 change fragment(s) are well formed', self.run_fold('--check').stdout)
        result = self.run_fold()
        self.assertEqual(self.read('docs/project/host-look.md'), LOOK + '\n' + first + second)
        self.assertIn('docs/project/host-look.md', result.stdout)
        self.assertNotIn('more than the 10', result.stdout)
        self.assertNotIn('Host look', self.read('CHANGELOG.md'))
        # A second fold adds below what is there.
        third = '- PLUG-5: Press Space in the window. Does the other filter play?\n'
        self.write('changes/PLUG-5.md', fragment('PLUG-5', '## Host look\n\n' + third))
        self.run_fold()
        self.assertEqual(self.read('docs/project/host-look.md'), LOOK + '\n' + first + second + third)

    def test_a_fold_without_host_look_leaves_the_page_alone_even_when_it_is_missing(self):
        (self.root / 'docs/project/host-look.md').unlink()
        self.write('changes/PLUG-3.md', fragment('PLUG-3', '## Changed\n\n- A change (PLUG-3).\n'))
        self.run_fold()
        self.assertFalse((self.root / 'docs/project/host-look.md').exists())

    def test_host_look_needs_its_page_and_section(self):
        self.write('changes/PLUG-3.md', fragment('PLUG-3', '## Host look\n\n- PLUG-3: Open the window. Is it there?\n'))
        self.write('docs/project/host-look.md', SPDX_MD + '# What to look at in a host\n\n## Something else\n')
        for mode in (('--check',), ()):
            self.assertIn('no "## To look at" section', self.run_fold(*mode, ok=False).stderr)
        # The smoke test reads that section, so the page needs it with no fragment about too.
        (self.root / 'changes/PLUG-3.md').rename(self.root / 'kept.md')
        self.assertIn('no "## To look at" section', self.run_fold('--check', ok=False).stderr)
        (self.root / 'kept.md').rename(self.root / 'changes/PLUG-3.md')
        (self.root / 'docs/project/host-look.md').unlink()
        self.assertIn('docs/project/host-look.md: missing', self.run_fold('--check', ok=False).stderr)
        self.assertTrue((self.root / 'changes/PLUG-3.md').exists())

    def test_a_list_longer_than_a_release_asks_is_left_to_shorten_by_hand(self):
        entries = ''.join(f'- PLUG-{number}: Open view {number}. Is it drawn?\n' for number in range(20, 31))
        self.write('changes/PLUG-3.md', fragment('PLUG-3', '## Host look\n\n' + entries))
        result = self.run_fold()
        self.assertIn('now has 11 entries; the release-notes pull request brings it to 10 at most', result.stdout)
        # Ten are a release's list as it is, and the fold moves entries as they were written.
        self.assertEqual(self.read('docs/project/host-look.md'), LOOK + '\n' + entries)
        self.setUp()
        self.write('changes/PLUG-3.md', fragment('PLUG-3', '## Host look\n\n' + entries[: entries.rindex('- PLUG-30')]))
        result = self.run_fold()
        self.assertNotIn('release-notes pull request', result.stdout)
        self.assertIn('and docs/project/host-look.md', result.stdout)

    def test_an_entry_may_name_a_deeper_check_the_smoke_test_has(self):
        # HOST-31, step 7: the smoke test works the named check's own steps in
        # place of asking the entry, and reads the name as this does.
        names = fold_changes.deeper_checks()
        self.assertEqual(len(names), len(set(names)))
        self.assertIn('voiceover', names)
        for name in names:
            entry = f'- PLUG-3, PLUG-4: Deeper check {name}: the row moved. Is it right?'
            self.assertEqual(fold_changes.look_problem(entry), '', name)
        # Words about a deeper look that do not set out to name a check are an ordinary entry.
        self.assertEqual(fold_changes.look_problem('- PLUG-3: Look deeper: check the row. Is it right?'), '')
        self.write(
            'changes/PLUG-3.md',
            fragment('PLUG-3', '## Host look\n\n- PLUG-3: Deeper check keyboard: a new row. Does Tab reach it?\n'),
        )
        self.run_fold('--check')

    def test_an_entry_may_be_as_long_as_the_form_says_and_no_longer(self):
        start = 'PLUG-3: '
        for length, ok in ((600, True), (601, False)):
            with self.subTest(length=length):
                text = start + 'x' * (length - len(start) - 1) + '?'
                self.write('changes/PLUG-3.md', fragment('PLUG-3', f'## Host look\n\n- {text}\n'))
                result = self.run_fold('--check', ok=ok)
                self.assertEqual('601 characters long' in result.stderr, not ok)

    def test_the_page_is_checked_where_it_stands_as_the_smoke_test_reads_it(self):
        # The release-notes pull request edits the list by hand: what the
        # tester is then asked is checked too, with no fragment about.
        good = (
            '- PLUG-3: Close the window and open it again.\n'
            '    Is it the size you left it?\n'
            'Prose after the list is no part of an entry.\n'
        )
        self.write('docs/project/host-look.md', LOOK + '\n' + good)
        self.assertIn('0 change fragment(s) are well formed', self.run_fold('--check').stdout)
        for bad, message in (
            ('- PLUG-3: Close the window and open it again.\n\n  Is it the size you left it?\n', 'must end with'),
            ('- Close the window and open it again. Is it the size you left it?\n', 'must start with its TODO ID'),
        ):
            with self.subTest(bad=bad):
                self.write('docs/project/host-look.md', LOOK + '\n' + bad)
                result = self.run_fold('--check', ok=False)
                self.assertIn('docs/project/host-look.md: "', result.stderr)
                self.assertIn(message, result.stderr)

    def test_the_smoke_test_reads_the_page_as_this_check_does(self):
        # Two programs read the page: this check, which says an entry can be
        # asked, and scripts/mac_smoke.sh, which asks it. Lines indented more
        # deeply, a blank line and prose after the list must mean the same to both.
        page = (
            '# What to look at\n\n## To look at\n\nProse before.\n\n'
            '- PLUG-140: Close the window and open it again.\n'
            '    Is it the size you left it?\n'
            '- PLUG-141: Press Space.\n  Does the other filter play,\n   at once?\n'
            'Prose straight after an entry ends it.\n'
            '  So this indented line is no part of it.\n'
            '- PLUG-142: Open the menu.\n\n  A line after a blank one is no part of it.\n'
            '- PLUG-145: Open the other menu.\n One space is not a continuation.\n'
            '- PLUG-143: The last one. Is it asked?\n\n## Elsewhere\n\n- PLUG-144: Not this?\n'
        )
        self.write('page.md', page)
        smoke = SCRIPT.parent / 'mac_smoke.sh'
        read = subprocess.run(
            ['bash', '-c', 'source "$1"; look_entries "$2"', 'bash', str(smoke), str(self.root / 'page.md')],
            check=True,
            capture_output=True,
            text=True,
        ).stdout.splitlines()
        self.assertEqual(
            read,
            [
                'PLUG-140: Close the window and open it again. Is it the size you left it?',
                'PLUG-141: Press Space. Does the other filter play, at once?',
                'PLUG-142: Open the menu.',
                'PLUG-145: Open the other menu.',
                'PLUG-143: The last one. Is it asked?',
            ],
        )
        checked = fold_changes.page_look_entries(page.splitlines())
        self.assertEqual([entry[2:] for entry in checked], read)

    def test_a_fold_without_host_look_does_not_name_the_page(self):
        self.write('changes/PLUG-3.md', fragment('PLUG-3', '## Changed\n\n- A change (PLUG-3).\n'))
        result = self.run_fold()
        self.assertIn('into CHANGELOG.md, TODO.md and docs/project/decisions.md;', result.stdout)

    def test_missing_group_is_created_in_order(self):
        self.write('changes/PLUG-3.md', fragment('PLUG-3', '## Added\n\n- New feature (PLUG-3).\n'))
        self.run_fold()
        self.assertIn(
            '## [Unreleased]\n\n### Added\n\n- New feature (PLUG-3).\n\n### Changed\n', self.read('CHANGELOG.md')
        )

    def test_fenced_heading_does_not_end_section_and_absent_done_id_still_flags_mentions(self):
        self.write(
            'TODO.md',
            SPDX_MD + '# TODO\n\n## Order\n\n- Follows PLUG-9.\n\n## Open\n\n'
            '- [ ] **PLUG-3 — Open.** Example:\n  ```md\n  ## Done\n  ```\n\n'
            '## Done\n\n- [x] **PLUG-1 — First.** 1 November 2026.\n',
        )
        self.commit('TODO with fence', '2026-11-19T00:00:00Z')
        self.write('changes/PLUG-9.md', fragment('PLUG-9', '## Done\n\n- [x] **PLUG-9 — Already gone.** 20 Nov.\n'))
        self.commit('PLUG-9', '2026-11-20T00:00:00Z')
        result = self.run_fold()
        self.assertIn('still names PLUG-9', result.stdout)
        todo = self.read('TODO.md')
        self.assertIn('## Done\n\n- [x] **PLUG-9 — Already gone.**', todo)
        self.assertIn('  ```md\n  ## Done\n  ```', todo)


if __name__ == '__main__':
    unittest.main()
