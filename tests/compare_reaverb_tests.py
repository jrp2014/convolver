#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Checks for the paired host benchmark that can run without REAPER."""

import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts/benchmarks'))
import compare_reaverb as bench


class BenchmarkTests(unittest.TestCase):
    def test_null_requires_matching_lengths_and_tight_sample_error(self):
        for frames, error, passes in [(100, '0', True), (100, '0.00005', False), (101, '0', False)]:
            output = (
                f'Output: out.wav: 48000 Hz, 2 channels, {frames} frames (2 ms)\n'
                'Expected: expected.wav: 48000 Hz, 2 channels, 100 frames (2 ms)\n'
                f'Largest difference: {error}\n'
            )
            with patch.object(bench.host, 'compare', return_value={'match': True, 'output': output}):
                self.assertEqual(bench.check_render(None, Path(), None, {}), passes)

    def test_monitor_requires_calibration_and_wet_audio_from_each_copy(self):
        data = {
            'device_rate': '48000',
            'device_block': '64',
            'probe_block': '64',
            'emissions': '3',
            'arrivals': '3',
            'start_position': '1',
            'end_position': '6',
            'emission': '12000',
            'arrival': '12137',
            'left_marker': '0.25',
            'right_marker': '0.25',
            'before': '5 0 1000',
            'after': '5 0 6000',
        }
        self.assertTrue(bench.monitor_result(data, 5, 'Delayed control'))
        self.assertFalse(bench.monitor_result(data, 5, 'Bypass'))
        self.assertFalse(bench.monitor_result(data, 5, 'Convolver'))
        data.update(arrival='12000', left_marker='0.125', right_marker='-0.09375', after='4500 0 6000')
        for name in ('emission', 'arrival', 'emissions', 'arrivals', 'left_marker', 'right_marker'):
            data['copy_1_' + name] = data[name]
        self.assertTrue(bench.monitor_result(data, 5, 'ReaVerb', 2))
        self.assertTrue(data['new_underrun_timestamp'])
        data['copy_1_arrivals'] = '0'
        self.assertFalse(bench.monitor_result(data, 5, 'ReaVerb', 2))

    def test_unresponsive_owned_process_stops_without_retry(self):
        with tempfile.TemporaryDirectory() as tmp:
            from unittest.mock import Mock

            proc = Mock()
            proc.poll.return_value = None
            with patch.object(bench.subprocess, 'Popen', return_value=proc) as launch, patch.object(
                bench.os, 'killpg'
            ) as stop:
                with self.assertRaises(bench.HostBlockedError), bench.Session(
                    Path('reaper'), Path(tmp), Path(tmp) / 'queue', 0
                ) as session:
                    session.start()
                launch.assert_called_once()
                stop.assert_called_once_with(proc.pid, bench.signal.SIGKILL)


if __name__ == '__main__':
    unittest.main()
