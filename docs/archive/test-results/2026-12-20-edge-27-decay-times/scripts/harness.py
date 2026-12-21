# SPDX-License-Identifier: GPL-2.0-or-later
"""EDGE-27 research harness: run the research CLI over WAV files and collect each fit's evidence."""
import json, math, struct, subprocess, sys, os
from concurrent.futures import ThreadPoolExecutor
import numpy as np

CLI = os.environ.get('CONVOLVER', '/tmp/research/convolver-research')
METRICS = [('edt', 0, -10, 20), ('t20', -5, -25, 35), ('t30', -5, -35, 45)]
MARGIN = 10.0
ISSUES = ['none', 'floor', 'range', 'incomplete', 'coverage', 'linearity', 'band']


def write_wav(path, rate, x):
    """x: (frames,) or (frames, channels) float; written as 32-bit float WAV."""
    x = np.asarray(x, dtype='<f4')
    if x.ndim == 1:
        x = x[:, None]
    frames, ch = x.shape
    data = x.tobytes()
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVE')
        f.write(b'fmt ' + struct.pack('<IHHIIHH', 16, 3, ch, rate, rate * ch * 4, ch * 4, 32))
        f.write(b'data' + struct.pack('<I', len(data)) + data)


def find_pairs(obj):
    if isinstance(obj, dict):
        if 'decay' in obj and 'input' in obj:
            yield obj
        else:
            for v in obj.values():
                yield from find_pairs(v)
    elif isinstance(obj, list):
        for v in obj:
            yield from find_pairs(v)


def inspect(path):
    out = subprocess.run([CLI, '--inspect', str(path), '--response', '--json'], capture_output=True)
    if out.returncode != 0:
        raise RuntimeError(f'{path}: {out.stderr.decode()[:300]}')
    return list(find_pairs(json.loads(out.stdout)))


def rows(path, **tags):
    """One row per pair, band and metric."""
    result = []
    for pair in inspect(path):
        for band in pair['decay']:
            for name, top, bottom, need in METRICS:
                m = band[name]
                row = dict(tags, input=pair['input'], band=band['centre_hz'] or 0, metric=name,
                           span_s=band['span_s'], range_db=band['range_db'], floor=band['noise_floor'],
                           issue=ISSUES[int(m['issue'])], fit_s=m.get('fit_s'))
                for k in ('samples', 'first_db', 'last_db', 'start_db', 'end_db', 'correlation',
                          'worst_db', 'gap_db', 'end_margin_db'):
                    row[k] = m.get(k)
                result.append(row)
    return result


def run_many(jobs, workers=4):
    """jobs: iterable of (path, tags)."""
    with ThreadPoolExecutor(workers) as pool:
        out = []
        for r in pool.map(lambda j: rows(j[0], **j[1]), jobs):
            out.extend(r)
        return out


# --- Policies: each returns None (trusted) or the reason it refuses. ---------------
def interval(row):
    return next((top, bottom) for name, top, bottom, _ in METRICS if name == row['metric'])


def base(row):
    """What every policy shares: reliability, and that a falling line was fitted."""
    return RELIABILITY(row)


def need(row):
    return next(n for name, _, _, n in METRICS if name == row['metric'])


def reliability_gates(row, margin=10.0):
    """ISO's range gates where the floor is found or absent; the end margin where it is indeterminate."""
    if row['issue'] not in ('none', 'band'):
        return row['issue']
    if row['floor'] == 'indeterminate':
        if row['end_margin_db'] is not None and not row['end_margin_db'] >= margin:
            return 'floor'
    elif row['range_db'] < need(row):
        return 'range'
    return 'band' if row['issue'] == 'band' else None


def reliability_margin(row, margin=10.0, gates=False):
    """The end margin for every response, with or without the range gates."""
    if row['issue'] not in ('none', 'band'):
        return row['issue']
    if gates and row['floor'] != 'indeterminate' and row['range_db'] < need(row):
        return 'range'
    if row['end_margin_db'] is not None and not row['end_margin_db'] >= margin:
        return 'end'
    return 'band' if row['issue'] == 'band' else None


RELIABILITY = reliability_gates


def policy_none(row):
    return base(row)


def policy_a(row, span=0.9, r=0.99):
    top, bottom = interval(row)
    if (b := base(row)):
        return b
    if row['first_db'] - row['last_db'] < span * (top - bottom):
        return 'coverage'
    if row['correlation'] > -r:
        return 'linearity'
    return None


def policy_b(row, tol=0.10):
    top, bottom = interval(row)
    if (b := base(row)):
        return b
    width = top - bottom
    if max(abs(row['start_db'] - top), abs(row['end_db'] - bottom)) > tol * width:
        return 'coverage'
    if row['worst_db'] > tol * width:
        return 'linearity'
    return None


def policy_g(row, gap=0.10, tol=0.10):
    """Largest unsampled step in level, then worst distance from the line."""
    top, bottom = interval(row)
    if (b := base(row)):
        return b
    width = top - bottom
    if row['gap_db'] > gap * width:
        return 'coverage'
    if row['worst_db'] > tol * width:
        return 'linearity'
    return None


def policy_iso(row, span=0.9, xi=10):
    """Span, then ISO 3382-2 Annex B's non-linearity 1000 (1 - r^2) at most xi per mille."""
    top, bottom = interval(row)
    if (b := base(row)):
        return b
    if row['first_db'] - row['last_db'] < span * (top - bottom):
        return 'coverage'
    if 1000 * (1 - row['correlation'] ** 2) > xi:
        return 'linearity'
    return None


POLICIES = {
    'none': policy_none,
    'A': policy_a,
    'B5': lambda r: policy_b(r, 0.05),
    'B10': lambda r: policy_b(r, 0.10),
    'B15': lambda r: policy_b(r, 0.15),
    'G10': lambda r: policy_g(r, 0.10, 0.10),
    'ISO': policy_iso,
}


def policy_x(row, gap=0.10, xi=10.0):
    """Coverage: no step in level larger than `gap` of the range without a sample.
    Linearity: ISO 3382-2 Annex B's 1000 (1 - r^2) at most `xi` per mille."""
    top, bottom = interval(row)
    if (b := base(row)):
        return b
    if row['gap_db'] > gap * (top - bottom):
        return 'coverage'
    if 1000 * (1 - row['correlation'] ** 2) > xi:
        return 'linearity'
    return None
