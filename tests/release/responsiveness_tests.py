# SPDX-License-Identifier: GPL-2.0-or-later
"""The release's qualification of loading responsiveness (REL-44): a run
qualifies only when all 24 cold and warm cases passed, so a skipped, failed or
unqualified timing entry, a missing record or a build that did not enforce the
limits is never a pass; and its sentence for the release notes states the
evidence."""

import sys
import unittest
from pathlib import Path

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
        result = 'FAILED' if entries['failed'] else 'NOT QUALIFIED' if entries['not_qualified'] else 'PASSED'
    return {'limits_enforced': enforced, 'build': 'optimised', 'result': result, 'entries': entries, 'runs': runs}


def four(**changed):
    """The four runs, all passed unless `changed` replaces one by label."""
    out = []
    for name, kind, _, _ in responsiveness.RUNS:
        out.append((name, kind, changed.get(f'{name}_{kind}', records())))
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


if __name__ == '__main__':
    unittest.main()
