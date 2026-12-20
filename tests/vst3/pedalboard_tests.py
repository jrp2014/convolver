# SPDX-License-Identifier: GPL-2.0-or-later
"""Play the built VST3 bundle in Spotify's Pedalboard, a JUCE-based host.

Usage: pedalboard_tests.py <bundle> <preset-tool>

Pedalboard drives the plug-in from Python one call at a time, so it reaches
host orders the SDK's own hosts do not: it starts the plug-in for the first
call's frames, and when a later call is longer it sets the larger block and
starts the plug-in again without stopping it; a new sample rate it sets the
same way (HOST-24, from jrp's Pedalboard 0.9.26 tests of 1.4.14 on Windows
and Ubuntu, 19 December 2026). Each case compares the audio with a direct
double-precision convolution, or with exact silence.

Needs the pedalboard and numpy modules; without them the test is skipped
(exit code 77). See docs/develop/plugin-testing.md#pedalboard.
"""

import os
import pathlib
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'plugins'))
from fixtures import (  # noqa: E402
    LATENCY,
    TOLERANCE,
    direct_convolution,
    noise,
    sparse_ir,
    write_float_wav,
)

SKIPPED = 77  # CTest's SKIP_RETURN_CODE for this test.
RATE = 48000
# One tap past the first call's 17 frames, and one past the longest call.
TAPS = [[(0, 0.5), (300, 0.25), (1100, -0.125)], [(0, 0.375), (37, 0.125), (1500, 0.0625)]]
GROWING = (17, 63, 127, 257, 1023)


def calls(frames, sizes):
    start = 0
    while start < frames:
        for size in sizes:
            if start >= frames:
                break
            yield start, min(frames, start + size)
            start += size


def play(np, plugin, source, rate, sizes):
    """`source` through `plugin` in calls of `sizes` frames, without a reset between them."""
    parts = [
        plugin.process(source[:, start:end].copy(), rate, buffer_size=max(sizes), reset=False)
        for start, end in calls(source.shape[1], sizes)
    ]
    return np.concatenate(parts, axis=1)


def error(np, actual, expected):
    expected = np.asarray(expected, dtype=np.float64)
    assert actual.shape == expected.shape, (actual.shape, expected.shape)
    assert np.isfinite(actual).all()
    return float(np.max(np.abs(actual - expected)))


def main():
    bundle, preset_tool = map(pathlib.Path, sys.argv[1:3])
    try:
        import numpy as np
        from pedalboard import load_plugin
    except ModuleNotFoundError as e:
        if e.name not in ('numpy', 'pedalboard') or os.environ.get('CONVOLVER_REQUIRE_PEDALBOARD') == '1':
            raise
        print(f'Skipped: {e}. Install the pedalboard and numpy modules to run this test.')
        return SKIPPED
    import pedalboard

    print(f'Pedalboard {pedalboard.__version__}, numpy {np.__version__}', flush=True)
    assert LATENCY == 0, 'the expected audio assumes no latency'
    length = max(p for taps in TAPS for p, _ in taps) + 1
    with tempfile.TemporaryDirectory() as directory:
        root = pathlib.Path(directory)
        write_float_wav(root / 'ir.wav', RATE, [sparse_ir(length, taps) for taps in TAPS])
        preset = root / 'filter.vstpreset'
        subprocess.run([str(preset_tool), str(root / 'ir.wav'), str(preset)], check=True)

        def fresh():
            plugin = load_plugin(str(bundle))
            assert plugin.name == 'Convolver', plugin.name
            plugin.load_preset(str(preset))
            return plugin

        frames = 4 * 1023 + length
        inputs = [noise(frames - length, 1) + [0.0] * length, noise(frames - length, 2) + [0.0] * length]
        source = np.array(inputs, dtype=np.float32)
        expected = direct_convolution(inputs, [(0, 0, TAPS[0]), (1, 1, TAPS[1])], frames)
        failures = []

        def check(name, worst, *, exact=False):
            print(f'{name}: worst error {worst:.3g}', flush=True)
            if not (worst == 0 if exact else worst < TOLERANCE):
                failures.append(name)

        check('fixed blocks', error(np, play(np, fresh(), source, RATE, (512,)), expected))
        # Pedalboard sets each larger block while the plug-in is active.
        # Before HOST-24 the first 17 frames were filtered and the rest
        # passed through dry.
        check('growing blocks', error(np, play(np, fresh(), source, RATE, GROWING), expected))
        # A new rate while active: the 48 kHz filter must not play at
        # 44.1 kHz (before HOST-24 it did, as in foobar2000), and plays
        # again, from silence, back at 48 kHz.
        plugin = fresh()
        # Switch while echoes are pending. None may reappear on return.
        before = play(np, plugin, source[:, :-length], RATE, (512,))
        check('before a rate change', error(np, before, np.asarray(expected)[:, :-length]))
        silence = np.zeros_like(source)
        check('another rate (exact silence)', error(np, play(np, plugin, source, 44100, (512,)), silence), exact=True)
        check('the rate again', error(np, play(np, plugin, source, RATE, (512,)), expected))
        if failures:
            print(f'Failed: {", ".join(failures)}')
            return 1
        print('Pedalboard: every case matched')
        return 0


if __name__ == '__main__':
    sys.exit(main())
