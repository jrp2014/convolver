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
import rehearsal  # noqa: E402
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
                'EVIDENCE os_build 26C62 (macOS 27.3), arm64, Apple M5 Max',
                # REAPER's bundle version, as 1.4.14's smoke log gave it.
                'EVIDENCE REAPER 7.86.0_f6d0464u, GarageBand 10.4.15',
                f'EVIDENCE file {self.pkgs["macos-arm64"]} {self.digests[self.pkgs["macos-arm64"]]}',
                f'EVIDENCE file {self.pkgs["macos-x86_64"]} {self.digests[self.pkgs["macos-x86_64"]]}',
                'PASS  A1 checksums',
                'FAIL  H2 REAPER under Rosetta (details above in /tmp/x/smoke-log.txt)',
                'MANUAL: Did the echo fade three times?',
                '  -> yes, three repeats',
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

    def test_a_host_that_was_not_installed_gives_no_test(self):
        self.smoke_log = self.smoke_log.replace('GarageBand 10.4.15', 'GarageBand none')
        drafted, notes = self.draft()
        self.assertNotIn('GarageBand', {e.get('host') for e in drafted['evidence']})
        self.assertTrue(any('GarageBand was not installed' in gap for gap in notes['missing']))

    def test_report_lists_what_a_person_writes(self):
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
        self.assertIn('H2 REAPER under Rosetta', text)
        self.assertIn('Did the echo fade three times?: yes, three repeats', text)
        self.assertIn('what the workloads run showed', text)
        self.assertIn('- attempt 1: failure', text)
        for name, digest in self.digests.items():
            self.assertIn(f'| `{name}` | `{digest}` |', text)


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
            'say "EVIDENCE os_build $(sw_vers -buildVersion) (macOS $(sw_vers -productVersion)), $(uname -m),',
            'say "EVIDENCE REAPER $(version_of "$REAPER_BUNDLE"), GarageBand $(version_of "$GARAGEBAND")"',
            'say "EVIDENCE file $(basename "$ARM_PKG") $(sha_of "$ARM_PKG")"',
            'say "EVIDENCE file $(basename "$X86_PKG") $(sha_of "$X86_PKG")"',
            'say "PASS  $name"',
            'say "FAIL  $name (details above in $LOG)"',
            'say "MANUAL: $1"',
            'say "  -> $answer"',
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


class RehearsalTests(unittest.TestCase):
    """REL-48: a notes or evidence change rehearses the prepare job alone,
    against the evidence's own candidate; anything else the dry run is
    triggered by runs the clean machines."""

    def setUp(self):
        self.triggers = rehearsal.trigger_paths((ROOT / '.github/workflows/publish.yml').read_text(encoding='utf-8'))

    def plan(self, *changes):
        return rehearsal.plan([change.split(' ', 1) for change in changes], self.triggers)

    def test_the_trigger_paths_are_read(self):
        self.assertIn('packaging/release-notes.md', self.triggers)
        self.assertIn('tests/release/clean_machine.py', self.triggers)
        self.assertIn('scripts/release/rehearsal.py', self.triggers)
        # Every light path is a trigger: none is light by being forgotten.
        for light in rehearsal.LIGHT:
            self.assertTrue(rehearsal.matches(light.replace('*', '1.2.3'), self.triggers), light)

    def test_light_changes(self):
        for changes, evidence_version in [
            (['modified packaging/release-notes.md'], ''),
            (['added packaging/evidence/1.4.14.json', 'modified docs/develop/releasing.md'], '1.4.14'),
            (['added packaging/evidence/1.4.9.json', 'added packaging/evidence/1.4.14.json'], '1.4.14'),
            (['removed packaging/evidence/1.4.14.json', 'modified scripts/release/prepare_release.py'], ''),
            (['modified scripts/release/tag_ci.py', 'modified CHANGELOG.md'], ''),
        ]:
            with self.subTest(changes=changes):
                outputs, heavy = self.plan(*changes)
                self.assertEqual(outputs, {'light': 'true', 'evidence': evidence_version})
                self.assertEqual(heavy, [])

    def test_anything_else_runs_the_clean_machines(self):
        for path in (
            '.github/workflows/publish.yml',
            'packaging/release-policy.json',
            'scripts/release/promotion_gate.py',
            'scripts/release/rehearsal.py',
            'tests/release/clean_machines.json',
            'plugins/identities.json',
        ):
            with self.subTest(path=path):
                outputs, heavy = self.plan('modified packaging/release-notes.md', f'modified {path}')
                self.assertEqual(outputs['light'], 'false')
                self.assertEqual(heavy, [path])

    def test_the_command_writes_the_outputs(self):
        with tempfile.TemporaryDirectory() as folder:
            output = Path(folder) / 'output'
            stdin = io.StringIO('added packaging/evidence/1.4.14.json\n\n')
            printed = io.StringIO()
            with mock.patch.object(sys, 'stdin', stdin), contextlib.redirect_stdout(printed):
                self.assertEqual(rehearsal.main(['--github-output', str(output)]), 0)
            self.assertEqual(output.read_text(encoding='utf-8'), 'light=true\nevidence=1.4.14\n')
            self.assertIn('v1.4.14', printed.getvalue())


if __name__ == '__main__':
    unittest.main()
