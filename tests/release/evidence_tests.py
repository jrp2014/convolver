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
        self.smoke_log = '\n'.join(
            [
                'EVIDENCE walkthrough window',
                'EVIDENCE os_build 26C62 (macOS 27.3), arm64, Apple M5 Max',
                # REAPER's bundle version, as 1.4.14's smoke log gave it.
                'EVIDENCE REAPER 7.86.0_f6d0464u, GarageBand 10.4.15',
                f'EVIDENCE file {self.pkgs["macos-arm64"]} {self.digests[self.pkgs["macos-arm64"]]}',
                f'EVIDENCE file {self.pkgs["macos-x86_64"]} {self.digests[self.pkgs["macos-x86_64"]]}',
                '== A1. Checksums, signatures, notarization and Gatekeeper',
                'PASS  A1 checksums',
                '== B. Save',
                'MANUAL: B1. Saved?',
                '  -> ok saved',
                '== D. VST3 on Apple silicon: REAPER from one command, three times (about 6 minutes)',
                'PASS  HOST vst3 arm64 run 1 of 3: REAPER render, save and reopen match the CLI',
                '== E. Upgrade',
                'MANUAL: E1. Reopened?',
                '  -> ok reopened',
                '== F. List',
                'MANUAL: F1. 48 kHz?',
                '  -> ok staircase',
                'MANUAL: F2. 96 kHz?',
                '  -> ok double hit',
                '== G. Audio Unit on Apple silicon: GarageBand (about 9 minutes)',
                'MANUAL: G2. Did the echo fade three times?',
                '  -> ok three repeats',
                '== H. The Intel installer, in REAPER under Rosetta (about 8 minutes)',
                'PASS  auval passes the Intel Audio Unit under Rosetta',
                'PASS  HOST vst3 x86_64 rosetta: REAPER render, save and reopen match',
                'MANUAL: H1. Intel AU?',
                '  -> ok Intel',
                '== J. Your own copies back',
                'EVIDENCE finished',
            ]
        )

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

    def test_only_confirmed_rates_and_host_observations_are_drafted(self):
        original = self.smoke_log
        for answer, host, arch, fmt in (
            ('saved', 'REAPER', 'arm64', 'vst3'),
            ('reopened', 'REAPER', 'arm64', 'vst3'),
            ('staircase', 'REAPER', 'arm64', 'vst3'),
            ('three repeats', 'GarageBand', 'arm64', 'au'),
            ('Intel', 'REAPER', 'x86_64', 'au'),
        ):
            for reply in ('', 'skip no time', 'fail silence', 'yes'):
                with self.subTest(answer=answer, reply=reply):
                    self.smoke_log = original.replace(f'  -> ok {answer}', f'  -> {reply}')
                    draft, notes = self.draft()
                    hosts = [
                        (e['host'], e['architecture'], e['formats']) for e in draft['evidence'] if e['kind'] == 'host'
                    ]
                    self.assertNotIn((host, arch, [fmt]), hosts)
                    self.assertEqual(len(hosts), 3)
                    self.assertTrue(notes['after_review'])
        for mode in ('core', 'window', 'extended', 'legacy'):
            for reply in ('ok double hit', '', 'skip', 'fail'):
                with self.subTest(mode=mode, reply=reply):
                    self.smoke_log = original.replace('ok double hit', reply)
                    if mode == 'legacy':
                        self.smoke_log = (
                            self.smoke_log.replace('EVIDENCE walkthrough window', '')
                            .replace('EVIDENCE finished', 'Automatic checks: 40 passed, 0 failed.')
                            .replace('  -> ok ', '  -> Yes. ')
                        )
                    else:
                        self.smoke_log = self.smoke_log.replace('walkthrough window', f'walkthrough {mode}')
                    draft, notes = self.draft()
                    hosts = [e for e in draft['evidence'] if e['kind'] == 'host']
                    self.assertEqual(len(hosts), 4)
                    native = next(h for h in hosts if h['host'] == 'REAPER' and h['architecture'] == 'arm64')
                    self.assertEqual(native['sample_rates'], [48000, 96000] if reply.startswith('ok') else [48000])
                    self.assertEqual(any('F2' in gap for gap in notes['missing']), not reply.startswith('ok'))

    def test_truncated_session_or_header_alone_is_not_host_evidence(self):
        original = self.smoke_log
        self.smoke_log = original.split('EVIDENCE finished')[0]
        draft, notes = self.draft()
        self.assertFalse(any(e['kind'] == 'host' for e in draft['evidence']))
        self.assertTrue(notes['after_review'])
        self.smoke_log = original.replace('MANUAL: G2. Did the echo fade three times?', '')
        draft, _ = self.draft()
        self.assertFalse(any(e.get('host') == 'GarageBand' for e in draft['evidence']))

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
        self.smoke_log = self.smoke_log.replace(self.digests[self.pkgs['macos-x86_64']], 'f' * 64)
        with self.assertRaisesRegex(ValueError, 'not this candidate'):
            self.draft()
        self.smoke_log = '\n'.join(line for line in self.smoke_log.splitlines() if 'x86_64.zip.pkg' not in line)
        with self.assertRaisesRegex(ValueError, 'no SHA-256'):
            self.draft()

    def test_refuses_a_smoke_test_on_an_intel_mac(self):
        self.smoke_log = self.smoke_log.replace(', arm64,', ', x86_64,')
        with self.assertRaisesRegex(ValueError, 'Apple silicon only'):
            self.draft()

    def test_a_host_test_that_did_not_run_or_failed_is_left_out(self):
        # The review of PR #712: every host test was drafted whatever the log said.
        rosetta = 'Rosetta is not installed (softwareupdate --install-rosetta): part H will be skipped.'
        cases = [
            (
                'failed in its part',
                self.smoke_log.replace('== J.', 'FAIL  H9 the AU in REAPER (details above in /x/smoke-log.txt)\n== J.'),
                {('REAPER', 'x86_64')},
                'part H had a failed check (H9 the AU in REAPER)',
            ),
            ('no Rosetta', rosetta + '\n' + self.smoke_log, {('REAPER', 'x86_64')}, 'part H was skipped'),
            (
                'no REAPER checker',
                self.smoke_log.replace(
                    'PASS  HOST vst3 arm64 run 1 of 3: REAPER render, save and reopen match the CLI',
                    'Skipped (no checker or no REAPER).',
                ),
                {('REAPER', 'arm64')},
                'part D was skipped',
            ),
            (
                'its check failed',
                self.smoke_log.replace('PASS  HOST vst3 x86_64', 'FAIL  HOST vst3 x86_64'),
                {('REAPER', 'x86_64')},
                'part H had a failed check',
            ),
            (
                'part missing',
                self.smoke_log.replace('== G. Audio Unit', '== X. Audio Unit'),
                {('GarageBand', 'arm64')},
                'part G did not run',
            ),
        ]
        for label, log, absent, reason in cases:
            with self.subTest(label):
                self.smoke_log = log
                drafted, notes = self.draft()
                hosts = {(e['host'], e['architecture']) for e in drafted['evidence'] if e['kind'] == 'host'}
                self.assertFalse(hosts & absent, hosts)
                self.assertTrue(any(reason in gap for gap in notes['missing']), notes['missing'])
                # The gate then still refuses, after the pending entries are marked.
                self.assertTrue(notes['after_review'])
                self.setUp()
        # Any failed check anywhere is named, even outside a host's part.
        self.smoke_log = self.smoke_log.replace('PASS  A1 checksums', 'FAIL  A1 checksums')
        _, notes = self.draft()
        self.assertIn('smoke test: "A1 checksums" failed', notes['missing'])

    def test_a_host_that_was_not_installed_gives_no_test(self):
        self.smoke_log = self.smoke_log.replace('GarageBand 10.4.15', 'GarageBand none')
        drafted, notes = self.draft()
        self.assertNotIn('GarageBand', {e.get('host') for e in drafted['evidence']})
        self.assertTrue(any('GarageBand was not installed' in gap for gap in notes['missing']))

    def test_report_lists_what_a_person_writes(self):
        self.assertFalse(evidence.smoke_facts(self.smoke_log)['omitted'])
        self.smoke_log = self.smoke_log.replace(
            'EVIDENCE walkthrough window',
            'EVIDENCE walkthrough window\nEVIDENCE omitted F3-F6 G4 I1-I3 Q7-restart',
        )
        self.smoke_log = self.smoke_log.replace(
            '== J.', 'FAIL  H2 REAPER under Rosetta (details above in /x/log)\n== J.'
        )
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
        self.assertIn('Failed automatic checks:\n\n- H2 REAPER under Rosetta', text)
        self.assertIn('- smoke test: "H2 REAPER under Rosetta" failed', text)
        self.assertIn('Did the echo fade three times?: ok three repeats', text)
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

    def test_the_smoke_script_still_writes_what_is_read(self):
        # smoke_facts reads these lines; scripts/mac_smoke.sh must still say them.
        script = (ROOT / 'scripts/mac_smoke.sh').read_text(encoding='utf-8')
        for line in [
            'say "EVIDENCE walkthrough $MODE"',
            'say "EVIDENCE omitted F3-F6 G4 I1-I3 Q7-restart"',
            'say "EVIDENCE omitted F3-F6 G4 I1-I3 Q1-Q8 M1-M2"',
            'say "EVIDENCE finished"',
            'say "EVIDENCE os_build $(sw_vers -buildVersion) (macOS $(sw_vers -productVersion)), $(uname -m),',
            'say "EVIDENCE REAPER $(version_of "$REAPER_BUNDLE"), GarageBand $(version_of "$GARAGEBAND")"',
            'say "EVIDENCE file $(basename "$ARM_PKG") $(sha_of "$ARM_PKG")"',
            'say "EVIDENCE file $(basename "$X86_PKG") $(sha_of "$X86_PKG")"',
            'say "PASS  $name"',
            'say "FAIL  $name (details above in $LOG)"',
            'say "MANUAL: $1"',
            'say "  -> $answer"',
            'say "== D. VST3 on Apple silicon',
            'say "== G. Audio Unit on Apple silicon',
            'say "== H. The Intel installer',
            'check "HOST vst3 arm64 run $attempt of $RUNS',
            'check "HOST vst3 x86_64 rosetta',
            'check "auval passes the Intel Audio Unit under Rosetta"',
            'part H will be skipped',
            'say "Skipped (no checker or no REAPER)."',
        ]:
            self.assertIn(line, script)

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
