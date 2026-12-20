#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for the headless Jalv and Carla checks' parts that need no host (HOST-23).

CI runs the Jalv and Carla jobs only overnight, on release tags, weekly and
by hand, never for pull requests, so these check in pre-commit what the
tests decide without JACK or a host: the filters written for the layouts
with no first-use example, which JACK latency ranges count as which known
Jalv bug, the JUCE base-64 and .vstpreset reading behind Carla's VST3
state, and the cases each job runs.
"""

import importlib.util
import pathlib
import struct
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


jalv_tests = load('jalv_tests', HERE.parent / 'lv2' / 'jalv_tests.py')
carla_tests = load('carla_tests', HERE / 'carla_tests.py')
JUCE = '.ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+'


def from_juce_base64(text):
    size, _, body = text.partition('.')
    value = sum(JUCE.index(character) << (6 * i) for i, character in enumerate(body))
    return value.to_bytes(int(size) + 8, 'little')[: int(size)]


class GeneratedFilters(unittest.TestCase):
    def test_every_output_differs_and_every_input_is_used(self):
        for layout in jalv_tests.LAYOUTS.values():
            with self.subTest(layout=layout['id']):
                fixture = jalv_tests.generated(layout)
                cfg = fixture['files']['filter.cfg'].decode('utf-8').splitlines()
                self.assertEqual(cfg[1], f'48000 {layout["inputs"]} {layout["outputs"]} 0')
                irs = [tuple(path['ir']) for path in fixture['paths'] if path['inputs'][0][1] == 1.0]
                self.assertEqual(len(set(irs)), layout['outputs'])
                used = {path['inputs'][0][0] for path in fixture['paths']}
                self.assertEqual(used, set(range(layout['inputs'])))
                # Four lines per route after the header, the input and the output delays.
                self.assertEqual(len(cfg) - 4, 4 * len(fixture['paths']))
                self.assertEqual(fixture['output_delays'][-1], 48)

    def test_every_layout_runs(self):
        self.assertEqual({case[0] for case in jalv_tests.CASES}, set(jalv_tests.LAYOUTS))
        self.assertEqual(
            [case for case in jalv_tests.CASES if len(case) > 5],
            [
                ('discrete-1-2', 'generated', 'path', 0, 0, 'index'),
            ],
        )

    def test_only_a_crash_in_jalvs_console_thread_is_the_known_bug(self):
        signalled = 'Thread 1 "jalv" received signal SIGSEGV, Segmentation fault.'
        in_libc = '#0  0x00007ffff7c9d3a0 in realloc () from /lib/x86_64-linux-gnu/libc.so.6'
        with_symbols = '#0  __GI___libc_realloc (oldmem=0x42c80000, bytes=49) at ./malloc/malloc.c:3440'
        self.assertTrue(jalv_tests.crashed_in_console([signalled, in_libc]))
        self.assertTrue(jalv_tests.crashed_in_console([signalled, with_symbols]))
        # The plug-in's audio or worker thread, or another function, is not the bug.
        other_thread = 'Thread 7 "jalv" received signal SIGSEGV, Segmentation fault.'
        self.assertFalse(jalv_tests.crashed_in_console([other_thread, in_libc]))
        in_plugin = '#0  0x00007ffff0012345 in convolver::Engine::process () from convolver.so'
        self.assertFalse(jalv_tests.crashed_in_console([signalled, in_plugin]))
        self.assertFalse(jalv_tests.crashed_in_console([in_libc]))


class JackLatency(unittest.TestCase):
    sources, sinks = ['j:in_1', 'j:in_2'], ['j:out_1']

    def ranges(self, capture_in, playback_in, capture_out, playback_out):
        result = dict.fromkeys(self.sources, ((capture_in,) * 2, (playback_in,) * 2))
        result.update(dict.fromkeys(self.sinks, ((capture_out,) * 2, (playback_out,) * 2)))
        return result

    def classify(self, *values, latency=256):
        return jalv_tests.classify_latency(self.ranges(*values), self.sources, self.sinks, latency)

    def test_correct_reversed_none_and_other(self):
        self.assertEqual(self.classify(0, 256, 256, 0), 'correct')
        self.assertEqual(self.classify(256, 0, 0, 256), 'reversed')
        self.assertEqual(self.classify(0, 0, 0, 0), 'none')
        self.assertTrue(self.classify(0, 0, 128, 0).startswith('unexpected: '))
        self.assertEqual(self.classify(0, 0, 0, 0, latency=0), 'correct')


class CarlaVst3State(unittest.TestCase):
    def test_waiting_only_changes_the_crossover_audio_check(self):
        waiting = (struct.unpack('f', struct.pack('f', 3 / 7))[0], 'Waiting for host')
        for fixture, _ in carla_tests.CASES['VST3']:
            seen = set()
            self.assertEqual(carla_tests.expect_silence('VST3', fixture, waiting, seen), fixture == 'crossover')
            self.assertEqual(seen, {'vst3-status'})
        for state in [(0, 'Waiting for host'), (waiting[0], 'Fault'), (waiting[0], 'Waiting for host now')]:
            with self.assertRaises(AssertionError):
                carla_tests.expect_silence('VST3', 'crossover', state, set())
        with self.assertRaises(AssertionError):
            carla_tests.expect_silence('LV2', 'stereo', waiting, set())

    def test_crossover_with_current_status(self):
        mismatch = (0.5, 'Silent, waiting for 2 in, 6 out: the host has 2 in, 2 out.')
        self.assertTrue(carla_tests.expect_silence('VST3', 'crossover', mismatch, set()))
        self.assertFalse(carla_tests.expect_silence('VST3', 'crossover', (0, 'Active'), set()))
        with self.assertRaises(AssertionError):
            carla_tests.expect_silence('VST3', 'stereo', mismatch, set())

    def test_juce_base64_round_trip(self):
        for data in (b'', b'\0', b'CNVS\x03\0\0\0', bytes(range(256))):
            with self.subTest(size=len(data)):
                self.assertEqual(from_juce_base64(carla_tests.juce_base64(data)), data)
        # The form Carla saved for Convolver's VST3 with no filter (Carla 2.5.10).
        self.assertEqual(carla_tests.juce_base64(b' \0\0\0CNVS\x03' + bytes(27))[:12], '36.f....LjSV')

    def test_vstpreset_chunks(self):
        comp, cont = b'component state', b'controller'
        header = b'VST3' + struct.pack('<i', 1) + b'0' * 32
        start = len(header) + 8
        listing = b'List' + struct.pack('<i', 2)
        listing += b'Comp' + struct.pack('<qq', start, len(comp))
        listing += b'Cont' + struct.pack('<qq', start + len(comp), len(cont))
        data = header + struct.pack('<q', start + len(comp) + len(cont)) + comp + cont + listing
        with tempfile.TemporaryDirectory() as folder:
            path = pathlib.Path(folder) / 'state.vstpreset'
            path.write_bytes(data)
            self.assertEqual(carla_tests.vstpreset_chunks(path), {'Comp': comp, 'Cont': cont})

    def test_every_format_has_cases(self):
        self.assertEqual(set(carla_tests.CASES), {'LV2', 'VST3'})
        self.assertTrue(all(latency == 0 for _, latency in carla_tests.CASES['VST3']))


if __name__ == '__main__':
    unittest.main()
