#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify run_callback_peaks.sh output and report before and after medians."""

import argparse
import csv
import math
from collections import defaultdict
from itertools import product
from pathlib import Path
from statistics import median


def read_results(path, backends=('PFFFT', 'FFTW')):
    groups = defaultdict(dict)
    with path.open(encoding='utf-8', newline='') as stream:
        for row in csv.DictReader(stream):
            fixture = tuple(int(row[k]) for k in ('inputs', 'outputs', 'paths', 'taps', 'latency'))
            group = groups[row['backend'], fixture]
            key = row['revision'], int(row['trial'])
            if key in group:
                raise ValueError(f'Duplicate {key} for {fixture}')
            for metric in ('peak_position', 'p99', 'p999', 'ns_frame'):
                value = float(row[metric])
                if not math.isfinite(value) or value <= 0:
                    raise ValueError(f'Invalid {metric} for {fixture}')
                row[metric] = value
            group[key] = row

    fixtures = {fixture for backend, fixture in groups}
    if len(fixtures) != 11 or set(groups) != set(product(backends, fixtures)):
        raise ValueError(f'Expected 11 matching workloads for {backends}')
    for case, group in groups.items():
        if set(group) != set(product(('before', 'after'), range(5))):
            raise ValueError(f'Expected one model and four timed trials per revision for {case}')
        if group['before', 0]['hash'] != group['after', 0]['hash']:
            raise ValueError(f'Different output samples for {case}')
    return groups


def summary(group):
    # Trial zero measures scheduled work units, never mix it into the timings.
    change = group['after', 0]['peak_position'] / group['before', 0]['peak_position'] - 1
    cells = [f'{change:+.1%}']
    for metric, scale in (('peak_position', 1000), ('p99', 1000), ('ns_frame', 1)):
        values = [median(group[rev, i][metric] for i in range(1, 5)) / scale for rev in ('before', 'after')]
        cells.append(' → '.join(f'{v:.1f}' for v in values))
    return ' | '.join(cells)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('csv', type=Path)
    parser.add_argument('--pffft', action='store_true', help='check a PFFFT-only comparison')
    args = parser.parse_args()
    results = read_results(args.csv, ('PFFFT',)) if args.pffft else read_results(args.csv)
    print(
        '| FFT | Routing and length | Latency (frames) | Modeled peak change | '
        'Busiest position (µs) | p99 (µs) | CPU (ns/frame) |'
    )
    print('| --- | --- | ---: | ---: | ---: | ---: | ---: |')
    for (fft, (inputs, outputs, paths, taps, latency)), rows in results.items():
        if taps >= 480000:
            routing = 'True stereo' if paths == 4 else 'Stereo'
            length = f'{taps // 48000} s'
        else:
            routing = f'{inputs}×{outputs}, {paths} paths'
            length = f'{taps:,} taps'
        print(f'| {fft} | {routing}, {length} | {latency} | {summary(rows)} |')
