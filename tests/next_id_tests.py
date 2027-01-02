#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests of scripts/next_id.py, without GitHub."""

import contextlib
import io
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
import next_id


class NextId(unittest.TestCase):
    def test_the_highest_number_counts(self):
        self.assertEqual(next_id.next_id('CI', {'CI-9', 'CI-10', 'TEST-44'}), 'CI-11')
        self.assertEqual(next_id.next_id('NEW', {'CI-9'}), 'NEW-1')
        for group in ('CI-9', 'ci', ''):
            self.assertRaisesRegex(ValueError, 'group', next_id.next_id, group, set())

    def taken(self, main='abc'):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / 'changes').mkdir()
            (root / 'changes/VST3-21-step2.md').touch()
            with mock.patch.multiple(
                next_id,
                github=mock.Mock(return_value={'object': {'sha': 'abc'}}),
                git=mock.Mock(return_value=main + '\n'),
                base_ids=mock.Mock(return_value={'CI-2'}),
                open_pulls=mock.Mock(return_value=[{'number': 7, 'title': 'CI-3: a draft', 'draft': True}]),
                pull_records=mock.Mock(return_value={'changes/CI-4.md': ''}),
            ):
                return next_id.taken_ids(root)

    def test_main_this_branch_and_open_pull_requests_count(self):
        self.assertEqual(self.taken(), {'CI-2', 'CI-3', 'CI-4', 'VST3-21'})

    def test_an_old_main_is_refused(self):
        self.assertRaisesRegex(ValueError, 'git fetch origin main', self.taken, 'old')

    def test_no_suggestion_without_github(self):
        errors = io.StringIO()
        with mock.patch.object(next_id, 'github', side_effect=OSError('offline')), contextlib.redirect_stderr(errors):
            self.assertEqual(next_id.main(['CI']), 1)
        self.assertIn('No ID suggested: offline', errors.getvalue())


if __name__ == '__main__':
    unittest.main()
