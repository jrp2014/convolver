#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise automatic versioning in disposable Git repositories."""

import contextlib
import functools
import importlib.util
import io
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from multiprocessing.util import Finalize
from pathlib import Path
from unittest import mock

# A commit hook can point fixture Git commands at the caller's index or worktree.
for key in [key for key in os.environ if key.startswith('GIT_')]:
    del os.environ[key]

SCRIPT = Path(__file__).resolve().parents[1] / 'scripts/version_source.py'
SPEC = importlib.util.spec_from_file_location('version_source', SCRIPT)
version_source = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(version_source)


@functools.lru_cache(maxsize=1)
def repository_template():
    """Share a read-only baseline across single-method suites in each worker."""
    temp = tempfile.TemporaryDirectory(prefix='convolver-version-template-')
    Finalize(None, temp.cleanup, exitpriority=0)
    template = Path(temp.name) / 'repo'
    template.mkdir()
    for args in (
        ('init', '-b', 'main'),
        ('config', 'user.name', 'Version test'),
        ('config', 'user.email', 'version@example.invalid'),
        ('config', 'commit.gpgsign', 'false'),
        ('config', 'tag.gpgsign', 'false'),
    ):
        subprocess.run(['git', *args], cwd=template, text=True, capture_output=True, check=True)
    (template / 'VERSION').write_text('0.2.0\n', encoding='utf-8')
    (template / 'portable').mkdir()
    (template / 'portable/example.cpp').write_text('// initial source\n', encoding='utf-8')
    for args in (
        ('add', '.'),
        ('commit', '-m', 'Change fixture'),
        ('tag', '-a', 'v0.2.0', '-m', 'Existing portable baseline'),
    ):
        subprocess.run(['git', *args], cwd=template, text=True, capture_output=True, check=True)
    return template


class GitFixture(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='convolver-version-')
        self.addCleanup(self.temp.cleanup)
        self.repo = Path(self.temp.name) / 'repo'
        shutil.copytree(repository_template(), self.repo)

    def git(self, *args, check=True):
        return subprocess.run(['git', *args], cwd=self.repo, text=True, capture_output=True, check=check).stdout.strip()

    def write(self, name, text):
        path = self.repo / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8')

    def commit(self):
        self.git('add', '.')
        self.git('commit', '-m', 'Change fixture')

    def run_version(self, *args, ok=True, env=None):
        if env is None:
            # Tests choose whether a run is the workflow's (TEST-12), whatever
            # runs them.
            env = {name: value for name, value in os.environ.items() if name != 'GITHUB_ACTIONS'}
        result = subprocess.run(
            [sys.executable, str(SCRIPT), *args], cwd=self.repo, text=True, capture_output=True, check=False, env=env
        )
        return self.check_result(result, ok)

    def check_result(self, result, ok):
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        if not ok:
            self.assertIn('Versioning failed:', result.stderr)
        return result


class CliTests(GitFixture):
    def test_cli_subprocess_entrypoint(self):
        self.write('docs/guide.md', 'Documentation\n')
        self.commit()
        self.run_version()


class InProcessFixture(GitFixture):
    def run_version(self, *args, ok=True, env=None):
        if env is None:
            env = {name: value for name, value in os.environ.items() if name != 'GITHUB_ACTIONS'}
        stdout, stderr = io.StringIO(), io.StringIO()
        code = 0
        here = Path.cwd()
        try:
            os.chdir(self.repo)
            with contextlib.ExitStack() as stack:
                stack.enter_context(mock.patch.dict(os.environ, env, clear=True))
                stack.enter_context(mock.patch.object(sys, 'argv', [str(SCRIPT), *args]))
                stack.enter_context(contextlib.redirect_stdout(stdout))
                stack.enter_context(contextlib.redirect_stderr(stderr))
                try:
                    status = version_source.main()
                    if isinstance(status, int):
                        code = status
                except SystemExit as stop:
                    if isinstance(stop.code, int):
                        code = stop.code
                    elif stop.code:
                        stderr.write(str(stop.code) + '\n')
                        code = 1
        finally:
            os.chdir(here)
        result = subprocess.CompletedProcess([str(SCRIPT), *args], code, stdout.getvalue(), stderr.getvalue())
        return self.check_result(result, ok)


class VersioningTests(InProcessFixture):
    def test_source_change_commits_version_and_annotated_tag_once(self):
        self.write('portable/example.cpp', '// changed source\n')
        self.commit()
        source = self.git('rev-parse', 'HEAD')
        self.run_version()
        self.assertEqual((self.repo / 'VERSION').read_text(encoding='utf-8'), '0.2.1\n')
        self.assertEqual(self.git('cat-file', '-t', 'v0.2.1'), 'tag')
        self.assertEqual(self.git('rev-parse', 'v0.2.1^{}'), self.git('rev-parse', 'HEAD'))
        self.assertEqual(self.git('rev-parse', 'HEAD^'), source)
        self.assertEqual(self.git('diff', '--name-only', 'HEAD^', 'HEAD'), 'VERSION')
        self.assertIn(source, self.git('for-each-ref', '--format=%(contents)', 'refs/tags/v0.2.1'))
        head = self.git('rev-parse', 'HEAD')
        self.run_version()
        self.assertEqual(self.git('rev-parse', 'HEAD'), head)

    def test_documentation_only_change_does_not_bump(self):
        self.write('docs/guide.md', 'Documentation\n')
        self.commit()
        head = self.git('rev-parse', 'HEAD')
        self.run_version()
        self.assertEqual(self.git('rev-parse', 'HEAD'), head)
        self.assertEqual(self.git('tag', '--list', 'v0.2.1'), '')

    def test_release_notes_change_makes_a_tag(self):
        # A preview's release-notes pull request changes only packaging/ and
        # the records; its merge must tag the commit the preview is built from.
        self.write('packaging/release-notes.md', 'Notes\n')
        self.commit()
        notes = self.git('rev-parse', 'HEAD')
        self.run_version()
        self.assertEqual((self.repo / 'VERSION').read_text(encoding='utf-8'), '0.2.1\n')
        self.assertEqual(self.git('rev-parse', 'HEAD^'), notes)
        self.assertEqual(self.git('rev-parse', 'v0.2.1^{}'), self.git('rev-parse', 'HEAD'))

    def test_release_evidence_change_does_not_bump(self):
        # Production evidence is read from main, never from a tag, so adding
        # it must not make a tag with no release behind it.
        self.write('packaging/evidence/1.0.0.json', '{}\n')
        self.commit()
        head = self.git('rev-parse', 'HEAD')
        self.run_version()
        self.assertEqual(self.git('rev-parse', 'HEAD'), head)
        self.assertEqual(self.git('tag', '--list', 'v0.2.1'), '')

    def test_explicit_minor_version_is_respected(self):
        self.write('VERSION', '0.3.0\n')
        self.commit()
        head = self.git('rev-parse', 'HEAD')
        self.run_version()
        self.assertEqual(self.git('rev-parse', 'v0.3.0^{}'), head)
        self.assertEqual((self.repo / 'VERSION').read_text(encoding='utf-8'), '0.3.0\n')

    def test_reverted_source_changes_still_receive_a_version(self):
        self.write('portable/example.cpp', '// intermediate\n')
        self.commit()
        self.write('portable/example.cpp', '// initial source\n')
        self.commit()
        self.run_version()
        self.assertEqual((self.repo / 'VERSION').read_text(encoding='utf-8'), '0.2.1\n')

    def test_dirty_or_wrong_branch_checkout_is_rejected(self):
        self.write('portable/example.cpp', '// unsaved change\n')
        self.run_version(ok=False)
        self.assertEqual((self.repo / 'VERSION').read_text(encoding='utf-8'), '0.2.0\n')
        self.commit()
        self.git('checkout', '-b', 'feature')
        self.run_version(ok=False)
        self.assertEqual((self.repo / 'VERSION').read_text(encoding='utf-8'), '0.2.0\n')

    def test_malformed_or_regressed_version_is_rejected(self):
        for value in ('0.01.0', '0.1.0', '0.3.0-beta.1'):
            self.write('VERSION', value + '\n')
            self.commit()
            self.run_version(ok=False)
            self.assertEqual((self.repo / 'VERSION').read_text(encoding='utf-8'), value + '\n')

    def test_conflicting_tag_is_never_moved(self):
        self.git('checkout', '-b', 'other')
        self.write('portable/example.cpp', '// other branch\n')
        self.commit()
        self.git('tag', '-a', 'v0.2.1', '-m', 'Do not overwrite')
        existing = self.git('rev-parse', 'v0.2.1')
        self.git('checkout', 'main')
        self.write('portable/example.cpp', '// main branch\n')
        self.commit()
        self.run_version(ok=False)
        self.assertEqual(self.git('rev-parse', 'v0.2.1'), existing)
        self.assertEqual((self.repo / 'VERSION').read_text(encoding='utf-8'), '0.2.0\n')

    def test_atomic_push_and_rejected_concurrent_push(self):
        remote = Path(self.temp.name) / 'remote.git'
        self.git('init', '--bare', str(remote))
        self.git('remote', 'add', 'origin', str(remote))
        self.git('push', 'origin', 'main', '--tags')
        self.write('cmake/example.cmake', '# source build change\n')
        self.commit()
        self.git('push', 'origin', 'main')
        self.run_version('--push', ok=False)  # Labels must be read or explicitly ignored.
        self.assertEqual(self.git('tag', '--list', 'v0.2.1'), '')
        self.run_version('--push', '--ignore-labels')
        self.assertIn(self.git('rev-parse', 'HEAD'), self.git('ls-remote', 'origin', 'refs/heads/main'))
        self.assertIn(self.git('rev-parse', 'v0.2.1'), self.git('ls-remote', 'origin', 'refs/tags/v0.2.1'))
        # An upstream change must reject both refs, never leave a detached tag.
        clone = Path(self.temp.name) / 'other'
        self.git('clone', '--branch', 'main', str(remote), str(clone))
        subprocess.run(
            [
                'git',
                '-C',
                str(clone),
                '-c',
                'user.name=Other',
                '-c',
                'user.email=other@example.invalid',
                '-c',
                'commit.gpgsign=false',
                'commit',
                '--allow-empty',
                '-m',
                'Concurrent push',
            ],
            check=True,
            capture_output=True,
        )
        subprocess.run(['git', '-C', str(clone), 'push', 'origin', 'main'], check=True, capture_output=True)
        self.write('portable/example.cpp', '// local next source\n')
        self.commit()
        self.run_version('--push', '--ignore-labels', ok=False)
        self.assertEqual(self.git('ls-remote', 'origin', 'refs/tags/v0.2.2'), '')

    def newer_merge(self):
        """A remote whose main has this repository's source change, and then a
        newer merge pushed by another clone: the race of TEST-12. Returns that
        clone."""
        remote = Path(self.temp.name) / 'remote.git'
        self.git('init', '--bare', str(remote))
        self.git('remote', 'add', 'origin', str(remote))
        self.git('push', 'origin', 'main', '--tags')
        self.write('portable/example.cpp', '// merged source\n')
        self.commit()
        self.git('push', 'origin', 'main')
        clone = Path(self.temp.name) / 'other'
        self.git('clone', '--branch', 'main', str(remote), str(clone))
        (clone / 'portable/example.cpp').write_text('// next merge\n', encoding='utf-8')
        identity = ['-c', 'user.name=Other', '-c', 'user.email=other@example.invalid', '-c', 'commit.gpgsign=false']
        subprocess.run(
            ['git', '-C', str(clone), *identity, 'commit', '-am', 'Next merge'], check=True, capture_output=True
        )
        return clone

    def workflow_environment(self):
        return {**os.environ, 'GITHUB_ACTIONS': 'true'}

    def assert_superseded_then_versioned_once(self, result):
        self.assertIn('the run for that push versions both', result.stdout)
        self.assertEqual(self.git('ls-remote', 'origin', 'refs/tags/v0.2.1'), '')
        # That run, from the newer main, versions both changes once.
        self.git('fetch', 'origin', 'main')
        self.git('reset', '--hard', 'origin/main')
        self.git('tag', '-d', 'v0.2.1', check=False)
        self.run_version('--push', '--ignore-labels', env=self.workflow_environment())
        self.assertIn(self.git('rev-parse', 'v0.2.1'), self.git('ls-remote', 'origin', 'refs/tags/v0.2.1'))
        self.assertEqual(self.git('rev-parse', 'v0.2.1^{}^'), self.git('rev-parse', 'origin/main^'))

    def test_run_superseded_by_a_newer_merge_succeeds_without_a_tag(self):
        # TEST-12: a merge reaching main before this run fetched is versioned,
        # with this run's change, by the run that merge starts.
        clone = self.newer_merge()
        subprocess.run(['git', '-C', str(clone), 'push', 'origin', 'main'], check=True, capture_output=True)
        result = self.run_version('--push', '--ignore-labels', env=self.workflow_environment())
        self.assertEqual(self.git('tag', '--list', 'v0.2.1'), '')
        self.assert_superseded_then_versioned_once(result)

    def test_push_rejected_by_a_newer_merge_succeeds_without_a_tag(self):
        # TEST-12: the newer merge arrives while this run pushes, so the
        # atomic push is rejected; a pre-push hook makes it land first, once.
        clone = self.newer_merge()
        hook = self.repo / '.git/hooks/pre-push'
        with hook.open('w', encoding='utf-8', newline='\n') as stream:
            stream.write(f'#!/bin/sh\nrm -- "$0"\ngit -C "{clone.as_posix()}" push -q origin main\n')
        hook.chmod(0o755)
        result = self.run_version('--push', '--ignore-labels', env=self.workflow_environment())
        self.assertFalse(hook.exists(), 'the race did not happen')
        self.assert_superseded_then_versioned_once(result)

    def test_manual_run_behind_main_fails(self):
        # Outside the workflow no run follows, so a main that moved on fails.
        clone = self.newer_merge()
        subprocess.run(['git', '-C', str(clone), 'push', 'origin', 'main'], check=True, capture_output=True)
        result = self.run_version('--push', '--ignore-labels', ok=False)
        self.assertIn('main has moved', result.stderr)
        self.assertEqual(self.git('ls-remote', 'origin', 'refs/tags/v0.2.1'), '')

    def test_server_rejection_cannot_publish_only_the_tag(self):
        remote = Path(self.temp.name) / 'remote.git'
        self.git('init', '--bare', str(remote))
        self.git('remote', 'add', 'origin', str(remote))
        self.git('push', 'origin', 'main', '--tags')
        self.write('portable/example.cpp', '// next source\n')
        self.commit()
        self.git('push', 'origin', 'main')
        source = self.git('rev-parse', 'HEAD')
        hook = remote / 'hooks/update'
        # Git for Windows runs hooks with sh, which also needs an LF shebang.
        with hook.open('w', encoding='utf-8', newline='\n') as stream:
            stream.write('#!/bin/sh\n[ "$1" != "refs/heads/main" ]\n')
        hook.chmod(0o755)
        self.run_version('--push', '--ignore-labels', ok=False)
        self.assertIn(source, self.git('ls-remote', 'origin', 'refs/heads/main'))
        self.assertEqual(self.git('ls-remote', 'origin', 'refs/tags/v0.2.1'), '')

    def test_shallow_checkout_is_rejected(self):
        clone = Path(self.temp.name) / 'shallow'
        self.git('clone', '--depth=1', self.repo.as_uri(), str(clone))
        self.repo = clone
        self.run_version(ok=False)


class StepLabelTests(InProcessFixture):
    """version:minor and version:major labels on merged pull requests (DOC-20),
    read through an in-process stand-in for the GitHub CLI that answers from a
    JSON map of commit to labels."""

    def setUp(self):
        super().setUp()
        self.label_map = {}
        self.calls = []
        self.gh_fail = False
        real_run = subprocess.run

        def fake_run(cmd, *args, **kwargs):
            if isinstance(cmd, (list, tuple)) and cmd and Path(cmd[0]).stem.lower() == 'gh':
                self.calls.append(' '.join(cmd[1:]))
                if self.gh_fail:
                    if kwargs.get('check'):
                        raise subprocess.CalledProcessError(1, cmd, output='', stderr='gh failed\n')
                    return subprocess.CompletedProcess(cmd, 1, stdout='', stderr='gh failed\n')
                commit = cmd[2].split('/')[-2]
                stdout = '\n'.join(self.label_map.get(commit, []))
                if stdout:
                    stdout += '\n'
                return subprocess.CompletedProcess(cmd, 0, stdout=stdout, stderr='')
            return real_run(cmd, *args, **kwargs)

        patcher = mock.patch.object(subprocess, 'run', side_effect=fake_run)
        patcher.start()
        self.addCleanup(patcher.stop)

    def label(self, mapping):
        self.label_map = dict(mapping)

    def change_source(self, text):
        self.write('portable/example.cpp', text)
        self.commit()
        return self.git('rev-parse', 'HEAD')

    def test_unlabelled_pull_requests_get_a_patch(self):
        self.change_source('// patch\n')
        self.label({})
        self.run_version('--labels-from', 'owner/repo')
        self.assertEqual((self.repo / 'VERSION').read_text(encoding='utf-8'), '0.2.1\n')
        self.assertIn('repos/owner/repo/commits/', '\n'.join(self.calls))

    def test_minor_label_resets_patch(self):
        self.git('tag', '-d', 'v0.2.0')
        self.write('VERSION', '0.2.3\n')
        self.commit()
        self.git('tag', '-a', 'v0.2.3', '-m', 'Patched baseline')
        commit = self.change_source('// minor\n')
        self.label({commit: ['documentation', 'version:minor']})
        result = self.run_version('--labels-from', 'owner/repo')
        self.assertEqual((self.repo / 'VERSION').read_text(encoding='utf-8'), '0.3.0\n')
        self.assertEqual(self.git('rev-parse', 'v0.3.0^{}'), self.git('rev-parse', 'HEAD'))
        self.assertIn('version:minor', result.stdout)

    def test_largest_label_since_the_last_tag_wins(self):
        first = self.change_source('// minor\n')
        second = self.change_source('// major\n')
        third = self.change_source('// patch\n')
        self.label({first: ['version:minor'], second: ['version:major'], third: []})
        self.run_version('--labels-from', 'owner/repo')
        self.assertEqual((self.repo / 'VERSION').read_text(encoding='utf-8'), '1.0.0\n')

    def test_label_does_not_lower_an_explicit_version(self):
        self.write('VERSION', '0.4.0\n')
        commit = self.change_source('// explicit\n')
        self.label({commit: ['version:minor']})
        self.run_version('--labels-from', 'owner/repo')
        self.assertEqual((self.repo / 'VERSION').read_text(encoding='utf-8'), '0.4.0\n')
        self.assertEqual(self.git('rev-parse', 'v0.4.0^{}'), commit)

    def test_documentation_only_label_is_not_read(self):
        self.write('docs/guide.md', 'Documentation\n')
        self.commit()
        self.label({self.git('rev-parse', 'HEAD'): ['version:minor']})
        self.run_version('--labels-from', 'owner/repo')
        self.assertEqual(self.git('tag', '--list', 'v0.3.0'), '')
        self.assertEqual(self.calls, [])

    def test_unreadable_labels_stop_versioning(self):
        self.change_source('// labels unknown\n')
        self.gh_fail = True
        self.run_version('--labels-from', 'owner/repo', ok=False)
        self.assertEqual((self.repo / 'VERSION').read_text(encoding='utf-8'), '0.2.0\n')
        self.assertEqual(self.git('tag', '--list', 'v0.2.1'), '')


CMAKE = os.environ.get('CONVOLVER_TEST_CMAKE') or shutil.which('cmake')


@unittest.skipUnless(CMAKE, 'CMake is not on PATH')
class BuildVersionTests(GitFixture):
    def setUp(self):
        super().setUp()
        source = SCRIPT.parent.parent / 'cmake'
        (self.repo / 'cmake').mkdir()
        for name in ('ConvolverBuildVersion.cmake', 'convolver_version.hpp.in'):
            shutil.copyfile(source / name, self.repo / 'cmake' / name)
        self.commit()
        self.build = Path(self.temp.name) / 'build'

    def generate(self, source=None, *options):
        source = source or self.repo
        subprocess.run(
            [
                CMAKE,
                '-DCONVOLVER_SOURCE_DIR=' + str(source),
                '-DCONVOLVER_BINARY_DIR=' + str(self.build),
                *options,
                '-P',
                str(source / 'cmake/ConvolverBuildVersion.cmake'),
            ],
            check=True,
            capture_output=True,
            text=True,
        )
        return (self.build / 'generated/convolver_version.hpp').read_text(encoding='utf-8')

    def test_identity_tracks_commits_and_uncommitted_edits(self):
        revision = self.git('rev-parse', '--short=12', 'HEAD')
        self.assertIn('"0.2.0+g' + revision + '"', self.generate())
        self.write('portable/example.cpp', '// local edit\n')
        self.assertIn('"0.2.0+g' + revision + '.dirty"', self.generate())
        self.commit()
        revision = self.git('rev-parse', '--short=12', 'HEAD')
        self.assertIn('"0.2.0+g' + revision + '"', self.generate())

    def test_archive_ignores_parent_repository_identity(self):
        archive = self.repo / 'archive'
        shutil.copytree(self.repo / 'cmake', archive / 'cmake')
        shutil.copyfile(self.repo / 'VERSION', archive / 'VERSION')
        self.assertIn('"0.2.0"', self.generate(archive))

    def test_git_is_optional(self):
        self.assertIn('"0.2.0"', self.generate(None, '-DCMAKE_DISABLE_FIND_PACKAGE_Git=ON'))


if __name__ == '__main__':
    unittest.main()
