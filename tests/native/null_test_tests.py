# SPDX-License-Identifier: GPL-2.0-or-later
"""The null test of docs/use/null-test.md (EDGE-5), as examples/null-test/reference.py writes it.

The packages carry the three files, and the release checks run the guide's
commands on them. This checks what the guide says of the files: that the
reference is the convolution it claims to be, by sums that share nothing with
how it was made; that its filter reaches every size of block; and that
Convolver nulls against it at each way the engine splits a filter, and does not
when the render is wrong.
"""

import importlib.util
import io
import json
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest import mock

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / 'examples/null-test/reference.py'
sys.path.insert(0, str(ROOT / 'tests/plugins'))
from fixtures import TOLERANCE, read_float_wav  # noqa: E402

spec = importlib.util.spec_from_file_location('reference', SCRIPT)
reference = importlib.util.module_from_spec(spec)
spec.loader.exec_module(reference)
CLI = None


def direct(recording, response, output, frame):
    """One exact output sample, one product at a time."""
    total = 0
    for channel, (source, target) in zip(response, reference.ROUTES):
        if target == output:
            for delay, tap in enumerate(channel):
                if 0 <= frame - delay < len(recording[source]):
                    total += tap * recording[source][frame - delay]
    return total


class NullTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory()
        cls.folder = Path(cls.temporary.name) / 'null-test'
        subprocess.run([sys.executable, str(SCRIPT), '--write', str(cls.folder)], check=True)
        shutil.copy(SCRIPT, cls.folder)
        cls.expected = read_float_wav(cls.folder / 'expected.wav')
        cls.peak = max(abs(sample) for channel in cls.expected for sample in channel)

    @classmethod
    def tearDownClass(cls):
        cls.temporary.cleanup()

    def render(self, *options):
        output = self.folder.parent / 'render.wav'
        files = ['--filter', self.folder / 'reverb.wav', '--input', self.folder / 'input.wav', '--output', output]
        subprocess.run(
            [CLI, *files, *options],
            check=True,
            capture_output=True,
        )
        compared = subprocess.run(
            [CLI, '--compare', output, self.folder / 'expected.wav'], capture_output=True, text=True, check=False
        )
        return read_float_wav(output), compared

    def test_large_integers_add_up_a_convolution(self):
        recording = [[3, -5, 32767, -32768], [0, 7, -1, 2]]
        response = [[8388607, -8388608, 1], [-1, 0, 4], [0, 0, -9], [5, -6, 7]]
        self.assertEqual(
            reference.convolve(recording, response),
            [[direct(recording, response, output, frame) for frame in range(6)] for output in (0, 1)],
        )

    def test_the_reference_is_the_convolution(self):
        recording, response = reference.signals()
        # The first and last frames, the loudest part and both ends of the tail.
        for frame in (0, 1, 24000, 47999, 48000, 100000, 143999, 191998):
            for output in (0, 1):
                exact = direct(recording, response, output, frame) / reference.FULL_SCALE
                rounded = struct.unpack('<f', struct.pack('<f', exact))[0]
                self.assertEqual(self.expected[output][frame], rounded, (output, frame))

    def test_the_script_checks_the_files_beside_it(self):
        script = self.folder / 'reference.py'
        result = subprocess.run([sys.executable, script], capture_output=True, text=True, check=True)
        self.assertIn('expected.wav is the exact convolution', result.stdout)
        expected = self.folder / 'expected.wav'
        original = expected.read_bytes()
        try:
            # The last bit of one sample in the middle.
            changed = bytearray(original)
            changed[len(changed) // 2 // 4 * 4] ^= 1
            expected.write_bytes(changed)
            # The sums the script has just found the original to hold, not worked out again.
            exact = [[int(sample * reference.FULL_SCALE) for sample in channel] for channel in self.expected]
            said = io.StringIO()
            with mock.patch.object(reference, 'convolve', return_value=exact), redirect_stdout(said):
                self.assertEqual(reference.check(self.folder), 1)
        finally:
            expected.write_bytes(original)
        self.assertIn('is not the exact convolution', said.getvalue())
        with mock.patch.object(reference, 'convolve', return_value=exact), redirect_stdout(said):
            self.assertEqual(reference.check(self.folder), 0)

    def test_the_filter_uses_the_largest_block(self):
        report = subprocess.run(
            [CLI, '--inspect', self.folder / 'reverb.wav', '--input-channels', '2', '--json'],
            capture_output=True,
            check=True,
        ).stdout
        (configuration,) = json.loads(report)['configurations']
        self.assertEqual(configuration['resources']['fft_frames'], 2 * 16384)
        self.assertEqual(len(configuration['paths']), 4)

    def test_convolver_nulls_against_it(self):
        # As a file render, as the plug-ins play it, and at Latency 256.
        for options in ((), ('--block-size', '0'), ('--block-size', '256')):
            with self.subTest(options=options):
                rendered, compared = self.render(*options)
                self.assertEqual(compared.returncode, 0, compared.stdout)
                self.assertIn('Match', compared.stdout)
                self.assertEqual([len(c) for c in rendered], [len(c) for c in self.expected])
                worst = max(
                    abs(got - want) for channels in zip(rendered, self.expected) for got, want in zip(*channels)
                )
                print(f'null test {" ".join(options) or "file render"}: {worst / self.peak:.3g} of the peak')
                self.assertLessEqual(worst, TOLERANCE * self.peak)

    def test_a_hundredth_of_a_decibel_is_found(self):
        _, compared = self.render('--gain-db', '-0.01')
        self.assertEqual(compared.returncode, 1)
        self.assertIn('it is -0.01 dB relative to the expected file', compared.stdout)


if __name__ == '__main__':
    CLI = str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
