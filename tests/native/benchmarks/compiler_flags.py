#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build Convolver with several compiler flag sets and time them.

Each variant is a separate Release build, with CMAKE_CXX_FLAGS_RELEASE and
CMAKE_C_FLAGS_RELEASE replaced by the variant's flags. Rounds alternate the
variants in a shuffled order per case, and every measurement is kept in the CSV.

By default it times convolver_benchmark over the room-correction cases
(10-18). Example, from the repository root (about 30 minutes for the default
variants and five rounds):

  python3 tests/native/benchmarks/compiler_flags.py --compiler clang++ --backend OOURA \\
      --work /tmp/flags --output flags.csv

--callback instead compares the portable Release settings as the plug-ins
use them (PERF-65): convolver_callback_benchmark driving HostProcessor, as
workloads.py does, over stereo room correction, the 2-to-6 crossover and the
30 s stereo reverb at 48 kHz, Latency 0 and 64-frame callbacks, giving the
median mean time and the median 99th-percentile callback of each variant;
and each variant's convolver_engine_tests, the double-precision oracle, with
its worst error relative to the output peak. The run fails if a variant's
oracle tests fail. Its default variants are the compiler's portable Release
settings: -O2, -O3 (the shipped one) and -O3 with link-time optimisation, or
with MSVC (the default on Windows) /O2 /Ob2 (the shipped one), /Ob3 and
link-time code generation. It needs libsndfile, as the callback benchmark
reads filters; pass a toolchain with --cmake-arg where CMake cannot find it:

  python3 tests/native/benchmarks/compiler_flags.py --callback --backend PFFFT \\
      --work /tmp/flags --output callback-flags.csv > callback-flags.md

Pin the benchmark to one core where the system allows it (--cpu 2 uses taskset
on Linux). Nothing else should run meanwhile. Add a variant with
--variant 'NAME=FLAGS', followed by |lto for link-time optimisation,
|baseline to build without the AVX2 kernels and |source=DIR to build another
source tree (an earlier commit from `git archive`, say), for example
--variant 'O3-baseline=-O3 -DNDEBUG|baseline'.
"""

import argparse
import csv
import io
import os
import random
import re
import shutil
import statistics
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import workloads

DEFAULT_VARIANTS = [
    'O2=-O2 -DNDEBUG',
    'O3=-O3 -DNDEBUG',
    'O3-lto=-O3 -DNDEBUG|lto',
    'O3-v3=-O3 -march=x86-64-v3 -DNDEBUG',
    'O3-v3-nofma=-O3 -march=x86-64-v3 -ffp-contract=off -DNDEBUG',
]
# --callback: the settings a release may use (no processor target), the
# shipped one first after -O2 for GCC and Clang, and first for MSVC (CMake's
# Release default; LTCG is link-time code generation).
PORTABLE_VARIANTS = ['O2=-O2 -DNDEBUG', 'O3=-O3 -DNDEBUG', 'O3-lto=-O3 -DNDEBUG|lto']
MSVC_VARIANTS = ['O2=/O2 /Ob2 /DNDEBUG', 'O2-Ob3=/O2 /Ob3 /DNDEBUG', 'O2-ltcg=/O2 /Ob2 /DNDEBUG|lto']
CALLBACK_WORKLOADS = ('stereo correction', '2-to-6 crossover', 'stereo reverb 30 s')
CALLBACK_SETTING = (48000, 0, 64)  # rate, Latency, callback frames
ORACLE = re.compile(r'^\s*overall: (.+?)\s+(\S+) of peak', re.MULTILINE)


def parse_variant(spec, source, *, no_avx2=False):
    name, _, rest = spec.partition('=')
    flags, *extras = rest.split('|')
    for extra in [e for e in extras if e.startswith('source=')]:
        source = Path(extra.partition('=')[2]).resolve()
        extras.remove(extra)
    unknown = set(extras) - {'lto', 'baseline'}
    if unknown:
        raise ValueError(f'unknown variant option {min(unknown)} in {spec}')
    return {
        'name': name,
        'flags': flags,
        'source': source,
        'lto': 'lto' in extras,
        'avx2': not (no_avx2 or 'baseline' in extras),
    }


def find_binary(build, name):
    found = [p for p in build.rglob(name + '*') if p.is_file() and p.suffix in ('', '.exe')]
    if not found:
        raise SystemExit(f'{name} was not built in {build}')
    return found[0]


def build_variant(variant, build, args, targets):
    """Configure and build one variant; return its binaries by target name."""
    configure = [
        'cmake',
        '-S',
        str(variant['source']),
        '-B',
        str(build),
        '-DCMAKE_BUILD_TYPE=Release',
        '-DCMAKE_CXX_FLAGS_RELEASE=' + variant['flags'],
        # PFFFT's FFT is C (FFT-2): the variant applies to it too.
        '-DCMAKE_C_FLAGS_RELEASE=' + variant['flags'],
        '-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=' + ('ON' if variant['lto'] else 'OFF'),
        '-DCONVOLVER_FFT_BACKEND=' + args.backend,
        '-DCONVOLVER_BUILD_BENCHMARKS=ON',
        '-DCONVOLVER_LEGACY_TESTS=OFF',
        '-DCONVOLVER_DOCUMENTATION_TESTS=OFF',
        '-DCONVOLVER_AVX2_KERNELS=' + ('ON' if variant['avx2'] else 'OFF'),
    ]
    if args.compiler:
        configure.append('-DCMAKE_CXX_COMPILER=' + args.compiler)
    if args.callback:
        # The callback benchmark reads filters (libsndfile); the oracle is a test.
        configure += ['-DCONVOLVER_BUILD_IO=ON', '-DCONVOLVER_BUILD_TESTS=ON']
    else:
        configure += ['-DCONVOLVER_BUILD_IO=OFF', '-DCONVOLVER_BUILD_CLI=OFF', '-DBUILD_TESTING=OFF']
    configure += args.cmake_arg or []
    subprocess.run(configure, check=True, stdout=subprocess.DEVNULL)
    jobs = str(os.cpu_count() or 2)  # A bare --parallel is unbounded with Makefiles (CI-135).
    command = ['cmake', '--build', str(build), '--config', 'Release', '--parallel', jobs, '--target', *targets]
    subprocess.run(command, check=True, stdout=subprocess.DEVNULL)
    return {target: find_binary(build, target) for target in targets}


def compiler(build):
    """The compiler's identity and version, as CMake found it."""
    for path in build.glob('CMakeFiles/*/CMakeCXXCompiler.cmake'):
        text = path.read_text(encoding='utf-8')
        found = dict(re.findall(r'set\(CMAKE_CXX_COMPILER_(ID|VERSION) "([^"]*)"\)', text))
        if found:
            return f'{found.get("ID", "?")} {found.get("VERSION", "?")}'
    return 'unknown compiler'


def oracle(binary):
    """Run one variant's engine tests: (passed, worst relative error, its case)."""
    result = subprocess.run([str(binary)], check=False, capture_output=True, text=True)
    found = ORACLE.search(result.stdout)
    worst = (float(found.group(2)), found.group(1)) if found else (float('nan'), 'not reported')
    if result.returncode != 0:
        sys.stderr.write(f'{binary} failed ({result.returncode}):\n{result.stdout[-4000:]}{result.stderr[-4000:]}\n')
    return result.returncode == 0, *worst


def callback_cases(names):
    rate = CALLBACK_SETTING[0]
    chosen = [c for c in workloads.cases() if c['workload'] in names and c['rate'] == rate]
    missing = set(names) - {c['workload'] for c in chosen}
    if missing:
        raise SystemExit(f'unknown workload: {", ".join(sorted(missing))}')
    return chosen


def callback_summary(rows, oracles, names, base, label):
    """The Markdown summary of a --callback run."""
    rate, latency, frames = CALLBACK_SETTING
    rounds = max(int(r['round']) for r in rows)
    out = [f'# Compiler flags: {label}', '', f'Machine: {rows[0]["machine"]}', '']
    out.append(f'Backend: {rows[0]["backend"]}; kernels: {rows[0]["kernels"]}; rounds: {rounds}')
    out.append('')
    out.append('| Variant | Compiler | Flags |')
    out.append('| --- | --- | --- |')
    for name, (flags, compiler_name) in names.items():
        out.append(f'| {name} | {compiler_name} | `{flags}` |')
    out.append('')
    out.append(
        f'Median over rounds at {rate // 1000} kHz, Latency {latency}, {frames}-frame callbacks; '
        f'lower is better. Mean: processing time in ns a frame, and in brackets the speed against '
        f'{base} (above 1 is faster). p99: the 99th-percentile callback in µs.'
    )
    out.append('')
    out.append('| Workload | ' + ' | '.join(f'{n} mean | {n} p99' for n in names) + ' |')
    out.append('| --- |' + ' ---: | ---: |' * len(names))
    for workload in dict.fromkeys(r['workload'] for r in rows):
        mine = [r for r in rows if r['workload'] == workload]
        mean = {n: workloads.median([r for r in mine if r['variant'] == n], 'ns_per_frame') for n in names}
        p99 = {n: workloads.median([r for r in mine if r['variant'] == n], 'p99_us') for n in names}
        cells = [f'{mean[n]:.1f} ({mean[base] / mean[n]:.3f}×) | {p99[n]:.1f}' for n in names]
        out.append(f'| {workload} | ' + ' | '.join(cells) + ' |')
    out.append('')
    out.append(
        'Double-precision oracle (convolver_engine_tests): the worst error relative to the '
        'output peak, and the group and kernel set it came from.'
    )
    out.append('')
    out.append('| Variant | Oracle tests | Worst error | Case |')
    out.append('| --- | --- | ---: | --- |')
    for name, (passed, worst, case) in oracles.items():
        out.append(f'| {name} | {"pass" if passed else "FAIL"} | {worst:.3g} | {case} |')
    return '\n'.join(out) + '\n'


def measure_callback(binaries, args, order, pin):
    _, latency, frames = CALLBACK_SETTING
    host = workloads.machine()
    rows = []
    for repeat in range(args.rounds):
        for case in callback_cases(args.workloads.split(',')):
            names = list(binaries)
            order.shuffle(names)
            for name in names:
                command = workloads.command(
                    binaries[name]['convolver_callback_benchmark'], case, 'warm', latency, frames, args.seconds
                )
                result, peak = workloads.run([*pin, *command])
                row = {'variant': name, 'round': repeat + 1, **case, 'latency': latency, **result}
                row.update(callback=frames, peak_rss_bytes=peak, machine=host)
                rows.append({k: str(v) for k, v in row.items()})
                print(
                    f'round {repeat + 1} {case["workload"]} {name}: {float(result["ns_per_frame"]):.1f} ns/frame, '
                    f'p99 {float(result["p99_us"]):.1f} µs',
                    file=sys.stderr,
                    flush=True,
                )
    return rows


def measure_engine(binaries, args, order, pin):
    rows = []
    cases = [int(c) for c in args.cases.split(',')]
    for repeat in range(args.rounds):
        for case in cases:
            names = list(binaries)
            order.shuffle(names)
            for name in names:
                result = subprocess.run(
                    [*pin, str(binaries[name]['convolver_benchmark']), str(case), str(args.seconds)],
                    capture_output=True,
                    text=True,
                    check=True,
                )
                row = next(csv.DictReader(io.StringIO(result.stdout)))
                row.update(variant=name, compiler=args.compiler or '', round=repeat + 1)
                rows.append(row)
    return rows


def engine_summary(rows, names, base):
    out = [f'Median ns/frame, and speedup over {base} (above 1 is faster)']
    out.append('| Case | ' + ' | '.join(names) + ' |')
    out.append('| --- |' + ' ---: |' * len(names))
    for case in dict.fromkeys(row['case'] for row in rows):
        median = {
            name: statistics.median(
                float(row['ns_per_frame']) for row in rows if row['case'] == case and row['variant'] == name
            )
            for name in names
        }
        cells = ' | '.join(f'{median[n]:.0f} ({median[base] / median[n]:.2f}×)' for n in names)
        out.append(f'| {case} | {cells} |')
    return '\n'.join(out) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--source', type=Path, default=Path(__file__).resolve().parents[3])
    parser.add_argument('--compiler', help="C++ compiler (default: CMake's choice)")
    parser.add_argument('--backend', default='OOURA', choices=['FFTW', 'OOURA', 'ACCELERATE', 'PFFFT'])
    parser.add_argument(
        '--variant', action='append', help='NAME=FLAGS[|lto][|baseline][|source=DIR]; replaces the defaults'
    )
    parser.add_argument('--msvc', action='store_true', help='default to MSVC variants (the default on Windows)')
    parser.add_argument('--no-avx2-kernels', action='store_true', help='configure with CONVOLVER_AVX2_KERNELS=OFF')
    parser.add_argument('--callback', action='store_true', help='callback workloads and the oracle (PERF-65)')
    parser.add_argument('--cases', default='10,11,12,13,14,15,16,17,18', help='convolver_benchmark cases')
    parser.add_argument(
        '--workloads', default=','.join(CALLBACK_WORKLOADS), help="--callback: workloads.py's workload names"
    )
    parser.add_argument('--rounds', type=int, default=5)
    parser.add_argument('--seconds', type=float, help='timed seconds a run (default 0.3; 1 with --callback)')
    parser.add_argument('--cpu', help='CPU to pin the benchmark to with taskset (Linux)')
    parser.add_argument('--cmake-arg', action='append', help='another CMake configure argument, repeatable')
    parser.add_argument('--label', default='this machine', help='--callback: the summary title')
    parser.add_argument('--work', type=Path, required=True, help='folder for the build directories')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.seconds is None:
        args.seconds = 1.0 if args.callback else 0.3
    if args.rounds < 3 or args.seconds <= 0:
        parser.error('use at least three rounds and a positive duration')
    if args.variant:
        specs = args.variant
    elif args.msvc or os.name == 'nt':
        specs = MSVC_VARIANTS
    else:
        specs = PORTABLE_VARIANTS if args.callback else DEFAULT_VARIANTS
    try:
        variants = [parse_variant(spec, args.source, no_avx2=args.no_avx2_kernels) for spec in specs]
    except ValueError as error:
        parser.error(str(error))
    targets = ['convolver_callback_benchmark', 'convolver_engine_tests'] if args.callback else ['convolver_benchmark']

    binaries, names, oracles = {}, {}, {}
    for variant in variants:
        build = args.work / variant['name']
        binaries[variant['name']] = build_variant(variant, build, args, targets)
        names[variant['name']] = (variant['flags'] + (' + LTO' if variant['lto'] else ''), compiler(build))
        if args.callback:
            oracles[variant['name']] = oracle(binaries[variant['name']]['convolver_engine_tests'])

    pin = ['taskset', '-c', args.cpu] if args.cpu and shutil.which('taskset') else []
    order = random.Random(1)
    measure = measure_callback if args.callback else measure_engine
    rows = measure(binaries, args, order, pin)
    with args.output.open('w', newline='', encoding='utf-8') as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)

    base = 'O3' if 'O3' in binaries else next(iter(binaries))
    if args.callback:
        sys.stdout.write(callback_summary(rows, oracles, names, base, args.label))
        failed = [name for name, (passed, _, _) in oracles.items() if not passed]
        if failed:
            print(f'Oracle tests failed with: {", ".join(failed)}', file=sys.stderr)
            return 1
    else:
        sys.stdout.write(engine_summary(rows, binaries, base))
    return 0


if __name__ == '__main__':
    sys.exit(main())
