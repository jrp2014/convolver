#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""convolver --compare: matches, the explained differences (shifted, short,
another level), refusals and exit codes. Standard library only."""

import os
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

try:
    import resource
except ImportError:  # Windows: memory is not measured there.
    resource = None

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'plugins'))
from fixtures import read_float_wav, wav_header

EXE = str(Path(sys.argv[1]).resolve())
EXAMPLES = Path(__file__).resolve().parents[2] / 'examples/first-use'
STEREO = EXAMPLES / 'stereo'


def read(path):
    """Interleaved samples of a canonical 32-bit float WAV, with rate and channels."""
    planar, rate = read_float_wav(path, with_rate=True)
    return rate, len(planar), [sample for frame in zip(*planar) for sample in frame]


def write(path, rate, channels, samples):
    data = struct.pack(f'<{len(samples)}f', *samples)
    path.write_bytes(wav_header(rate, channels, tag=3, bits=32, data_size=len(data)) + data)
    return path


def write_pcm16(path, rate, channels, frames, marks):
    """A 16-bit WAV of silence with the sample at each (frame, channel) set to
    its value, written a block at a time: this process stays small, since a
    child's peak memory, which the test measures, can include its parent's."""
    size = frames * channels * 2
    with path.open('wb') as f:
        f.write(wav_header(rate, channels, tag=1, bits=16, data_size=size))
        start, block = f.tell(), bytes(1 << 20)
        for _ in range(size // len(block)):
            f.write(block)
        f.write(block[: size % len(block)])
        for (frame, channel), value in marks.items():
            f.seek(start + (frame * channels + channel) * 2)
            f.write(struct.pack('<h', value))
    return path


def compare(output, expected, code, stdin=None, *, error=False):
    p = subprocess.run([EXE, '--compare', str(output), str(expected)], input=stdin, capture_output=True, check=False)
    # Windows writes text-mode newlines as CRLF.
    assert p.returncode == code, (output, expected, p)
    if error:
        assert p.stderr and b'Match:' not in p.stdout and b'Different:' not in p.stdout, p
        return p.stderr.decode('utf-8').replace('\r\n', '\n')
    assert not p.stderr, p
    text = p.stdout.decode('utf-8').replace('\r\n', '\n')
    verdicts = [line.split(':')[0] for line in text.splitlines() if line.startswith(('Match:', 'Different:'))]
    assert verdicts == ['Match' if code == 0 else 'Different'], text
    return text


def mismatch(text, actual, expected):
    # The file headers alone already contain both values. The verdict must
    # identify which file needs changing and which value to aim for.
    verdict = next(line for line in text.splitlines() if line.startswith('Different:'))
    assert 0 <= verdict.find('output') < verdict.find(actual) < verdict.find('expected') < verdict.find(expected), text


def main():
    expected = STEREO / 'expected.wav'
    rate, channels, samples = read(expected)
    with tempfile.TemporaryDirectory(prefix='convolver-compare-') as temporary:
        d = Path(temporary)
        # The CLI's own render matches, as float and as dithered 16-bit PCM.
        for name, form in (('float.wav', 'wav-float'), ('pcm16.wav', 'wav-pcm16')):
            subprocess.run(
                [
                    EXE,
                    '--filter',
                    str(STEREO / 'filter.cfg'),
                    '--input',
                    str(STEREO / 'input.wav'),
                    '--output',
                    str(d / name),
                    '--output-format',
                    form,
                ],
                check=True,
                capture_output=True,
            )
            text = compare(d / name, expected, 0)
            assert 'relative to the expected peak' in text, text
        # The crossover's quieter peak (0.32): dithered 16-bit still matches,
        # within two 16-bit steps rather than -80 dB of its peak.
        crossover = EXAMPLES / 'crossover'
        render = ['--filter', str(crossover / 'filter.cfg'), '--input', str(crossover / 'input.wav')]
        render += ['--output', str(d / 'crossover.wav'), '--output-format', 'wav-pcm16']
        subprocess.run([EXE, *render], check=True, capture_output=True)
        compare(d / 'crossover.wav', crossover / 'expected.wav', 0)
        exact = compare(expected, expected, 0)
        assert 'Largest difference: 0\n' in exact and 'within the limit' not in exact, exact
        reference = write(d / 'reference.wav', rate, 1, [0.5])
        tiny = write(d / 'tiny.wav', rate, 1, [0.5 + 2**-24])
        text = compare(tiny, reference, 0)
        # DIAG-20: a difference that still matches is said to be within the
        # limit, before the verdict, with no warning to contradict it.
        assert '5.96e-08' in text and 'within the limit' in text and 'inaudible' in text, text
        assert 'Warning' not in text and text.rstrip().splitlines()[-1].startswith('Match:'), text
        dither = write(d / 'dither.wav', rate, 1, [0.5 + 2**-16])
        text = compare(dither, reference, 0)
        assert 'within the limit' in text and 'inaudible' not in text and 'Warning' not in text, text
        silence = write(d / 'silence.wav', rate, 1, [0.0])
        quiet = write(d / 'quiet.wav', rate, 1, [2**-24])
        assert 'inaudible' not in compare(quiet, silence, 0)
        # Exactly the absolute limit matches. The next float past it fails,
        # even if it is in just one channel after the reference ends.
        stereo = write(d / 'pair.wav', rate, 2, [0.5, 0.0])
        limit = 2**-14
        for step, code in [(0, 0), (2**-37, 1)]:
            tail = write(d / 'tail.wav', rate, 2, [0.5, 0.0, 0.0, limit + step])
            text = compare(tail, stereo, code)
            assert 'channel 2, frame 1 ' in text, text
        # A render with silence after the tail (a host's longer tail) matches.
        longer = write(d / 'longer.wav', rate, channels, samples + [0.0] * channels * 1000)
        compare(longer, expected, 0)
        # Late by the plug-in's 256 frames: explained as uncompensated latency.
        late = write(d / 'late.wav', rate, channels, [0.0] * channels * 256 + samples)
        text = compare(late, expected, 1)
        assert '256 frames (5.33 ms) earlier' in text and 'latency' in text and 'too soon' not in text, text
        # Early: the expected file's start is cut off, so only an expected file
        # that starts with silence can show it.
        padded = write(d / 'padded.wav', rate, channels, [0.0] * channels * 10 + samples)
        text = compare(expected, padded, 1)
        assert '10 frames (0.21 ms) later' in text and 'input' in text and 'latency' not in text, text
        # Cut short: explained as a missing tail.
        short = write(d / 'short.wav', rate, channels, samples[: channels * 4096])
        text = compare(short, expected, 1)
        assert 'ends 3048 frames (63.50 ms) too soon' in text and 'tail' in text, text
        # Late and short together: both are said.
        late_short = write(d / 'late_short.wav', rate, channels, [0.0] * channels * 256 + samples[: channels * 6000])
        text = compare(late_short, expected, 1)
        assert '256 frames (5.33 ms) earlier' in text and 'also ends 1144 frames' in text, text
        # Late against an expected file whose extra frames are silent: only
        # the timing is said, as for a level or polarity difference.
        silent_end = write(d / 'silent_end.wav', rate, channels, samples + [0.0] * channels * 500)
        text = compare(late, silent_end, 1)
        assert '256 frames (5.33 ms) earlier' in text and 'too soon' not in text, text
        # Empty and silent output.
        assert 'The output is empty' in compare(write(d / 'empty.wav', rate, channels, []), expected, 1)
        silent = write(d / 'silent.wav', rate, channels, [0.0] * len(samples))
        assert 'The output is silent' in compare(silent, expected, 1)
        # DIAG-18: shortening the render must not hide a simultaneous
        # gain or polarity error. A sub-threshold tail needs no warning.
        faint = write(d / 'faint_tail.wav', rate, channels, samples + [1e-9] * channels * 100)
        for name, gain in [('quieter', 0.5), ('inverted', -1), ('both', -0.5)]:
            scaled = [s * gain for s in samples]
            full = write(d / f'{name}.wav', rate, channels, scaled)
            short = write(d / f'{name}_short.wav', rate, channels, scaled[: channels * 4096])
            for output, target in [(full, expected), (full, faint), (short, expected)]:
                # The measurement line can also say -6.02 dB. Check the diagnosis.
                diagnosis = compare(output, target, 1).split('Different:', 1)[1]
                assert ('polarity is reversed' in diagnosis) == (gain < 0), diagnosis
                assert ('-6.02 dB' in diagnosis) == (abs(gain) == 0.5), diagnosis
                assert ('too soon' in diagnosis) == (output == short), diagnosis
                if output == short:
                    assert '3048 frames' in diagnosis and 'tail' in diagnosis, diagnosis
        # Swapped channels: nothing simpler explains it.
        swapped = [samples[i + 1 - 2 * (i % 2)] for i in range(len(samples))]
        text = compare(write(d / 'swapped.wav', rate, channels, swapped), expected, 1)
        assert 'Different' in text and 'Check that the output was rendered' in text, text
        # Another rate or channel count is refused before comparing.
        text = compare(write(d / 'rate.wav', 44100, channels, samples), expected, 1)
        mismatch(text, '44100 Hz', '48000 Hz')
        text = compare(write(d / 'mono.wav', rate, 1, samples[::2]), expected, 1)
        mismatch(text, '1 channel', '2 channels')
        # PERF-39: a three-minute 8-channel file, 69,120,000 samples, more
        # than the 67,108,864 Convolver holds of a file, compares with itself
        # a block at a time, in bounded memory.
        frames = 48000 * 180
        long = write_pcm16(d / 'long.wav', 48000, 8, frames, {(1000, 3): 12000, (frames - 1, 7): -9000})
        text = compare(long, long, 0)
        assert '8 channels, 8640000 frames (180000.00 ms)' in text and 'Match' in text, text
        if resource:
            peak = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
            peak *= 1 if sys.platform == 'darwin' else 1024  # Bytes on macOS, KiB elsewhere.
            assert peak < 100 * 1024 * 1024, f'comparing it with itself peaked at {peak} bytes (about 20 MiB expected)'
        # A rate or channel mismatch with it is refused from the headers,
        # showing the lengths they declare, without decoding it.
        text = compare(long, write(d / 'rate_short.wav', 44100, 8, [0.0] * 8), 1)
        assert '8640000 frames (180000.00 ms)' in text, text
        mismatch(text, '48000 Hz', '44100 Hz')
        # Files too long to hold that differ: the difference is found, and
        # the diagnosis says it cannot look for a cause.
        changed = d / 'changed.wav'
        shutil.copyfile(long, changed)
        with changed.open('r+b') as f:
            f.seek(44 + (8500000 * 8 + 2) * 2)
            f.write(struct.pack('<h', 16000))
        text = compare(changed, long, 1)
        assert 'channel 3, frame 8500000' in text and 'Different' in text, text
        assert 'Convolver cannot say why' in text and 'shorter excerpt' in text, text
        if resource:  # Found too long from the first pass, not by reading them again.
            peak = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
            peak *= 1 if sys.platform == 'darwin' else 1024
            assert peak < 100 * 1024 * 1024, f'explaining the long difference peaked at {peak} bytes'
        changed.unlink()
        # A missing second file or "-" is refused as such, not after the
        # first file has been read whole (when it would be too long).
        text = compare(long, d / 'missing.wav', 1, error=True)
        assert 'missing.wav' in text and 'too long' not in text, text
        text = compare(long, '-', 2, error=True)
        assert 'not standard input' in text, text
        long.unlink()
        # A stream, which cannot be read twice, is read whole first: it still
        # matches, and a difference is still explained.
        if os.name != 'nt':
            text = compare('/dev/stdin', expected, 0, stdin=expected.read_bytes())
            assert 'Match' in text, text
            text = compare('/dev/stdin', expected, 1, stdin=(d / 'quieter.wav').read_bytes())
            assert '-6.02 dB' in text.split('Different:', 1)[1], text
            # Two pipes that one program writes in turn, as a shell's process
            # substitution can: each is read whole before the next is opened,
            # since the second opens only once the first has been drained.
            # The file is larger than a pipe's buffer.
            piped = write(d / 'piped.wav', 48000, 1, [((i * 5) % 11 - 5) / 8 for i in range(262144)])
            first, second = d / 'first.fifo', d / 'second.fifo'
            os.mkfifo(first)
            os.mkfifo(second)
            # No writer yet. A bad argument or unusable regular file must
            # be reported before trying to open either pipe.
            for other, code in [('-', 2), ('--json', 2), (d / 'missing.wav', 1)]:
                for pair in [(first, other), (other, second)]:
                    p = subprocess.run([EXE, '--compare', *pair], capture_output=True, timeout=10, check=False)
                    assert p.returncode == code and p.stderr and not p.stdout, (pair, p)

            def produce():
                for fifo in (first, second):
                    with fifo.open('wb') as f:
                        f.write(piped.read_bytes())

            threading.Thread(target=produce, daemon=True).start()
            try:
                p = subprocess.run(
                    [EXE, '--compare', str(first), str(second)], capture_output=True, check=False, timeout=60
                )
            except subprocess.TimeoutExpired:
                raise AssertionError('comparing two pipes written in turn did not finish in 60 s') from None
            assert p.returncode == 0 and b'Match' in p.stdout, p
            first.unlink()
            second.unlink()
            piped.unlink()
        # PERF-39: past the first pass's first block of 65,536 frames. A
        # render cut short after 70,000 frames of 140,000 is explained as
        # short, its largest difference where the expected file goes on
        # without it; of two equal differences either side of frame 65,536,
        # the earlier is reported.
        tone = [((i * 7) % 13 - 6) / 8 for i in range(140000)]
        expected_long = write(d / 'expected_long.wav', 48000, 1, tone)
        text = compare(write(d / 'short_long.wav', 48000, 1, tone[:70000]), expected_long, 1)
        loudest = max(abs(v) for v in tone[70000:])
        frame = next(i for i in range(70000, len(tone)) if abs(tone[i]) == loudest)
        assert f'channel 1, frame {frame} ' in text and 'ends 70000 frames (1458.33 ms) too soon' in text, text
        tie = list(tone)
        tie[65535] += 0.5
        tie[65536] += 0.5
        text = compare(write(d / 'tie.wav', 48000, 1, tie), expected_long, 1)
        assert 'channel 1, frame 65535 ' in text, text
        # A rate mismatch is found from the headers: a file whose samples
        # could not be decoded (a NaN) still gets the rate verdict.
        text = compare(write(d / 'rate_nan.wav', 44100, channels, [float('nan')] * channels), expected, 1)
        mismatch(text, '44100 Hz', '48000 Hz')
        # Unreadable files and usage.
        compare(d / 'missing.wav', expected, 1, error=True)
        compare('-', expected, 2, error=True)
        # DIAG-56: a mistake on the command line names what is wrong and
        # gives a fix, as rendering does, without the usage text.
        for args, problem in (
            (['--compare'], '--compare needs two files'),
            (['--compare', str(expected)], '--compare needs two files, and one is given'),
            (['--compare', 'a', 'b', 'c'], '--compare takes two files, and 3 are given'),
            (['--compare', 'a', 'b', '--tolerance', '0.1'], 'unknown option: --tolerance'),
            (['--compare', 'a', '--json'], 'unknown option: --json'),
            (['--compare', '--json'], 'unknown option: --json'),
            # Only a word after two dashes is an option; other names are files.
            (['--compare', '-3dB.wav', 'b', 'c'], '--compare takes two files, and 3 are given'),
            (['--compare', '-', str(expected)], "--compare needs two files, not standard input ('-')"),
            (['--filter', 'a', '--compare', 'a', 'b'], '--compare must be the first argument'),
        ):
            p = subprocess.run([EXE, *args], capture_output=True, text=True, check=False)
            assert p.returncode == 2 and p.stderr.startswith(f'convolver: error: {problem}\n'), (args, p)
            assert '\n  Fix: ' in p.stderr and 'Usage:' not in p.stderr and not p.stdout, (args, p)
        for flag in ('--help', '-h'):  # IO-18: -h is short for --help.
            p = subprocess.run([EXE, '--compare', flag], capture_output=True, check=True)
            assert b'Exit status: 0 the files match' in p.stdout, flag
        assert b'--compare OUTPUT EXPECTED' in subprocess.run([EXE, '--help'], capture_output=True, check=True).stdout
    print('compare: matches, explained differences and refusals passed')


if __name__ == '__main__':
    main()
