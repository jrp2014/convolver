# SPDX-License-Identifier: GPL-2.0-or-later
"""The release start command refuses a superseded or unfolded tag, starts
every tag workflow once, and its status gives one verdict that a draft
whose files are not the candidate's never passes (REL-49)."""

import json
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
import evidence  # noqa: E402
import start  # noqa: E402

REPO = 'o/r'
SHA = 'c' * 40


def run(identifier, conclusion='success', status='completed', branch='v1.2.3'):
    return {
        'id': identifier,
        'run_number': identifier,
        'run_attempt': 1,
        'status': status,
        'conclusion': conclusion,
        'head_branch': branch,
        'html_url': f'https://github.com/o/r/actions/runs/{identifier}',
    }


class Fake:
    """GitHub's REST answers for one tag, v1.2.3."""

    def __init__(self):
        self.tags = ['v1.2.2', 'v1.2.3']
        self.changes = ['README.md']
        self.open_runs = {'waiting': [], 'queued': [], 'in_progress': []}
        self.pending = [{'environment': {'name': 'macos-signing'}}]
        self.since = []
        self.releases = []
        self.candidate = {
            'assets': [
                {'name': 'a.zip', 'sha256': 'a' * 64, 'kind': 'binary'},
                {'name': 'a.pkg', 'sha256': 'b' * 64, 'kind': 'installer'},
                {'name': 'a-manifest.json', 'sha256': 'd' * 64, 'kind': 'manifest'},
            ]
        }

    def api(self, endpoint):
        if endpoint == f'repos/{REPO}/git/ref/tags/v1.2.3':
            return {'object': {'type': 'tag', 'sha': 'e' * 40}}
        if endpoint == f'repos/{REPO}/git/tags/{"e" * 40}':
            return {'object': {'type': 'commit', 'sha': SHA}}
        if endpoint.startswith(f'repos/{REPO}/tags?'):
            return [{'name': name} for name in self.tags]
        if endpoint == f'repos/{REPO}/contents/changes?ref=v1.2.3':
            return [{'name': name} for name in self.changes]
        if endpoint.startswith(f'repos/{REPO}/actions/workflows/release.yml/runs?'):
            status = endpoint.split('status=')[1].split('&')[0]
            return {'workflow_runs': self.open_runs[status]}
        if endpoint.endswith('/pending_deployments'):
            return self.pending
        if endpoint == f'repos/{REPO}/compare/v1.2.3...main':
            return {'commits': [{'sha': 'f' * 40, 'commit': {'message': m}} for m in self.since]}
        if endpoint.startswith(f'repos/{REPO}/releases?'):
            return self.releases
        if endpoint.startswith(f'repos/{REPO}/actions/runs/') and '/jobs?' in endpoint:
            return {'jobs': [{'name': 'collect', 'id': 77}]}
        raise AssertionError(endpoint)

    def text(self, endpoint):
        assert endpoint == f'repos/{REPO}/actions/jobs/77/logs', endpoint
        return '2026-12-19T00:00:00Z ' + evidence.MARKER + json.dumps(self.candidate) + '\n'

    def draft(self, **digests):
        names = {'a.zip': 'a' * 64, 'a.pkg': 'b' * 64}
        names.update(digests)
        self.releases = [
            {
                'tag_name': 'v1.2.3',
                'draft': True,
                'assets': [{'name': n, 'digest': f'sha256:{d}'} for n, d in names.items() if d is not None],
            }
        ]


class StartTests(unittest.TestCase):
    def setUp(self):
        self.github = Fake()
        self.runs = {}
        patcher = mock.patch.object(start, 'latest_tag_runs', side_effect=self.latest)
        patcher.start()
        self.addCleanup(patcher.stop)
        self.lines = []
        self.commands = []

    def latest(self, repository, tag, sha, workflows):
        self.assertEqual((repository, tag, sha), (REPO, 'v1.2.3', SHA))
        return {workflow: self.runs.get(workflow) for workflow in workflows}

    def start(self, **options):
        return start.start(
            REPO, 'v1.2.3', api=self.github.api, dispatch=self.commands.append, out=self.lines.append, **options
        )

    def status(self):
        return start.status(REPO, 'v1.2.3', api=self.github.api, text=self.github.text, out=self.lines.append)

    def test_starts_every_workflow_once(self):
        self.github.open_runs['waiting'] = [run(5, None, 'waiting', 'v1.2.2')]
        self.assertEqual(self.start(), [])
        workflows = [command[3] for command in self.commands]
        self.assertEqual(
            workflows,
            ['release.yml', 'regression.yml', 'vst3.yml', 'lv2.yml', 'au.yml', 'fuzz.yml', 'lint.yml', 'workloads.yml'],
        )
        self.assertIn('sign_macos=true', self.commands[0])
        self.assertIn('budget=true', self.commands[-1])
        self.assertTrue(all(command[command.index('--ref') + 1] == 'v1.2.3' for command in self.commands))
        # A superseded preparation is named, with how to cancel it, never cancelled.
        self.assertIn('  If it is superseded, cancel it: gh run cancel 5 -R o/r', self.lines)

    def test_an_unsigned_preview(self):
        self.start(sign=False)
        self.assertNotIn('sign_macos=true', self.commands[0])

    def test_refuses_and_starts_nothing(self):
        for label, change, reason in [
            ('newer tag', lambda: self.github.tags.append('v1.2.10'), 'v1.2.10 came after v1.2.3'),
            ('fragment', lambda: self.github.changes.append('PLUG-1.md'), 'unfolded fragments (PLUG-1.md)'),
            ('started', lambda: self.runs.update(release=run(9)), 'already has manual runs'),
        ]:
            with self.subTest(label):
                self.setUp()
                change()
                problems = self.start()
                self.assertEqual(self.commands, [])
                self.assertTrue(any(reason in problem for problem in problems), problems)

    def passed(self):
        for n, workflow in enumerate(('release', 'regression', 'vst3', 'lv2', 'au', 'fuzz', 'lint', 'workloads')):
            self.runs[workflow] = run(100 + n)

    def test_status_before_a_draft(self):
        self.passed()
        self.assertEqual(self.status(), [])
        self.assertIn('No draft for v1.2.3 yet.', self.lines)
        self.runs['fuzz'] = run(200, 'failure')
        self.assertEqual(self.status(), ['fuzz: run 200 attempt 1 (completed, failure)'])

    def test_status_names_the_signing_approval(self):
        self.passed()
        self.runs['release'] = run(100, None, 'waiting')
        problems = self.status()
        self.assertEqual(problems, ['candidates: run 100 attempt 1 (waiting, no conclusion)'])
        self.assertTrue(any('waits for your approval (macos-signing)' in line for line in self.lines))

    def test_workloads_and_later_commits_are_reported_not_required(self):
        self.passed()
        self.runs['workloads'] = run(300, 'failure')
        self.github.since = ['chore: version source as v1.2.4', 'PLUG-9: something (#1)']
        self.assertEqual(self.status(), [])
        self.assertTrue(any(line.startswith('Workloads: workloads: run 300') for line in self.lines))
        self.assertTrue(any('main has 1 commit(s)' in line for line in self.lines))
        # With a draft, the verdict still names the unsettled workloads result.
        self.github.draft()
        self.lines.clear()
        self.assertEqual(self.status(), [])
        self.assertTrue(self.lines[-1].startswith('Ready to publish once the workloads result'), self.lines[-1])

    def test_the_final_check_before_publish(self):
        self.passed()
        self.github.draft()
        self.assertEqual(self.status(), [])
        self.assertTrue(self.lines[-1].startswith('Ready to publish'))
        for label, change, reason in [
            ('changed file', {'a.pkg': 'f' * 64}, "the draft's a.pkg has SHA-256"),
            ('missing file', {'a.pkg': None}, 'the draft lacks a.pkg'),
            ('extra file', {'b.zip': 'a' * 64}, 'the draft holds b.zip'),
        ]:
            with self.subTest(label):
                self.github.draft(**change)
                problems = self.status()
                self.assertTrue(any(reason in problem for problem in problems), problems)
                self.assertTrue(self.lines[-1].startswith('Not ready to publish'))
        self.github.draft()
        self.github.releases[0]['draft'] = False
        self.assertIn('the release for v1.2.3 is already published', self.status())

    def test_a_tag_that_is_not_a_release_tag(self):
        with self.assertRaises(SystemExit), mock.patch('sys.stderr'):
            start.main(['status', 'main'])


if __name__ == '__main__':
    unittest.main()
