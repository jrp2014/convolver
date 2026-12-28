<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# The supported workloads at 1.5.12, 28 December 2026

EDGE-5: what the user guide
[what one plug-in can handle](../../use/supported-workloads.md) states.
Twelve filters at 48 and 96 kHz were measured on GitHub's three runners and
jrp's M5 Max. Every one that a project can save stayed within the project's
limit for a supported workload, except a full 7.1 matrix at 96 kHz, which was
over it on all three runners and within it on the M5 Max. On the M5 Max every
filter measured both times costs less than in November: 19 to 23% less for
room correction, crossovers and matrices, and 31 to 45% less for reverbs.

## Method

[`workloads.py`](../../../tests/native/benchmarks/workloads.py), three rounds,
as for the [supported workloads of November](2026-10-24-fft-and-engine-measurements.md#supported-workloads):
noise filters of 65,536 taps (1.4 s at 48 kHz) for room correction and
crossovers and of 10, 30 and 60 s for reverbs, played through
`HostProcessor` in 64- and 512-frame callbacks at Latency 0 and 256, one
process for each run. A 96 kHz workload is the same filter with twice the
taps. The new `state` scenario encodes what a project saves for each filter
with the default settings.

| Machine (`run` in the raw data) | CPU | System | Compiler | FFT, kernels |
| --- | --- | --- | --- | --- |
| Linux runner (`linux-runner`) | AMD EPYC 7763, 4 vCPUs | Ubuntu 26.04 image 20261214.36.1 | GCC 15.2.0 | PFFFT, AVX2+FMA |
| Windows runner (`windows-runner`) | AMD EPYC 7763, 4 vCPUs | Windows Server 2025 image 20261213.340.1 | MSVC 19.52 | PFFFT, AVX2+FMA |
| macOS runner (`macos-runner`) | Apple M1 (Virtual), 3 vCPUs | macOS 26.7.3, image 20261215.0569.1 | AppleClang 21.0.0 | Accelerate, baseline |
| jrp's Mac (`m5-max`) | Apple M5 Max, 18 cores | macOS 27.3.1 | Not recorded | Accelerate, baseline |

The runners measured `c3cb858` (1.5.12) in the
[Workload measurements](../../../.github/workflows/workloads.yml) run
52304877869. jrp ran the same script on a build of the branch the same
afternoon; the engine's source is the same in every commit of the branch.
The runners are shared machines, so their figures are indicative.
[Raw data](../../benchmarks/2026-12-28-workloads-1.5.12.csv): every run, in
the columns of November's with the size of the saved state added.

## Processing time

Mean processing time as a percentage of one core, Latency 0, 64-frame
callbacks, the median of three rounds:

| Workload | Linux | Windows | macOS | M5 Max |
| --- | ---: | ---: | ---: | ---: |
| stereo correction, 48 kHz | 0.42 | 0.60 | 0.42 | 0.28 |
| stereo correction, 96 kHz | 0.94 | 1.3 | 1.5 | 0.65 |
| 2-to-6 crossover, 48 kHz | 1.0 | 1.3 | 1.1 | 0.60 |
| 2-to-6 crossover, 96 kHz | 2.4 | 2.8 | 2.4 | 1.4 |
| 5.1 correction, 48 kHz | 1.2 | 1.7 | 1.2 | 0.76 |
| 5.1 correction, 96 kHz | 2.8 | 3.7 | 3.3 | 1.7 |
| 7.1 correction, 48 kHz | 1.6 | 2.3 | 2.2 | 1.0 |
| 7.1 correction, 96 kHz | 3.8 | 5.1 | 5.3 | 2.3 |
| 7.1 matrix, 48 kHz | 10.0 | 11.3 | 10.5 | 5.1 |
| 7.1 matrix, 96 kHz | 25.4 | 27.0 | 31.7 | 12.5 |
| stereo reverb 10 s, 48 kHz | 0.58 | 0.78 | 0.77 | 0.36 |
| stereo reverb 10 s, 96 kHz | 1.6 | 1.9 | 1.9 | 0.90 |
| stereo reverb 30 s, 48 kHz | 0.94 | 1.1 | 1.1 | 0.54 |
| stereo reverb 30 s, 96 kHz | 3.1 | 3.4 | 3.2 | 1.6 |
| stereo reverb 60 s, 48 kHz | 1.6 | 1.7 | 1.4 | 0.79 |
| stereo reverb 60 s, 96 kHz | 5.4 | 5.4 | 5.7 | 2.5 |
| true stereo reverb 10 s, 48 kHz | 1.1 | 1.3 | 0.97 | 0.59 |
| true stereo reverb 10 s, 96 kHz | 2.8 | 3.1 | 2.8 | 1.5 |
| true stereo reverb 30 s, 48 kHz | 1.8 | 1.8 | 1.8 | 0.92 |
| true stereo reverb 30 s, 96 kHz | 5.7 | 5.9 | 5.9 | 2.9 |
| true stereo reverb 60 s, 48 kHz | 2.8 | 2.9 | 3.5 | 1.4 |
| true stereo reverb 60 s, 96 kHz | 10.1 | 9.9 | 9.3 | 4.7 |
| 7.1 reverb 10 s, 48 kHz | 2.6 | 3.2 | 2.4 | 1.4 |
| 7.1 reverb 10 s, 96 kHz | 6.9 | 7.9 | 6.4 | 3.4 |

The 99th-percentile callback as a percentage of its period, the highest over
the four settings:

| Workload | Linux | Windows | macOS | M5 Max |
| --- | ---: | ---: | ---: | ---: |
| stereo correction, 48 kHz | 1 | 2 | 1 | 1 |
| stereo correction, 96 kHz | 3 | 4 | 9 | 1 |
| 2-to-6 crossover, 48 kHz | 2 | 2 | 3 | 1 |
| 2-to-6 crossover, 96 kHz | 4 | 6 | 9 | 2 |
| 5.1 correction, 48 kHz | 2 | 4 | 3 | 1 |
| 5.1 correction, 96 kHz | 5 | 7 | 10 | 3 |
| 7.1 correction, 48 kHz | 3 | 4 | 7 | 2 |
| 7.1 correction, 96 kHz | 6 | 9 | 15 | 4 |
| 7.1 matrix, 48 kHz | 14 | 18 | 27 | 8 |
| 7.1 matrix, 96 kHz | 34 | 41 | 80 | 19 |
| stereo reverb 10 s, 48 kHz | 4 | 6 | 4 | 2 |
| stereo reverb 10 s, 96 kHz | 8 | 9 | 8 | 3 |
| stereo reverb 30 s, 48 kHz | 4 | 5 | 4 | 2 |
| stereo reverb 30 s, 96 kHz | 9 | 10 | 10 | 4 |
| stereo reverb 60 s, 48 kHz | 4 | 7 | 4 | 2 |
| stereo reverb 60 s, 96 kHz | 10 | 14 | 16 | 4 |
| true stereo reverb 10 s, 48 kHz | 6 | 6 | 4 | 2 |
| true stereo reverb 10 s, 96 kHz | 11 | 12 | 10 | 4 |
| true stereo reverb 30 s, 48 kHz | 6 | 6 | 5 | 2 |
| true stereo reverb 30 s, 96 kHz | 11 | 14 | 17 | 5 |
| true stereo reverb 60 s, 48 kHz | 5 | 7 | 10 | 2 |
| true stereo reverb 60 s, 96 kHz | 15 | 17 | 44 | 6 |
| 7.1 reverb 10 s, 48 kHz | 7 | 9 | 6 | 3 |
| 7.1 reverb 10 s, 96 kHz | 14 | 17 | 20 | 6 |

The 99th percentile leaves out 1 callback in 100. The single longest callback
of any run, as a percentage of its period, and the runs that had one over its
period, over the 24 workloads, four settings and three rounds (288 runs):

| | Linux | Windows | macOS | M5 Max |
| --- | ---: | ---: | ---: | ---: |
| Callbacks timed | 10,480,768 | 8,616,960 | 9,135,232 | 17,824,192 |
| Longest callback, % of its period | 79 | 1,304 | 5,993 | 33 |
| Runs with a callback over its period | 0 | 8 | 102 | 0 |
| Runs with 1 callback in 1,000 over its period | 0 | 1 | 15 | 0 |

The medians hide these: the 60 s stereo reverb at 96 kHz, in 64-frame
callbacks at Latency 0 on the virtual Mac, had a longest callback of 4,753,
77 and 903% of its period in its three rounds, a median of 903%. The
64-tap baseline, which costs almost nothing, had callbacks of up to 304% on
the same machine and 40% on Windows, so other work on the shared machines is
the likely cause; nothing recorded here proves it. The figures are processing
budgets and do not promise uninterrupted playback.

## Preparation

Preparation in ms (startup, Latency 0, 512-frame callbacks):

| Workload | Linux | Windows | macOS | M5 Max |
| --- | ---: | ---: | ---: | ---: |
| stereo correction, 48 kHz | 2 | 1 | 2 | 1 |
| stereo correction, 96 kHz | 3 | 3 | 3 | 2 |
| 2-to-6 crossover, 48 kHz | 3 | 4 | 11 | 2 |
| 2-to-6 crossover, 96 kHz | 6 | 7 | 7 | 3 |
| 5.1 correction, 48 kHz | 4 | 4 | 4 | 2 |
| 5.1 correction, 96 kHz | 8 | 8 | 7 | 3 |
| 7.1 correction, 48 kHz | 6 | 5 | 9 | 2 |
| 7.1 correction, 96 kHz | 11 | 10 | 9 | 4 |
| 7.1 matrix, 48 kHz | 30 | 35 | 30 | 13 |
| 7.1 matrix, 96 kHz | 60 | 68 | 53 | 25 |
| stereo reverb 10 s, 48 kHz | 11 | 10 | 15 | 7 |
| stereo reverb 10 s, 96 kHz | 21 | 19 | 22 | 10 |
| stereo reverb 30 s, 48 kHz | 31 | 27 | 31 | 14 |
| stereo reverb 30 s, 96 kHz | 62 | 55 | 52 | 23 |
| stereo reverb 60 s, 48 kHz | 60 | 54 | 53 | 23 |
| stereo reverb 60 s, 96 kHz | 120 | 103 | 83 | 43 |
| true stereo reverb 10 s, 48 kHz | 18 | 18 | 20 | 10 |
| true stereo reverb 10 s, 96 kHz | 34 | 35 | 51 | 16 |
| true stereo reverb 30 s, 48 kHz | 50 | 51 | 48 | 22 |
| true stereo reverb 30 s, 96 kHz | 100 | 102 | 84 | 40 |
| true stereo reverb 60 s, 48 kHz | 99 | 101 | 87 | 40 |
| true stereo reverb 60 s, 96 kHz | 198 | 187 | 264 | 76 |
| 7.1 reverb 10 s, 48 kHz | 43 | 38 | 31 | 17 |
| 7.1 reverb 10 s, 96 kHz | 81 | 75 | 147 | 30 |

## Memory and saved state

Peak resident memory of the benchmark process on the Windows runner, less
6 MiB, the lowest of the runs with a filter of only 64 taps, in 512-frame callbacks at Latency 0: while
playing and while another filter of the same size replaces it, when two
filters and two engines are held. The saved state is the same on every
machine.

| Workload | Playing, MiB | Replacing, MiB | Saved state, bytes |
| --- | ---: | ---: | ---: |
| stereo correction, 48 kHz | 1 | 4 | 524,404 |
| stereo correction, 96 kHz | 4 | 9 | 1,048,692 |
| 2-to-6 crossover, 48 kHz | 4 | 11 | 1,573,092 |
| 2-to-6 crossover, 96 kHz | 10 | 22 | 3,145,956 |
| 5.1 correction, 48 kHz | 6 | 15 | 1,573,092 |
| 5.1 correction, 96 kHz | 14 | 30 | 3,145,956 |
| 7.1 correction, 48 kHz | 9 | 20 | 2,097,436 |
| 7.1 correction, 96 kHz | 19 | 40 | 4,194,588 |
| 7.1 matrix, 48 kHz | 51 | 105 | 16,779,068 |
| 7.1 matrix, 96 kHz | 103 | 209 | 33,556,284 |
| stereo reverb 10 s, 48 kHz | 18 | 38 | 3,840,116 |
| stereo reverb 10 s, 96 kHz | 37 | 75 | 7,680,116 |
| stereo reverb 30 s, 48 kHz | 55 | 111 | 11,520,116 |
| stereo reverb 30 s, 96 kHz | 110 | 221 | 23,040,116 |
| stereo reverb 60 s, 48 kHz | 110 | 221 | 23,040,116 |
| stereo reverb 60 s, 96 kHz | 219 | 441 | 46,080,116 |
| true stereo reverb 10 s, 48 kHz | 29 | 61 | 7,680,172 |
| true stereo reverb 10 s, 96 kHz | 59 | 119 | 15,360,172 |
| true stereo reverb 30 s, 48 kHz | 88 | 177 | 23,040,172 |
| true stereo reverb 30 s, 96 kHz | 175 | 353 | 46,080,172 |
| true stereo reverb 60 s, 48 kHz | 175 | 353 | 46,080,172 |
| true stereo reverb 60 s, 96 kHz | 351 | 705 | 92,160,172 (over the 64 MiB limit) |
| 7.1 reverb 10 s, 48 kHz | 77 | 155 | 15,360,284 |
| 7.1 reverb 10 s, 96 kHz | 149 | 301 | 30,720,284 |

The M5 Max's process peaked 3 to 8 MiB higher than the Windows runner's in
every one of these runs.

## What it shows

- **The limit** (mean at most 25% of a core and the 99th-percentile callback at
  most half its period, at every setting): apart from the matrix at 96 kHz,
  every filter that fits the saved state used at most 12% of a core and took
  at most 27% of the period, on every machine. Without the matrix at 48 kHz
  the highest are 8.0% and 20%.
- **The full 7.1 matrix at 96 kHz** used at most 25.4% of a core on Linux,
  27.5% on Windows and 31.7% on the virtual Mac, where its slowest callbacks
  took 80% of their period; on the M5 Max 12.6% and 19%. In November it fitted
  on the Linux and Windows runners, whose processors were newer (EPYC 9V74
  and 9V45) than these.
- **Latency 256 against 0**, on the two EPYC runners and the M5 Max: 17 to 33%
  less for room correction, crossovers and the matrix, 10 to 25% less for
  the 10 s reverbs, and at most 18% less for the 30 and 60 s ones. The
  virtual Mac's runs vary too much between rounds to say.
- **Against November on the M5 Max**
  ([FFT-6](2026-10-24-fft-and-engine-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon),
  Accelerate, the same benchmark at 0.22.17 and macOS 27.2.0): stereo
  correction 0.351 to 0.28% of a core, the 2-to-6 crossover 0.746 to 0.60%,
  the 7.1 matrix 6.435 to 5.1%, a 30 s stereo reverb 0.889 to 0.54%, a 60 s one
  1.427 to 0.79% and a 30 s true-stereo one 1.613 to 0.92%. The engine, the
  compiler and macOS all changed in between, so this shows what a user gets,
  not what one change gave.
- **Memory** is within 6 MiB of November's for every filter.
