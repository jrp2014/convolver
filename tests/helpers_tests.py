#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for scripts/helpers.py (CI-93), the helpers several scripts share."""

import hashlib
import http.client
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
import helpers  # noqa: E402

# A commit hook exports GIT_INDEX_FILE (and, in a linked worktree, GIT_DIR),
# and git -c exports GIT_CONFIG_PARAMETERS; left in place, the scratch
# repositories' commands would reach the real one. Nothing here needs them.
for name in [name for name in os.environ if name.startswith('GIT_')]:
    del os.environ[name]

# git without the user's or the system's configuration, with an author.
CLEAN = {
    'GIT_CONFIG_GLOBAL': os.devnull,
    'GIT_CONFIG_NOSYSTEM': '1',
    'GIT_AUTHOR_NAME': 'Test',
    'GIT_AUTHOR_EMAIL': 'test@example.com',
    'GIT_COMMITTER_NAME': 'Test',
    'GIT_COMMITTER_EMAIL': 'test@example.com',
}


class GitTests(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.root = Path(self.folder.name)
        patcher = mock.patch.dict(os.environ, CLEAN)
        patcher.start()
        self.addCleanup(patcher.stop)
        helpers.git('init', '-q', '-b', 'main', cwd=self.root)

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

    def test_failure_without_a_message_gives_the_exit_status(self):
        with self.assertRaises(helpers.GitError) as raised:
            helpers.git('rev-parse', '--verify', '--quiet', 'no-such-branch', cwd=self.root)
        self.assertEqual(str(raised.exception), 'git rev-parse --verify --quiet no-such-branch failed: exit status 1')

    def test_failure_keeps_the_reason_and_leaves_out_hints(self):
        # A push that main has moved past: git's last lines are hints, and
        # the reason (rejected, fetch first) comes before them.
        remote, other = self.root / 'remote.git', self.root / 'other'
        helpers.git('init', '-q', '--bare', '-b', 'main', str(remote))
        helpers.git('clone', '-q', str(remote), str(other))
        for folder in (self.root, other):
            helpers.git('commit', '-q', '--allow-empty', '-m', folder.name, cwd=folder)
        helpers.git('push', '-q', 'origin', 'main', cwd=other)
        helpers.git('remote', 'add', 'origin', str(remote), cwd=self.root)
        pushed = subprocess.run(
            ['git', 'push', 'origin', 'main'], cwd=self.root, capture_output=True, text=True, check=False
        )
        self.assertIn('hint:', pushed.stderr)  # What the message must leave out.
        with self.assertRaises(helpers.GitError) as raised:
            helpers.git('push', '--atomic', 'origin', 'main', cwd=self.root)
        message = str(raised.exception)
        self.assertTrue(message.startswith('git push --atomic origin main failed: '), message)
        self.assertIn('[rejected]', message)
        self.assertNotIn('hint:', message)
        self.assertNotIn('\n', message)

    def test_timeout(self):
        with self.assertRaises(subprocess.TimeoutExpired):
            helpers.git('hash-object', '--stdin', cwd=self.root, timeout=0)


class GitHubTests(unittest.TestCase):
    """github() reads JSON and, with a body, sends it (CI-98)."""

    def request(self, answer, *args, **kwargs):
        sent = []

        def urlopen(request, timeout):
            sent.append(request)
            self.assertEqual(timeout, 30)
            return io.BytesIO(answer)

        environment = {'GITHUB_API_URL': 'https://api.example.invalid', 'GITHUB_TOKEN': 'token', 'GH_TOKEN': ''}
        with mock.patch.dict(os.environ, environment), mock.patch('urllib.request.urlopen', urlopen):
            result = helpers.github('/repos/o/n', *args, **kwargs)
        return result, sent[0]

    def test_get(self):
        result, request = self.request(b'{"name": "n"}')
        self.assertEqual(result, {'name': 'n'})
        self.assertEqual((request.get_method(), request.full_url), ('GET', 'https://api.example.invalid/repos/o/n'))
        self.assertEqual(request.get_header('Authorization'), 'Bearer token')
        self.assertIsNone(request.data)

    def test_an_answer_cut_short_is_an_oserror(self):
        class Response(io.BytesIO):
            def read(self, *_):
                raise http.client.IncompleteRead(b'{"na', 11)

        with mock.patch('urllib.request.urlopen', lambda *_, **__: Response()), self.assertRaises(OSError) as raised:
            helpers.github('/repos/o/n')
        self.assertIn('IncompleteRead', str(raised.exception))

    def test_body_is_sent_as_json(self):
        result, request = self.request(b'', body={'ref': 'main'})
        self.assertIsNone(result)  # 204 No Content
        self.assertEqual(request.get_method(), 'POST')
        self.assertEqual(json.loads(request.data), {'ref': 'main'})
        self.assertEqual(request.get_header('Content-type'), 'application/json')
        _, request = self.request(b'{}', body={'state': 'closed'}, method='PATCH')
        self.assertEqual(request.get_method(), 'PATCH')


class StepOutputTests(unittest.TestCase):
    def test_appends_name_value_lines(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'output'
            path.write_text('earlier=1\n', encoding='utf-8')
            helpers.step_outputs(path, {'build': 'true', 'archive': 'C:/work/a b.zip'})
            helpers.step_outputs(str(path), {})
            self.assertEqual(path.read_text(encoding='utf-8'), 'earlier=1\nbuild=true\narchive=C:/work/a b.zip\n')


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


class ImageFilesTests(unittest.TestCase):
    """CI-114: one reading of the images a page shows, for the packages'
    guides and CI's scope."""

    def test_each_form_gives_its_address(self):
        for text, address in (
            ('![a](images/x.png)', 'images/x.png'),
            ('![two\nlines](images/x.png)', 'images/x.png'),
            ('![a]( images/x.png )', 'images/x.png'),  # Spaces round the address.
            ('![a](images/x.png "A title")', 'images/x.png'),
            ('![a](images/x.png \'A "title" (of a kind)\')', 'images/x.png'),
            ('![a](images/x.png (A title))', 'images/x.png'),
            ('![a](<images/two words.png>)', 'images/two words.png'),
            ('![a](images/x_(2).png)', 'images/x_(2).png'),
            ('<img src="images/x.png">', 'images/x.png'),
            ("<img\n  alt='a' src = 'images/x.png' width=\"9\">", 'images/x.png'),
            # An address goes on to its own kind of quote, not to the other.
            ('<img src="images/it\'s.png">', "images/it's.png"),
            ("<img src='images/a\"b.png'>", 'images/a"b.png'),
            ('<img data-src="images/y.png" src="images/x.png">', 'images/x.png'),
        ):
            with self.subTest(text=text):
                self.assertEqual(helpers.image_files('Prose. ' + text + ' More.'), ([address], 0))

    def test_an_image_it_cannot_read_is_counted(self):
        for text in (
            '![a][reference]',
            '![a](images/x.png "no end)',
            '![a](two words.png)',
            '<img src=images/x.png>',
            '<img alt="no source">',
            '<img data-src="images/y.png">',
        ):
            with self.subTest(text=text):
                self.assertEqual(helpers.image_files('![b](b.png)\n' + text), (['b.png'], 1))

    def test_links_are_not_images(self):
        self.assertEqual(helpers.image_files('[a](images/x.png) and `src="y.png"`'), ([], 0))


if __name__ == '__main__':
    unittest.main()
