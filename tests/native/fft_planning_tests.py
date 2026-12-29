#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Real-library planning, fresh-process wisdom reuse and file protection."""

import math
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

if not __debug__:
    sys.exit('This test needs Python assertions. Run without -O or -OO and unset PYTHONOPTIMIZE.')

exe = str(Path(sys.argv[1]).resolve())


def run(*args, ok=True, timeout=60):
    p = subprocess.run([exe, *map(str, args)], capture_output=True, timeout=timeout, check=False)
    assert (p.returncode == 0) == ok, (args, p.returncode, p.stderr.decode())
    return p


def wav(path, samples):
    with wave.open(str(path), 'wb') as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(48000)
        f.writeframes(struct.pack('<' + 'h' * len(samples), *samples))


with tempfile.TemporaryDirectory(prefix='convolver-planning-') as directory:
    root = Path(directory)
    impulse, audio = root / 'impulse.wav', root / 'input.wav'
    h = [int(3000 * math.cos(i * 0.21)) for i in range(137)]
    x = [int(5000 * math.sin(i * 0.31)) for i in range(219)]
    wav(impulse, h)
    wav(audio, x)
    base = ['--filter', impulse, '--input', audio, '--output-format', 'raw-float']
    wisdom = root / 'plans-µ.txt'
    fftw = 'FFT backend: FFTW' in run('--version').stdout.decode()
    if fftw:
        expected = [0.0] * (len(x) + len(h) - 1)
        for i, v in enumerate(x):
            for j, w in enumerate(h):
                expected[i + j] += (v / 32768) * (w / 32768)
        # The engine's transform sizes do not depend on the latency (PERF-2),
        # so one tuning serves every block size. Exhaustive planning of every
        # size takes minutes, so it is time-limited here. CI-72: patient
        # tuning of every size is most of this test's time, so it runs once,
        # as the default: the patient renders below can use its wisdom only
        # if the default tuning is patient (measured wisdom is refused). It
        # tunes into the Unicode-named file, which the CLI creates itself.
        for plan in ('measure', 'patient', 'exhaustive'):
            saved = wisdom if plan == 'patient' else root / f'{plan}.txt'
            limit = ['--fft-time-limit', '0.1'] if plan == 'exhaustive' else []
            chosen = [] if plan == 'patient' else ['--fft-plan', plan]
            # Patient tuning searches every size. On a busy runner it can
            # exceed 60 s. CTest still bounds the whole test at 120 s.
            run('--tune-fft', saved, '--block-size', 17, *chosen, *limit, timeout=110 if plan == 'patient' else 60)
            assert 'fftw' in saved.read_text(encoding='utf-8').lower()
            for block in (17, 64, 131):
                # A separate process must reconstruct the plans solely from disk.
                for mode in ([], ['--fft-wisdom', saved]):
                    out = root / 'out.raw'
                    if mode and plan == 'exhaustive':
                        # A time-limited search is not saved as exhaustive wisdom.
                        p = run(
                            *base, '--output', out, '--block-size', block, '--fft-plan', plan, *limit, *mode, ok=False
                        )
                        assert 'wisdom' in p.stderr.decode().lower()
                        continue
                    run(*base, '--output', out, '--block-size', block, '--fft-plan', plan, *limit, *mode)
                    actual = struct.unpack('<' + 'f' * (out.stat().st_size // 4), out.read_bytes())
                    assert len(actual) == len(expected)
                    assert all(math.isfinite(a) and abs(a - b) <= 2e-5 * (1 + abs(b)) for a, b in zip(actual, expected))
            if plan == 'measure':
                # A missing plan must fail before opening output, even if output exists.
                out.write_bytes(b'preserve me')
                p = run(*base, '--output', out, '--fft-wisdom', saved, '--fft-plan', 'patient', ok=False)
                assert 'wisdom' in p.stderr.decode().lower()
                assert out.read_bytes() == b'preserve me'
        # Time-limited planning, the historical "Take 1 minute" mode shortened,
        # tuned exhaustively above; a render can be limited too.
        run(
            *base,
            '--output',
            root / 'limited.raw',
            '--block-size',
            32,
            '--fft-plan',
            'patient',
            '--fft-time-limit',
            '0.25',
        )
        for bad in ('0', '-1', 'nan', 'x', '86401'):
            run(*base, '--output', root / 'bad-limit.raw', '--fft-plan', 'measure', '--fft-time-limit', bad, ok=False)
        run(*base, '--output', root / 'bad-limit.raw', '--fft-time-limit', '1', ok=False)
        assert not (root / 'bad-limit.raw').exists()
        # Rendering defaults to estimate, which accepts the default (patient)
        # tuning's wisdom; that wisdom is not tuned again for these checks.
        run(*base, '--output', root / 'default.raw', '--block-size', 16, '--fft-wisdom', wisdom)
        before = wisdom.read_bytes()
        run('--tune-fft', wisdom, '--block-size', 16, ok=False)
        run(*base, '--output', wisdom, '--block-size', 16, '--fft-wisdom', wisdom, ok=False)
        assert wisdom.read_bytes() == before
        # DIAG-55: each refused wisdom file is named, with its cause and a fix.
        for payload, problem, cause in (
            (b'garbage', 'cannot use the FFTW wisdom file', 'It is not wisdom that --tune-fft saved'),
            (
                b'(fftw-3.3.11 fftwf_wisdom)\0junk',
                'cannot use the FFTW wisdom file',
                'It is not wisdom that --tune-fft saved',
            ),
            (b'', 'cannot use the FFTW wisdom file', 'It is empty.'),
            (b'x' * (1024 * 1024 + 1), 'is too large', 'It is over 1 MiB'),
        ):
            bad = root / 'bad.txt'
            bad.write_bytes(payload)
            dest = root / 'not-created.raw'
            p = run(*base, '--output', dest, '--fft-wisdom', bad, ok=False)
            message = p.stderr.decode()
            assert p.returncode == 1, (payload[:16], p.returncode, message)
            assert problem in message, message
            assert 'bad.txt' in message, message
            assert '  Cause: ' + cause in message, message
            assert '--tune-fft' in message.split('  Fix: ')[1], message
            assert not dest.exists()
        # A folder: it cannot be opened on Windows and cannot be read elsewhere.
        p = run(*base, '--output', root / 'unread.raw', '--fft-wisdom', root, ok=False)
        assert p.returncode == 1, (p.returncode, p.stderr.decode())
        assert 'the FFTW wisdom file' in p.stderr.decode(), p.stderr.decode()
        assert '  Cause: ' in p.stderr.decode(), p.stderr.decode()
        assert '  Fix: ' in p.stderr.decode(), p.stderr.decode()
        run(*base, '--output', root / 'missing.raw', '--fft-wisdom', root / 'missing.txt', ok=False)
    else:
        for args in (
            ['--tune-fft', wisdom],
            [*base, '--output', wisdom, '--fft-plan', 'measure'],
            [*base, '--output', wisdom, '--fft-wisdom', impulse],
        ):
            p = run(*args, ok=False)
            assert 'FFTW' in p.stderr.decode()
            assert not wisdom.exists()
    for target in (impulse, audio):
        before = target.read_bytes()
        run('--tune-fft', target, ok=False)
        assert target.read_bytes() == before
    for args in (
        ['--tune-fft', root / 'invalid.txt', '--fft-plan', 'invalid'],
        ['--tune-fft', root / 'invalid.txt', '--block-size', 1048577],
        ['--tune-fft', '-'],
        ['--tune-fft', root / 'invalid.txt', '--fft-plan', 'estimate'],
        ['--tune-fft', root / 'invalid.txt', '--input', audio],
        ['--tune-fft', root / 'invalid.txt', '--fft-wisdom', impulse],
    ):
        run(*args, ok=False)
        assert not (root / 'invalid.txt').exists()
    # Options that contradict each other are a usage error, as for filtering.
    refused = run('--tune-fft', root / 'invalid.txt', '--fft-plan', 'estimate', ok=False)
    assert refused.returncode == 2, refused

print('FFT planning, wisdom persistence, direct convolution and error handling passed')
