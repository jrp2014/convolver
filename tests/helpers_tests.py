#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for scripts/helpers.py (CI-93), the helpers several scripts share."""

import hashlib
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
import helpers  # noqa: E402

# git without the user's or the system's configuration.
CLEAN = {**os.environ, 'GIT_CONFIG_GLOBAL': os.devnull, 'GIT_CONFIG_NOSYSTEM': '1'}


class GitTests(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.root = Path(self.folder.name)
        subprocess.run(['git', 'init', '-q', '-b', 'main'], cwd=self.root, env=CLEAN, check=True)

    def test_text_and_bytes(self):
        self.assertEqual(helpers.git('symbolic-ref', '--short', 'HEAD', cwd=self.root), 'main\n')
        self.assertEqual(helpers.git('symbolic-ref', '--short', 'HEAD', cwd=self.root, binary=True), b'main\n')

    def test_standard_input(self):
        blob = 'e69de29bb2d1d6434b8b29ae775ad8c2e48c5391'  # The empty file.
        for binary in (False, True):
            with self.subTest(binary=binary):
                answer = helpers.git(
                    'hash-object', '-w', '--stdin', cwd=self.root, input_text='', binary=binary
                ).strip()
                self.assertEqual(answer.decode() if binary else answer, blob)
                found = helpers.git(
                    'cat-file', '--batch-check', cwd=self.root, input_text=blob + '\n', binary=binary
                ).strip()
                self.assertEqual(found.decode() if binary else found, f'{blob} blob 0')

    def test_failure_names_the_command_and_gits_reason(self):
        for binary in (False, True):
            with self.subTest(binary=binary), self.assertRaises(helpers.GitError) as raised:
                helpers.git('rev-parse', '--verify', 'no-such-branch', cwd=self.root, binary=binary)
            # git's own words, in the last line it wrote (they vary with its language).
            message = str(raised.exception)
            self.assertTrue(message.startswith('git rev-parse --verify no-such-branch failed: '), message)
            self.assertNotIn('\n', message)
            self.assertNotIn('exit status', message)
            self.assertIsInstance(raised.exception, RuntimeError)

    def test_failure_without_a_message_gives_the_exit_status(self):
        with self.assertRaises(helpers.GitError) as raised:
            helpers.git('rev-parse', '--verify', '--quiet', 'no-such-branch', cwd=self.root)
        self.assertEqual(str(raised.exception), 'git rev-parse --verify --quiet no-such-branch failed: exit status 1')

    def test_timeout(self):
        with self.assertRaises(subprocess.TimeoutExpired):
            helpers.git('hash-object', '--stdin', cwd=self.root, timeout=0)


class Sha256Tests(unittest.TestCase):
    def test_matches_hashlib_across_blocks(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'data.bin'
            data = bytes(range(256)) * 5000  # Longer than one megabyte block.
            path.write_bytes(data)
            expected = hashlib.sha256(data).hexdigest()
            self.assertEqual(helpers.sha256(path), expected)
            self.assertEqual(helpers.sha256(str(path)), expected)
            path.write_bytes(b'')
            self.assertEqual(helpers.sha256(path), hashlib.sha256(b'').hexdigest())


class VersionTests(unittest.TestCase):
    def test_versions(self):
        self.assertEqual(helpers.version_tuple('1.2.10'), (1, 2, 10))
        self.assertEqual(helpers.version_tuple('0.0.0'), (0, 0, 0))
        for text in ('1.2', '1.2.3.4', '01.2.3', '1.02.3', '1.2.03', 'v1.2.3', '1.2.3 ', '1.2.x', '', None):
            with self.subTest(text=text):
                self.assertIsNone(helpers.version_tuple(text))


if __name__ == '__main__':
    unittest.main()
