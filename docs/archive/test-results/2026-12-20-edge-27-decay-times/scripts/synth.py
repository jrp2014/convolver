# SPDX-License-Identifier: GPL-2.0-or-later
"""EDGE-27 synthetic test set. Each case: name, family, rate, samples, expect.
expect maps metric -> ('value', seconds, tolerance) must report it; ('none',) must not report;
('either', seconds, tolerance) may refuse, but a reported time must be within tolerance;
('any',) unconstrained. Labels were fixed before any policy was scored.
"""
import math, sys, importlib.util
import numpy as np

V, N, E = 'value', 'none', 'either'
NONE3 = dict(edt=(N,), t20=(N,), t30=(N,))


def val(t, edt=0.10, t20=0.05, t30=0.03):
    return dict(edt=(V, t, edt), t20=(V, t, t20), t30=(V, t, t30))


def expo(rate, seconds, rt, rng=None):
    n = np.arange(int(round(seconds * rate)))
    env = 10.0 ** (-3 * n / rate / rt)
    return env * (rng.standard_normal(len(n)) if rng is not None else 1.0)


def jrp_cases(probe_path):
    spec = importlib.util.spec_from_file_location('decay_probe', probe_path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    for name, family, rate, width, h in mod.fixtures():
        h = np.array(h, dtype=float) / float(2 ** (8 * width - 1))
        if family in ('sparse', 'step_sweep'):
            expect = NONE3
        elif family in ('exponential', 'noise_tail'):
            expect = val(1.0, edt=0.15 if family == 'noise_tail' else 0.02)
        elif family == 'direct7':
            expect = dict(edt=(N,), t20=(E, 1.0, 0.10), t30=(V, 1.0, 0.10))
        elif family == 'direct21':
            expect = dict(edt=(N,), t20=(N,), t30=(E, 1.0, 0.10))
        else:  # echo_train: an exponential envelope of repeated echoes, 0.06 dB per ms of spacing.
            # Four or fewer steps in a range are plateaux, not a rate; more may be either.
            step = 0.06 * int(name.split('_')[1][:-2])
            expect = {m: (N,) if width / step <= 4 else (E, 1.0, 0.15)
                      for m, width in (('edt', 10), ('t20', 20), ('t30', 30))}
        yield 'jrp_' + name, 'jrp_' + family, rate, h, expect


def impulses(frames, at):
    h = np.zeros(frames)
    for n, v in at:
        h[n] = v
    return h


def review_cases():
    rng = np.random.default_rng(11)
    # Review 1: a 1.0 s noise decay after 200 ms of silence.
    yield ('r1_decay_after_silence', 'review', 8000,
           np.concatenate([np.zeros(1600), expo(8000, 2.5, 1.0, rng)]), val(1.0, edt=0.15))
    # Review 3: a decaying tone over light noise, with a late spike louder than the tone.
    rate = 48000
    t = np.arange(2 * rate) / rate
    h = 0.05 * np.sin(2 * np.pi * 1000 * t) * 10 ** (-3 * t / 0.2) + 5.7e-5 * rng.standard_normal(len(t))
    h[int(0.8 * rate)] = 0.6
    yield 'r3_late_spike', 'review', rate, h, dict(edt=(E, 0.2, 0.10), t20=(N,), t30=(N,))
    # jrp: truncated 0.15 s decay after 5 ms.
    h = np.concatenate([np.zeros(240), expo(48000, 0.1, 0.15)])
    yield 'jrp_truncated_after_delay', 'review', 48000, h, dict(edt=(V, 0.15, 0.03), t20=(E, 0.15, 0.05), t30=(N,))
    yield 'two_taps_60db', 'review', 48000, impulses(9600, [(0, 1), (4800, 0.001)]), NONE3
    yield 'four_taps_20db', 'review', 48000, impulses(6000, [(0, 1), (2000, .1), (4000, .01), (5999, .001)]), NONE3
    yield 'four_taps_uneven', 'review', 48000, impulses(6000, [(0, 1), (500, .3), (3000, .03), (5900, .002)]), NONE3
    yield 'two_taps_100ms', 'review', 48000, impulses(9600, [(0, 1), (4800, 0.5)]), NONE3
    for gap, drop in ((240, 9), (0, 10)):
        tail = expo(8000, 2.5, 1.0, np.random.default_rng(5))
        h = np.concatenate([np.zeros(gap + 1), tail])
        h[0] = math.sqrt(np.sum(tail ** 2) * (10 ** (drop / 10) - 1))
        yield (f'r5_direct{drop}_gap{gap}', 'review', 8000, h,
               dict(edt=(N,), t20=(E, 1.0, 0.10), t30=(E, 1.0, 0.10)))
    # jrp: a plateau at -20 dB.
    h = np.zeros(6000)
    h[0] = 1
    h[1:5000] = 1e-6 * rng.standard_normal(4999)
    h[5000] = 0.1
    h[5001:] = 1e-3 * 10 ** (-3 * np.arange(1, 1000) / 480)
    yield 'jrp_plateau', 'review', 48000, h, NONE3


def extra_cases():
    # Closed-form exponentials and diffuse tails at four rates.
    for rate in (8000, 44100, 48000, 96000):
        for rt in (0.1, 0.4, 1.5, 4.0):
            length = min(1.6 * rt, 6.0) if rt > 1 else 2.0 * rt
            yield f'exp_{rate}_{rt}', 'exponential', rate, expo(rate, length, rt), val(rt, 0.02, 0.02, 0.02)
            for seed in range(2):
                yield (f'tail_{rate}_{rt}_{seed}', 'diffuse', rate,
                       expo(rate, length, rt, np.random.default_rng(100 + seed)), val(rt, 0.20, 0.08, 0.05))
    rate = 48000
    # Diffuse tails over a stationary noise floor at several depths.
    for depth in (30, 40, 50, 60, 80):
        for seed in range(3):
            rng = np.random.default_rng(200 + seed)
            h = expo(rate, 3.0, 1.0, rng) + 10 ** (-depth / 20) * rng.standard_normal(3 * rate)
            # The measured range is close to the depth; a time needs its range (20, 35, 45 dB).
            want = {}
            for m, need, tol in (('edt', 20, 0.2), ('t20', 35, 0.08), ('t30', 45, 0.05)):
                want[m] = (V, 1.0, tol) if depth >= need + 8 else (N,) if depth <= need - 8 else (E, 1.0, 2 * tol)
            yield f'floor_{depth}_{seed}', 'noise_floor', rate, h, want
    # A decaying tone, and two close modes that beat.
    t = np.arange(2 * rate) / rate
    for f in (100, 1000):
        yield f'tone_{f}', 'tone', rate, np.sin(2 * np.pi * f * t + 0.3) * 10 ** (-3 * t / 0.8), val(0.8, 0.05, 0.03, 0.03)
    h = (np.sin(2 * np.pi * 100 * t) + np.sin(2 * np.pi * 103 * t)) * 10 ** (-3 * t / 0.8)
    yield 'tone_beating', 'tone', rate, h, dict(edt=(E, 0.8, 0.5), t20=(E, 0.8, 0.25), t30=(E, 0.8, 0.15))
    # A direct sound above a diffuse tail, with and without a gap.
    for drop in (1, 3, 5, 12, 15, 30):
        for gap_ms in (0, 20):
            tail = expo(rate, 2.0, 1.0, np.random.default_rng(300 + drop))
            gap = gap_ms * rate // 1000
            h = np.concatenate([np.zeros(gap + 1), tail])
            h[0] = math.sqrt(np.sum(tail ** 2) * (10 ** (drop / 10) - 1))
            # The tail's samples start `drop` dB down: a metric is supported when they
            # cover its range, unsupported when they cover half or less, else either.
            want = {}
            for m, top, bottom in (('edt', 0, -10), ('t20', -5, -25), ('t30', -5, -35)):
                missing = (min(drop, -bottom) - (-top)) / (top - bottom) if drop > -top else 0
                if m == 'edt':
                    missing = min(drop, 10) / 10
                want[m] = (V, 1.0, 0.10) if missing <= 0.02 else (N,) if missing >= 0.5 else (E, 1.0, 0.15)
            if drop == 1:
                want['edt'] = (E, 1.0, 0.25)
            yield f'direct_{drop}_gap{gap_ms}', 'direct', rate, h, want
    # Two slopes: fast then slow (coupled rooms), and slow then fast.
    for name, first, second, knee in (('fast_slow', 0.3, 1.5, 15), ('fast_slow', 0.3, 1.5, 25),
                                      ('slow_fast', 1.5, 0.3, 15), ('fast_slow', 0.5, 0.8, 20)):
        rng = np.random.default_rng(400 + knee)
        a = expo(rate, 3.0, first, rng)
        b = expo(rate, 3.0, second, rng)
        if name == 'fast_slow':  # Sum of two decays, the slow one `knee` dB down in energy rate.
            h = a + 10 ** (-knee / 20) * b
        else:  # Slow until `knee` dB down, then fast.
            switch = int(knee / 60 * first * rate)
            env = 10.0 ** (-3 * np.arange(3 * rate) / rate / first)
            env[switch:] = env[switch] * 10.0 ** (-3 * np.arange(3 * rate - switch) / rate / second)
            h = env * rng.standard_normal(3 * rate)
        lo, hi = min(first, second), max(first, second)
        mid = (lo + hi) / 2
        tol = (hi - lo) / 2 / mid + 0.1  # A reported time must lie between the two rates.
        yield (f'{name}_{first}_{second}_{knee}', 'two_slopes', rate, h,
               dict(edt=(E, mid, tol), t20=(E, mid, tol), t30=(E, mid, tol)))
    # Gain and delay variants of one tail: the times must not change.
    tail = expo(rate, 2.0, 0.7, np.random.default_rng(500))
    yield 'gain_minus60', 'variant', rate, 1e-3 * tail, val(0.7, 0.2, 0.08, 0.05)
    yield 'delay_333ms', 'variant', rate, np.concatenate([np.zeros(15984), tail]), val(0.7, 0.2, 0.08, 0.05)
    # Low noise before the onset (a pre-trigger), 40 dB below the peak.
    rng = np.random.default_rng(510)
    h = np.concatenate([0.003 * rng.standard_normal(4800), tail])
    yield 'pre_noise', 'variant', rate, h, val(0.7, 0.2, 0.08, 0.05)
    # Decays cut off while still falling, with and without a fade.
    for cut_db in (20, 30, 40, 50, 65):
        for fade in (False, True):
            rt = 1.0
            n = int(cut_db / 60 * rt * rate)
            h = expo(rate, 2.0, rt, np.random.default_rng(600 + cut_db))[:n].copy()
            if fade:
                k = n // 10
                h[-k:] *= np.linspace(1, 0, k)
            want = {}
            for m, need, tol in (('edt', 20, 0.2), ('t20', 35, 0.10), ('t30', 45, 0.08)):
                # A cut needs 16 dB below the lower level where the end is indeterminate;
                # a fade deepens the measured range, so a faded cut may be either.
                want[m] = ((V, rt, tol) if cut_db >= need + 8 else
                           (N,) if cut_db <= need - 5 and not fade else (E, rt, max(2 * tol, 0.10)))
            yield f'cut_{cut_db}{"_fade" if fade else ""}', 'cutoff', rate, h, want
    # A spike at the very end of a clean tail.
    h = expo(rate, 1.5, 0.5, np.random.default_rng(700))
    h[-1] = 0.5
    yield 'terminal_spike', 'spike', rate, h, dict(edt=(E, 0.5, 0.25), t20=(E, 0.5, 0.15), t30=(E, 0.5, 0.15))
    # Signals with no decay to time.
    rng = np.random.default_rng(800)
    yield 'steady_noise', 'no_decay', rate, rng.standard_normal(rate), NONE3
    yield 'steady_tone', 'no_decay', rate, np.sin(2 * np.pi * 440 * np.arange(rate) / rate), NONE3
    yield 'rising', 'no_decay', rate, expo(rate, 1.0, 0.5, rng)[::-1].copy(), NONE3
    gated = rng.standard_normal(rate // 2) * 0.3
    yield 'gated_flat', 'no_decay', rate, np.concatenate([gated, np.zeros(2400)]), NONE3
    # A flat burst that then decays quickly: gated reverb.
    h = np.concatenate([rng.standard_normal(rate // 4), expo(rate, 0.3, 0.05, rng)])
    yield 'gated_then_fast', 'no_decay', rate, h, dict(edt=(N,), t20=(N,), t30=(N,))
    # Staircases: k equal steps across 40 dB in 0.4 s.
    for steps in (2, 3, 4, 6, 8, 12, 20, 40):
        h = np.zeros(int(0.45 * rate))
        for k in range(steps + 1):
            # Each tap's energy makes the curve fall 40/steps dB.
            level = -40 * k / steps
            nxt = -40 * (k + 1) / steps if k < steps else -200
            h[int(0.4 * rate * k / steps)] = math.sqrt(10 ** (level / 10) - 10 ** (nxt / 10))
        rt = 0.4 * 60 / 40
        want = NONE3 if steps <= 4 else dict(edt=(E, rt, 0.3), t20=(E, rt, 0.15), t30=(E, rt, 0.15))
        yield f'stairs_{steps}', 'staircase', rate, h, want
    # Filters, not reverbs: a linear-phase low-pass, a comb, a minimum-phase resonance.
    n = np.arange(-2047, 2048)
    lowpass = np.sinc(n * 2000 / rate * 2) * np.blackman(len(n))
    yield 'linear_phase_lowpass', 'filter', rate, lowpass, dict(edt=('any',), t20=('any',), t30=('any',))
    comb = np.zeros(rate)
    comb[::4800] = 0.7 ** np.arange(10)
    yield 'comb_100ms', 'filter', rate, comb, dict(edt=(N,), t20=(E, 1.937, 0.15), t30=(E, 1.937, 0.15))
    t = np.arange(rate) / rate
    yield 'resonance_60hz', 'filter', rate, np.sin(2 * np.pi * 60 * t) * np.exp(-t / 0.05), val(6.908 * 0.05, 0.1, 0.05, 0.05)


def all_cases(probe_path):
    yield from jrp_cases(probe_path)
    yield from review_cases()
    yield from extra_cases()
