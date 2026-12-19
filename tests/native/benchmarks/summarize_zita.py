#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check a complete run_zita.sh CSV and print trial medians in Markdown."""

import argparse
import csv
import math
from itertools import product
from pathlib import Path
from statistics import median

ENGINES = ('FFTW', 'PFFFT', 'Zita')
CASES = ('short', 'room', 'crossover', 'matrix', 'reverb10', 'reverb30', 'reverb60', 'true30')
BLOCKS = (64, 256)
TRIALS = (1, 2, 3)


def read_results(path):
    rows = {}
    fixtures = {}
    with path.open(encoding='utf-8', newline='') as stream:
        for row in csv.DictReader(stream):
            case, block = row['case'], int(row['block'])
            key = (case, block, row['engine'], int(row['trial']))
            if key in rows:
                raise ValueError(f'Duplicate result for {key}')
            fixture = tuple(int(row[k]) for k in ('inputs', 'outputs', 'paths', 'taps'))
            if fixture != fixtures.setdefault(case, fixture):
                raise ValueError(f'Inconsistent fixture for {key}')
            data = {k: float(v) for k, v in row.items() if k not in ('case', 'engine')}
            if not all(math.isfinite(v) and v >= 0 for v in data.values()):
                raise ValueError(f'Invalid measurement for {key}')
            if data['relative_error'] > 1e-5 or data['callbacks'] * block != 49152:
                raise ValueError(f'Failed accuracy or duration check for {key}')
            if not data['p50_us'] <= data['p99_us'] <= data['max_us'] or not data['offline_x']:
                raise ValueError(f'Invalid timings for {key}')
            rows[key] = data
    expected = set(product(CASES, BLOCKS, ENGINES, TRIALS))
    if set(rows) != expected:
        raise ValueError(
            f'Expected three complete trials. Missing {len(expected - rows.keys())} rows, '
            f'unexpected {len(rows.keys() - expected)}.'
        )
    return rows


def summarize(rows):
    print('| Filter | Frames | Offline CPU (% of one core) | Offline speed (× real time) | Paced p99 (µs) |')
    print('| --- | ---: | ---: | ---: | ---: |')
    for case, block in product(CASES, BLOCKS):
        cells = []
        for metric in ('offline_cpu_pct', 'offline_x', 'p99_us'):
            values = [median(rows[case, block, engine, t][metric] for t in TRIALS) for engine in ENGINES]
            cells.append(' / '.join(f'{v:.2f}' if metric == 'offline_cpu_pct' else f'{v:.1f}' for v in values))
        print(f'| {case} | {block} | {" | ".join(cells)} |')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('csv', type=Path)
    print('Each cell gives Convolver FFTW / Convolver PFFFT / Zita.\n')
    summarize(read_results(parser.parse_args().csv))
