#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check PERF-68 trial pairing, summary and CSV validation without a benchmark build."""

import csv
import io
import tempfile
import unittest
from contextlib import ExitStack, redirect_stdout
from pathlib import Path
from unittest.mock import patch

import callback_peaks as peaks


def sample(change):
    # Distinct keys, deliberately identical measurements within a round.
    return [
        ','.join(peaks.FIELDS),
        *(f'Accelerate,{taps},2,2,2,0' + f',100,{100 + change},{change}' * 4 for taps in range(1, 13)),
    ]


class CallbackPeaks(unittest.TestCase):
    def test_reject_incomplete_or_mixed_trials(self):
        data = sample(1)
        for bad in (
            data[:-1],
            [*data[:-1], data[1]],
            [*data[:-1], data[-1].replace('Accelerate', 'PFFFT')],
            [*data[:-1], data[-1].replace('100', 'nan')],
            [*data[:-1], data[-1].rsplit(',', 1)[0]],
            [data[0].replace('p99_before', 'other'), *data[1:]],
        ):
            with self.subTest(row=bad[-1]), self.assertRaises(ValueError):
                peaks.read_rows(bad, 'ACCELERATE')

    def test_median_excludes_model_and_matches_by_case(self):
        model, first, second, third = map(sample, (80, -5, -3, 20))
        second[1:] = reversed(second[1:])
        second[1] = second[1].replace(',97,-3', ',99,-1')
        outputs = ['\n'.join(lines) for lines in (model, first, second, third)]
        summary = io.StringIO()
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            with ExitStack() as stack:
                stack.enter_context(patch('sys.argv', ['peaks', 'benchmark', 'ACCELERATE', '--rounds', '3']))
                stack.enter_context(patch.object(peaks, 'Path', side_effect=lambda name: root / name))
                stack.enter_context(patch.object(peaks.workloads, 'cpu_name', return_value='test'))
                run = stack.enter_context(patch.object(peaks.subprocess, 'check_output', side_effect=outputs))
                stack.enter_context(redirect_stdout(summary))
                peaks.main()
            self.assertEqual(run.call_args_list[0].args[0][1:], ['--model'])
            self.assertEqual(run.call_args_list[1].args[0][1:], ['--cycles', '384'])
            with (root / 'results/trials.csv').open(encoding='utf-8', newline='') as stream:
                rows = list(csv.DictReader(stream))
            self.assertEqual(len(rows), 36)
            self.assertEqual({r['trial'] for r in rows}, {'1', '2', '3'})
            self.assertIn('| 1 | 2 | 2 | 2 | 0 | -3.00 |', summary.getvalue())
            self.assertIn('| 12 | 2 | 2 | 2 | 0 | -1.00 |', summary.getvalue())


if __name__ == '__main__':
    unittest.main()
