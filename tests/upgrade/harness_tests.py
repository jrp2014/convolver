#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for run_upgrade.py's checks that need no build, without macOS (COMPAT-1).

The Audio Unit check drops the frames before the reported latency and then
compares the rest. These feed it a render, as avaudioengine_render would
write one, for 0.14.0's first-use-stereo-settings state (Latency 256), and
check that damage in the dropped frames fails it. Others check which
retained renders a later release, built the same way, rendered differently,
so that they keep only the bound. They run in pre-commit.
"""

import contextlib
import importlib.util
import io
import json
import math
import pathlib
import struct
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location('run_upgrade', HERE / 'run_upgrade.py')
run_upgrade = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(run_upgrade)

FOLDER = HERE / '0.14.0'
CASE = next(
    c
    for c in json.loads((FOLDER / 'au.json').read_text(encoding='utf-8'))['cases']
    if c['name'] == 'first-use-stereo-settings'
)


class AudioUnitPrefix(unittest.TestCase):
    def setUp(self):
        self.expected = run_upgrade.fixtures.read_float_wav(FOLDER / CASE['expected'])
        self.latency = CASE['latency']
        self.assertGreater(self.latency, 0, 'the case must have frames before its latency')

    def check(self, change=None):
        """check_au's result for the release's audio after silence, changed by change(channels)."""
        channels = [[0.0] * self.latency + list(channel) for channel in self.expected]
        if change:
            change(channels)
        frames = len(channels[0])
        interleaved = [channels[c][i] for i in range(frames) for c in range(len(channels))]

        def render(args):
            pathlib.Path(args[4]).write_bytes(struct.pack(f'<{len(interleaved)}f', *interleaved))
            return 0, f'latency {self.latency}\n'

        with tempfile.TemporaryDirectory() as work, contextlib.redirect_stdout(io.StringIO()):
            original, run_upgrade.run = run_upgrade.run, render
            try:
                return run_upgrade.check_au(FOLDER, CASE, 'render', 509, pathlib.Path(work), {})
            finally:
                run_upgrade.run = original

    def test_release_audio_after_silence_passes(self):
        self.assertIsNone(self.check())

    def test_nan_before_the_latency_fails(self):
        def change(channels):
            channels[1][10] = math.nan

        failure = self.check(change)
        self.assertIsNotNone(failure)
        self.assertIn('sample 10 of channel 1 is nan, before the reported latency of 256 frames', failure)

    def test_infinity_before_the_latency_fails(self):
        def change(channels):
            channels[0][self.latency - 1] = -math.inf

        failure = self.check(change)
        self.assertIsNotNone(failure)
        self.assertIn('is -inf, before the reported latency', failure)

    def test_sound_before_the_latency_fails(self):
        def change(channels):
            channels[0][100] = 0.5

        self.assertIn('0.5 before the reported latency of 256 frames', self.check(change) or '')

    def test_nan_after_the_latency_fails(self):
        def change(channels):
            channels[0][self.latency + 5] = math.nan

        self.assertIn('sample 5 of channel 0 is nan', self.check(change) or '')


BUILD = {'compiler': 'GNU 12.3.0', 'configuration': 'Release', 'flags': ' -O3 -DNDEBUG -g', 'backend': 'PFFFT'}


class ChangedLater(unittest.TestCase):
    """A render a later release built the same way changed keeps only the bound."""

    def write(self, root, version, digest, backend='FFT backend: PFFFT / 1.3.2, SSE1'):
        folder = root / version
        folder.mkdir()
        record = {
            'captured': {'build': BUILD, 'cli_version': [backend, 'CPU kernels: AVX2+FMA']},
            'files': {'expected/a.wav': digest, 'package/a.cfg': 'same'},
        }
        (folder / 'manifest.json').write_text(json.dumps(record), encoding='utf-8')
        return folder

    def changed(self, *specs):
        with tempfile.TemporaryDirectory() as temporary:
            root = pathlib.Path(temporary)
            folders = [self.write(root, *spec) for spec in specs]
            return run_upgrade.changed_later(folders)

    def test_a_render_changed_by_a_later_release_is_found(self):
        self.assertEqual(self.changed(('0.22.27', 'one'), ('0.22.33', 'two')), {('0.22.27', 'expected/a.wav')})

    def test_the_later_release_keeps_its_check(self):
        self.assertNotIn(('0.22.33', 'expected/a.wav'), self.changed(('0.22.27', 'one'), ('0.22.33', 'two')))

    def test_versions_are_ordered_by_number(self):
        # 0.13.12 is later than 0.13.2, though it sorts before it as text.
        self.assertEqual(self.changed(('0.13.12', 'two'), ('0.13.2', 'one')), {('0.13.2', 'expected/a.wav')})

    def test_a_different_build_changes_nothing(self):
        other = 'FFT backend: Ooura / fftsg (built in)'
        self.assertEqual(self.changed(('0.22.10', 'one', other), ('0.22.27', 'two')), set())

    def test_the_same_render_changes_nothing(self):
        self.assertEqual(self.changed(('0.22.33', 'one'), ('0.22.41', 'one')), set())

    def test_exact_for_relaxes_only_the_changed_file(self):
        folder = pathlib.Path('0.22.27')
        changed = {('0.22.27', 'expected/a.wav')}
        with contextlib.redirect_stdout(io.StringIO()) as printed:
            self.assertFalse(run_upgrade.exact_for(folder, 'expected/a.wav', changed, exact=True))
        self.assertIn('rendered it differently', printed.getvalue())
        self.assertTrue(run_upgrade.exact_for(folder, 'expected/b.wav', changed, exact=True))
        self.assertFalse(run_upgrade.exact_for(folder, 'expected/b.wav', changed, exact=False))


if __name__ == '__main__':
    unittest.main()
