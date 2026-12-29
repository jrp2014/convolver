#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for scripts/nightly.py, the overnight full CI on main (CI-98),
against a GitHub that answers from memory."""

import itertools
import re
import sys
import tempfile
import unittest
import urllib.error
from datetime import datetime, timedelta, timezone
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
import ci_scope  # noqa: E402
import nightly  # noqa: E402

REPOSITORY = 'owner/name'
OLD, HEAD = 'a' * 40, 'b' * 40
NOW = datetime(2026, 12, 12, 9, 0, tzinfo=timezone.utc)


class GitHub:
    """Answers the calls nightly.py makes; records what it sends."""

    def __init__(self):
        self.runs = []  # The nightly workflow's runs, newest first.
        self.watchdog_runs = []  # The watchdog's scheduled runs, newest first.
        self.steps = {}  # Nightly run id: its testing step's conclusion.
        self.passes = {}  # Nightly run id: the commit its FULL_RUN_NOTICE notice names.
        self.tested = {}  # Nightly run id: the commit its TESTED_NOTICE notice names.
        self.main = HEAD  # Where main is: each dispatched run tests it.
        self.on_dispatch = None  # Called after each dispatch, to move main.
        self.files = ['portable/host.cpp']  # Changed between two commits.
        self.compare_status = 'ahead'
        self.issues = []
        self.started = {}  # Workflow run id: its record.
        self.jobs = {}  # Run id: its jobs.
        self.artifacts = {}
        self.sent = []
        self.dispatch_answer = None
        self.workflow_created = '2026-12-01T00:00:00Z'
        self.polls = 0
        self.poll_errors = 0  # Polls of a run that fail before it answers.
        self.issue_time = '2026-12-12T09:00:00Z'
        self.comments = {}  # Issue number: its comments.
        self.reruns = {}  # Workflow run id: (conclusion, jobs) for each attempt started again.
        self.stale = {}  # Workflow run id: its next attempt, shown after one more poll.
        self.job_notes = {}  # Job id: the messages of its annotations.

    def __call__(self, path, body=None, method=None):
        if body is not None:
            self.sent.append((method or 'POST', path, body))
            return self.write(path, body, method)
        if path.startswith(f'/repos/{REPOSITORY}/actions/workflows/{nightly.NIGHTLY}/runs'):
            return {'workflow_runs': self.runs}
        if path.startswith(f'/repos/{REPOSITORY}/actions/workflows/{nightly.WATCHDOG}/runs?'):
            assert 'event=schedule' in path
            return {'workflow_runs': self.watchdog_runs}
        if path == f'/repos/{REPOSITORY}/actions/workflows/{nightly.NIGHTLY}':
            return {'created_at': self.workflow_created}
        if path == f'/repos/{REPOSITORY}/commits/main':
            return {'sha': self.main}
        match = re.fullmatch(rf'/repos/{REPOSITORY}/check-runs/(\d+)/annotations\?per_page=100', path)
        if match and int(match[1]) in self.job_notes:
            return [{'title': '', 'message': message} for message in self.job_notes[int(match[1])]]
        if match:
            number = int(match[1]) // 10
            notes = [{'title': 'Something else', 'message': 'x'}]
            if number in self.passes:
                notes.append({'title': nightly.FULL_RUN_NOTICE, 'message': self.passes[number] + '\n'})
            if number in self.tested:
                notes.append({'title': nightly.TESTED_NOTICE, 'message': self.tested[number] + '\n'})
            return notes
        if '/compare/' in path:
            commits = [
                {
                    'sha': 'c' * 40,
                    'html_url': 'https://example.invalid/c',
                    'commit': {'message': 'PLUG-1: something\n\nbody'},
                }
            ]
            return {
                'status': self.compare_status,
                'files': [{'filename': name} for name in self.files],
                'commits': commits,
            }
        match = re.fullmatch(rf'/repos/{REPOSITORY}/issues/(\d+)/comments\?.*', path)
        if match:
            return self.comments.get(int(match[1]), [])
        if path.startswith(f'/repos/{REPOSITORY}/issues?'):
            return [issue for issue in self.issues if 'state=all' in path or issue['state'] == 'open']
        match = re.fullmatch(rf'/repos/{REPOSITORY}/actions/runs/(\d+)/jobs\?filter=latest&per_page=100', path)
        if match:
            number = int(match[1])
            if number in self.steps:
                steps = [{'name': 'decide', 'conclusion': 'success'}]
                steps.append({'name': nightly.TESTING_STEP, 'conclusion': self.steps[number]})
                return {'jobs': [{'name': 'nightly', 'id': number * 10, 'steps': steps}]}
            return {'jobs': self.jobs.get(number, [])}
        match = re.fullmatch(rf'/repos/{REPOSITORY}/actions/runs/(\d+)/artifacts\?per_page=100', path)
        if match:
            return {'artifacts': self.artifacts.get(int(match[1]), [])}
        match = re.fullmatch(rf'/repos/{REPOSITORY}/actions/runs/(\d+)', path)
        if match:
            self.polls += 1
            if self.poll_errors:
                self.poll_errors -= 1
                raise OSError('502 Bad Gateway')
            number = int(match[1])
            answer = dict(self.started[number])
            self.started[number].update(self.stale.pop(number, {}))
            return answer
        raise AssertionError(f'unexpected request {path}')

    def write(self, path, body, method):
        match = re.fullmatch(rf'/repos/{REPOSITORY}/actions/workflows/(\w+)\.yml/dispatches', path)
        if match:
            if self.dispatch_answer is not None:
                return self.dispatch_answer
            number = 1000 + len(self.started)
            self.started[number] = {
                'id': number,
                'status': 'completed',
                'conclusion': 'success',
                'head_sha': self.main,
                'html_url': f'https://example.invalid/runs/{number}',
                'workflow': match[1],
            }
            if self.on_dispatch:
                self.on_dispatch(match[1])
            return {'workflow_run_id': number}
        match = re.fullmatch(rf'/repos/{REPOSITORY}/actions/runs/(\d+)/rerun-failed-jobs', path)
        if match:
            number = int(match[1])
            if not self.reruns.get(number):
                raise OSError('403 Forbidden')
            conclusion, jobs = self.reruns[number].pop(0)
            run = self.started[number]
            # GitHub answers with the finished attempt for a moment after.
            self.stale[number] = {'conclusion': conclusion, 'run_attempt': run.get('run_attempt', 1) + 1}
            self.jobs[number] = jobs
            return None
        match = re.fullmatch(rf'/repos/{REPOSITORY}/actions/runs/(\d+)/cancel', path)
        if match:
            self.started[int(match[1])].update(conclusion='cancelled')
            return {}
        if path == f'/repos/{REPOSITORY}/issues':
            issue = dict(body, number=len(self.issues) + 1, state='open', html_url='https://example.invalid/i')
            issue['created_at'] = issue['updated_at'] = self.issue_time
            issue['body'] = body['body']
            self.issues.append(issue)
            return issue
        match = re.fullmatch(rf'/repos/{REPOSITORY}/issues/(\d+)(/comments)?', path)
        if match:
            issue = self.issues[int(match[1]) - 1]
            issue['updated_at'] = self.issue_time
            if match[2]:
                comment = {'body': body['body'], 'user': {'login': nightly.BOT}}
                self.comments.setdefault(int(match[1]), []).append(comment)
            if not match[2]:
                issue.update(body)
            return {}
        raise AssertionError(f'unexpected write {path}')

    def nightly_run(
        self, number, sha, *, tested, event='schedule', created=NOW, status='completed', conclusion=None, commit=True
    ):
        self.runs.append(
            {
                'id': number,
                'head_sha': sha,
                'event': event,
                'status': status,
                'conclusion': conclusion if conclusion is not None else ('success' if status == 'completed' else None),
                'created_at': created.isoformat().replace('+00:00', 'Z'),
                'html_url': f'https://example.invalid/nightly/{number}',
            }
        )
        if tested is not None:
            self.steps[number] = tested
        if tested == 'success' and commit:
            self.passes[number] = sha if commit is True else commit
        if tested in ('success', 'failure') and commit:
            self.tested[number] = sha if commit is True else commit


def incident(number=1, kind=nightly.KIND_FAILED, created='2026-12-12T03:30:00Z', state='open', updated=None, run=None):
    named = f'\n{nightly.RUN_MARKER.format(run)}' if run else ''
    return {
        'number': number,
        'state': state,
        'created_at': created,
        'updated_at': updated or created,
        'body': f'{nightly.MARKER}\n{kind}\ntext{named}',
        'html_url': f'https://example.invalid/issues/{number}',
    }


class Decide(unittest.TestCase):
    def setUp(self):
        self.github = GitHub()

    def decide(self):
        return nightly.decide(self.github, REPOSITORY, HEAD)

    def test_no_earlier_full_pass(self):
        self.assertEqual(self.decide(), (True, 'no earlier night passed in full', None))
        # A night that tested nothing, and one whose testing failed, are passed over.
        self.github.nightly_run(3, OLD, tested='skipped')
        self.github.nightly_run(2, OLD, tested='failure', conclusion='failure')
        self.assertTrue(self.decide()[0])

    def test_code_since_the_last_full_pass(self):
        self.github.nightly_run(3, 'f' * 40, tested='skipped')
        self.github.nightly_run(2, OLD, tested='success')
        run, why, since = self.decide()
        self.assertEqual((run, since), (True, OLD))
        self.assertIn('code or tests changed', why)
        for files in (
            ['tests/plugins/fixtures.py'],
            ['README.md'],
            ['docs/use/plugins.md'],
            ['.github/workflows/x.yml'],
        ):
            with self.subTest(files=files):
                self.github.files = files
                self.assertTrue(self.decide()[0])

    def test_documentation_alone_skips(self):
        self.github.nightly_run(2, OLD, tested='success')
        self.github.files = ['TODO.md', 'docs/develop/ci.md', 'VERSION', 'changes/CI-98.md']
        run, why, since = self.decide()
        self.assertEqual((run, since), (False, OLD))
        self.assertIn('only documentation', why)
        self.github.passes[2] = HEAD
        self.assertIn('is still at', self.decide()[1])
        self.assertFalse(self.decide()[0])

    def test_an_open_incident_or_an_unlisted_comparison_runs(self):
        self.github.nightly_run(2, OLD, tested='success')
        self.github.files = ['TODO.md']
        self.github.compare_status = 'diverged'
        self.assertIn('cannot be listed', self.decide()[1])
        self.github.compare_status = 'ahead'
        self.github.issues.append(incident(kind=nightly.KIND_MISSING))
        run, why, since = self.decide()
        self.assertEqual((run, since), (True, OLD))
        self.assertIn('incident is open', why)
        # A pull request, or an issue without the marker, is no incident.
        self.github.issues = [dict(incident(), pull_request={}), {'number': 2, 'state': 'open', 'body': 'x'}]
        self.assertFalse(self.decide()[0])


class NoNewCommit(unittest.TestCase):
    """jrp, 12 December 2026: the overnight and watchdog runs do their work
    only when main has had a commit since the previous one (CI-103)."""

    def setUp(self):
        self.github = GitHub()
        patcher = mock.patch('sys.stdout')
        self.stdout = patcher.start()
        self.addCleanup(patcher.stop)
        # main() asks the clock; the runs here are dated from NOW.
        watch = nightly.watch
        patcher = mock.patch.object(nightly, 'watch', lambda *args, **kwargs: watch(*args, **kwargs, now=NOW))
        patcher.start()
        self.addCleanup(patcher.stop)

    def printed(self):
        return ''.join(call.args[0] for call in self.stdout.write.call_args_list)

    def scheduled(self):
        return nightly.decide(self.github, REPOSITORY, HEAD, scheduled=True, this_run=7)

    def test_a_scheduled_night_without_a_new_commit_tests_nothing(self):
        # Tonight's run (7); last night's (6) tested HEAD and failed, and its
        # incident is open, which would otherwise make tonight test main.
        self.github.nightly_run(7, HEAD, tested=None, status='in_progress')
        self.github.nightly_run(6, HEAD, tested='failure', conclusion='failure')
        self.github.issues.append(incident())
        run, why, since = self.scheduled()
        self.assertEqual((run, since), (False, None))
        self.assertIn('no commit since the previous overnight run, https://example.invalid/nightly/6', why)
        # A night started by hand still tests main.
        self.assertTrue(nightly.decide(self.github, REPOSITORY, HEAD, this_run=7)[0])
        # So does a scheduled night after a commit.
        self.github.tested[6] = OLD
        self.assertTrue(self.scheduled()[0])

    def test_a_night_that_had_nothing_to_test_counts(self):
        self.github.nightly_run(6, HEAD, tested='skipped')
        self.github.nightly_run(5, OLD, tested='success')
        self.assertFalse(self.scheduled()[0])

    def test_a_night_that_did_not_see_its_workflows_through_does_not_count(self):
        """Cancelled, timed out, or unable to start them: it recorded no
        TESTED_NOTICE, so the commit is tested the next night."""
        cases = {
            'cancelled': {'tested': 'cancelled', 'conclusion': 'cancelled'},
            'could not start': {'tested': 'failure', 'conclusion': 'failure', 'commit': False},
            'still going': {'tested': None, 'status': 'in_progress'},
        }
        for name, night in cases.items():
            with self.subTest(name):
                self.github = GitHub()
                self.github.nightly_run(6, HEAD, **night)
                self.github.nightly_run(5, OLD, tested='success')
                self.assertEqual(self.scheduled()[:2], (True, 'code or tests changed on main since ' + OLD[:12]))

    def test_the_first_night_and_the_run_itself(self):
        self.assertTrue(self.scheduled()[0])
        # Only tonight's own run so far: it is not the previous one.
        self.github.nightly_run(7, HEAD, tested='skipped')
        self.assertTrue(nightly.decide(self.github, REPOSITORY, HEAD, scheduled=True, this_run='7')[0])

    def test_a_night_records_the_commit_it_saw_through(self):
        clock = iter(range(0, 10**6, 60))
        waiting = {'sleep': lambda seconds: None, 'clock': lambda: next(clock)}

        def fail(path, body, method, original=self.github.write):
            answer = original(path, body, method)
            if path.endswith('/vst3.yml/dispatches'):
                self.github.started[answer['workflow_run_id']]['conclusion'] = conclusion
                # A test that failed: the project's verdict.
                self.github.jobs[answer['workflow_run_id']] = [job('Test')] if conclusion == 'failure' else []
            return answer

        self.github.write = fail
        for conclusion, recorded in (
            ('failure', True),
            ('cancelled', False),
            ('timed_out', False),
            ('startup_failure', False),
        ):
            with self.subTest(conclusion):
                self.stdout.reset_mock()
                nightly.run_nightly(self.github, REPOSITORY, HEAD, OLD, 'jrp', **waiting)
                notice = f'::notice title={nightly.TESTED_NOTICE}::{HEAD}'
                self.assertEqual(notice in self.printed(), recorded)

    def test_a_night_whose_report_failed_is_tested_again(self):
        """A failed night records TESTED_NOTICE only once its incident is
        written: if writing it fails, the next night tests the commit."""

        def fail(path, body, method, original=self.github.write):
            if path == f'/repos/{REPOSITORY}/issues':
                raise OSError('502 Bad Gateway')
            answer = original(path, body, method)
            if path.endswith('/vst3.yml/dispatches'):
                self.github.started[answer['workflow_run_id']]['conclusion'] = 'failure'
                self.github.jobs[answer['workflow_run_id']] = [job('Test')]
            return answer

        self.github.write = fail
        clock = iter(range(0, 10**6, 60))
        with self.assertRaises(OSError):
            nightly.run_nightly(
                self.github, REPOSITORY, HEAD, OLD, 'jrp', sleep=lambda seconds: None, clock=lambda: next(clock)
            )
        self.assertNotIn(nightly.TESTED_NOTICE, self.printed())

    def test_later_quiet_nights_do_not_hide_an_unreported_failure(self):
        """A review of 12 December 2026: night 6 failed after the morning
        check without reporting; night 7, with no new commit, had nothing to
        test. Neither the morning check nor a push may pass over night 6."""
        self.github.watchdog_runs = [
            {'id': 21, 'head_sha': HEAD, 'html_url': 'u'},
            {'id': 20, 'head_sha': HEAD, 'html_url': 'u'},
        ]
        self.github.nightly_run(7, HEAD, tested='skipped', created=NOW - timedelta(hours=6))
        self.github.nightly_run(6, HEAD, tested='cancelled', conclusion='cancelled', created=NOW - timedelta(hours=30))
        for event in ('schedule', 'push'):
            with self.subTest(event):
                self.github.issues.clear()
                self.assertEqual(self.watchdog(event), 1)
                self.assertIn('nightly/6 ended "cancelled" without opening an incident', self.github.issues[0]['body'])
        # Reported (an incident names night 6): nothing to say, and the
        # morning check skips again.
        self.github.issues = [incident(1, created='2026-12-11T05:00:00Z', run=6)]
        self.stdout.reset_mock()
        self.assertEqual(self.watchdog('schedule'), 0)
        self.assertIn('Watchdog skipped', self.printed())

    def test_the_nightly_command_passes_its_event_and_run(self):
        self.github.nightly_run(7, HEAD, tested=None, status='in_progress')
        self.github.nightly_run(6, HEAD, tested='success')
        argv = ['decide', '--repository', REPOSITORY, '--head', HEAD, '--run-id', '7']
        with mock.patch.object(nightly, 'github', self.github):
            self.assertEqual(nightly.main([*argv, '--event', 'schedule']), 0)
            self.assertIn('Overnight CI is skipped: main has had no commit since', self.printed())
            self.stdout.reset_mock()
            self.assertEqual(nightly.main([*argv, '--event', 'workflow_dispatch']), 0)
            self.assertIn('is still at', self.printed())

    def watchdog(self, event):
        argv = ['watch', '--repository', REPOSITORY, '--head', HEAD, '--owner', 'jrp', '--run-id', '21']
        with mock.patch.object(nightly, 'github', self.github):
            return nightly.main([*argv, '--event', event])

    def test_the_morning_check_skips_when_nothing_happened(self):
        # The previous scheduled check (20) saw HEAD, and the newest night,
        # long overdue (which a check would report), had nothing to test.
        self.github.watchdog_runs = [
            {'id': 21, 'head_sha': HEAD, 'html_url': 'https://example.invalid/watch/21'},
            {'id': 20, 'head_sha': HEAD, 'html_url': 'https://example.invalid/watch/20'},
        ]
        self.github.nightly_run(6, HEAD, tested='skipped', created=NOW - timedelta(days=3))
        self.assertEqual(self.watchdog('schedule'), 0)
        self.assertIn('Watchdog skipped: main has had no commit since the previous scheduled check', self.printed())
        self.assertIn('https://example.invalid/watch/20', self.printed())
        self.assertEqual(self.github.issues, [])
        # A push is a commit: it checks.
        self.assertEqual(self.watchdog('push'), 1)
        self.assertEqual(len(self.github.issues), 1)

    def test_the_morning_check_runs_after_a_commit(self):
        same = [{'id': 20, 'head_sha': HEAD, 'html_url': 'u'}]
        cases = {
            'main moved since the previous check': ([{'id': 20, 'head_sha': OLD, 'html_url': 'u'}], {}),
            'no previous check': ([], {}),
            # main moved after the check before last, and the night since
            # tested it: main is where the last check saw it, but the night
            # is new.
            'the night tested something': (same, {'tested': 'success'}),
            'the night failed': (same, {'tested': 'failure', 'conclusion': 'failure'}),
            # The commit the last check saw is still waiting for its night.
            'no night since main moved': (same, {'sha': OLD}),
            # A night by hand this morning, with nothing to test, does not
            # hide the scheduled one before it, which failed.
            'a night by hand since': (same, {'tested': 'failure', 'conclusion': 'failure', 'by hand': True}),
        }
        for name, (checks, night) in cases.items():
            with self.subTest(name):
                self.github.watchdog_runs = checks
                self.github.runs = []
                by_hand = night.pop('by hand', False)
                if by_hand:
                    self.github.nightly_run(7, HEAD, tested='skipped', event='workflow_dispatch')
                self.github.nightly_run(
                    6, night.pop('sha', HEAD), **{'tested': 'skipped', **night}, created=NOW - timedelta(days=3)
                )
                self.github.issues.clear()
                self.assertEqual(self.watchdog('schedule'), 1)
                self.assertIn('started 3 days', self.github.issues[0]['body'])


GITHUB_ERROR = 'GitHub Actions has encountered an internal error when running your job.'
TIMED_OUT = 'The job running on runner GitHub Actions 12 has exceeded the maximum execution time of 45 minutes.'


def job(step, conclusion='failure', number=1):
    """A failed job whose first failed step is step (None: no step failed)."""
    steps = [{'name': 'Set up job', 'conclusion': 'success'}]
    if step:
        steps.append({'name': step, 'conclusion': 'failure' if conclusion == 'failure' else conclusion})
    return {
        'id': number,
        'name': 'linux',
        'conclusion': conclusion,
        'html_url': 'https://example.invalid/job',
        'steps': steps,
    }


class OutsideTheProject(unittest.TestCase):
    """jrp, 12 December 2026: a night that failed for reasons outside the
    project is run again until it reaches a verdict."""

    def setUp(self):
        self.github = GitHub()
        patcher = mock.patch('sys.stdout')
        self.stdout = patcher.start()
        self.addCleanup(patcher.stop)

    def printed(self):
        return ''.join(call.args[0] for call in self.stdout.write.call_args_list)

    def night(self, first, reruns=()):
        """Run a night whose vst3 run fails first as (conclusion, jobs), then
        as each of reruns when started again."""

        def fail(path, body, method, original=self.github.write):
            answer = original(path, body, method)
            if path.endswith('/vst3.yml/dispatches'):
                number = answer['workflow_run_id']
                self.github.started[number]['conclusion'] = first[0]
                self.github.jobs[number] = first[1]
                self.github.reruns[number] = list(reruns)
            return answer

        self.github.write = fail
        clock = iter(range(0, 10**6, 60))
        return nightly.run_nightly(
            self.github,
            REPOSITORY,
            HEAD,
            OLD,
            'jrp',
            run_id='77',
            sleep=lambda seconds: None,
            clock=lambda: next(clock),
        )

    def reran(self):
        return [path for _, path, _ in self.github.sent if path.endswith('/rerun-failed-jobs')]

    def test_the_outside_steps_come_from_the_workflows(self):
        outside = nightly.outside_steps()
        # Others' actions, by name or as GitHub names an unnamed one (the
        # pinned ref without its comment), with their Post steps; and the
        # local compiler-cache action, which only runs another's.
        for name in (
            'Run actions/checkout@v7',
            'Post Run actions/checkout@v7',
            'Run actions/upload-artifact@v7',
            'Run actions/upload-artifact@cf430e030ddbb5b0abf93d22962f4752f3646cd9',
            'Cache pre-commit environments',
            'Compiler cache',
            'Post Compiler cache',
        ):
            self.assertIn(name, outside)
        # The project's own steps, and local actions with steps of their own.
        for name in (
            nightly.TESTING_STEP,
            'Decide whether main changed since the last full pass',
            'Keep test evidence',
            'Newest pluginval release',
            'Newest VST3 SDK',
            'Run ./.github/actions/newest-compiler',
        ):
            self.assertNotIn(name, outside)

    def test_workflow_steps_ignores_block_scalars_and_keeps_quoted_hashes(self):
        yaml = (
            'jobs:\n'
            '  j:\n'
            '    steps:\n'
            '      - name: "Step # 1"\n'
            '        uses: actions/checkout@v7  # pinned\n'
            '      - name: Generate YAML\n'
            '        run: |\n'
            '          cat <<EOF\n'
            '          - name: Not a step\n'
            '            uses: fake/action@v1\n'
            '          EOF\n'
        )
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'sample.yml'
            path.write_text(yaml, encoding='utf-8')
            steps = nightly.workflow_steps(path)
        self.assertEqual(len(steps), 2)
        self.assertEqual(steps[0], {'name': 'Step # 1', 'uses': 'actions/checkout@v7'})
        self.assertEqual(steps[1]['name'], 'Generate YAML')
        self.assertNotIn('uses', steps[1])

    def test_which_failures_are_outside_the_project(self):
        self.github.job_notes = {
            2: [GITHUB_ERROR],
            3: [TIMED_OUT],
            4: [],
            5: ['No files were found with the provided path: build/evidence. No artifacts will be uploaded.'],
        }
        outside = {
            'Run actions/checkout@v7',
            'Post Run actions/checkout@v7',
            'Compiler cache',
            'Run actions/upload-artifact@v7',
        }
        for failure, expected in (
            (job('Test'), False),
            (job('Build the VST3 plug-in'), False),
            (job('Run ./.github/actions/newest-compiler'), False),
            (job('Set up job'), True),
            (job('Run actions/checkout@v7'), True),
            (job('Post Run actions/checkout@v7'), True),
            (job('Compiler cache'), True),
            (job(None), True),
            (job('Test', conclusion='cancelled', number=2), True),
            (job('Test', conclusion='cancelled', number=4), True),
            # A job stopped at its time limit is the project's verdict.
            (job('Test', conclusion='cancelled', number=3), False),
            (job('Test', conclusion='timed_out', number=3), False),
            # An upload a project step left without its file.
            (job('Run actions/upload-artifact@v7', number=5), False),
        ):
            with self.subTest(step=failure['steps'][-1]['name'], conclusion=failure['conclusion'], job=failure['id']):
                self.assertEqual(nightly.failed_outside(self.github, REPOSITORY, failure, outside), expected)

    def test_a_project_failure_is_a_verdict(self):
        for first in (
            ('failure', [job('Test')]),
            ('failure', [job('Test', 'cancelled', 3)]),
            ('cancelled', [job('Test'), job(None)]),
            ('failure', [job('Run actions/checkout@v7'), job('Test')]),
        ):
            with self.subTest(first=first):
                self.github = GitHub()
                self.github.job_notes = {3: [TIMED_OUT]}
                self.stdout.reset_mock()
                self.assertEqual(self.night(first), 1)
                self.assertEqual(self.reran(), [])
                self.assertIn(f'::notice title={nightly.TESTED_NOTICE}::{HEAD}', self.printed())

    def test_started_again_until_it_passes(self):
        self.assertEqual(self.night(('failure', [job('Run actions/checkout@v7')]), [('success', [])]), 0)
        self.assertEqual(len(self.reran()), 1)
        # The report says what was started again.
        self.assertIn('### Started again', self.printed())
        self.assertIn('- vst3: attempt 1 of [run', self.printed())
        self.assertIn(f'::notice title={nightly.FULL_RUN_NOTICE}::{HEAD}', self.printed())
        self.assertIn(f'::notice title={nightly.TESTED_NOTICE}::{HEAD}', self.printed())

    def test_started_again_until_a_project_failure(self):
        self.github.job_notes = {7: [GITHUB_ERROR]}
        outside = ('cancelled', [job('Test', conclusion='cancelled', number=7)])
        self.assertEqual(self.night(outside, [('failure', [job('Test')])]), 1)
        self.assertEqual(len(self.reran()), 1)
        self.assertIn(f'::notice title={nightly.TESTED_NOTICE}::{HEAD}', self.printed())
        self.assertNotIn('No verdict', self.github.issues[0]['body'])

    def test_no_verdict_after_every_round(self):
        outside = ('failure', [job(None)])
        self.assertEqual(self.night(outside, [outside] * nightly.RERUN_ROUNDS), 1)
        self.assertEqual(len(self.reran()), nightly.RERUN_ROUNDS)
        self.assertNotIn(nightly.TESTED_NOTICE, self.printed())
        body = self.github.issues[0]['body']
        self.assertIn('No verdict: vst3 failed only outside the project', body)
        self.assertIn(nightly.RUN_MARKER.format(77), body)

    def test_a_run_that_cannot_start_again_has_no_verdict(self):
        self.assertEqual(self.night(('startup_failure', [])), 1)
        self.assertIn('could not start again', self.printed())
        self.assertNotIn(nightly.TESTED_NOTICE, self.printed())


class Run(unittest.TestCase):
    def setUp(self):
        self.github = GitHub()
        patcher = mock.patch('sys.stdout')
        self.stdout = patcher.start()
        self.addCleanup(patcher.stop)

    def run_nightly(self, since=OLD):
        clock = iter(range(0, 10**6, 60))
        return nightly.run_nightly(
            self.github,
            REPOSITORY,
            HEAD,
            since,
            'jrp',
            nightly_url='https://example.invalid/nightly/9',
            sleep=lambda seconds: None,
            clock=lambda: next(clock),
        )

    def test_dispatches_every_gated_workflow_on_main(self):
        started = nightly.dispatch(self.github, REPOSITORY)
        self.assertEqual(list(started), list(ci_scope.WORKFLOWS))
        for method, path, body in self.github.sent:
            self.assertEqual(method, 'POST')
            self.assertEqual(body['ref'], 'main')
            self.assertTrue(body['return_run_details'])
            name = path.split('/workflows/')[1].split('.yml')[0]
            self.assertEqual(body.get('inputs'), nightly.INPUTS.get(name))
        # The smoke campaigns keep their everyday length; the night's own
        # jobs are asked for (CI-108..CI-111).
        self.assertEqual(nightly.INPUTS['fuzz']['seconds'], '60')
        for name in ('regression', 'fuzz', 'release'):
            self.assertEqual(nightly.INPUTS[name]['overnight'], 'true')

    def test_every_input_is_one_the_workflow_takes(self):
        # GitHub refuses to start a workflow with an input it does not
        # declare, which would stop the whole night.
        for name, inputs in nightly.INPUTS.items():
            text = (ROOT / '.github/workflows' / f'{name}.yml').read_text(encoding='utf-8')
            declared = text.split('  workflow_dispatch:\n', 1)[1].split('\n\n', 1)[0]
            for key in inputs:
                with self.subTest(workflow=name, input=key):
                    self.assertRegex(declared, rf'(?m)^      {re.escape(key)}:$')

    def test_a_pass_closes_open_incidents(self):
        self.github.issues = [incident(1), incident(2, nightly.KIND_MISSING)]
        self.assertEqual(self.run_nightly(), 0)
        self.assertEqual([issue['state'] for issue in self.github.issues], ['closed', 'closed'])
        closes = [(method, path) for method, path, body in self.github.sent if body.get('state') == 'closed']
        self.assertEqual(
            closes, [('PATCH', f'/repos/{REPOSITORY}/issues/1'), ('PATCH', f'/repos/{REPOSITORY}/issues/2')]
        )
        comment = next(body['body'] for method, path, body in self.github.sent if path.endswith('/1/comments'))
        self.assertIn('Every workflow passed in full', comment)

    def test_a_failure_opens_an_incident_for_the_owner_then_adds_to_it(self):
        original = self.github.write

        def write(path, body, method):
            answer = original(path, body, method)
            if path.endswith('/vst3.yml/dispatches'):
                number = answer['workflow_run_id']
                self.github.started[number]['conclusion'] = 'failure'
                self.github.jobs[number] = [
                    {'name': 'macos-26 / AUTO', 'conclusion': 'failure', 'html_url': 'https://example.invalid/job/1'},
                    {'name': 'linux', 'conclusion': 'success', 'html_url': 'https://example.invalid/job/2'},
                    {'name': 'scope', 'conclusion': 'skipped', 'html_url': 'https://example.invalid/job/3'},
                ]
                self.github.artifacts[number] = [
                    {'id': 7, 'name': 'vst3-test-evidence', 'expired': False},
                    {'id': 8, 'name': 'old', 'expired': True},
                ]
            return answer

        self.github.write = write
        self.assertEqual(self.run_nightly(), 1)
        self.assertEqual(len(self.github.issues), 1)
        issue = self.github.issues[0]
        self.assertEqual(issue['assignees'], ['jrp'])
        self.assertIn(HEAD[:12], issue['title'])
        body = issue['body']
        for expected in (
            nightly.MARKER,
            nightly.KIND_FAILED,
            'vst3: **failure**',
            'regression: **success**',
            'Job [macos-26 / AUTO](https://example.invalid/job/1): failure',
            'vst3-test-evidence',
            f'Last full pass: `{OLD[:12]}`',
            'PLUG-1: something',
            'Owner: @jrp',
            'https://example.invalid/nightly/9',
        ):
            self.assertIn(expected, body)
        self.assertNotIn('Job [linux]', body)
        self.assertNotIn('[old]', body)
        # The next failure adds to the open incident instead of opening another.
        self.github.sent.clear()
        self.assertEqual(self.run_nightly(), 1)
        self.assertEqual(len(self.github.issues), 1)
        self.assertTrue(any(path.endswith('/issues/1/comments') for _, path, _ in self.github.sent))

    def test_a_dispatch_without_a_run_id_is_an_incident(self):
        self.github.dispatch_answer = {}
        self.assertEqual(self.run_nightly(since=None), 1)
        self.assertIn('could not start every workflow', self.github.issues[0]['body'])

    def test_runs_still_going_at_the_time_limit_fail(self):
        nightly.dispatch(self.github, REPOSITORY)
        number = next(iter(self.github.started))
        self.github.started[number].update(status='in_progress', conclusion=None)
        ticks = iter(range(0, 10**7, 60))
        runs = nightly.wait(
            self.github,
            REPOSITORY,
            {'regression': number},
            limit_hours=0.5,
            sleep=lambda seconds: None,
            clock=lambda: next(ticks),
        )
        self.assertEqual(runs['regression']['status'], 'in_progress')
        self.assertGreater(self.github.polls, 20)
        passed, text = nightly.report(self.github, REPOSITORY, runs, None, HEAD)
        self.assertFalse(passed)
        self.assertIn('still in_progress', text)
        self.assertIn('Last full pass: none recorded.', text)

    def test_a_failed_poll_is_asked_again(self):
        nightly.dispatch(self.github, REPOSITORY)
        self.github.poll_errors = 3
        ticks = iter(range(0, 10**7, 60))
        runs = nightly.wait(
            self.github,
            REPOSITORY,
            dict.fromkeys(['regression'], 1000),
            sleep=lambda seconds: None,
            clock=lambda: next(ticks),
        )
        self.assertEqual(runs['regression']['conclusion'], 'success')

    def test_an_unreadable_commit_passes_nothing(self):
        self.github.poll_errors = 1  # The first lookup, while checking the commits.
        self.github.issues = [incident(1)]
        self.assertEqual(self.run_nightly(), 0)
        self.assertEqual(self.github.issues[0]['state'], 'open')
        self.assertNotIn(nightly.FULL_RUN_NOTICE, self.output())

    def output(self):
        return ''.join(call.args[0] for call in self.stdout.write.call_args_list)

    def test_a_full_pass_records_its_one_commit(self):
        self.assertEqual(self.run_nightly(), 0)
        self.assertIn(f'::notice title={nightly.FULL_RUN_NOTICE}::{HEAD}', self.output())
        self.assertIn(f'::notice title={nightly.TESTED_NOTICE}::{HEAD}', self.output())

    def test_main_moving_while_the_workflows_start(self):
        """jrp, 12 December 2026: workflows that tested different commits
        must not together count as a full pass. Main moves after the second
        dispatch; the two runs on the older commit are cancelled and started
        again on the newer one, and the night records that one."""
        newer = 'd' * 40
        count = []

        def move(name):
            count.append(name)
            if len(count) == 2:
                self.github.main = newer

        self.github.on_dispatch = move
        self.github.issues = [incident(1)]
        self.assertEqual(self.run_nightly(), 0)
        cancels = [path for _, path, _ in self.github.sent if path.endswith('/cancel')]
        self.assertEqual(len(cancels), 2)
        self.assertEqual(len(count), len(ci_scope.WORKFLOWS) + 2)
        self.assertIn(f'::notice title={nightly.FULL_RUN_NOTICE}::{newer}', self.output())
        self.assertEqual(self.github.issues[0]['state'], 'closed')

    def test_realign_ignores_cancel_conflict_when_run_already_finished(self):
        newer = 'd' * 40
        count = []

        def move(name):
            count.append(name)
            if len(count) == 2:
                self.github.main = newer

        orig_write = self.github.write

        def write_with_409(path, body, method):
            if path.endswith('/cancel'):
                raise urllib.error.HTTPError(path, 409, 'Conflict', {}, None)
            return orig_write(path, body, method)

        self.github.on_dispatch = move
        with mock.patch.object(self.github, 'write', side_effect=write_with_409):
            self.assertEqual(self.run_nightly(), 0)
        self.assertIn(f'::notice title={nightly.FULL_RUN_NOTICE}::{newer}', self.output())

    def test_a_failed_restart_is_an_incident(self):
        count = []

        def move(name):
            count.append(name)
            if len(count) == 5:  # main moves before the last workflow starts,
                self.github.main = 'e' * 40
            if len(count) == 6:  # and starting the others again is refused.
                self.github.dispatch_answer = {}

        self.github.on_dispatch = move
        self.assertEqual(self.run_nightly(), 1)
        self.assertIn('starting them again on it failed', self.github.issues[0]['body'])

    def test_main_never_settling_passes_nothing(self):
        moves = (f'{number:040x}' for number in itertools.count(1))

        def move(name):
            self.github.main = next(moves)

        self.github.on_dispatch = move
        self.github.issues = [incident(1)]
        self.assertEqual(self.run_nightly(), 0)
        self.assertNotIn(nightly.FULL_RUN_NOTICE, self.output())
        self.assertIn('tested different commits', self.output())
        self.assertEqual(self.github.issues[0]['state'], 'open', 'no full pass closes nothing')
        # And decide() does not count it: run 9 passed its step but recorded no commit.
        self.github.nightly_run(9, HEAD, tested='success', commit=False)
        self.assertIsNone(nightly.last_full_pass(self.github, REPOSITORY, self.github.runs))


class Watch(unittest.TestCase):
    def setUp(self):
        self.github = GitHub()
        patcher = mock.patch('sys.stdout')
        patcher.start()
        self.addCleanup(patcher.stop)

    def watch(self):
        return nightly.watch(self.github, REPOSITORY, 'jrp', now=NOW)[0]

    def test_in_order(self):
        self.github.nightly_run(5, HEAD, tested='skipped', created=NOW - timedelta(hours=6))
        self.assertIsNone(self.watch())
        # A run started by hand does not stand in for the schedule.
        self.github.runs.insert(0, dict(self.github.runs[0], id=6, event='workflow_dispatch', conclusion='failure'))
        self.assertIsNone(self.watch())
        self.assertEqual(self.github.issues, [])

    def test_missing_run(self):
        self.github.nightly_run(5, HEAD, tested='success', created=NOW - timedelta(hours=40))
        self.assertIn('started 1 day, 16:00:00 ago', self.watch())
        self.assertEqual(self.github.issues[0]['assignees'], ['jrp'])
        self.assertIn(nightly.KIND_MISSING, self.github.issues[0]['body'])
        # Already open: no second issue, no comment and no failed run on every push.
        self.github.sent.clear()
        self.assertEqual(nightly.watch(self.github, REPOSITORY, 'jrp', now=NOW)[1], False)
        self.assertEqual((len(self.github.issues), self.github.sent), (1, []))

    def test_never_ran(self):
        self.github.workflow_created = (NOW - timedelta(hours=3)).isoformat()
        self.assertIsNone(self.watch(), 'just added')
        self.github.workflow_created = '2026-12-01T00:00:00Z'
        self.assertIn('never run on its schedule', self.watch())

    def test_stuck_run(self):
        self.github.nightly_run(5, HEAD, tested=None, created=NOW - timedelta(hours=7), status='in_progress')
        self.assertIn('has not finished', self.watch())

    def test_failure_without_an_incident(self):
        self.github.nightly_run(5, HEAD, tested=None, created=NOW - timedelta(hours=5), conclusion='failure')
        self.assertEqual(nightly.watch(self.github, REPOSITORY, 'jrp', now=NOW)[1], True)
        self.assertIn('without opening an incident', self.github.issues[0]['body'])
        # An incident opened for it answers it, open or closed since.
        for state in ('open', 'closed'):
            with self.subTest(state=state):
                self.github.issues = [incident(1, created='2026-12-12T05:00:00Z', state=state, run=5)]
                self.assertIsNone(self.watch())
        # One opened for another night does not, even when edited since
        # (a review of 12 December 2026): an old incident's edit is no report.
        for run in (4, None):
            with self.subTest(run=run):
                self.github.issues = [
                    incident(1, created='2026-12-11T03:30:00Z', updated='2026-12-12T06:00:00Z', run=run)
                ]
                self.assertIsNotNone(self.watch())

    def test_a_failure_added_to_an_open_incident_is_reported(self):
        """jrp, 12 December 2026: night after night of failures, each added
        to the incident already open, must not raise a watchdog incident."""
        self.github.issues = [incident(1, created='2026-12-10T03:40:00Z')]
        self.github.nightly_run(5, HEAD, tested='failure', created=NOW - timedelta(hours=5), conclusion='failure')
        # Edited since, but not by this night: no report.
        self.github.issues[0]['updated_at'] = '2026-12-12T06:00:00Z'
        self.github.comments[1] = [{'body': 'Looking at it.', 'user': {'login': 'jrp2014'}}]
        self.assertIsNotNone(self.watch())
        self.github.issues = [incident(1, created='2026-12-10T03:40:00Z')]
        self.github.comments.clear()
        # The night failed and commented on incident 1 (as run_nightly() does).
        nightly.open_or_add(self.github, REPOSITORY, nightly.KIND_FAILED, 'title', 'Failed again.', 'jrp', run_id=5)
        self.assertEqual(len(self.github.issues), 1)
        self.assertEqual(self.github.issues[0]['updated_at'], '2026-12-12T09:00:00Z')
        self.assertEqual(nightly.watch(self.github, REPOSITORY, 'jrp', now=NOW), (None, False))
        self.assertEqual(len(self.github.issues), 1)
        # A comment naming the run, but not the bot's, is no report.
        self.github.comments[1][0]['user'] = {'login': 'someone'}
        self.assertIsNotNone(self.watch())
        # A "missing" incident is no report of a failed night.
        self.github.issues = [incident(1, nightly.KIND_MISSING, created='2026-12-12T05:00:00Z')]
        self.assertIsNotNone(self.watch())

    def test_failure_followed_by_a_full_pass_by_hand(self):
        """The recovery ci.md describes: a night started by hand passes in
        full and closes the incident; the failed scheduled night is then
        answered, not reported again on every push."""
        self.github.nightly_run(6, HEAD, tested='success', event='workflow_dispatch', created=NOW - timedelta(hours=2))
        self.github.nightly_run(5, OLD, tested=None, created=NOW - timedelta(hours=5), conclusion='failure')
        self.assertIsNone(self.watch())
        # A night by hand that tested nothing, or failed, is no answer.
        for tested in ('skipped', 'failure'):
            with self.subTest(tested=tested):
                self.github.steps[6] = tested
                self.assertIsNotNone(self.watch())
                self.github.issues.clear()


class Workflows(unittest.TestCase):
    def test_the_nightly_workflow(self):
        text = (ROOT / '.github/workflows' / nightly.NIGHTLY).read_text(encoding='utf-8')
        self.assertIn("    - cron: '17 3 * * *'", text)
        self.assertIn(f"      - name: '{nightly.TESTING_STEP}'", text)
        for permission in ('actions: write', 'issues: write', 'contents: read', 'checks: read'):
            self.assertIn(f'      {permission}\n', text)
        self.assertIn('python3 scripts/nightly.py decide', text)
        self.assertIn('python3 scripts/nightly.py run', text)
        self.assertIn('NIGHTLY_OWNER: jrp2014', text)

    def test_the_watchdog_workflow(self):
        text = (ROOT / '.github/workflows/nightly-watchdog.yml').read_text(encoding='utf-8')
        self.assertIn('python3 scripts/nightly.py watch', text)
        self.assertEqual(nightly.WATCHDOG, 'nightly-watchdog.yml')
        self.assertIn('  push:\n    branches: [main]', text)
        self.assertIn('  schedule:', text)
        self.assertIn('      issues: write\n', text)
        self.assertIn('      checks: read\n', text)
        self.assertIn('NIGHTLY_OWNER: jrp2014', text)

    def test_the_watchdog_allows_for_the_schedule(self):
        text = (ROOT / '.github/workflows' / nightly.NIGHTLY).read_text(encoding='utf-8')
        hour = int(re.search(r"cron: '\d+ (\d+) \* \* \*'", text)[1])
        self.assertLess(hour, 24)
        self.assertGreater(nightly.MISSING_HOURS, 24)
        self.assertLess(nightly.STUCK_HOURS, nightly.MISSING_HOURS)


if __name__ == '__main__':
    unittest.main()
