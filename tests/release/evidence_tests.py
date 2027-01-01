# SPDX-License-Identifier: GPL-2.0-or-later
"""The drafted release evidence binds every entry to the candidate's hashes,
writes only what CI or the smoke test showed as passed, and leaves what a
person judges pending, which the gate refuses (REL-47)."""

import contextlib
import datetime as dt
import io
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
sys.path.insert(0, str(ROOT / 'tests/release'))
import evidence  # noqa: E402
from gate_tests import Fixture  # noqa: E402

MACHINES = json.loads((ROOT / 'tests/release/clean_machines.json').read_text(encoding='utf-8'))


def job(name, conclusion='success', attempt=1):
    return {
        'name': name,
        'conclusion': conclusion,
        'status': 'completed',
        'run_attempt': attempt,
        'html_url': f'https://github.com/o/r/actions/runs/1/job/{abs(hash(name)) % 1000}',
    }


def tag_run(identifier, conclusion='success'):
    return {
        'id': identifier,
        'run_number': identifier,
        'run_attempt': 1,
        'status': 'completed',
        'conclusion': conclusion,
        'html_url': f'https://github.com/o/r/actions/runs/{identifier}',
    }


# What each host test rests on, written out apart from evidence.SMOKE_TESTS so
# that dropping a requirement there fails here.
INSTALLED = {'B.vst3', 'C.vst3', 'C.au', 'H.vst3', 'H.au'}
REQUIRED = {
    ('arm64', 'vst3'): (
        'B.vst3 C.vst3 A.arm C.vst3-arch C.vst3-signature D.render1',
        'B1 B1.window E1.version E1 E1.window F1 F1.rate F1.window',
    ),
    ('arm64', 'au'): ('C.au A.arm C.au-arch C.au-signature', 'G1.version G2 G2.rate G2.window'),
    ('x86_64', 'vst3'): (
        'H.vst3 A.intel H.vst3-arch H.vst3-signature H.render',
        'H.intel H2.version H2 H2.rate',
    ),
    ('x86_64', 'au'): (
        'H.au A.intel H.au-arch H.au-signature H.auval',
        'H.intel H1.version H1 H1.rate H1.window',
    ),
}


class EvidenceTests(Fixture):
    def setUp(self):
        super().setUp()
        # The candidate as the collect job records it: no evidence yet.
        for record in self.candidate['platforms']:
            record['evidence'] = {}
            for qualification in record['installer_evidence'].values():
                qualification['evidence'] = {}
        self.run = {
            'id': 1,
            'status': 'completed',
            'conclusion': 'success',
            'html_url': 'https://github.com/o/r/actions/runs/1',
        }
        self.jobs = [job('collect'), job('check-signed (macos-26, macos-arm64)')]
        self.jobs.append(job('check-signed (macos-26-intel, macos-x86_64)'))
        self.jobs += [job(f'Clean machine ({machine["name"]})') for machine in MACHINES]
        workflows = evidence.REQUIRED_WORKFLOWS + evidence.REPORTED_WORKFLOWS
        self.tag_runs = {workflow: tag_run(10 + n) for n, workflow in enumerate(workflows)}
        self.digests = {asset['name']: asset['sha256'] for asset in self.candidate['assets']}
        self.pkgs = {r['id']: r['installers'][0] for r in self.candidate['platforms'] if r['id'].startswith('macos')}
        arm, intel = self.pkgs['macos-arm64'], self.pkgs['macos-x86_64']
        self.session = {
            'mode': 'window',
            'omitted': 'F3-F6 G4 I1-I3 Q7-restart',
            'version': self.version,
            'source_commit': self.candidate['source_commit'],
            'previous': '1.0.0',
            'os_build': '26C62',
            'macos': '27.3',
            'architecture': 'arm64',
            'cpu': 'Apple M5 Max',
            'versions': {'REAPER': '7.86.0_f6d0464u', 'GarageBand': '10.4.15'},
            'files': {arm: self.digests[arm], intel: self.digests[intel]},
            'automatic': {},
            'answers': {},
            'finished': True,
        }
        # F2 is REAPER's second sample rate, which no host test requires.
        for checks, answers in (*REQUIRED.values(), ('', 'F2 F2.rate F2.window')):
            for key in checks.split():
                version = '1.0.0' if key == 'B.vst3' else self.version if key in INSTALLED else ''
                self.session['automatic'][key] = {'label': key, 'result': 'pass', 'note': version}
            for key in answers.split():
                self.session['answers'][key] = {'label': key, 'result': 'ok', 'note': ''}
        self.session['answers']['G2'].update(label='Did the echo fade three times?', note='three repeats')
        # Parts W and L as a session with nothing to report has them (HOST-31).
        self.session['automatic']['window.look'] = {
            'label': 'Window by script',
            'result': 'pass',
            'note': '89 findings passed, and the script reached its end',
        }
        self.session['look_list'] = '0'

    @property
    def smoke_log(self):
        """The session as mac_smoke.sh's `record` writes it."""
        sections = ('versions', 'files', 'automatic', 'answers', 'finished')
        facts = {k: v for k, v in self.session.items() if k not in sections}
        lines = [('fact', 'format', '1')]
        lines += [('fact', *item) for item in (*facts.items(), *self.session['versions'].items())]
        lines += [('file', *item) for item in self.session['files'].items()]
        for kind, section in (('check', 'automatic'), ('answer', 'answers')):
            for key, item in self.session[section].items():
                lines.append((kind, key, item['result'], item['label'], item['note']))
        if self.session['finished']:
            lines.append(('finished',))
        return ''.join('\t'.join(line) + '\n' for line in lines)

    def draft(self, *, smoke=True, **changes):
        arguments = {
            'run': self.run,
            'jobs': self.jobs,
            'tag_runs': self.tag_runs,
            'machines': MACHINES,
            'smoke': evidence.smoke_facts(self.smoke_log) if smoke else None,
            'record': 'https://github.com/o/r/blob/main/docs/archive/reviews/x.md',
        }
        arguments.update(changes)
        return evidence.draft(self.candidate, self.policy, **arguments)

    def kinds(self, drafted):
        return {e['kind']: e['result'] for e in drafted['evidence']}

    def test_everything_shown_leaves_only_what_a_person_judges(self):
        drafted, notes = self.draft()
        results = self.kinds(drafted)
        self.assertEqual(results.pop('host'), 'pending')
        self.assertEqual(results.pop('license_review'), 'pending')
        self.assertEqual(set(results.values()), {'passed'})
        self.assertEqual(notes['missing'], [])
        # Once a person marks the pending entries passed, the gate has
        # nothing left to refuse: the draft covers every required kind.
        self.assertEqual(notes['after_review'], [])
        # As drafted, the gate refuses: pending is never passed.
        problems = self.gate.production_problems(
            self.gate.with_evidence(self.candidate, drafted, self.policy), self.policy
        )
        self.assertTrue(any('host' in p for p in problems), problems)
        self.assertTrue(any('license_review' in p for p in problems), problems)

    def test_every_entry_is_bound_to_the_candidate_hashes(self):
        drafted, _ = self.draft()
        for item in drafted['evidence']:
            for name, digest in item['files'].items():
                self.assertEqual(digest, self.digests[name], name)
            self.assertRegex(item['record'], r'^https://github\.com/o/r/blob/main/docs/archive/reviews/x\.md#[a-z-]+$')

    def test_host_tests_follow_the_smoke_log(self):
        drafted, _ = self.draft()
        hosts = [e for e in drafted['evidence'] if e['kind'] == 'host']
        self.assertEqual(len(hosts), 4)
        for host in hosts:
            self.assertEqual(host['os_build'], '26C62')
            self.assertEqual(host['host_version'], {'REAPER': '7.86', 'GarageBand': '10.4.15'}[host['host']])
            self.assertEqual(len(host['files']), 1)
            self.assertTrue(next(iter(host['files'])).endswith('.pkg'))
        intel = [h for h in hosts if h['architecture'] == 'x86_64']
        self.assertEqual({tuple(h['formats']) for h in intel}, {('vst3',), ('au',)})
        self.assertTrue(all(h['host_execution'] == 'rosetta' for h in intel))
        self.assertTrue(all('host_execution' not in h for h in hosts if h['architecture'] == 'arm64'))

    def test_wrong_garageband_version_and_heard_echo(self):
        self.session['automatic']['C.au'].update(result='fail', note='1.0.0')
        self.session['answers']['G1.version'].update(result='fail', note='wrong version')
        drafted, notes = self.draft()
        self.assertFalse(any(e.get('host') == 'GarageBand' for e in drafted['evidence']))
        self.assertTrue(any('C.au' in gap for gap in notes['missing']))
        self.assertTrue(notes['after_review'])

    def hosts(self, drafted):
        return {(e['architecture'], *e['formats']) for e in drafted['evidence'] if e['kind'] == 'host'}

    def test_each_format_needs_its_own_installation_and_observations(self):
        for host, (checks, answers) in REQUIRED.items():
            for section, keys in (('automatic', checks.split()), ('answers', answers.split())):
                for key in keys:
                    # What two host tests share, such as the package's receipt, holds back both.
                    sharing = {other for other, required in REQUIRED.items() if key in ' '.join(required).split()}
                    for result in ('missing', 'fail', 'skip', 'wrong version'):
                        if result == 'wrong version' and key not in INSTALLED:
                            continue
                        with self.subTest(host=host, key=key, result=result):
                            items = self.session[section]
                            saved = items.pop(key)
                            if result == 'wrong version':
                                items[key] = dict(saved, note=self.version + '0')
                            elif result != 'missing':
                                items[key] = dict(saved, result=result)
                            draft, notes = self.draft()
                            items[key] = saved
                            self.assertEqual(self.hosts(draft), set(REQUIRED) - sharing)
                            self.assertTrue(any(key in gap for gap in notes['missing']), notes['missing'])
                            self.assertTrue(notes['after_review'])

    def test_a_failed_answer_no_host_test_requires_is_still_listed(self):
        self.session['answers']['G3'] = {'label': 'Refusal clear?', 'result': 'fail', 'note': 'no reason given'}
        draft, notes = self.draft()
        self.assertEqual(self.hosts(draft), set(REQUIRED))
        self.assertIn('smoke test: G3 "Refusal clear?" failed (no reason given)', notes['missing'])

    def test_only_confirmed_rates_are_drafted(self):
        for mode in ('core', 'window', 'extended'):
            self.session['mode'] = mode
            if mode == 'extended':
                for n in (2, 3):
                    self.session['automatic'][f'D.render{n}'] = {'label': 'render', 'result': 'pass', 'note': ''}
            for key in ('F2', 'F2.rate', 'F2.window'):
                for result in ('ok', 'skip', 'fail'):
                    with self.subTest(mode=mode, key=key, result=result):
                        self.session['answers'][key]['result'] = result
                        draft, notes = self.draft()
                        native = next(
                            e for e in draft['evidence'] if e.get('host') == 'REAPER' and e['architecture'] == 'arm64'
                        )
                        self.assertEqual(native['sample_rates'], [48000, 96000] if result == 'ok' else [48000])
                        self.assertEqual(any('F2' in gap for gap in notes['missing']), result != 'ok')
                self.session['answers'][key]['result'] = 'ok'

    def test_truncated_session_or_header_alone_is_not_host_evidence(self):
        self.session['finished'] = False
        draft, notes = self.draft()
        self.assertNotIn('host', self.kinds(draft))
        self.assertTrue(notes['after_review'])
        self.session['finished'] = True
        self.session['answers'].clear()
        self.assertNotIn('host', self.kinds(self.draft()[0]))

    def test_rejects_malformed_or_ambiguous_records(self):
        good = self.smoke_log
        for text, reason in (
            (good[:-1], 'middle of a line'),
            (good.replace('\tok\t', '\tyes\t', 1), 'is not a fact'),
            (good.replace('\tpass\t', '\tok\t', 1), 'is not a fact'),
            (good + 'answer\tJ1\tok\tlate\t\n', 'follows the end'),
            (good.replace('answer\tG2\t', 'answer\tB1\t'), 'repeats B1'),
            (good.replace('fact\tprevious\t1.0.0\n', ''), 'do not give previous'),
            (good.replace('fact\tformat\t1', 'fact\tformat\t2'), 'EVIDENCE os_build'),
        ):
            with self.subTest(reason=reason), self.assertRaisesRegex(ValueError, reason):
                evidence.smoke_facts(text)
        for field in ('version', 'source_commit'):
            old = self.session[field]
            self.session[field] = 'different'
            with self.assertRaisesRegex(ValueError, 'differs from the candidate'):
                self.draft()
            self.session[field] = old

    def test_a_check_that_did_not_pass_is_left_out_and_listed(self):
        cases = [
            (
                'clean machine',
                {'jobs': [j for j in self.jobs if j['name'] != f'Clean machine ({MACHINES[0]["name"]})']},
                {'clean_install', 'download', 'uninstall'},
                'did not run',
            ),
            (
                'failed clean machine',
                {'jobs': [job(j['name'], 'failure') if j['name'].startswith('Clean') else j for j in self.jobs]},
                {'clean_install', 'download', 'uninstall'},
                'did not pass',
            ),
            (
                'tag CI',
                {'tag_runs': dict(self.tag_runs, fuzz=tag_run(99, 'failure'))},
                {'automated', 'sanitizers'},
                'full CI on the tag',
            ),
            (
                'unsigned run',
                {'jobs': [j for j in self.jobs if not j['name'].startswith('check-signed')]},
                {'upgrade'},
                'upgrade on macOS',
            ),
            (
                'failed run',
                {'run': dict(self.run, conclusion='failure')},
                {'automated', 'sanitizers', 'source_rebuild'},
                'candidate run',
            ),
        ]
        for label, changes, absent, reason in cases:
            with self.subTest(label):
                drafted, notes = self.draft(**changes)
                self.assertFalse(absent & set(self.kinds(drafted)), self.kinds(drafted))
                self.assertTrue(any(reason in gap for gap in notes['missing']), notes['missing'])
                self.assertTrue(notes['after_review'])

    def test_clean_machines_hold_only_for_their_platforms_and_once_finished(self):
        machines = [m for m in MACHINES if m['platform'] != 'windows-x86']
        drafted, notes = self.draft(machines=machines)
        clean = next(e for e in drafted['evidence'] if e['kind'] == 'clean_install')
        self.assertFalse(any('windows-x86.' in name for name in clean['files']), clean['files'])
        self.assertIn('clean machines: none listed for windows-x86', notes['missing'])
        # A platform added after the tag: its machines had nothing to run.
        later = {'name': 'Later', 'platform': 'linux-riscv64'}
        drafted, notes = self.draft(machines=[*MACHINES, later])
        self.assertEqual(self.kinds(drafted)['clean_install'], 'passed')
        self.assertEqual(notes['missing'], [])
        running = dict(job(f'Clean machine ({MACHINES[0]["name"]})'), status='in_progress', conclusion=None)
        jobs = [running if j['name'] == running['name'] else j for j in self.jobs]
        drafted, notes = self.draft(jobs=jobs)
        self.assertNotIn('clean_install', self.kinds(drafted))
        self.assertTrue(any('has not finished' in gap for gap in notes['missing']), notes['missing'])

    def test_the_draft_runs_only_the_clean_machines_that_did_not_pass(self):
        # REL-50: a run since REL-47 passed them all; the draft runs none.
        names = [m['name'] for m in MACHINES]
        self.assertEqual(evidence.clean_machines_left(MACHINES, self.jobs, MACHINES), ([], names))
        # A run before REL-47 ran none; the draft runs every one, as it does
        # for a tag without a list.
        others = [j for j in self.jobs if not j['name'].startswith('Clean machine (')]
        self.assertEqual(evidence.clean_machines_left(MACHINES, others, MACHINES), (MACHINES, []))
        self.assertEqual(evidence.clean_machines_left(MACHINES, self.jobs, None), (MACHINES, []))
        # A machine whose entry changed since the tag, under the same name,
        # ran another way: it runs again.
        changed = [dict(MACHINES[0], container='ubuntu:22.04-minimal'), *MACHINES[1:]]
        self.assertEqual(evidence.clean_machines_left(changed, self.jobs, MACHINES), ([changed[0]], names[1:]))
        # One that failed, is still running, or ran only on a later version
        # of the list is run again; the rest are reused.
        failed, running, added = MACHINES[0], MACHINES[1], dict(MACHINES[2], name='Ubuntu 26.04')
        jobs = [
            dict(j, conclusion='failure')
            if j['name'] == f'Clean machine ({failed["name"]})'
            else dict(j, status='in_progress', conclusion=None)
            if j['name'] == f'Clean machine ({running["name"]})'
            else j
            for j in self.jobs
        ]
        left, reused = evidence.clean_machines_left([*MACHINES, added], jobs, [*MACHINES, added])
        self.assertEqual(left, [failed, running, added])
        self.assertEqual(reused, [m['name'] for m in MACHINES[2:]])

    def test_the_workloads_run_does_not_hold_the_evidence(self):
        drafted, notes = self.draft(tag_runs=dict(self.tag_runs, workloads=tag_run(98, 'failure')))
        self.assertEqual(self.kinds(drafted)['automated'], 'passed')
        self.assertEqual(notes['missing'], [])

    def test_no_smoke_log_means_no_host_tests(self):
        drafted, notes = self.draft(smoke=False)
        self.assertNotIn('host', self.kinds(drafted))
        self.assertIn('host tests: no smoke log given (--smoke)', notes['missing'])

    def test_refuses_a_smoke_test_of_other_files(self):
        name = self.pkgs['macos-x86_64']
        self.session['files'][name] = 'f' * 64
        with self.assertRaisesRegex(ValueError, 'not this candidate'):
            self.draft()
        del self.session['files'][name]
        with self.assertRaisesRegex(ValueError, 'no SHA-256'):
            self.draft()

    def test_refuses_a_smoke_test_on_an_intel_mac(self):
        self.session['architecture'] = 'x86_64'
        with self.assertRaisesRegex(ValueError, 'Apple silicon only'):
            self.draft()

    def test_skipped_rosetta_and_failed_or_missing_render(self):
        checks = self.session['automatic']
        for key in list(checks):
            if key.startswith('H.'):
                del checks[key]
        self.session['mode'] = 'extended'
        draft, notes = self.draft()
        self.assertEqual([e['host'] for e in draft['evidence'] if e['kind'] == 'host'], ['GarageBand'])
        self.assertTrue(any('D.render2' in gap for gap in notes['missing']))
        checks['D.render2'] = {'label': 'second render', 'result': 'fail', 'note': ''}
        checks['A.files'] = {'label': 'A1 checksums', 'result': 'fail', 'note': ''}
        draft, notes = self.draft()
        self.assertIn('smoke test: "A1 checksums" failed', notes['missing'])
        self.assertEqual([e['host'] for e in draft['evidence'] if e['kind'] == 'host'], ['GarageBand'])

    def test_a_host_that_was_not_installed_gives_no_test(self):
        self.session['versions']['GarageBand'] = 'none'
        drafted, notes = self.draft()
        self.assertNotIn('GarageBand', {e.get('host') for e in drafted['evidence']})
        self.assertTrue(any('GarageBand was not installed' in gap for gap in notes['missing']))

    def test_old_q4_is_never_split_into_inferred_results(self):
        for host in ('REAPER', 'GarageBand'):
            self.session['answers'][f'{host}.Q4'] = {'label': 'Gain?', 'result': 'fail', 'note': 'Undo removed insert'}
        summary = evidence.gain_results(evidence.smoke_facts(self.smoke_log))
        self.assertIn('- GarageBand (combined answer): **fail**', summary)
        self.assertFalse(any('Return' in line or 'Undo' in line for line in summary))
        self.session['mode'] = 'core'
        self.assertEqual(evidence.gain_results(evidence.smoke_facts(self.smoke_log)), [])

    def test_q4_reports_only_the_applicable_keys_without_changing_playback_evidence(self):
        before, _ = self.draft()
        for key, result in [
            ('REAPER.Q4.second', 'ok'),
            ('REAPER.Q4.undo', 'skip'),
            ('REAPER.Q4.close', 'ok'),
            ('GarageBand.Q4.escape', 'fail'),
        ]:
            self.session['answers'][key] = {'label': 'Gain?', 'result': result, 'note': 'check focus'}
        after, notes = self.draft()
        self.assertEqual(before, after)
        self.assertIn('smoke test: GarageBand.Q4.escape "Gain?" failed (check focus)', notes['missing'])
        for mode in ('window', 'extended'):
            self.session['mode'] = mode
            summary = evidence.gain_results(evidence.smoke_facts(self.smoke_log))
            self.assertIn('- REAPER second Escape: **ok**', summary)
            self.assertLess(
                summary.index('- REAPER Undo: **skip**'), summary.index('- REAPER close and reopen: **ok**')
            )
            self.assertIn('- GarageBand Return: **missing**', summary)
            self.assertIn('- GarageBand Escape: **fail**', summary)
            self.assertFalse(any('GarageBand Undo' in line or 'GarageBand second' in line for line in summary))

    def test_an_answer_the_smoke_tests_script_gave_stands_for_the_persons(self):
        # HOST-31: mac_smoke.sh records what its script found in REAPER as a
        # check under the question's key, and once its answers stand does not
        # ask a question that passed.
        self.session['script_answers'] = 'stand'
        for key in ('E1.version', 'E1', 'H2'):
            del self.session['answers'][key]
            self.session['automatic'][key] = {
                'label': f'REAPER by script: {key}',
                'result': 'pass',
                'note': f'what the script found for {key}',
            }
        found, notes = self.draft()
        self.assertEqual(len([e for e in found['evidence'] if e['kind'] == 'host']), 4)
        self.assertEqual(notes['missing'], [])
        smoke = evidence.smoke_facts(self.smoke_log)
        text = evidence.report(
            self.candidate,
            notes,
            run=self.run,
            tag='v' + self.version,
            tag_runs=self.tag_runs,
            smoke=smoke,
            responsiveness=[],
            today=dt.date(2026, 12, 29),
        )
        self.assertIn('Answered by the script in REAPER, and not asked of the person:', text)
        self.assertIn('- E1.version: what the script found for E1.version', text)
        self.assertNotIn('- F1: ', text)
        # One that failed or was skipped is no answer, and a person's answer comes first.
        for result in ('fail', 'skip'):
            self.session['automatic']['H2']['result'] = result
            _, notes = self.draft()
            self.assertTrue([line for line in notes['missing'] if f'H2 was not confirmed ({result})' in line], result)
        self.session['answers']['H2'] = {'label': 'H2', 'result': 'ok', 'note': ''}
        smoke = evidence.smoke_facts(self.smoke_log)
        self.assertTrue(evidence.confirmed(smoke, 'H2'))
        self.assertFalse(evidence.scripted(smoke, 'H2'))
        self.session['answers']['H2']['result'] = 'fail'
        self.session['automatic']['H2']['result'] = 'pass'
        self.assertFalse(evidence.confirmed(evidence.smoke_facts(self.smoke_log), 'H2'))
        # While the script only runs beside the person, its pass answers nothing by itself.
        for mode in ('beside', None):
            self.session.pop('script_answers')
            if mode:
                self.session['script_answers'] = mode
            self.assertFalse(evidence.confirmed(evidence.smoke_facts(self.smoke_log), 'E1'), mode)
            self.session['script_answers'] = 'stand'
        self.assertTrue(evidence.confirmed(evidence.smoke_facts(self.smoke_log), 'E1'))
        self.session['script_answers'] = 'perhaps'
        with self.assertRaisesRegex(ValueError, "script_answers as 'perhaps'"):
            evidence.smoke_facts(self.smoke_log)

    def short_walk(self):
        """The session as the short walk leaves it (HOST-31, step 7): the
        script answered in REAPER wherever it can, the version and the rates
        came from the Convolver log, and the lists at other rates were not
        asked."""
        self.session.update(mode='short', script_answers='stand', omitted='the deeper checks: list-rates')
        answers, checks = self.session['answers'], self.session['automatic']
        by_script = 'B1 B1.window E1.version E1 E1.window H.intel H2.version H2 H2.rate H1.version H1 H1.rate H1.window'
        for key in by_script.split():
            del answers[key]
            checks[key] = {'label': f'REAPER by script: {key}', 'result': 'pass', 'note': f'found for {key}'}
        for key, host in (('F1.rate', 'REAPER'), ('G1.version', 'GarageBand'), ('G2.rate', 'GarageBand')):
            del answers[key]
            checks[key] = {'label': f'{host} runs it (the Convolver log)', 'result': 'pass', 'note': ''}
        for key in ('F2', 'F2.rate', 'F2.window'):
            del answers[key]

    def methods(self, drafted):
        return {
            (e['host'], e['architecture'], *e['formats']): e.get('method')
            for e in drafted['evidence']
            if e['kind'] == 'host'
        }

    def test_each_host_test_says_how_it_was_made(self):
        # A person answered everything: the walk beside the script, or an older one.
        drafted, _ = self.draft()
        self.assertEqual(set(self.methods(drafted).values()), {'hand'})
        self.short_walk()
        drafted, notes = self.draft()
        self.assertEqual(notes['missing'], [])
        self.assertEqual(
            self.methods(drafted),
            {
                # The upgrade by script, the echo list by hand.
                ('REAPER', 'arm64', 'vst3'): 'script-and-hand',
                # What the log gave belongs to the step the person worked.
                ('GarageBand', 'arm64', 'au'): 'hand',
                ('REAPER', 'x86_64', 'vst3'): 'script',
                ('REAPER', 'x86_64', 'au'): 'script',
            },
        )
        # The gate reads the file it drafted, and refuses a method it does not know.
        evidence.with_evidence(self.candidate, drafted, self.policy)
        host = next(e for e in drafted['evidence'] if e['kind'] == 'host')
        for wrong in ('by magic', ['script'], ''):
            host['method'] = wrong
            with self.assertRaisesRegex(ValueError, 'gives method as .* not as one of script, hand, script-and-hand'):
                evidence.with_evidence(self.candidate, drafted, self.policy)

    def test_what_the_short_walk_did_not_ask_is_not_missing(self):
        self.short_walk()
        drafted, notes = self.draft()
        native = next(e for e in drafted['evidence'] if e.get('host') == 'REAPER' and e['architecture'] == 'arm64')
        self.assertEqual(native['sample_rates'], [48000])
        self.assertEqual(notes['missing'], [])
        # Once an entry of the look list sends the walk to the lists at other rates, they count.
        answers, checks = self.session['answers'], self.session['automatic']
        for key in ('F2', 'F2.window'):
            answers[key] = {'label': key, 'result': 'ok', 'note': ''}
        checks['F2.rate'] = {'label': 'REAPER at 96000 Hz (the Convolver log)', 'result': 'pass', 'note': ''}
        drafted, notes = self.draft()
        native = next(e for e in drafted['evidence'] if e.get('host') == 'REAPER' and e['architecture'] == 'arm64')
        self.assertEqual(native['sample_rates'], [48000, 96000])
        checks['F2.rate'].update(result='skip', note='F2 was not answered ok')
        answers['F2']['result'] = 'skip'
        _, notes = self.draft()
        self.assertTrue(any('F2, F2.rate unconfirmed, leaving out 96000 Hz' in gap for gap in notes['missing']))

    def test_what_the_log_gave_counts_whoever_answered_the_rest(self):
        self.short_walk()
        for answers in ('stand', 'beside'):
            self.session['script_answers'] = answers
            smoke = evidence.smoke_facts(self.smoke_log)
            for key in ('F1.rate', 'G1.version', 'G2.rate'):
                self.assertTrue(evidence.confirmed(smoke, key), (answers, key))
                self.assertFalse(evidence.scripted(smoke, key))
        self.session['script_answers'] = 'stand'
        # Read only for a step answered ok: skipped with the step, it confirms nothing.
        self.session['automatic']['G2.rate'].update(result='skip', note='G2 was not answered ok')
        self.session['answers']['G2'].update(
            result='skip',
            note='not observed: answered ok, but the Convolver log has no line from Convolver 1.0.1 in GarageBand',
        )
        drafted, notes = self.draft()
        self.assertNotIn(('GarageBand', 'arm64', 'au'), self.methods(drafted))
        self.assertTrue(any('G2 was not confirmed (skip)' in gap for gap in notes['missing']), notes['missing'])
        text = self.report(notes)
        self.assertIn('Read from the Convolver log for a step answered ok, and not asked:', text)
        self.assertIn('- F1.rate: REAPER runs it (the Convolver log)', text)
        self.assertNotIn('- G2.rate: GarageBand runs it (the Convolver log)\n', text)
        self.assertIn('- G2.rate: GarageBand runs it (the Convolver log) (G2 was not answered ok)', text)
        self.assertIn('Answered ok and not taken, because the Convolver log shows no such host at work', text)
        self.assertIn(
            '- G2. Did the echo fade three times? (answered ok, but the Convolver log has no line from Convolver '
            '1.0.1 in GarageBand)',
            text,
        )
        self.assertIn('Walkthrough: short (finished).', text)
        self.assertIn('### Gain and Escape (Q4)', text)

    def test_a_failed_finding_of_the_script_against_the_persons_ok(self):
        # While the script only runs beside the person, the person's answer
        # decides and the failed finding is listed; once its answers stand,
        # the row is left out.
        self.session['automatic']['H2'] = {'label': 'REAPER by script: H2', 'result': 'fail', 'note': 'differs'}
        rows = {}
        for mode in ('beside', 'stand'):
            self.session['script_answers'] = mode
            found, notes = self.draft()
            rows[mode] = len([e for e in found['evidence'] if e['kind'] == 'host'])
            self.assertTrue([line for line in notes['missing'] if 'REAPER by script: H2' in line], mode)
            unconfirmed = [line for line in notes['missing'] if 'H2 was not confirmed (ok, the script: fail)' in line]
            self.assertEqual(bool(unconfirmed), mode == 'stand')
        self.assertEqual(rows, {'beside': 4, 'stand': 3})
        smoke = evidence.smoke_facts(self.smoke_log)
        text = evidence.report(
            self.candidate,
            notes,
            run=self.run,
            tag='v' + self.version,
            tag_runs=self.tag_runs,
            smoke=smoke,
            responsiveness=[],
            today=dt.date(2026, 12, 29),
        )
        self.assertIn(
            "### The script beside the tester\n\nThe script's findings in REAPER beside the person's answers:", text
        )
        self.assertIn('### Guided answers\n\n<details><summary>Every question and its answer</summary>', text)
        self.assertIn('- H2: the script fail, the person ok', text)

    def report(self, notes):
        return evidence.report(
            self.candidate,
            notes,
            run=self.run,
            tag='v' + self.version,
            tag_runs=self.tag_runs,
            smoke=evidence.smoke_facts(self.smoke_log),
            responsiveness=[],
            today=dt.date(2026, 12, 29),
        )

    def test_where_the_script_and_the_person_differ(self):
        # HOST-31, step 5: before the script's answers may stand, the report
        # sets each of its findings beside the person's answer to the same
        # question, whichever host test the question belongs to, and names
        # the ones that differ. A skip on either side compares nothing.
        self.session['script_answers'] = 'beside'
        found = {'B1': 'pass', 'E1': 'pass', 'H2': 'fail', 'H1': 'skip', 'E2.undo': 'pass'}
        for key, result in found.items():
            self.session['automatic'][key] = {
                'label': f'REAPER by script: {key}',
                'result': result,
                'note': f'{key} read',
            }
        self.session['answers']['E2.undo'] = {
            'label': 'Did Undo take the gain back?',
            'result': 'fail',
            'note': 'no step',
        }
        self.session['answers']['E1']['result'] = 'skip'
        # A finding with no question of its own, and a question the script did not try.
        self.session['automatic']['script.upgrade.log'] = {
            'label': 'REAPER by script: log',
            'result': 'pass',
            'note': '',
        }
        _, notes = self.draft()
        text = self.report(notes)
        for line in (
            '- B1: the script pass, the person ok',
            '- H2: the script fail, the person ok',
            '- E2.undo: the script pass, the person fail',
            'They differ on 2 of the 3 that both answered:\n',
            '- H2. H2',
            '- E2.undo. Did Undo take the gain back?',
            '  - the script: pass (E2.undo read)',
            '  - the person: fail (no step)\n',
            'One of the two skipped 2, which compares nothing: E1, H1.\n',
        ):
            self.assertIn(line + '\n', text)
        self.assertNotIn('- script.upgrade.log: the script', text)
        self.assertNotIn('- F1: the script', text)
        # With nothing between them, it says so; with nothing to compare, nothing.
        self.session['answers']['E2.undo']['result'] = 'ok'
        self.session['automatic']['H2']['result'] = 'pass'
        _, notes = self.draft()
        self.assertIn('They agree on all 3 that both answered.\n', self.report(notes))
        for key in found:
            del self.session['automatic'][key]
        _, notes = self.draft()
        self.assertNotIn('beside the tester', self.report(notes))

    def test_the_window_by_script_is_reported_for_the_review_of_its_pictures(self):
        # Part W takes no question's place: the report says what its script
        # found and asks for the review of the pictures; a part that left
        # none is missing evidence, and a finding that failed is a failed check.
        _, notes = self.draft()
        text = self.report(notes)
        self.assertEqual(notes['missing'], [])
        self.assertIn('### The window by script\n\n`window.look`: **pass** (89 findings passed, and the script', text)
        self.assertIn('**To write:** what `scripts/smoke/window_compare.py` printed', text)
        checks = self.session['automatic']
        checks['window.look'].update(result='skip', note='its script was not fetched or its host did not compile')
        _, notes = self.draft()
        gap = 'the window by script: skipped (its script was not fetched or its host did not compile), so there'
        self.assertTrue([line for line in notes['missing'] if line.startswith(gap)], notes['missing'])
        self.assertEqual(len([e for e in self.draft()[0]['evidence'] if e['kind'] == 'host']), 4)
        # mac_smoke.sh records a failed finding under its own key and no window.look.
        del checks['window.look']
        checks['window.gain.typed'] = {
            'label': 'Window by script: window.gain.typed',
            'result': 'fail',
            'note': 'still 0',
        }
        _, notes = self.draft()
        text = self.report(notes)
        self.assertEqual(notes['missing'], ['smoke test: "Window by script: window.gain.typed" failed'])
        self.assertIn(
            'The script did not count the window as looked at (`window.look`), for what failed below.\n\n'
            '- window.gain.typed: **fail** (still 0)\n\n**To write:**',
            text,
        )
        del checks['window.gain.typed']
        _, notes = self.draft()
        self.assertTrue(notes['missing'][0].startswith('the window by script: part W recorded nothing'))
        self.assertIn('Part W recorded nothing', self.report(notes))
        # A session that stopped early says so once, not part by part.
        self.session['finished'] = False
        self.assertFalse([line for line in self.draft()[1]['missing'] if 'window' in line or 'look list' in line])

    def test_the_look_list_is_listed_with_what_leaves_the_page(self):
        # Part L asks each entry of docs/project/host-look.md at the commit
        # under test: an entry answered ok leaves the page once the release
        # is published, and any other stays.
        entries = {
            'L1': ('ok', 'PLUG-9: drop a file on the window. Does the badge say Active?', ''),
            'L2': ('fail', 'EDGE-4: press B. Does the echo change?', 'no change'),
            'L3': ('skip', 'PLUG-7: open Speakers. Do both meters move?', 'no time'),
        }
        self.session['look_list'] = '4'
        for key, (result, label, note) in entries.items():
            self.session['answers'][key] = {'label': label, 'result': result, 'note': note}
        _, notes = self.draft()
        text = self.report(notes)
        self.assertIn(
            '### The look list\n\n- L1. PLUG-9: drop a file on the window. Does the badge say Active? **ok**\n', text
        )
        self.assertIn('- L2. EDGE-4: press B. Does the echo change? **fail** no change\n', text)
        self.assertIn('- L4. **no answer**\n', text)
        self.assertIn(
            '- L4. **no answer**\n\nAnswered ok, to take out of the page once the release is published: L1.\n\n'
            'To stay on the page, or to become an open item: L2 (fail), L3 (skip), L4 (no answer).\n\n',
            text,
        )
        self.assertIn('the look list: L4 has no answer', notes['missing'])
        self.assertTrue([line for line in notes['missing'] if line.startswith('smoke test: L2 "EDGE-4')])
        self.assertEqual(len([e for e in self.draft()[0]['evidence'] if e['kind'] == 'host']), 4)
        # No entry, a page that could not be read, a core run, and results that never say.
        self.session['look_list'] = '0'
        _, notes = self.draft()
        self.assertIn('The list at the commit under test had no entry.', self.report(notes))
        self.assertEqual(
            notes['missing'][:1], ['smoke test: L2 "EDGE-4: press B. Does the echo change?" failed (no change)']
        )
        for key in entries:
            del self.session['answers'][key]
        del self.session['look_list']
        _, notes = self.draft()
        self.assertEqual(notes['missing'], ['the look list: the results do not say that part L was reached'])
        self.session['automatic']['L.list'] = {'label': 'Look list', 'result': 'skip', 'note': 'could not be read'}
        _, notes = self.draft()
        self.assertEqual(notes['missing'], ['the look list: not asked (could not be read)'])
        self.assertIn('### The look list\n\nNot asked: could not be read.\n', self.report(notes))
        del self.session['automatic']['L.list']
        self.session.update(mode='core', omitted='E3 F3-F6 G4 I1-I3 N1-N8 L Q1-Q9 M1-M2')
        _, notes = self.draft()
        self.assertEqual(notes['missing'], [])
        self.assertIn('Not asked: a core run leaves part L out.', self.report(notes))
        for damaged in ('ten', '-1', '1.5', ''):
            self.session['look_list'] = damaged
            with self.assertRaisesRegex(ValueError, 'look_list'):
                evidence.smoke_facts(self.smoke_log)

    def test_report_lists_what_a_person_writes(self):
        self.session['automatic']['H.restore'] = {'label': 'Restore', 'result': 'skip', 'note': 'No Rosetta'}
        self.session['automatic']['H.extra'] = {'label': 'H2 REAPER under Rosetta', 'result': 'fail', 'note': ''}
        _, notes = self.draft()
        text = evidence.report(
            self.candidate,
            notes,
            run=self.run,
            tag='v' + self.version,
            tag_runs=dict(self.tag_runs, workloads=tag_run(98, 'failure')),
            smoke=evidence.smoke_facts(self.smoke_log),
            responsiveness=[job('responsiveness', 'failure'), job('responsiveness', 'success', 2)],
            today=dt.date(2026, 12, 19),
        )
        self.assertTrue(text.startswith('<!-- SPDX-License-Identifier: GPL-2.0-or-later -->\n# Release evidence'))
        # Each record link's anchor is a heading of the report, as GitHub
        # makes anchors: lower case, punctuation dropped, spaces to hyphens.
        anchors = {
            re.sub(r'[^a-z0-9 -]', '', heading.lower()).replace(' ', '-')
            for heading in re.findall(r'^## (.+)$', text, re.MULTILINE)
        }
        self.assertLessEqual(set(evidence.SECTIONS.values()), anchors)
        self.assertIn('Outside this host walkthrough: F3-F6 G4 I1-I3 Q7-restart.', text)
        self.assertIn(f'C.au: {self.version} (pass)', text)
        self.assertIn('Skipped automatic checks:\n\n- H.restore: Restore (No Rosetta)', text)
        self.assertIn('Failed automatic checks:\n\n- H2 REAPER under Rosetta', text)
        self.assertIn('- smoke test: "H2 REAPER under Rosetta" failed', text)
        self.assertIn('Did the echo fade three times? **ok** three repeats', text)
        self.assertIn('### Gain and Escape (Q4)', text)
        self.assertIn('what the workloads run showed', text)
        self.assertIn('- attempt 1: failure', text)
        for name, digest in self.digests.items():
            self.assertIn(f'| `{name}` | `{digest}` |', text)


class CleanMachinesLeftCommandTests(unittest.TestCase):
    """REL-50: what publish.yml runs, `evidence.py RUN --clean-machines-left
    MAIN --ran-from TAG`, with the API answered here."""

    def left(self, jobs, *, ran=True, changed=False):
        run = {'id': 7, 'event': 'workflow_dispatch', 'head_branch': 'v1.4.20', 'head_sha': 'abc'}

        def gh_api(endpoint):
            if endpoint.endswith('/actions/runs/7'):
                return json.dumps(run)
            self.assertIn('/actions/runs/7/jobs?filter=latest', endpoint)
            return json.dumps({'jobs': jobs})

        with tempfile.TemporaryDirectory() as temporary:
            listed = Path(temporary) / 'main.json'
            here = [dict(MACHINES[0], os='ubuntu-26.04'), *MACHINES[1:]] if changed else MACHINES
            listed.write_text(json.dumps(here), encoding='utf-8')
            tagged = Path(temporary) / 'tagged.json'
            if ran:
                tagged.write_text(json.dumps(MACHINES), encoding='utf-8')
            printed = io.StringIO()
            arguments = ['7', '--clean-machines-left', str(listed), '--ran-from', str(tagged)]
            with mock.patch.object(evidence, 'gh_api', gh_api), contextlib.redirect_stdout(printed):
                self.assertEqual(evidence.main(arguments), 0)
        return json.loads(printed.getvalue())

    def test_prints_what_the_draft_runs(self):
        passed = [job(f'Clean machine ({machine["name"]})') for machine in MACHINES]
        names = [machine['name'] for machine in MACHINES]
        self.assertEqual(self.left(passed), {'run': [], 'reused': names})
        # Without the tag's list, or with an entry changed since, it reuses
        # none of what it cannot match.
        self.assertEqual(self.left(passed, ran=False), {'run': MACHINES, 'reused': []})
        changed = self.left(passed, changed=True)
        self.assertEqual([m['name'] for m in changed['run']], names[:1])
        self.assertEqual(changed['reused'], names[1:])
        # A run before REL-47, with no clean machines, reuses none.
        self.assertEqual(self.left([job('collect')]), {'run': MACHINES, 'reused': []})


class LogTests(unittest.TestCase):
    def test_the_record_survives_the_job_log(self):
        # release.yml's collect job prints the record on one line after the
        # marker, then SHA256SUMS; a job log puts a time stamp before each line.
        workflow = (ROOT / '.github/workflows/release.yml').read_text(encoding='utf-8')
        self.assertIn(
            f'echo "{evidence.MARKER}$(jq -cS . build/assets/candidate.json)"\n          cat build/assets/SHA256SUMS\n',
            workflow,
        )
        candidate = {'schema': 1, 'version': '1.2.3', 'assets': [{'name': 'a.zip', 'sha256': 'b' * 64}]}
        printed = [
            # The step's command as the log shows it, then its output.
            '##[group]Run echo "' + evidence.MARKER + '$(jq -cS . build/assets/candidate.json)"',
            '\x1b[36;1mecho "' + evidence.MARKER + '$(jq -cS . build/assets/candidate.json)"\x1b[0m',
            evidence.MARKER + json.dumps(candidate, separators=(',', ':')),
            'b' * 64 + '  a.zip',
        ]
        log = ''.join(f'2026-12-19T00:00:0{n}.0000000Z {line}\n' for n, line in enumerate(printed))
        self.assertEqual(evidence.candidate_from_log(log), candidate)
        with self.assertRaisesRegex(ValueError, 'two different'):
            evidence.candidate_from_log(log + log.replace('1.2.3', '1.2.4'))
        with self.assertRaisesRegex(ValueError, 'printed no candidate record'):
            evidence.candidate_from_log('nothing here\n')

    def test_old_transcripts_can_be_read_but_cannot_confirm_versions(self):
        old = evidence.smoke_facts(
            'EVIDENCE os_build 26C62 (macOS 27.3), arm64, Apple M5 Max\n'
            'EVIDENCE REAPER 7.86, GarageBand 10.4.15\n'
            'EVIDENCE walkthrough window\n'
            'MANUAL: G2. Heard the echo?\n  -> ok three repeats\n'
            'MANUAL: REAPER Q4. Gain?\n  -> Escape took the key\nEVIDENCE finished\n'
        )
        self.assertEqual(old['answers']['1']['note'], 'ok three repeats')
        self.assertEqual(old['answers']['2']['note'], 'Escape took the key')
        self.assertEqual(evidence.gain_results(old), [])
        for test in evidence.SMOKE_TESTS:
            self.assertIn('older transcript', evidence.smoke_gap(old, test))

    def test_host_versions_as_the_notes_name_them(self):
        for given, expected in [
            ('7.86.0_f6d0464u', '7.86'),
            ('10.4.15', '10.4.15'),
            ('7.0', '7.0'),
            ('8.0.0', '8.0'),
            ('none', 'none'),
        ]:
            with self.subTest(given=given):
                self.assertEqual(evidence.host_version(given), expected)

    def test_a_log_that_is_not_the_smoke_log(self):
        with self.assertRaisesRegex(ValueError, 'EVIDENCE os_build'):
            evidence.smoke_facts('PASS  something\n')


if __name__ == '__main__':
    unittest.main()
