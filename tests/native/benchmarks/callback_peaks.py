#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run PERF-68's paired benchmark, keeping model weights separate from measured times."""

import argparse
import csv
import math
import os
import platform
import subprocess
from pathlib import Path
from statistics import median

KEY = ('backend', 'taps', 'inputs', 'outputs', 'paths', 'latency')
METRICS = ('peak', 'mean', 'p99', 'p999')
FIELDS = (*KEY, *(f'{metric}_{suffix}' for metric in METRICS for suffix in ('before', 'after', 'change')))


def read_rows(lines, backend):
    reader = csv.DictReader(lines)
    if tuple(reader.fieldnames or ()) != FIELDS:
        raise ValueError('Unexpected callback benchmark columns')
    rows = {}
    for row in reader:
        key = tuple(row[field] for field in KEY)
        if None in row or None in row.values() or row['backend'].upper() != backend or key in rows:
            raise ValueError(f'Invalid or duplicate workload {key}')
        if not all(math.isfinite(float(row[field])) for field in FIELDS[len(KEY) :]):
            raise ValueError(f'Non-finite measurement for {key}')
        rows[key] = row
    if len(rows) != 12:
        raise ValueError(f'Expected 12 workloads, got {len(rows)}')
    return rows


def processor():
    if platform.system() == 'Darwin':
        return subprocess.check_output(['sysctl', '-n', 'machdep.cpu.brand_string'], text=True).strip()
    if platform.system() == 'Windows':
        import winreg

        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r'HARDWARE\DESCRIPTION\System\CentralProcessor\0') as key:
            return winreg.QueryValueEx(key, 'ProcessorNameString')[0].strip()
    for line in Path('/proc/cpuinfo').read_text(encoding='utf-8').splitlines():
        if line.startswith('model name'):
            return line.partition(':')[2].strip()
    return platform.machine()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('benchmark', type=Path)
    parser.add_argument('backend', choices=['ACCELERATE', 'PFFFT', 'FFTW'])
    parser.add_argument('--rounds', type=int, default=4)
    parser.add_argument('--cycles', type=int, default=384)
    args = parser.parse_args()
    if args.rounds < 1 or args.cycles < 2 or args.cycles % 2:
        parser.error('Use at least one round and an even number of cycles >= 2')
    out = Path('results')
    out.mkdir(exist_ok=True)
    exe = args.benchmark.resolve()
    model = subprocess.check_output([exe, '--model'], text=True)
    (out / 'model.csv').write_text(model, encoding='utf-8')
    cases = read_rows(model.splitlines(), args.backend)
    trials = []
    with (out / 'trials.csv').open('w', encoding='utf-8', newline='') as stream:
        writer = csv.DictWriter(stream, ('trial', *FIELDS), lineterminator='\n')
        writer.writeheader()
        for trial in range(1, args.rounds + 1):
            data = subprocess.check_output([exe, '--cycles', str(args.cycles)], text=True)
            rows = read_rows(data.splitlines(), args.backend)
            if rows.keys() != cases.keys():
                raise ValueError(f'Trial {trial} has different workloads from the model')
            writer.writerows({'trial': trial, **row} for row in rows.values())
            trials.append(rows)

    arch = os.getenv('ARCH', platform.machine())
    print(f'### PERF-68 on {processor()} ({platform.system()}, {arch}, {args.backend})')
    print(f'\nCommit {os.getenv("GITHUB_SHA", "local")}. Bit-identical output in the model run.')
    print(f'\nMedian paired change (%) over {args.rounds} trials of {args.cycles} cycles, 64 frames at 48 kHz.')
    print('Negative means faster. Peak is the busiest recurring callback.\n')
    print('| Taps | In | Out | Paths | Latency | Peak | Mean | p99 | p99.9 |')
    print('| ---: ' * 9 + '|')
    for key in cases:
        changes = [median(float(t[key][f'{metric}_change']) for t in trials) for metric in METRICS]
        print('| ' + ' | '.join([*key[1:], *(f'{x:+.2f}' for x in changes)]) + ' |')


if __name__ == '__main__':
    main()
