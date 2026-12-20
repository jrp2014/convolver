<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-2 response analysis cost, 20 December 2026

What `convolver --inspect --response` costs on PERF-3's
[supported workloads](../../../develop/fft-measurements.md#supported-workloads),
and a check that plain `--inspect` is no slower than before. The design
asked for both ([computing the analysis](../../../project/plans/2026-12-12-filter-banks-outputs-and-display.md#computing-the-analysis)).

**Result.** Plain `--inspect` took the same time and memory with and
without EDGE-2 on every workload: the medians differ by at most a few
milliseconds either way, which is the machine's noise, and the peak memory
is identical. With `--response` the analysis took from 0.07 s (stereo
room correction at 48 kHz) to 7.2 s (a 60 s true-stereo reverb at 96 kHz)
and at most 235 MiB, against 94 MiB for plain inspection of the same filter.

## Setup

- **Builds.** Release builds, Clang 23.1.8, FFTW backend (plain inspection
  plans no FFT, and the analysis uses its own double-precision transform
  whatever the backend): `main` at `ef6ce9d` (1.4.33) and PR #735's
  branch, whose later commits changed only the summaries' wording.
- **Machine.** A Claude Code cloud container: Linux x86-64, 4 vCPUs of an
  Intel Xeon at 2.30 GHz, Ubuntu 24.04. A shared machine: the figures show
  the size of each cost, not what a quiet desktop gives.
- **Workloads.** [`generate.py`](generate.py) writes PERF-3's twelve
  workloads at 48 and 96 kHz as `.cfg` files and 32-bit float WAV files:
  exponentially decaying noise (RT60 half the filter's length) over a noise
  floor 100 dB down; 65,536 taps at 48 kHz for the corrections and
  crossovers, twice that at 96 kHz; 10, 30 and 60 s for the reverbs. The
  true-stereo and matrix workloads name one file for each input.
- **Method.** [`measure.py`](measure.py) runs each build's
  `--inspect FILTER --json` four times, alternating the order, then the
  branch's `--inspect FILTER --response --json` twice, each in its own
  process, and records the median wall time and the largest peak resident
  memory ([`results.csv`](results.csv)).

## Results

Times in milliseconds for plain inspection, seconds for `--response`;
memory in MiB.

| Workload | Pairs | Plain, `main` | Plain, branch | Plain memory, `main` / branch | `--response` | `--response` memory |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| stereo correction, 48 kHz | 2 | 4 | 4 | 14 / 14 | 0.07 | 14 |
| stereo correction, 96 kHz | 2 | 5 | 4 | 14 / 14 | 0.15 | 21 |
| 2-to-6 crossover, 48 kHz | 6 | 4 | 5 | 14 / 14 | 0.21 | 15 |
| 2-to-6 crossover, 96 kHz | 6 | 7 | 5 | 14 / 14 | 0.39 | 25 |
| 5.1 correction, 48 kHz | 6 | 4 | 4 | 14 / 14 | 0.20 | 15 |
| 5.1 correction, 96 kHz | 6 | 8 | 6 | 14 / 14 | 0.40 | 24 |
| 7.1 correction, 48 kHz | 8 | 5 | 5 | 14 / 14 | 0.25 | 16 |
| 7.1 correction, 96 kHz | 8 | 7 | 7 | 14 / 14 | 0.55 | 26 |
| 7.1 matrix, 48 kHz | 64 | 19 | 19 | 23 / 23 | 2.66 | 32 |
| 7.1 matrix, 96 kHz | 64 | 41 | 40 | 39 / 39 | 4.46 | 56 |
| stereo reverb 10 s, 48 kHz | 2 | 7 | 7 | 14 / 14 | 0.34 | 25 |
| stereo reverb 10 s, 96 kHz | 2 | 11 | 12 | 14 / 14 | 0.72 | 36 |
| stereo reverb 30 s, 48 kHz | 2 | 16 | 14 | 17 / 18 | 0.61 | 53 |
| stereo reverb 30 s, 96 kHz | 2 | 32 | 26 | 28 / 28 | 1.53 | 105 |
| stereo reverb 60 s, 48 kHz | 2 | 25 | 26 | 28 / 28 | 1.60 | 111 |
| stereo reverb 60 s, 96 kHz | 2 | 59 | 59 | 50 / 50 | 3.79 | 191 |
| true stereo reverb 10 s, 48 kHz | 4 | 14 | 12 | 14 / 14 | 0.76 | 29 |
| true stereo reverb 10 s, 96 kHz | 4 | 26 | 21 | 21 / 21 | 1.59 | 58 |
| true stereo reverb 30 s, 48 kHz | 4 | 26 | 26 | 28 / 28 | 1.28 | 75 |
| true stereo reverb 30 s, 96 kHz | 4 | 60 | 55 | 50 / 50 | 3.10 | 149 |
| true stereo reverb 60 s, 48 kHz | 4 | 42 | 43 | 50 / 50 | 3.45 | 133 |
| true stereo reverb 60 s, 96 kHz | 4 | 104 | 104 | 94 / 94 | 7.20 | 235 |
| 7.1 reverb 10 s, 48 kHz | 8 | 25 | 25 | 21 / 21 | 1.53 | 36 |
| 7.1 reverb 10 s, 96 kHz | 8 | 41 | 38 | 36 / 36 | 3.00 | 73 |

What the time goes on, from the design's arithmetic and changes measured
during the work (not profiled): each pair's octave-band filtering and decay
curves, which read every sample eight times; the transform of the whole
pair (2^23 points for 60 s at 96 kHz); and, below 25 Hz for a 65,536-tap
filter at 48 kHz, the cells evaluated directly at four frequencies, which
dominate the 64-pair matrix. Writing those sums in real arithmetic (a
`std::complex` product checks for infinities on every multiply) halved the
matrix's time, and taking the decay curve's levels only where they are
used cut the 60 s true-stereo reverb from 8.9 to 6.4 s on a single run.
