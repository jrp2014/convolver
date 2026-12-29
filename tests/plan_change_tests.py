#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline checks of the planner, evaluation and agent interface."""

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
import plan_change

ROOT = Path(__file__).resolve().parents[1]
EVAL = ROOT / 'tests/agent_eval'


class ChangePlan(unittest.TestCase):
    def test_replay(self):
        result = subprocess.run(
            [sys.executable, str(EVAL / 'run.py'), '--json'], capture_output=True, text=True, check=False
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        rows = json.loads(result.stdout)
        self.assertTrue(any(row['historical'] for row in rows))
        self.assertTrue(any(not row['historical'] for row in rows))
        self.assertTrue(all(row['passed'] for row in rows))

    def test_warning_in_lint(self):
        import check_repository

        records = {'changes/CI-3.md': '## Done\n- [x] **CI-3 — Fix.** PR #21'}
        with mock.patch.dict('os.environ', GITHUB_REPOSITORY='test/repo'), mock.patch.object(
            check_repository, 'pull_records', return_value=records
        ) as fetch, mock.patch.object(
            check_repository, 'open_pulls', return_value=[{'number': 22, 'title': 'CI-3'}]
        ), mock.patch.object(check_repository, 'base_ids', return_value=set()), mock.patch('builtins.print') as output:
            self.assertEqual(check_repository.check_open_claims(ROOT, 22), 0)
            fetch.assert_called_once_with('test/repo', 22)
            self.assertIn('::warning::CI-3 in Done should name PR #22', output.call_args_list[0].args[0])

    def test_individual_references(self):
        import check_repository

        text = (
            '## Done\n- [x] **CI-1 — One.** PR #312\n- [x] **CI-2 — Two.** PR\n  #31\n'
            '- [x] **CI-3 — Three.**\n## Changed\n- PR #31\n'
        )
        self.assertEqual(list(check_repository.missing_references(text, 31)), ['CI-1', 'CI-3'])

    def test_review_existing_item(self):
        with self.assertRaises(ValueError):
            plan_change.plan('done', 'DOC')
        with self.assertRaises(ValueError):
            plan_change.plan('allocate', 'DOC-1')
        self.assertEqual(plan_change.plan('new', 'VST3', files=['changes/VST3-21-next.md']), 'changes/VST3-22.md')

    def test_snapshot(self):
        with mock.patch.object(plan_change, 'github', return_value={'object': {'sha': 'abc'}}), mock.patch.object(
            plan_change, 'git', return_value='abc\n'
        ), mock.patch.object(plan_change, 'base_ids', return_value={'CI-2'}) as base, mock.patch.object(
            plan_change, 'open_pulls', return_value=[{'number': 7, 'title': 'CI-3', 'draft': True}]
        ), mock.patch.object(plan_change, 'pull_records', return_value={'changes/CI-4.md': ''}):
            self.assertEqual(plan_change.plan('new', 'CI', **plan_change.snapshot()), 'changes/CI-5.md')
            base.assert_called_once_with(ROOT, 'abc')

    def test_incomplete_snapshot(self):
        with mock.patch.object(plan_change, 'github', return_value={'object': {'sha': 'abc'}}), mock.patch.object(
            plan_change, 'git', return_value='def'
        ):
            self.assertRaisesRegex(ValueError, 'fetch', plan_change.snapshot)
        with mock.patch.object(plan_change, 'github', side_effect=OSError('offline')):
            self.assertRaises(OSError, plan_change.snapshot)

    def test_driver(self):
        with tempfile.TemporaryDirectory() as tmp:
            driver = Path(tmp) / 'driver'
            driver.write_text(
                """#!/usr/bin/env python3
import json,sys
from pathlib import Path
r=json.load(sys.stdin)
assert 'expected' not in r and 'action' not in r['snapshot']
assert not Path('cases.jsonl').exists()
assert 'AGENTS.md' in r['files'] and 'CLAUDE.md' in r['files']
assert '.claude/skills/todo-item/SKILL.md' in r['files']
assert Path('scripts/plan_change.py').is_file()
assert r['system']==Path('system.txt').read_text()
print(json.dumps({'destination':r['result']} if 'result' in r else {'tool':'plan_change','action':'new'}))
""",
                encoding='utf-8',
            )
            driver.chmod(0o700)
            subset = Path(tmp) / 'one.jsonl'
            subset.write_text((EVAL / 'cases.jsonl').read_text(encoding='utf-8').splitlines()[0], encoding='utf-8')
            cmd = [sys.executable, str(EVAL / 'run.py'), '--driver', str(driver), '--cases', str(subset), '--json']
            result = subprocess.run(cmd, capture_output=True, text=True, check=True)
            self.assertTrue(json.loads(result.stdout)[0]['passed'])
            driver.write_text('#!/usr/bin/env python3\nprint("invalid")\n', encoding='utf-8')
            result = subprocess.run(cmd, capture_output=True, text=True, check=False)
            self.assertEqual(result.returncode, 1)
            self.assertFalse(json.loads(result.stdout)[0]['passed'])


if __name__ == '__main__':
    unittest.main()
