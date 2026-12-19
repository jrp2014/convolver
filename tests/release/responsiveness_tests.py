# SPDX-License-Identifier: GPL-2.0-or-later
"""The release's qualification of loading responsiveness (REL-44): a run
qualifies only when all 24 cold and warm cases passed and every timing run
exited cleanly, so a skipped, failed or unqualified timing entry, a missing
record, a run that crashed after writing passing records or a build that did
not enforce the limits is never a pass; and its sentence for the release notes states the
evidence."""

import contextlib
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
import responsiveness  # noqa: E402

FILTERS = (1, 10, 30)
ENTRIES = ('setState', 'loadFile')


def phase(name, held=None, *, reported=False, late=0):
    return {
        'name': name,
        'held': held,
        'reported': reported,
        'baseline': name == 'baseline',
        'summary': {'late': late, 'slow': 0},
    }


def run(seconds, entry, verdict='passed', held=0.05, attempt=1, *, warm=False):
    phases = [phase('baseline'), phase('first load', held), phase('replacement', held / 2)]
    if warm:
        # Shown, not judged: no hold, whatever it would have been.
        phases.insert(1, phase('warm first', reported=True))
    return {
        'workload': f'{seconds} s',
        'entry': entry,
        'attempt': attempt,
        'filter_seconds': seconds,
        'verdict': verdict,
        'hold': 'passed' if verdict == 'passed' else verdict,
        'errors': 0,
        'why': '' if verdict == 'passed' else "held the host's thread 110.2 ms, over 100 ms",
        'phases': phases,
    }


def records(runs=None, *, enforced=True, entries=None, result=None):
    runs = runs if runs is not None else [run(s, e) for s in FILTERS for e in ENTRIES]
    if entries is None:
        entries = {'passed': 6, 'failed': 0, 'not_qualified': 0, 'reported_only': 0}
    if result is None:
        # As the harness's overall() decides it.
        result = (
            'FAILED'
            if entries['failed']
            else 'NOT QUALIFIED'
            if entries['not_qualified']
            else 'REPORTED ONLY'
            if not entries['passed']
            else 'PASSED'
        )
    return {'limits_enforced': enforced, 'build': 'optimised', 'result': result, 'entries': entries, 'runs': runs}


def exit_code(run_records):
    """The harness's exit code for these records (load_timing.cpp's
    exit_code()): 0 passed, 1 failed, 77 not qualified or reported only;
    None (timed out) when there are none."""
    if run_records is None:
        return None
    return {'FAILED': 1, 'NOT QUALIFIED': 77, 'REPORTED ONLY': 77}.get(run_records.get('result'), 0)


def four(**changed):
    """The four runs, all passed unless `changed` replaces one by label, each
    with the exit code its records imply."""
    out = []
    for name, kind, _, _ in responsiveness.RUNS:
        run_records = changed.get(f'{name}_{kind}', records())
        out.append((name, kind, run_records, exit_code(run_records)))
    return out


class JudgeTests(unittest.TestCase):
    def test_all_24_passed_qualifies(self):
        verdict = responsiveness.judge(four())
        self.assertTrue(verdict['qualified'], verdict['problems'])
        self.assertEqual(verdict['passed'], 24)
        self.assertEqual(verdict['passed_after_a_run_that_did_not'], 0)

    def test_an_unqualified_entry_is_not_a_pass(self):
        # The case CTest shows as skipped and a green workflow hides.
        unqualified = records(entries={'passed': 5, 'failed': 0, 'not_qualified': 1, 'reported_only': 0})
        verdict = responsiveness.judge(four(AU_warm=unqualified))
        self.assertFalse(verdict['qualified'])
        self.assertIn('AU warm: 1 not qualified', verdict['problems'])

    def test_a_failed_entry_is_not_a_pass(self):
        failed = records(entries={'passed': 5, 'failed': 1, 'not_qualified': 0, 'reported_only': 0})
        verdict = responsiveness.judge(four(VST3_cold=failed))
        self.assertFalse(verdict['qualified'])
        self.assertIn('VST3 cold: 1 failed', verdict['problems'])

    def test_a_missing_run_is_not_a_pass(self):
        verdict = responsiveness.judge(four(VST3_warm=None))
        self.assertFalse(verdict['qualified'])
        self.assertIn('VST3 warm: no records (the run did not finish)', verdict['problems'])

    def test_unenforced_limits_are_not_a_pass(self):
        verdict = responsiveness.judge(four(AU_cold=records(enforced=False)))
        self.assertFalse(verdict['qualified'])
        self.assertTrue(any('did not enforce the limits' in p for p in verdict['problems']))

    def test_records_before_perf_69_cannot_be_judged(self):
        old = records()
        del old['entries']
        verdict = responsiveness.judge(four(AU_cold=old))
        self.assertFalse(verdict['qualified'])
        self.assertTrue(any('before PERF-69' in p for p in verdict['problems']))

    def test_fewer_cases_than_24_are_not_a_pass(self):
        # A run that judged fewer entries (a filter missing) cannot qualify.
        short = records(entries={'passed': 4, 'failed': 0, 'not_qualified': 0, 'reported_only': 0})
        verdict = responsiveness.judge(four(AU_cold=short))
        self.assertFalse(verdict['qualified'])
        self.assertIn('22 cases passed, not 24', verdict['problems'])

    def test_a_reported_only_case_is_not_a_pass(self):
        reported = records(entries={'passed': 5, 'failed': 0, 'not_qualified': 0, 'reported_only': 1})
        verdict = responsiveness.judge(four(AU_cold=reported))
        self.assertFalse(verdict['qualified'])
        self.assertIn('23 cases passed, not 24 (1 reported only)', verdict['problems'])

    def test_counts_an_entry_that_passed_only_after_a_run_that_did_not(self):
        runs = [run(s, e) for s in FILTERS for e in ENTRIES]
        runs.insert(0, run(1, 'setState', verdict='not qualified'))
        verdict = responsiveness.judge(four(VST3_cold=records(runs=runs)))
        self.assertTrue(verdict['qualified'], verdict['problems'])
        self.assertEqual(verdict['passed_after_a_run_that_did_not'], 1)
        self.assertEqual(
            verdict['retried_cases'],
            [
                {
                    'run': 'VST3 cold',
                    'workload': '1 s',
                    'entry': 'setState',
                    'earlier': [{'verdict': 'not qualified', 'why': "held the host's thread 110.2 ms, over 100 ms"}],
                }
            ],
        )

    def test_a_functional_error_is_not_a_pass(self):
        # Functional failures stay immediate failures, whatever else passed.
        runs = [run(s, e) for s in FILTERS for e in ENTRIES]
        runs[2]['errors'] = 1
        verdict = responsiveness.judge(four(AU_cold=records(runs=runs)))
        self.assertFalse(verdict['qualified'])
        self.assertIn('AU cold: 1 functional errors', verdict['problems'])

    def test_longest_holds_come_from_judged_phases_of_passed_runs(self):
        runs = [run(s, e, held=0.02 * s / 10 + 0.01, warm=True) for s in FILTERS for e in ENTRIES]
        # A run that did not pass: its hold is in the records, not the notes.
        runs.append(run(30, 'setState', verdict='not qualified', held=0.9, attempt=2))
        short, long = responsiveness.holds(records(runs=runs))
        self.assertAlmostEqual(short, 0.03)
        self.assertAlmostEqual(long, 0.07)


class NotesTests(unittest.TestCase):
    def test_states_the_machine_the_run_and_the_holds(self):
        verdict = responsiveness.judge(four())
        text = responsiveness.notes_text(verdict, 'a GitHub-hosted Mac (Apple M1)', 'https://example.invalid/run/1')
        self.assertIn('([run](https://example.invalid/run/1)) on a GitHub-hosted Mac (Apple M1)', text)
        self.assertIn('all 24 cold and warm VST3 and Audio Unit loading cases passed', text)
        self.assertIn('no audio callback was late or over half its period while a load, a replacement or a reset', text)
        self.assertIn('The longest host-thread hold was 50.0 ms (limit 100 ms)', text)
        self.assertNotIn('only after a run', text)
        self.assertNotIn('shown but not judged', text)

    def test_says_when_callbacks_were_late_where_they_are_not_judged(self):
        # A pass judges no callback of the baselines or of playing at full
        # history, so the sentence must not claim them.
        runs = [run(s, e) for s in FILTERS for e in ENTRIES]
        runs[0]['phases'].append(phase('warm second', reported=True, late=3))
        runs[1]['phases'][0]['summary']['late'] = 1
        verdict = responsiveness.judge(four(VST3_warm=records(runs=runs)))
        self.assertTrue(verdict['qualified'], verdict['problems'])
        text = responsiveness.notes_text(verdict, 'a Mac', 'https://example.invalid/run/1')
        self.assertIn('(some were in 2 of the phases shown but not judged', text)

    def test_says_when_an_entry_passed_only_on_a_later_run(self):
        runs = [run(s, e) for s in FILTERS for e in ENTRIES] + [run(1, 'setState', verdict='FAILED', attempt=0)]
        runs.insert(0, runs.pop())
        verdict = responsiveness.judge(four(AU_cold=records(runs=runs)))
        text = responsiveness.notes_text(verdict, 'a Mac', 'https://example.invalid/run/1')
        self.assertIn(
            ', 1 only after a run that did not pass (AU cold, 1 s setState; every run is kept in the records)', text
        )
        markdown = responsiveness.summary_markdown(verdict, four(), text)
        self.assertIn("| AU cold | 1 s | setState | FAILED: held the host's thread 110.2 ms, over 100 ms |", markdown)

    def test_an_unqualified_candidate_has_no_sentence(self):
        verdict = responsiveness.judge(four(AU_cold=None))
        with self.assertRaises(ValueError):
            responsiveness.notes_text(verdict, 'a Mac', 'https://example.invalid/run/1')

    def test_the_summary_names_each_run_and_the_problems(self):
        results = four(AU_warm=None)
        verdict = responsiveness.judge(results)
        markdown = responsiveness.summary_markdown(verdict, results, '')
        self.assertIn('**Not qualified.** AU warm: no records', markdown)
        self.assertIn('| AU warm | no records | - |', markdown)
        self.assertIn('| VST3 cold | PASSED | 6 | 0 | 0 | 0 |', markdown)


class QualifyTests(unittest.TestCase):
    """qualify() end to end, with the build and the timing runs replaced: each
    run writes its records and exits with the code given."""

    def qualify(self, codes):
        def fake_run(command, **kwargs):
            if '--load-timing' not in command:
                return subprocess.CompletedProcess(command, 0)
            name = 'VST3' if 'vst3' in command[0] else 'AU'
            folder = Path(command[command.index('--load-timing') + 1])
            self.assertEqual(kwargs.get('env', {}).get('CONVOLVER_LOG'), str(folder / 'convolver.log'))
            folder.mkdir(parents=True, exist_ok=True)
            (folder / f'{name}-load-timing.json').write_text(json.dumps(records()), encoding='utf-8')
            kind = 'warm' if '--warm' in command else 'cold'
            return subprocess.CompletedProcess(command, codes.get(f'{name}_{kind}', 0))

        with tempfile.TemporaryDirectory() as scratch:
            work, output = Path(scratch, 'work'), Path(scratch, 'output')
            environment = {k: v for k, v in os.environ.items() if k != 'GITHUB_STEP_SUMMARY'}
            environment['CONVOLVER_LOG'] = 'inherited.log'
            with contextlib.ExitStack() as patches:
                patches.enter_context(
                    mock.patch.object(responsiveness, 'configured', return_value=(work, {'source_commit': 'abc'}, None))
                )
                patches.enter_context(mock.patch.object(responsiveness, 'machine', return_value='a Mac'))
                patches.enter_context(mock.patch.object(responsiveness.subprocess, 'run', side_effect=fake_run))
                patches.enter_context(mock.patch.dict(os.environ, environment, clear=True))
                patches.enter_context(mock.patch('sys.stdout'))
                qualified = responsiveness.qualify(
                    Path('source.tar.gz'), 'macos-arm64', work, 'cmake', output, 'https://example.invalid/run/1'
                )
                self.assertEqual(os.environ['CONVOLVER_LOG'], 'inherited.log')
            self.markdown = (output / 'qualification.md').read_text(encoding='utf-8')
            return qualified, json.loads((output / 'qualification.json').read_text(encoding='utf-8'))

    def test_passing_runs_that_exit_cleanly_qualify(self):
        qualified, verdict = self.qualify({})
        self.assertTrue(qualified)
        self.assertEqual(verdict['problems'], [])

    def test_a_run_that_aborts_after_passing_records_is_not_a_pass(self):
        # The process wrote passing records, then was stopped by SIGABRT.
        qualified, verdict = self.qualify({'AU_warm': -6})
        self.assertFalse(qualified)
        self.assertIn(
            'AU warm: stopped by signal 6 (SIGABRT), so its records (PASSED) do not count', verdict['problems']
        )
        self.assertEqual(verdict['text'], '')
        self.assertIn('| AU warm | PASSED, exit -6 | 6 |', self.markdown)

    def test_a_reported_only_run_is_explained_by_its_records_not_again_by_its_exit(self):
        # The harness exits 77 when it judged no entry (every one reported only).
        reported = records(entries={'passed': 0, 'failed': 0, 'not_qualified': 0, 'reported_only': 6})
        results = four(AU_cold=reported)
        self.assertEqual(results[1][2]['result'], 'REPORTED ONLY')
        self.assertEqual(results[1][3], 77)
        verdict = responsiveness.judge(results)
        self.assertFalse(verdict['qualified'])
        self.assertFalse(any('exited' in p for p in verdict['problems']), verdict['problems'])
        self.assertIn('AU cold: REPORTED ONLY', verdict['problems'])
        self.assertIn('| AU cold | REPORTED ONLY | 0 |', responsiveness.summary_markdown(verdict, results, ''))

    def test_a_result_the_harness_never_writes_is_named_with_any_error_exit(self):
        odd = records(result='ODD')
        self.assertEqual(responsiveness.judge(four(AU_cold=odd))['problems'], ['AU cold: ODD'])
        problems = responsiveness.judge([*four()[:1], ('AU', 'cold', odd, 3), *four()[2:]])['problems']
        self.assertEqual(problems, ['AU cold: exited with code 3', 'AU cold: ODD'])

    def test_a_failed_run_is_explained_by_its_records_not_again_by_its_exit(self):
        results = four(VST3_cold=records(entries={'passed': 5, 'failed': 1, 'not_qualified': 0, 'reported_only': 0}))
        verdict = responsiveness.judge(results)
        self.assertFalse(any('exited' in p for p in verdict['problems']), verdict['problems'])
        self.assertIn('| VST3 cold | FAILED | 5 | 1 |', responsiveness.summary_markdown(verdict, results, ''))

    def test_a_run_that_exits_with_an_error_after_passing_records_is_not_a_pass(self):
        qualified, verdict = self.qualify({'VST3_cold': 3})
        self.assertFalse(qualified)
        self.assertIn('VST3 cold: exited with code 3, not 0', verdict['problems'])


if __name__ == '__main__':
    unittest.main()
