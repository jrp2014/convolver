<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# FFT and engine measurements

[Documentation index](../README.md) · [FFT guide](fft-backends.md)

**In short:**

- FFT libraries, the headlines (details in the
  [FFT guide](fft-backends.md)):
  - On Linux x86-64 (28 November 2026), PFFFT cost 19–38% less CPU per
    plug-in instance than Ooura and as much as FFTW or a little less, with
    shorter worst callbacks, and prepared a 30 s filter in about 40% less
    time than Ooura and 30% less than FFTW; it became the Linux and Windows
    plug-ins' FFT ([on Linux](#pffft-ooura-and-fftw-on-linux)).
  - Keeping PFFFT's own bin order (FFT-10, 15 December 2026) made a
    transform pair 2–9% faster on Linux x86-64 with the same output bits;
    the whole engine's difference was within the cloud machine's noise
    ([PFFFT bin order](#pffft-bin-order)).
  - On jrp's M5 Max (FFT-6, 29 November 2026), PFFFT cost 10–28% less CPU
    than Accelerate on every real-time workload and prepared every filter
    faster, with the same oracle accuracy; Accelerate was about 9% faster
    only for the noise estimate of 10 to 30 s reverbs. jrp kept Accelerate
    as the Mac default
    ([on Apple silicon](#pffft-accelerate-and-ooura-on-apple-silicon)).
  - On the same Mac with the 0.13.0 engine's candidate (8 November 2026), FFTW built with NEON took
    10–28% less processing time than Accelerate, and saved wisdom a further
    3.7% (median); for one stereo 30 s instance that is 0.75% against 0.90%
    of a core ([backend and wisdom](#backend-and-wisdom-comparison)).
- The direct sum of a filter's first taps (PERF-81 for the AVX2 kernels,
  PERF-82 for the others, 17 December 2026) takes less time for a full
  64-frame chunk, with the same output bits: 29–47% less with the AVX2
  kernels on Linux x86-64 (GCC and Clang), 67–68% less on hosted Apple
  silicon, 17–52% less on other ARM64 machines with GCC and Clang, and
  30–50% less with the SSE2 kernels with GCC and Clang. With MSVC it
  changed by −12% to +8%. At Latency 0 the median 64-frame callback fell
  3.6–7.7% on Linux x86-64
  ([the direct sum](#the-direct-sum-of-full-chunks)).
- These are dated records, each with its machine, build, workload and raw
  data; they explain the choices in the [FFT guide](fft-backends.md), which
  states the conclusions.
- In the archived uniform-engine measurements of October 2026, long filters
  spent most of their time in the per-partition multiply-accumulate
  ([October 2026](#october-2026-uniform-engine)). That finding does not establish
  the FFT share of the nonuniform engine (PERF-2).
- The supported workloads (PERF-3, 21 November 2026): every filter that
  fits the plug-ins' saved state, except a full 7.1 matrix at 96 kHz,
  played in real time with room to spare on four shared machines
  ([supported workloads](#supported-workloads)). Stereo room correction
  and the 2-to-6 crossover stay within the everyday budget of 3% of one
  core, checked before each preview
  ([the everyday budget](#the-everyday-budget)). Measured again at 0.22.17
  (29 November 2026), with PFFFT the full 7.1 matrix at 96 kHz is also
  within the ceiling on the Linux and Windows runners (though not on the
  AMD EPYC 7763 Windows runner of 1 December, at 28.6% of a core at
  Latency 0 in 64-frame callbacks:
  [on the x86-64 runners](#largest-block-on-the-x86-64-runners)), and room correction
  costs about half as much as on 21 November, on runners with other CPUs
  ([again at 0.22.17](#again-at-02217-with-pffft)).
- A mono filter on each channel (PERF-35, 7 December 2026): prepared
  once instead of once per channel, a 30 s filter on eight channels
  prepared in about half the time and held 43% less memory, with output
  the same bit for bit
  ([one filter shared](#one-filter-shared-by-several-paths)).
- A lone instance's busiest recurring callback (PERF-68, 17 December 2026):
  moving a transform one boundary early when the model predicts a lower
  peak reduced the median peak by 7.29% with Accelerate and 10.95% with
  PFFFT on the [M5 Max](#m5-max-scheduler-results). The Accelerate
  crossover peak rose by 167 ns. See the [Linux comparison](#avoiding-simultaneous-transforms)
  and the [hosted results](#native-windows-arm64-msvc-after-fft-11) for other machines.
- Mixing when nothing ramps (PERF-85, 21 December 2026): reading the
  shares as constants took 4–8% less time per frame with short filters,
  where the mix is much of the work, with the same output bits
  ([mixing in the steady state](#mixing-in-the-steady-state)).
- Many instances on one host thread (PERF-55, 7 December 2026): with each
  living instance's schedule started at its own point, the 99th-percentile
  callback of eight to 32 instances fell by 35–53% in 64-frame callbacks,
  and by 37% in 128-frame callbacks; a lone instance is unchanged, and
  instances playing together differ from the command line only by float
  rounding ([staggered instances](#staggered-instances)).
- Then and now (22 November 2026, jrp's M5 Max): with a 65,536-tap stereo
  filter in large blocks, the historical 4.3 and current engines both ran
  at about 1,540 times real time, against 40 times for 2.19 on a 2006
  Pentium 4; at a Latency of 256 frames the current engine was 4.5 times as
  fast with the same FFTW 3.3.11 build
  ([performance then and now](#performance-then-and-now); commands and raw
  timings in [reproduce](#reproducing-the-historical-stereo-comparison)).
- Extreme levels (FFT-5, 25 November 2026): the FFTW plan changed output
  only by float rounding, at every level; one tap above 2^127 (1.7e38)
  overflowed inside the convolution with every plan tried. The noise
  estimate no longer depends on either
  ([extreme levels and the FFTW plan](#extreme-levels-and-the-fftw-plan)).
- Partition layout (29 November 2026, jrp's M5 Max): on a 30 s reverb a
  largest block of 16,384 frames cost 33% less CPU than the 8,192 shipped
  then, with peaks still small there, larger ones little more for much larger
  peaks, and 1.4 s filters never reach the cap; no user setting
  ([largest block and Latency](#largest-block-and-latency-on-apple-silicon)).
- Largest block on x86-64 (PERF-49, 1 December 2026, GitHub's Linux and
  Windows runners, 96 kHz in 64-frame callbacks): 16,384 frames cost 16 to
  47% less CPU than 8,192 on reverbs of 10 to 60 s, with every reverb's p99
  callback under 40% of the 50% ceiling (the 7.1 matrix, which does not
  reach the cap, is unchanged); the engine uses 16,384 since
  ([on the x86-64 runners](#largest-block-on-the-x86-64-runners)).
- Compiler flags (1 December 2026, jrp's M5 Max): neither `-O2` nor
  link-time optimisation was consistently faster than the shipped `-O3`,
  with the same oracle accuracy; jrp kept the release flags and the x86-64
  baseline ([compiler flags on Apple silicon](#compiler-flags-on-apple-silicon)).
  On the Linux and Windows runners GCC's `-O2` was 1.2 to 1.6 times slower
  than `-O3`, and LTO and MSVC's other options were within the runners' noise
  ([Linux and Windows runners](#compiler-flags-on-the-linux-and-windows-runners)).
- Measure again on the target machine before a speed claim
  ([reproduce](#reproduce)).

Dated measurements behind the choices in the [FFT guide](fft-backends.md):
FFT libraries and their planning with the current engine, the cost of
starting, resetting and replacing a filter, long reverbs, the supported
workloads and the commands to measure again. The October 2026 measurements of
the uniform engine (FFTW builds, spectrum layout, shared transforms,
overlap-add against overlap-save, compiler flags and the AVX2 kernels) are
archived ([October 2026](#october-2026-uniform-engine)). Each section names its
machine, build and workload, and links its raw data in
[`docs/benchmarks/`](../benchmarks/). They are records, not a ranking that
holds on every machine: later engine changes and other machines need new
measurements ([reproduce](#reproduce)). The conclusions that guide current
choices are in the FFT guide; read this page when you need the evidence or
are about to measure again.

Contents: [continuous A/B comparison](#continuous-ab-comparison) ·
[comparison with Zita](#comparison-with-zita-convolver) ·
[comparing Accelerate and FFTW](#comparing-accelerate-and-fftw) ·
[backend and wisdom comparison](#backend-and-wisdom-comparison) ·
[Ooura with the new engine](#ooura-with-the-nonuniform-engine) ·
[PFFFT experiment](#pffft-ordered-transform-experiment) ·
[PFFFT, Ooura and FFTW on Linux](#pffft-ooura-and-fftw-on-linux) ·
[PFFFT, Accelerate and Ooura on Apple silicon](#pffft-accelerate-and-ooura-on-apple-silicon) ·
[October 2026, uniform engine](#october-2026-uniform-engine) ·
[startup, reset and filter loading](#startup-reset-and-filter-loading) ·
[long reverbs and zero latency](#long-reverbs-and-zero-latency) ·
[the non-uniform engine](#the-non-uniform-engine) ·
[compiler flags on Apple silicon](#compiler-flags-on-apple-silicon) ·
[compiler flags on the Linux and Windows runners](#compiler-flags-on-the-linux-and-windows-runners) ·
[idle after the tail](#idle-after-the-tail) ·
[offline blocks](#offline-blocks) ·
[many estimates at once](#many-estimates-at-once) ·
[finding shared filters](#finding-shared-filters) ·
[supported workloads](#supported-workloads) ·
[performance then and now](#performance-then-and-now) ·
[extreme levels and the FFTW plan](#extreme-levels-and-the-fftw-plan) ·
[reproduce](#reproduce)

## Continuous A/B comparison

Two filters in one `HostProcessor` cost about twice one. On 27 December 2026
on a Linux cloud machine (Xeon at 2.1 GHz, FFTW, Clang 23), 64-frame
callbacks at 48 kHz, 1,333 µs available, took these microseconds
([raw results](../benchmarks/2026-12-27-edge4-pair.csv); means and 99th
percentiles are medians of six runs, or twelve for one filter).

| Filter | One mean / p99 | Pair mean / p99 | Pair p99, both schedules together |
| --- | ---: | ---: | ---: |
| Stereo correction | 6.5 / 28 | 13.2 / 51 | 53 |
| Crossover, 2 in and 6 out | 15.9 / 50 | 31.5 / 74 | 82 |
| Eight independent channels | 26.6 / 65 | 54.6 / 100 | 109 |
| 8 × 8 matrix, 64 paths | 188.5 / 259 | 403.8 / 503 | 478 |
| Stereo reverb, 10 s | 9.0 / 71 | 19.7 / 98 | 167 |
| Stereo reverb, 30 s | 16.8 / 83 | 42.9 / 132 | 179 |
| True stereo reverb, 30 s | 33.2 / 97 | 78.5 / 157 | 214 |

The second filter's schedule of large blocks is half a period from the
first's, so that they do not both do their largest work in one callback. The
last column is without that: it helps long filters and makes no clear
difference to the rest. The machine is shared, so single maxima say little:
of 860,160 timed calls at 64 and 256 frames four went over their period,
three of them with one filter.

Loading a second filter also finds each filter's loudness and the
difference in time between the two
([raw times](../benchmarks/2026-12-27-edge4-comparing.csv), same machine).
Medians in milliseconds:

| Filter | Loudness of one | Difference in time |
| --- | ---: | ---: |
| Stereo correction | 3 | 12 |
| Eight independent channels | 8 | 34 |
| 8 × 8 matrix, 64 paths | 56 | 238 |
| Stereo reverb, 10 s | 29 | 36 |
| Stereo reverb, 30 s | 132 | 100 |
| True stereo reverb, 30 s | 234 | 184 |

The loudness takes about a quarter of what the prototype's did (504 and
871 ms for the last two rows on this machine), with the same figure within
0.0000000001 dB from 44.1 kHz up (0.0005 dB at 8 kHz, where the topmost bin now
counts half, as it should) and 28 MiB of working memory at most. A filter of 16,777,216
taps took 2.0 s. The time difference is found in blocks, so its memory does
not grow with the filters.

To repeat, build `convolver_comparison_benchmark` as below, and run it with
no argument for the first table or `--prepare` for the second.

### The prototype on a Mac

These are the measurements of the private prototype that `HostProcessor`
replaced; the benchmark now drives `HostProcessor`.

On 20 December 2026, on an Apple M5 Max with AppleClang 21 and Accelerate,
the private comparison processor took 2.00 to 2.07 times as long per
callback as a single engine. Both filters run even between selections.
The 8 × 8 matrix took the largest share of the available time. In that
case each output sums eight separate convolutions per filter.

[Raw results](../benchmarks/2026-12-20-edge4-pair.csv) at 48 kHz, zero
latency, 64 and 256 frames. The table gives the 64-frame results in
microseconds, with 1,333 µs available. Mean and 99th percentile (p99)
are the medians of three runs. Maximum is the slowest call in any run.
Memory counts the engine buffers used for admission, excluding input
files, analysis scratch space and other process memory.

| Filter | One mean | Pair mean | Pair p99 | Pair maximum | Pair buffers (MiB) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Stereo correction | 3.53 | 7.17 | 15.54 | 29.00 | 4.65 |
| Crossover, 2 in and 6 out | 8.05 | 16.19 | 23.92 | 40.83 | 13.40 |
| Eight independent channels | 13.37 | 26.80 | 35.08 | 58.33 | 17.78 |
| 8 × 8 matrix, 64 paths | 70.72 | 146.68 | 170.58 | 787.54 | 133.31 |
| Stereo reverb, 10 s | 4.81 | 9.76 | 53.71 | 68.50 | 32.59 |
| Stereo reverb, 30 s | 7.52 | 15.29 | 51.29 | 83.38 | 90.59 |
| True stereo reverb, 30 s | 13.27 | 27.06 | 59.29 | 87.21 | 179.10 |

No pair call exceeded its period in 107,520 timed calls across both
block sizes. These were unpaced wall times on one Mac. They exclude
host scheduling, plug-in overhead and preparation. They cannot establish
how many instances will meet a host deadline. Matching was off because
the prototype at that time could match only up to 1,048,576 taps.

The [benchmark](../../tests/native/benchmarks/comparison.cpp) used, and uses,
distinct seeded noise for the two filters. Corrections, crossover and
matrix have 65,536 taps per path. Reverbs use decaying noise, with
two paths for stereo and four for true stereo. Each engine processes
at least a full response of input before timing. The benchmark alternates
the order of the single engine and pair each round, processes 262,144
frames per run and switches the pair every 8,192 frames, including the
5.33 ms fades. It checks for nonfinite output outside the timer.

To build and run it on a Mac with Accelerate, from the repository root:

```sh
cmake -S . -B build-pair -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release -DCONVOLVER_BUILD_BENCHMARKS=ON
cmake --build build-pair --target convolver_comparison_benchmark
build-pair/convolver_comparison_benchmark > pair.csv
```

### Preparing matched reverbs

On 20 December 2026 the private processor matched two 30 s reverbs at
48 kHz in 484 ms for stereo and 872 ms for true stereo on the same M5 Max.
The two engines alone account for little of that time. The best serial
experiment took 98 and 179 ms respectively, using the response analysis
transform from [#735](https://github.com/jrp2014/convolver/pull/735)
and a cheaper way of computing the same frequency weights.

[Raw times and offsets](../benchmarks/2026-12-20-edge4-matching.csv).
Each cell gives the median and maximum in milliseconds for five fresh
constructions from the same in-memory filters as above. The timer includes
validation, matching when on, and preparing both engines. It excludes file
I/O, destruction, plug-in work and playback. Matching runs first in round
zero and the order alternates.

| Method | Stereo median / max (ms) | True stereo median / max (ms) |
| --- | ---: | ---: |
| Matching off (`portable`, matching 0) | 17 / 18 | 35 / 35 |
| Matching on (`portable`) | 484 / 488 | 872 / 882 |
| Two workers (`bounded2`) | 258 / 271 | 480 / 482 |
| Ooura (`rdft`) | 165 / 185 | 244 / 249 |
| Ooura with real power ratios (`ooura`) | 98 / 111 | 179 / 183 |
| Same with two workers (`ooura2`) | 46 / 56 | 83 / 86 |
| Accelerate with real power ratios (`fast`) | 191 / 219 | 289 / 292 |
| Same with two workers (`fast2`) | 105 / 110 | 155 / 169 |

The processor computes the full zero-padded spectrum in interleaved
groups. A longer impulse takes more passes, and each pass reads every tap,
so beyond 1,048,576 taps the matching time grows with the square of the
length; only the 256 MiB prepared-engine budget bounds it. A
16,777,216-tap mono filter at 96 kHz is admitted, and took 3.15 s to
prepare in a Release build on the Linux cloud VM (the
[independent review of #737](https://github.com/jrp2014/convolver/pull/737#issuecomment-7896919235),
20 December 2026), so load qualification must cover the longest bank
admitted. The transform and weights together still take at most 40 MiB
plus one double, separate from any summed routing kernel and the 256 MiB
prepared-engine budget.

The last six rows were experiments outside the tree, built with AppleClang
21 at `-O3 -DNDEBUG`. Each worker analysed one filter while the calling
thread built both engines. The real transforms used the full 4,194,304
points in one pass per channel pair, either Ooura's double `rdft` from
`c3640d84` or Accelerate's `vDSP_fft_zripD` with power divided by four.
For each K section the faster weights used the squared magnitude of
`a + b z + c z²` as `(b + (a + c) x)² + (a - c)² (1 - x²)`, where
`x` is the cosine of the angle. Offsets agreed within 0.000000001 dB
on these two pairs. Ooura used about 64 MiB per analysis for the
transform, weights and work tables, or 128 MiB for two at once.

The serial Ooura experiment with real power ratios, now adopted with a
fixed scratch budget, left about 67 ms after the slowest true-stereo
preparation. A full
[load-timing test](load-timing.md) must include all work holding the host
thread, up to 250 ms for 30 s, and check for late callbacks and calls over
half a period during loading. These measurements cannot qualify a host.

## Comparison with Zita Convolver

The [runner](../../tests/native/benchmarks/run_zita.sh) compares the
[public engine with zita-convolver 4](../../tests/native/benchmarks/zita.cpp)
on Linux. Both process identical interleaved float streams at 48 kHz
with no added delay. Zita's planar input and output copies count towards
its time. A planar host could give a different result. This measures the
libraries, excluding EasyEffects, PipeWire, plug-in controls and disk I/O.

### Reproduce the comparison

On Debian 13 install `build-essential`, `cmake`, `git`, `python3`,
`libfftw3-dev` and `libzita-convolver-dev`. From the checkout root on
an otherwise idle machine, run

```sh
sh tests/native/benchmarks/run_zita.sh > zita.csv 2> zita-build.log
python3 tests/native/benchmarks/summarize_zita.py zita.csv
```

The script builds Release targets under `build-zita` and fetches PFFFT
1.3.2 through the project's source helper. For an offline build set
`CONVOLVER_PFFFT_SOURCE_DIR` to an existing stamped source directory.
Keep the build log with the CSV for the revision, CPU, compiler and
library details. Zita is optional and only the comparison target links it.
zita-convolver is licensed GPL-3.0-or-later (Ubuntu's `libzita-convolver4`
4.0.3 copyright file), so `convolver_zita_benchmark`, which links it, is
GPL-3.0-or-later as built. It is a measurement tool that is never installed
or packaged; no Convolver build that ships links zita-convolver.
For a single run after building, use
`build-zita/FFTW/convolver_zita_benchmark zita room 64`, replacing
`zita` with `core` for Convolver. Use `--cases` to list the workloads.

Each of three rounds rotates the order of Convolver with FFTW,
Convolver with PFFFT and Zita with FFTW. Each row starts a new process.
The short and room filters are independent 2,048- and 65,536-tap stereo
paths. Crossover alternates the two inputs across six outputs. Matrix
connects all eight inputs to all eight outputs. Both use 65,536 taps
per path. Reverbs use exponentially decaying noise, two paths for
stereo and four for true stereo. These synthetic filters reproduce the
workload and routing, without modelling a particular room.

- Convolver runs at Latency 0. Zita uses the callback size for both
  quantum and minimum partition, its maximum partition of 8,192, the
  actual fraction of connected pairs, default options (FFTW estimate
  plans, as Convolver's default planning also uses), ordinary Linux
  scheduling and synchronous `process(true)` so it waits for workers.
- Preparation covers construction, planning, loading taps and starting
  workers. Both runs then pause 50 ms outside the measurements to allow
  Zita's detached threads to start. Peak RSS in KiB covers the whole
  process, including the original filter and buffers.
- Each row first checks differently weighted impulses on all inputs.
  The expected sample on each output is the sum of the corresponding
  taps times the input weights in double precision. A non-finite sample
  or maximum absolute error above 0.00001 times the reference peak
  aborts the run. The check covers the complete response and one silent
  block. It tests routing, alignment and the tail for that input.
- After at least a full filter length of noise, the driver schedules
  49,152 frames at absolute times. It reports callback wall time in
  microseconds (median, p99 and maximum), counts calls taking longer
  than a period (`overruns`) and counts completions past their scheduled
  deadline including late wake-ups (`late`). The latter two can differ.
- The next 524,288 frames run flat out. Speed is audio duration divided
  by elapsed wall time. Both CPU columns divide process CPU time across
  all threads by audio duration, as a percentage of one core. The paced
  column includes the driver's timing and wake-up costs. The offline
  column includes neither sleeping nor per-call timers.

### Linux results on 15 December 2026

[Raw measurements](../benchmarks/2026-12-15-zita.csv) on a shared
x86-64 Linux 6.18.64 VM (AMD EPYC 9V74, four cores of CPU quota).
The engine was at `68a8697b6058`, built with GCC 14.2.0 and CMake 4.5.1
(`-O3 -DNDEBUG`). The Debian 13 packages were zita-convolver
4.0.3-2+b2 and FFTW 3.3.10-2+b1. Both FFTW runs linked the same
single-precision shared library. PFFFT was 1.3.2 (`74d3570c5f29`).

Convolver with FFTW used less total offline CPU in 15 of 16 cases and
finished sooner in 11. With PFFFT the counts were 16 and 13. The clearest
trade-off was between long stereo reverbs and the dense matrix.

- At 64 frames, the 60 s stereo reverb ran at 34.1× real time with
  Convolver FFTW and 11.8× with Zita. Peak process memory was similar
  (115 and 115 MiB respectively, rounded). The three offline speeds for
  Convolver ranged from 30.2× to 37.7× and Zita's from 10.9× to 12.6×.
- On the 8×8 matrix at the same block size Zita finished about twice as
  fast despite using more total CPU. Its workers can run concurrently.
  The measured speed ranges were 6.3–7.9× for Convolver FFTW and
  14.0–15.5× for Zita. Other cases were closer. At 256 frames the
  room-correction ranges overlapped.
- Zita had the lower median p99 callback time in 13 of 16 comparisons
  with Convolver FFTW and 10 with PFFFT. Across 23,040 callbacks per
  engine, Convolver FFTW, Convolver PFFFT and Zita respectively took
  longer than a period 259, 244 and 47 times. Including late wake-ups,
  771, 1,024 and 310 completions missed their deadlines. The shared VM
  gave widely varying timings. For example, the three FFTW room p99s
  at 64 frames were 74, 747 and 100 µs. Repeat on the intended audio
  machine before choosing an engine for live playback.
- All 144 impulse checks passed. The largest errors relative to the
  reference peak were 5.24e-7 for both Convolver builds and 5.82e-7
  for Zita. The test establishes agreement for the fixtures at this
  tolerance. It does not measure audible quality.

The [summary script](../../tests/native/benchmarks/summarize_zita.py)
checks the CSV and takes the median of the three trials for each metric.

Each cell gives Convolver FFTW / Convolver PFFFT / Zita.

| Filter | Frames | Offline CPU (% of one core) | Offline speed (× real time) | Paced p99 (µs) |
| --- | ---: | ---: | ---: | ---: |
| short | 64 | 0.21 / 0.17 / 1.09 | 465.8 / 600.0 / 91.9 | 110.2 / 30.6 / 95.0 |
| short | 256 | 0.24 / 0.18 / 0.22 | 412.4 / 537.5 / 465.1 | 2013.0 / 825.8 / 937.7 |
| room | 64 | 0.39 / 0.37 / 1.39 | 258.3 / 268.0 / 126.5 | 100.1 / 95.3 / 86.9 |
| room | 256 | 0.42 / 0.37 / 1.14 | 240.5 / 267.8 / 185.5 | 1018.7 / 729.9 / 1982.7 |
| crossover | 64 | 1.61 / 1.17 / 3.10 | 60.1 / 85.6 / 80.0 | 233.9 / 954.0 / 113.0 |
| crossover | 256 | 0.97 / 0.91 / 2.22 | 103.4 / 110.4 / 112.5 | 637.7 / 1011.8 / 1282.2 |
| matrix | 64 | 13.23 / 12.38 / 19.93 | 7.6 / 8.1 / 14.6 | 545.9 / 2163.0 / 628.3 |
| matrix | 256 | 15.20 / 11.54 / 18.56 | 6.6 / 8.7 / 15.4 | 3357.3 / 6426.2 / 920.1 |
| reverb10 | 64 | 0.77 / 0.88 / 2.85 | 129.6 / 112.9 / 68.5 | 2010.2 / 255.4 / 214.6 |
| reverb10 | 256 | 0.84 / 0.92 / 2.61 | 117.9 / 108.5 / 61.5 | 4638.7 / 789.9 / 3380.8 |
| reverb30 | 64 | 1.48 / 1.51 / 5.81 | 67.4 / 66.1 / 23.2 | 281.8 / 1066.7 / 110.1 |
| reverb30 | 256 | 1.72 / 1.61 / 5.54 | 58.0 / 61.9 / 21.1 | 5426.3 / 549.5 / 704.2 |
| reverb60 | 64 | 2.93 / 2.32 / 9.94 | 34.1 / 41.4 / 11.8 | 1003.0 / 277.4 / 150.0 |
| reverb60 | 256 | 2.70 / 2.37 / 9.83 | 36.4 / 42.3 / 11.1 | 747.3 / 2686.6 / 303.5 |
| true30 | 64 | 2.41 / 2.96 / 9.88 | 41.5 / 33.8 / 12.2 | 807.8 / 2287.0 / 179.4 |
| true30 | 256 | 2.85 / 2.50 / 9.20 | 34.0 / 39.9 / 12.6 | 662.2 / 2589.3 / 367.5 |

## Comparing Accelerate and FFTW

**Result:** the 15–17-fold gain PERF-2 brought to 30 s filters at latency
256 came from the engine, not the FFT library. In the paired run of the same engine
([below](#backend-and-wisdom-comparison)) FFTW with NEON took 10–28% less
processing time than Accelerate, and the Mac kept Accelerate all the same,
because it ships with macOS and has no shared planner.

Separate a change of FFT library from a change of convolution engine:

| Record | What changed | What it establishes |
| --- | --- | --- |
| [18 October backend comparison](../archive/reviews/2026-10-18-uniform-engine-measurements.md#processing-benchmark) | Accelerate versus FFTW 3.3.11 with NEON, using the same uniform engine | Processing and preparation costs for those builds and workloads; not a prediction for the nonuniform engine |
| [8 November PERF-2 Mac results](https://github.com/jrp2014/convolver/pull/139#issuecomment-6727945108) | v0.12.12 (`7451d76`) versus candidate `6cf7260`, both using Accelerate | The engine improvement at latency 256, and the candidate's extra CPU cost at latency 0; not an Accelerate-versus-FFTW comparison |
| [8 November backend and wisdom comparison](#backend-and-wisdom-comparison) | Accelerate, FFTW estimation and FFTW with saved patient wisdom, all at PERF-2 candidate `c607fe9` | Backend and planning differences within the new engine, with corrected timing after warm-up |

The PERF-2 run used an M5 Max and five rounds per case. At latency 256,
the candidate was about 15–17 times faster for 30-second filters. That gain
came from the engine change, not a different FFT library. The report keeps
the callback outliers, unequal percentile sample counts and machine conditions
explicit; it does not qualify dropout-free host playback.

Do not apply the older backend ratios to the new engine: use the separate
comparison below. A backend comparison must keep the engine revision,
routing, filter, latency, callback
size and compiler settings fixed. Record the FFTW version and SIMD build,
planning mode and any imported wisdom. Measure preparation separately, start
the processing timer after warm-up, and report the measured callback count
alongside throughput and callback percentiles. Passing the same numerical
checks remains a prerequisite.

Multiple partition lengths do not prevent FFTW tuning: each transform size
has its own plans. In PERF-2, preparation creates the stage plans and
`--tune-fft` covers the stage sizes. FFTW selects how to execute those
transforms; it does not choose Convolver's partition layout or scheduling,
or accelerate the direct convolution at the start of a zero-latency filter.
Measured planning and saved wisdom are explicit CLI options, not automatic
plug-in tuning ([tuning instructions](../use/command-line-fft-tuning.md)).

For Mac distribution, Accelerate remains the default: it is part of macOS
and avoids shipping FFTW and coordinating its shared planner with other
plug-ins. The new measurements demonstrate an FFTW speed benefit, not that
those integration costs disappear. FFTW remains an optional build for
measured gains or CLI tuning
([backend selection](fft-backends.md#accelerate-by-default-on-macos)).

<a id="perf-2-backend-and-wisdom-comparison"></a>

## Backend and wisdom comparison

**Result:** FFTW with NEON took 10–28% less processing time than
Accelerate, and saved patient wisdom a further 3.7% (median) at a one-off
tuning cost of 1.7 s. For one stereo 30 s instance that is 0.90% of a core
with Accelerate, 0.75% with FFTW and 0.73% with wisdom: real, but small for
one instance.

Measured on 8 November 2026 using the nonuniform-engine candidate `c607fe9`
(0.13.0), before its merge. All three cases used the same source, Release
settings, baseline convolution kernels and single-threaded Convolver
processing on an Apple M5 Max, 128 GB, macOS 27.2:

- **Accelerate:** the macOS framework, with no manual tuning.
- **FFTW estimate:** official FFTW 3.3.11, single precision, native ARM64
  with NEON, `-O3 -fomit-frame-pointer -mtune=native -fstrict-aliasing`,
  statically linked. No saved wisdom was imported.
- **FFTW patient wisdom:** the same FFTW binary, importing plans made with
  `--tune-fft` and `--fft-plan patient`. Before measurement, a small test-only
  wrapper required patient wisdom for forward and inverse transforms at
  every stage size; missing wisdom would fail rather than silently estimate.
  Plan creation and wisdom import took place outside timed processing.

Both backends passed the FFT and convolution oracles (largest reported
relative engine error 3.14e-7). All 12 first-use fixture renders, covering
both latencies and wisdom use, passed; their worst error was 1.49e-7.

Six rounds used every ordering of the three cases once. Each warmed case
measured at least one second **after preparation and warm-up**, with 64- and
512-frame callbacks, latencies 0 and 256, and stereo, true-stereo and 2-to-6
crossover routing. All 648 rows completed, each with at least 3,968 measured
callbacks. AC power and Low Power Mode off were recorded at the start; AC
power was recorded at the end. Other apps remained active, so this is not a
quiet-machine or host-playback qualification.

### Processing savings

Each figure uses the median ns/frame over six rounds per case. Ranges cover
the routing and callback combinations. The wisdom column compares with
**FFTW estimation**, not with Accelerate; do not add the two percentages.

| Filter taps | Latency | Less processing time: FFTW estimate versus Accelerate | Further saving: patient wisdom versus FFTW estimate |
| --- | ---: | ---: | --- |
| 4,096 | 0 | 19.4–27.3% | 0.8% slower to 10.9% faster |
| 4,096 | 256 | 25.8–28.1% | 4.0–5.5% |
| 65,536 | 0 | 18.2–22.2% | 3.4–4.9% |
| 65,536 | 256 | 18.5–20.1% | 6.5–7.5% |
| 1,440,000 (30 s at 48 kHz) | 0 | 12.1–16.2% | 0.1–2.4% |
| 1,440,000 (30 s at 48 kHz) | 256 | 9.7–13.7% | 2.2–3.3% |

Wisdom's median saving across the 36 distinct workload/settings combinations
was **3.7%**, with no guarantee of a gain in every case. Differences around
1% should not drive a deployment choice on this interactive machine.

**Relative speed is not the same as whole-machine CPU usage.** For the
30-second stereo filter at latency 0 and callback 64, median costs were
187.023 ns/frame with Accelerate, 156.8185 with FFTW estimation, and 153.007
with wisdom. At 48 kHz those correspond to about **0.90%, 0.75% and 0.73% of
one core's processing capacity**. FFTW estimation reduced this instance's
processing time by 16.2%, but saved only about 0.15 percentage points of one
core. Wisdom saved a further 2.4% of the FFTW work, about 0.018 percentage
points of one core. These are estimates from elapsed processing time, not
DAW CPU-meter readings. A saving may matter with many instances or a busy
audio thread even when one instance is inexpensive.

One row in **each** mode had a maximum callback duration above its budget
(64 frames at 48 kHz allows 1,333.3 microseconds): Accelerate 1,475 us, FFTW
estimate 1,587.46 us and wisdom 1,387.54 us. Their p99 values were far below
the budget. The raw files retain these outliers; neither the speedups nor
the larger sample counts prove dropout-free host playback. A callback is
one block of audio processed by the plug-in. Measuring thousands of blocks
gives more useful percentile samples than the earlier harness's minimum
64, but does not remove operating-system scheduling effects.

### Tuning and preparation costs

Patient tuning took **1.72 seconds** and wrote a **5,362-byte** wisdom file
for all stage sizes on this Mac. No time limit was imposed. A long-standing
FFTW setup can pay that cost once and reuse the file across sessions; wisdom
is about transform sizes and execution settings, not particular filter
coefficients. It avoids repeating the search, rather than making a saved
plan inherently faster than the same plan obtained by measuring again.

Separate preparation measurements used stereo, callback 64, six rounds and
repeated preparations in each process. Medians below include engine/FFT plan
construction and filter spectra, but exclude decoding, process startup,
wisdom import and the wrapper's matching-plan checks. Repeated preparations
can reuse FFTW's process-local planner knowledge, so these are not cold
plug-in loading times.

| Filter taps | Latency | Accelerate preparation ms | FFTW estimate ms | FFTW wisdom ms |
| --- | ---: | ---: | ---: | ---: |
| 4,096 | 0 | 0.046 | 0.044 | 0.036 |
| 4,096 | 256 | 0.041 | 0.034 | 0.024 |
| 1,440,000 | 0 | 8.308 | 8.485 | 6.346 |
| 1,440,000 | 256 | 8.226 | 8.406 | 6.316 |

For ordinary Mac plug-in users, no wisdom step is required: the distributed
plug-in uses Accelerate. A custom FFTW plug-in currently has no wisdom-file
control and does not discover CLI-generated wisdom automatically. The
measured tuning benefit is available through the
[explicit FFTW CLI workflow](../use/command-line-fft-tuning.md), or
through an application that integrates the core's wisdom API. Generating a
file alone does not change a plug-in's performance.

### SIMD is different from threading

NEON processes several numbers per instruction on one core; it was enabled
in this FFTW build. OpenMP spreads work over threads; it was not enabled,
nor was FFTW's separate POSIX-thread backend. OpenMP can be provided on
macOS by an additional compiler/runtime installation; FFTW also supports
[POSIX threads on macOS](https://www.fftw.org/fftw3_doc/Installation-and-Supported-Hardware_002fSoftware.html).
Its absence here does not disable NEON or make the build scalar.

This is an optimized single-threaded build, not proof of a globally optimal
configuration. No threaded comparison was performed. FFTW documents
[synchronization overhead and size-dependent benefits](https://www.fftw.org/fftw3_doc/How-Many-Threads-to-Use_003f.html);
extra threads would also change Convolver's audio scheduling and deployment
requirements. Neither threads nor a different default backend are implied
by this measurement.

Raw evidence and reproduction material:

- [Processing CSV](../benchmarks/2026-11-08-perf2-fft-processing.csv): all
  rounds, sample counts, percentiles and maxima.
- [Preparation CSV](../benchmarks/2026-11-08-perf2-fft-preparation.csv): all
  72 preparation measurements.
- [Run record](../benchmarks/2026-11-08-perf2-fft-record.json): machine,
  revisions, build choices, source hash, tuning time, correctness output,
  test-only wrapper patch and CMake recipe. Local paths identify the run;
  substitute a scratch directory when reproducing.
- [Comparison driver](../benchmarks/2026-11-08-perf2-fft-run.py): invoke with
  the prepared scratch directory described in the run record. Production
  engine and plug-in code were not modified.

## Ooura with the nonuniform engine

**Result:** Ooura, without SIMD, cost about as much as Accelerate: 11–16%
less for 4,096 taps, 3–12% more for 65,536 taps and within 4% for a 30 s
filter, while preparing a 30 s filter took about 60% longer.

Measured on the same M5 Max on 8 November 2026 at `c607fe9`, in a separate
paired run against fresh Accelerate controls. Four rounds alternated which
backend ran first; settings and workloads match the preceding comparison.
All 288 processing rows and 32 preparation rows completed, with at least
3,968 callbacks per processing row. This is not a simultaneous four-way
comparison with FFTW, and it does not predict Linux or Windows performance.

Ooura passed the FFT and engine oracles, and all eight first-use fixture
renders across the two backends and latencies passed (worst error 1.49e-7).
Other applications remained active. No row exceeded its callback budget in
this run; that is an observation, not a guarantee about host playback.

For **stereo, 64-frame callbacks at 48 kHz**, median processing costs were:

| Filter taps | Latency frames | Accelerate ns/frame | Ooura ns/frame | Accelerate: % of one core | Ooura: % of one core |
| --- | ---: | ---: | ---: | ---: | ---: |
| 4,096 | 0 | 52.082 | 44.893 | 0.250 | 0.215 |
| 4,096 | 256 | 30.087 | 25.479 | 0.144 | 0.122 |
| 65,536 | 0 | 74.206 | 77.409 | 0.356 | 0.372 |
| 65,536 | 256 | 51.408 | 56.704 | 0.247 | 0.272 |
| 1,440,000 (30 s) | 0 | 187.069 | 182.243 | 0.898 | 0.875 |
| 1,440,000 (30 s) | 256 | 159.502 | 159.892 | 0.766 | 0.767 |

The calculation is `ns/frame × 48,000 / 10,000,000`. It estimates the share
of one core's time needed to keep pace with the stream, not total-machine
CPU use or a DAW meter. Across routing and callback combinations, Ooura used
about 11–16% less processing time for 4,096 taps, 3–12% more for 65,536 taps,
and stayed within about 4% for the 30-second filter. Its age alone is not a
reason to replace it.

Preparation is a separate cost: median repeated preparation for the
30-second stereo filter was 13.43 ms with Ooura versus 8.31 ms with
Accelerate at latency 0, and 12.86 versus 8.26 ms at latency 256. The short
filter took about 0.024 ms with Ooura. These figures exclude file decoding
and are not first-load host measurements.

Evidence: [processing CSV](../benchmarks/2026-11-08-perf2-ooura-processing.csv),
[preparation CSV](../benchmarks/2026-11-08-perf2-ooura-preparation.csv), and
[run record](../benchmarks/2026-11-08-perf2-ooura-record.json). Reproduce with
[the comparison driver](../benchmarks/2026-11-08-perf2-fft-run.py) and its
`--ooura` option after preparing the two builds.

## PFFFT ordered-transform experiment

**Result:** a trial PFFFT adapter cost 12–36% less processing time than
Ooura on the M5 Max and prepared a 30 s filter in half the time. The
defaults stayed as they were then; the [Linux run](#pffft-ooura-and-fftw-on-linux)
three weeks later made PFFFT the Linux and Windows plug-ins' FFT.

Measured on 8 November 2026 on the same M5 Max at Convolver `c607fe9`, with
PFFFT at `237ffa283b17e5ef88ef8198b465f41b0268011d`, the fork's head on
5 November, fixed for this trial only. Builds take PFFFT's newest release
instead ([supporting libraries](build.md#supporting-libraries)). This is an
**experimental adapter outside production source**, not a supported backend.
It uses PFFFT's ordered real transforms and NEON, Release `-O3 -DNDEBUG`,
prepared aligned workspace and our unchanged spectrum/MAC contract. Thus
its timing includes PFFFT's reordering. Existing Ooura handles transforms
below 32 points for the custom tiny test layouts; every transform in the
timed workloads is at least 128 points and uses PFFFT.

Four rounds alternated PFFFT and fresh Ooura controls. All 288 processing
rows and 32 preparation rows completed, with at least 4,096 callbacks per
processing row. The same filter lengths, latencies, routing and callbacks
as above were used. The direct FFT and engine oracles passed; the largest
relative engine error was 3.14e-7. Eight first-use fixture comparisons passed,
with worst error 1.34e-7. These checks establish numerical agreement on this
build; they are not Windows, Linux or DAW qualification.

The ranges below use median ns/frame over four rounds per case and cover
stereo, true stereo, crossover and both callback sizes. The last columns
are the **stereo, 64-frame callback** case at 48 kHz.

| Filter taps | Latency frames | PFFFT: less processing time than Ooura | Ooura: % of one core | PFFFT: % of one core |
| --- | ---: | ---: | ---: | ---: |
| 4,096 | 0 | 12.9–20.8% | 0.214 | 0.172 |
| 4,096 | 256 | 20.3–23.6% | 0.122 | 0.096 |
| 65,536 | 0 | 21.0–30.3% | 0.369 | 0.259 |
| 65,536 | 256 | 33.4–35.7% | 0.271 | 0.175 |
| 1,440,000 (30 s) | 0 | 12.4–16.9% | 0.868 | 0.724 |
| 1,440,000 (30 s) | 256 | 12.6–17.0% | 0.758 | 0.629 |

For the 30-second stereo filter at latency 0, Ooura took 180.926 ns/frame
and PFFFT 150.7845. That saves about **0.145 percentage points of one core**,
not 14.5% of the Mac. These are elapsed-time capacity estimates, as above.
Separate sessions must not be read as a precise PFFFT-versus-FFTW ranking.

Repeated preparation of that long filter took median 6.81 ms with PFFFT
versus 13.35 ms with Ooura at latency 0; at latency 256, 6.73 versus
13.06 ms. The short filter took about 0.013 ms versus 0.024 ms. As above,
preparation excludes file decoding and process startup.

Two PFFFT rows had a maximum above the 1,333.3 us budget for 64 frames:
1,526.5 us (true stereo, 65,536 taps, latency 256) and 1,963.17 us (true
stereo, 30 s, latency 256). Their p99 values were 9.75 and 36.417 us.
Ooura had no over-budget row in this paired run. Other apps remained active;
these occasional maxima cannot establish a backend-specific cause, nor may
they be discarded to claim dropout-free playback.

**Conclusion:** retain the existing defaults. The absolute saving is small
for one instance; do not add backend-specific storage, tiny-transform
special cases or new deployment work for a marginal gain. If a Linux or
Windows workload warrants further work, measure the ordered adapter there
first. A spectrum-storage redesign was not needed to demonstrate a gain
on this Mac. The remaining integration questions and
PocketFFT/KissFFT assessment are in the
[alternatives review](fft-backends.md#alternatives-for-linux-and-windows).

Evidence: [processing CSV](../benchmarks/2026-11-08-perf2-pffft-processing.csv),
[preparation CSV](../benchmarks/2026-11-08-perf2-pffft-preparation.csv), and
[run record](../benchmarks/2026-11-08-perf2-pffft-record.json). The record
contains the scratch adapter, build recipe, the trial's PFFFT commit and oracle
output; the [driver](../benchmarks/2026-11-08-perf2-fft-run.py) accepts
`--pffft-build PATH`. No installed plug-in or production engine was changed.

## PFFFT, Ooura and FFTW on Linux

**Result:** PFFFT cost 19–38% less CPU per plug-in instance than Ooura and
as much as FFTW or a little less: within 8% for room correction, where each
was ahead in some runs, and 3–15% less for crossovers and reverbs. Its
worst callbacks were about half Ooura's and 6–23% shorter than FFTW's, and
it prepared a 30 s filter in about 40% less time than Ooura and 30% less
than FFTW, with the same oracle accuracy.

Measured on 28 November 2026 for FFT-2, on 4-core Intel Xeon cloud VMs (no
SMT), Clang 18.1.3 Release, AVX2+FMA kernels, at `main` `ddb1394`: the
plug-in build with Ooura, the same with PFFFT v1.3.1 (SSE, no FMA), and the
command-line build with Ubuntu's FFTW 3.3.10 (SSE2 and AVX codelets,
estimate plans). jrp chose PFFFT for the Linux and Windows plug-ins from
these figures ([FFT guide](fft-backends.md#pffft-on-linux-and-windows)).

**CPU per instance.** `convolver_callback_benchmark` through `HostProcessor`,
Latency 0, warm, three rounds alternating the three builds
([script](../benchmarks/2026-11-28-fft2-callbacks.sh)); median ns per frame
(less is better) and median p99 callback time. The first run used a
prototype adapter on a 2.10 GHz VM
([raw](../benchmarks/2026-11-28-fft2-prototype-callbacks.csv)); the second
repeated it with the shipped `fft_pffft.cpp` on a 2.30 GHz VM
([raw](../benchmarks/2026-11-28-fft2-callbacks.csv)):

| Workload | Callback | Ooura | PFFFT | FFTW | PFFFT saves on Ooura | p99 µs, Ooura / PFFFT / FFTW | Shipped adapter: Ooura / PFFFT / FFTW | Saves |
| --- | ---: | ---: | ---: | ---: | ---: | --- | --- | ---: |
| Stereo correction, 65,536 taps | 64 | 177 | 112 | 115 | 37% | 49 / 32 / 34 | 175 / 111 / 106 | 37% |
| Stereo correction, 65,536 taps | 128 | 176 | 110 | 120 | 38% | 75 / 48 / 52 | 150 / 100 / 106 | 33% |
| Stereo correction, 16,384 taps | 64 | 129 | 82 | 76 | 37% | 24 / 12 / 11 | 120 / 78 / 80 | 35% |
| 2-to-6 crossover, 65,536 taps | 64 | 359 | 264 | 279 | 26% | 70 / 55 / 57 | 329 / 231 / 248 | 30% |
| 3 s true-stereo reverb | 128 | 315 | 230 | 257 | 27% | 97 / 75 / 80 | 304 / 233 / 249 | 23% |
| 30 s stereo reverb | 64 | 442 | 357 | 369 | 19% | 116 / 67 / 71 | 444 / 342 / 357 | 23% |
| 30 s stereo reverb | 128 | 452 | 362 | 396 | 20% | 148 / 102 / 112 | 438 / 337 / 395 | 23% |

PFFFT and FFTW were within 8% of each other for room correction, and PFFFT
3–15% cheaper for the crossover and the reverbs. A stereo room-correction
instance at 48 kHz falls from 0.85% to 0.54% of a core. A shared VM varies
by up to 20% between rounds; the three builds alternated, so the comparison
holds better than the absolute figures.

**The worst callbacks.** The cost at each position of the 8,192-frame
schedule, one stereo instance, with the prototype: the worst position is a
large transform landing whole on one callback, so a faster FFT shrinks it
most. Stereo correction, 65,536 taps, 64-frame callbacks: Ooura 45.7 µs,
PFFFT 21.9 µs, FFTW 23.4 µs. 30 s stereo reverb: 120.9, 56.3 and 72.8 µs at
64 frames; 137.0, 70.5 and 81.1 µs at 128.

**Loading.** The engine's preparation (the forward transform of every
partition) in a restore timed as Audacity's Play does it, Manual gain, two
runs each: 30 s stereo, Ooura 34–40 ms, PFFFT 19–24 ms, FFTW 31–32 ms; 120 s
stereo, 183–205, 121–142 and 123–138 ms. The noise estimate behind Gain mode
Estimated (`convolver_estimate_benchmark`): 30 s stereo 1,442 → 1,109 ms and
10 s 397 → 275 ms, Ooura to PFFFT.

**Accuracy.** Worst error against the double-precision oracle
(`native.engine`), relative to the output peak, Release: PFFFT 3.12e-7
(2.62 float epsilons, `layouts`, baseline kernels), Ooura 2.86e-7 (2.40,
`shared_input_mixes`). In a Debug build with ASan and UBSan, PFFFT's worst
was 4.13e-7 (3.46 epsilons, `layouts` at B = 1, AVX2+FMA kernels). The
paired CLI comparison (`backend_equivalence.py`, 16 cases) put PFFFT within
6.6e-7 of Ooura (RMS 7.8e-8). The 30 s estimate's figure moved by 6e-7 dB.

**What was not adopted.** PFFFT's own convolution routine
(`pffft_zconvolve_accumulate`, which works on its internal spectrum order)
saves the reordering, but it is 4-wide SSE against the engine's 8-wide AVX2
multiply-add: weighted by each workload's stage layout, correction was 1–2%
slower and reverbs 11% slower. Compiled with FMA, PFFFT's transforms alone
were 2–12% faster, but no workload measured a difference end to end beyond
the 20% spread between rounds, and its results differ from the SSE build's
by about 1.5 float epsilons, so it would need a second copy chosen at run
time for no measured gain. Not measured: Windows, ARM (the
[Mac trial](#pffft-ordered-transform-experiment) measured NEON), and GCC
or MSVC builds; CI runs PFFFT's tests with GCC, Clang and MSVC.

## PFFFT bin order

**Result:** with PFFFT's own bin order (FFT-10), one forward and one inverse
transform took 2–9% less time on Linux x86-64, with GCC and with Clang,
and the output was the same bit for bit. The whole engine showed no
difference beyond the cloud machine's noise.

Measured on 15 December 2026 on a 4-core Intel Xeon cloud VM at 2.30 GHz
(no SMT), Release builds of PFFFT 1.3.2 (SSE) with AVX2+FMA kernels, one
built with GCC 13.3 and one with Clang 23.

**The transforms.** `convolver_fft_order_benchmark` times a `forward_split`
and `inverse_split` pair at each engine transform length, in frequency order
and in PFFFT's own order. The two take turns in one process; each figure is
the best of 41 rounds ([raw](../benchmarks/2026-12-15-fft10-order.csv)).
Change in time per pair, two runs per compiler:

| Points | GCC 13.3 | Clang 23 |
| ---: | --- | --- |
| 128 | −8.7%, −7.0% | −8.6%, −8.1% |
| 256 | −7.9%, −5.6% | −6.2%, −5.7% |
| 512 | −5.8%, −4.8% | −7.6%, −7.9% |
| 1,024 | −5.3%, −5.9% | −5.4%, −2.3% |
| 2,048 | −5.5%, −4.8% | −6.0%, −4.1% |
| 4,096 | −5.0%, −8.2% | −5.9%, −6.8% |
| 8,192 | −3.7%, −5.4% | −4.0%, −3.6% |
| 16,384 | −7.3%, −5.1% | −6.0%, −5.2% |
| 32,768 | −6.5%, −6.0% | −6.0%, −5.5% |

The first version of the adapter copied each group of four with a loop
that Clang compiled into scalar code for short transforms and long
shuffles for long ones, so with Clang it gained nothing over frequency
order (not kept). The shipped version copies each group of eight values
through a small array, which both compilers turn into vector loads and
stores.

**The engine.** `compare_engines.py` ran `main` (`f485b39`) against the
first version (`4f1fd98`, GCC 13.3) for stereo correction, a 2-to-6
crossover and a true-stereo reverb at 65,536, 480,000 and 1,440,000 taps, in
64- and 512-frame callbacks, five rounds of 2 s
([raw](../benchmarks/2026-12-15-fft10-engine.csv)). The candidate's median
time per frame was lower in 11 of 18 cases and higher in 7, by −13% to
+26%, while rounds of the same build differed by up to a factor of two. The transforms
are only part of the engine's work, so their saving is smaller than this
machine's noise. Both builds' worst error against the fixtures was 1.3e-7.

**Accuracy.** `native.fft` checks that a product through PFFFT's order and
one through frequency order give the same bits at every tested length.
`native.engine`'s worst error against the double-precision oracle with the
Clang build was 2.86e-7 of peak (2.40 float epsilons,
`shared_input_mixes`), as before.

Not measured: Windows (MSVC), 64-bit ARM (NEON, also four wide, so it
takes the new path), and a live host.

To repeat the transform timing, configure a Release build with
`-DCONVOLVER_FFT_BACKEND=PFFFT -DCONVOLVER_BUILD_BENCHMARKS=ON`, build
`convolver_fft_order_benchmark` and run it on an otherwise idle core:

```sh
cmake --build build --target convolver_fft_order_benchmark
taskset -c 1 build/convolver_fft_order_benchmark
```

## The direct sum of full chunks

**Result:** summing a full 64-frame chunk in a loop of fixed length
made the direct sum of a filter's first taps take 29–47% less time for the
AVX2 kernels on Linux x86-64 with GCC 13.3 and Clang 23 (PERF-81). With
the other kernel sets taking the same path (PERF-82), it took 67–68% less
on hosted Apple silicon (the Mac's arm64 slice), 17–52% less on other
ARM64 machines with GCC and Clang, and 30–50% less for the SSE2 baseline
with GCC and Clang. The output was the same bit for bit. With MSVC the
SSE2 and NEON sums changed by −12% to +8%, and +25% for 16 taps with the
ARM64 compiler, which no package uses. At Latency 0, where that sum gives
each 64-frame callback its first block of taps, the median callback took
3.6–7.7% less time on Linux x86-64.

PERF-81 was measured on 17 December 2026 on a 4-core Intel Xeon cloud VM
at 2.10 GHz, Release builds with Ooura and AVX2+FMA kernels, one built with
GCC 13.3 and one with Clang 23, each against `main` at `396a1c3` with only
`kernels.inc` changed back, pinned to one core. MSVC and Apple Clang were
not measured for PERF-81. The other sets' figures are
[below](#every-kernel-set).

**Why.** The direct sum adds each tap's contribution to the whole chunk
before the next tap. With a fixed count of 64 the compiler keeps the
chunk's eight AVX vectors of partial sums in registers for every tap and
writes them out once; with a variable count it loads and stores the output
for each tap. The multiplications and additions are the same, in the same
order. The full chunk is a function of its own that is never inlined:
inlined, GCC set up its 256-byte array's stack frame on every call, and
33-frame chunks took up to 10% longer. SSE and NEON need sixteen vectors
for the chunk: AArch64 has 32 vector registers, x86-64 sixteen and 32-bit
x86 eight, so there the compiler keeps only some of them in registers.

**The sum alone.** `convolver_kernel_benchmark --direct TAPS FRAMES SECONDS`
times one chunk's sum while walking through a 16,384-frame input. The old
and new builds took turns, seven rounds of 0.15 s each; the figures are the
best of the seven ([raw](../benchmarks/2026-12-17-perf81-direct.csv)).

| Taps | 64 frames, GCC 13.3 | 64 frames, Clang 23 | 33 frames, GCC 13.3 | 33 frames, Clang 23 |
| ---: | --- | --- | --- | --- |
| 16 | 68 → 49 ns (−29%) | 80 → 44 ns (−45%) | −1.5% | −0.1% |
| 32 | 132 → 89 ns (−33%) | 156 → 84 ns (−46%) | −1.0% | −1.9% |
| 64 | 275 → 174 ns (−37%) | 310 → 164 ns (−47%) | −1.1% | +0.4% |
| 128 | 530 → 336 ns (−37%) | 614 → 326 ns (−47%) | −2.1% | +1.6% |

Full chunks are the common case: a host that calls with a multiple of
64 frames sees only those.

**Whole callbacks.** `convolver_long_reverb_benchmark --mode measure
--candidate engine --ir-seconds 1 --paths P --callback 64 --seconds 2
--block 0` played P independent mono 1 s filters at Latency 0, unpaced.
Median of seven alternating runs:

| Paths | Compiler | Median callback | Mean callback |
| ---: | --- | --- | --- |
| 2 | Clang 23 | 6.04 → 5.59 µs (−7.5%) | 10.02 → 9.54 µs (−4.8%) |
| 8 | Clang 23 | 25.16 → 23.22 µs (−7.7%) | 43.66 → 41.40 µs (−5.2%) |
| 2 | GCC 13.3 | 6.39 → 6.16 µs (−3.6%) | 10.59 → 10.48 µs (−1.0%) |
| 8 | GCC 13.3 | 26.46 → 25.25 µs (−4.6%) | 46.71 → 43.28 µs (−7.3%) |

The mean includes each filter's large transforms, whose callbacks vary
between runs by more than this change. A latency above 0 leaves fewer
taps, or none, to the direct sum, so it gains less.

To repeat, build both revisions with `-DCONVOLVER_BUILD_BENCHMARKS=ON` and
run, for each, alternating:

```sh
build/convolver_kernel_benchmark --direct 64 64 0.15
build/convolver_long_reverb_benchmark --mode measure --candidate engine \
  --ir-seconds 1 --paths 2 --callback 64 --seconds 2 --block 0
```

### Every kernel set

PERF-82 (17 December 2026) gave the baseline set, which is NEON on ARM64
and SSE2 on x86 CPUs without AVX2 and FMA, the same full-chunk path. Each
GitHub-hosted runner (shared virtual machines; their CPUs were not
recorded) built `main` at `1f91b8d` and the change (Release, Ooura) and ran
both builds' `convolver_kernel_benchmark --direct TAPS FRAMES 0.1`
alternately, seven rounds; the figures are the best of the seven
([raw](../benchmarks/2026-12-17-perf82-direct.csv)). The Linux x64 rows
are the cloud VM above, with 0.15 s rounds, `--baseline`, and 33 and 63
frames only. The AVX2+FMA rows run the same code in both builds (PERF-81
is on `main`), so they show how much two builds of the same code differ.
The Windows packages are built with Visual Studio 2022 (`windows-2022`).

| Machine and runner | Compiler | Set | 16 taps, 64 frames | 32 taps | 64 taps | 128 taps | 33, 63 and 1 frames |
| --- | --- | --- | --- | --- | --- | --- | --- |
| macOS ARM64, macos-latest | Apple Clang 21 | NEON | 101 → 33 ns (−67%) | 210 → 67 ns (−68%) | 411 → 133 ns (−68%) | 816 → 269 ns (−67%) | −1 to +1% |
| Linux ARM64, ubuntu-24.04-arm | Clang 18 | NEON | 92 → 56 ns (−39%) | 185 → 111 ns (−40%) | 372 → 222 ns (−40%) | 744 → 443 ns (−40%) | 0% |
| Linux ARM64, ubuntu-24.04-arm | GCC 13.3 | NEON | 72 → 60 ns (−17%) | 143 → 116 ns (−19%) | 285 → 227 ns (−20%) | 566 → 449 ns (−21%) | −14 to 0% |
| Windows ARM64, windows-11-arm | ClangCL | NEON | 100 → 51 ns (−50%) | 206 → 99 ns (−52%) | 403 → 197 ns (−51%) | 815 → 393 ns (−52%) | −3 to 0% |
| Windows ARM64, windows-11-arm | MSVC 19.52 | NEON | 119 → 150 ns (+25%) | 289 → 293 ns (+1%) | 567 → 581 ns (+2%) | 1133 → 1134 ns (0%) | −12 to +5% |
| Linux x64, cloud VM | GCC 13.3 | SSE2 | 119 → 76 ns (−36%) | 255 → 150 ns (−41%) | 489 → 277 ns (−43%) | 990 → 546 ns (−45%) | −11 to −2% |
| Linux x64, cloud VM | Clang 23 | SSE2 | 115 → 73 ns (−37%) | 232 → 140 ns (−40%) | 465 → 280 ns (−40%) | 969 → 581 ns (−40%) | +4 to +31% |
| macOS x64, macos-15-intel | Apple Clang 17 | SSE2 | 154 → 107 ns (−30%) | 304 → 183 ns (−40%) | 548 → 373 ns (−32%) | 1438 → 724 ns (−50%) | −14 to +21% |
| Windows x64, windows-2022 | Visual Studio 2022 | SSE2 | 88 → 95 ns (+8%) | 178 → 184 ns (+3%) | 354 → 358 ns (+1%) | 703 → 710 ns (+1%) | −1 to +1% |
| Windows x64, windows-latest | MSVC 19.52 | SSE2 | 124 → 122 ns (−1%) | 243 → 235 ns (−3%) | 486 → 466 ns (−4%) | 952 → 918 ns (−4%) | −1 to +4% |
| Windows x86 (32-bit), windows-2022 | Visual Studio 2022 | SSE2 | 109 → 102 ns (−7%) | 210 → 195 ns (−7%) | 388 → 383 ns (−1%) | 784 → 750 ns (−4%) | −8 to +2% |
| Windows x86 (32-bit), windows-latest | MSVC 19.52 | SSE2 | 118 → 114 ns (−3%) | 245 → 215 ns (−12%) | 446 → 410 ns (−8%) | 890 → 812 ns (−9%) | −1 to +6% |
| macOS x64, macos-15-intel | Apple Clang 17 | AVX2+FMA, same code | 35 → 37 ns (+4%) | 69 → 70 ns (+2%) | 136 → 133 ns (−2%) | 272 → 273 ns (0%) | −4 to +9% |
| Windows x64, windows-2022 | Visual Studio 2022 | AVX2+FMA, same code | 81 → 82 ns (0%) | 156 → 157 ns (0%) | 309 → 308 ns (0%) | 608 → 606 ns (0%) | 0 to +5% |
| Windows x64, windows-latest | MSVC 19.52 | AVX2+FMA, same code | 81 → 81 ns (0%) | 157 → 157 ns (0%) | 313 → 313 ns (0%) | 617 → 617 ns (0%) | −8 to +1% |

Which packages this reaches: the Mac's arm64 slice (Apple Clang), and the
32-bit Windows package and x86-64 machines without AVX2 and FMA (SSE2).
Every Mac that runs the x86-64 slice has AVX2, and Windows on Arm runs the
x64 package, so the macOS x64 SSE2 and Windows ARM64 rows describe builds
that no user runs. The other lengths' changes, in both directions, are of
the size the AVX2+FMA rows show between two builds of the same code: the
Clang SSE2 build's 33- and 63-frame chunks, for example, run the same loop
code as before at new addresses.

## Plain arithmetic in the AVX2 kernels

**Result:** replacing the AVX2 kernels' fused multiply-add intrinsics with
the baseline set's plain C++ loops kept accuracy but gained no speed: the
partition sums took from 3% less to 7% more time with the compilers that
build the packages, and up to 20% more with ClangCL. jrp kept the
intrinsics on 17 December 2026 (TODO's
[kernel rounding](../../TODO.md#kernel-rounding) guidance, tried when PERF-81
and PERF-82 changed `kernels.inc`).

**Variants.** Main's AVX2 set; the same loops as the baseline set, compiled
for AVX2 with contraction still off (plain); and those loops with
contraction allowed (`-ffp-contract=fast`, MSVC `/fp:contract`), so the
compiler fuses where it chooses (plain, contracted). The direct sum was not
part of the trial.

**Accuracy.** On the Linux cloud VM (Release, PFFFT, GCC 13.3 and Clang 23)
both variants kept every oracle and error-bound test within its bound and
passed `native.kernel_divergence`. The worst oracle error over all groups
was 3.46 float epsilons with main, 2.94 plain, and 2.94 (Clang) or 3.46
(GCC) contracted. Plain arithmetic without contraction gave
exactly the baseline set's output, so two of `native.engine`'s checks
would have changed with it: "FMA kernels gave the baseline's results bit
for bit" failed, and contraction made the AVX2 direct sum differ from the
baseline's. The largest full-scale divergence from the baseline was 4.82e-7
of peak with main, 0 plain and 5.43e-7 contracted.

**Speed.** One program held all three versions of `kernels.inc`, each in
its own namespace, and timed `accumulate()` over 129 to 4097 bins and 8 to
64 partitions, best of 31 alternating rounds, twice per runner
([raw](../benchmarks/2026-12-17-kernel-rounding.csv)). Change against
main's intrinsics:

| Machine and runner | Compiler | Plain | Plain, contracted |
| --- | --- | --- | --- |
| Linux x64, ubuntu-22.04 | GCC 12.3 (Linux packages) | −2% to +2% | −1% to +4% |
| Windows x64, windows-latest | MSVC 19.52 | −1% to +2% | −6% to 0% |
| macOS x64, macos-15-intel | Apple Clang 17 (Intel slice) | 0% to +5% | −4% to +6% |
| Linux x64, cloud VM | GCC 13.3 | 0% to +7% | 0% to +3% |
| Linux x64, cloud VM | Clang 23 | 0% to +2% | −4% to +2% |
| Linux x64, ubuntu-24.04 | GCC 14.2 | −3% to +3% | −3% to +10% |
| Windows x64, windows-latest | ClangCL 22.1 | +3% to +20% | +2% to +17% |
| macOS ARM64 under Rosetta, macos-latest | Apple Clang 21 | −51% to −45% | −14% to +6% |

Under Rosetta, which runs the Intel slice on Apple silicon only when a user
asks for it, the plain loops were about twice as fast, presumably because
Rosetta translates fused multiply-adds slowly; the arm64 slice runs
natively and uses neither. Visual Studio 2022, which builds the Windows
packages, was not measured.

## PFFFT, Accelerate and Ooura on Apple silicon

**Result:** PFFFT cost 10–28% less CPU than Accelerate on every real-time
workload and prepared every filter faster, with the same oracle accuracy;
Accelerate was about 9% faster only for the noise estimate of 10 to 30 s
reverbs. jrp kept Accelerate as the Mac default
([FFT guide](fft-backends.md#accelerate-by-default-on-macos)).

FFT-6's paired run, by jrp on his Mac on 29 November 2026: the three
backends a Mac build can use, built from the same source and measured in
one session, so that the comparison the [PFFFT experiment](#pffft-ordered-transform-experiment)
could only make across sessions is direct. PFFFT cost 10 to 28% less CPU
than Accelerate on every real-time workload measured and prepared every
filter faster; Accelerate was faster only in the noise estimate for long
reverbs. jrp kept Accelerate as the Mac default ("Don't change Accelerate
as the default FFT library for the Mac";
[FFT guide](fft-backends.md#accelerate-by-default-on-macos)). PFFFT stays a
Mac build option (FFT-7).

**Source and machine.** `main` at `4656486` (0.22.17), three Release builds
(`-O3 -DNDEBUG`): PFFFT 1.3.1 with NEON, Accelerate (vDSP) and Ooura
(`fftsg`). Apple M5 Max (arm64), macOS 27.2.0, Apple Clang 21.0.0. The
workloads, the [supported workloads](#supported-workloads)' room
correction, crossover, matrix and reverb filters, ran through
`HostProcessor`, single-threaded, as the plug-ins drive the engine. Three rounds,
the three builds in rotated order in each; 3,456 to 453,632 timed callbacks
per workload per round. The tables give medians over the rounds. jrp's
driver script and raw CSVs stay on his Mac until they are added beside the
other [benchmark data](../benchmarks/); the figures below are his summary.

**Accuracy.** Each build passed the double-precision oracle
(`convolver_engine_tests`) and the 16-case CLI comparison
(`backend_equivalence.py`, 213,324 samples). Worst error relative to the
output peak: PFFFT 3.14e-7 (2.63 float epsilons, −130.1 dB), Accelerate
3.61e-7 (3.03 epsilons, −128.9 dB), Ooura 3.14e-7 (−130.1 dB). PFFFT and
Accelerate agreed within 9.54e-7 (−120.4 dB), RMS 8.54e-8 (−141.4 dB).

**CPU and preparation.** Mean processing time as a percentage of one core
at 48 kHz (96 kHz where stated), 64-frame callbacks (1,333 µs at 48 kHz),
Latency 0; how much less PFFFT cost than Accelerate at Latency 0 and at
Latency 256; and preparation, the forward transform of every partition:

| Workload | PFFFT | Accelerate | Ooura | PFFFT against Accelerate, Latency 0 | Latency 256 | Preparation ms, PFFFT / Accelerate / Ooura |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Stereo correction, 65,536 taps | 0.254 | 0.351 | 0.368 | 27.7% less | 26.9% less | 0.49 / 1.13 / 0.72 |
| 2-to-6 crossover, 65,536 taps | 0.596 | 0.746 | 0.819 | 20.1% | 28.1% | 1.21 / 2.00 / 1.97 |
| 5.1 correction, 65,536 taps | 0.802 | 0.986 | 1.174 | 18.6% | 22.5% | 1.36 / 2.17 / 2.19 |
| 7.1 correction, 65,536 taps | 1.089 | 1.279 | 1.536 | 14.8% | 24.0% | 1.87 / 2.61 / 2.76 |
| 7.1 matrix (64 paths), 65,536 taps | 5.726 | 6.435 | 8.159 | 11.0% | 20.8% | 12.16 / 13.94 / 19.90 |
| 7.1 matrix (64 paths), 96 kHz | 13.966 | 15.648 | 18.794 | 10.7% | 19.5% | 23.55 / 27.10 / 40.05 |
| Stereo reverb 10 s | 0.421 | 0.527 | 0.573 | 20.1% | 22.3% | 3.52 / 4.90 / 5.20 |
| Stereo reverb 30 s | 0.758 | 0.889 | 0.901 | 14.8% | 16.1% | 9.47 / 11.74 / 15.19 |
| True-stereo reverb 30 s | 1.425 | 1.613 | 1.667 | 11.6% | 15.4% | 18.22 / 20.46 / 29.48 |
| Stereo reverb 60 s | 1.292 | 1.427 | 1.445 | 9.5% | 12.1% | 21.10 / 21.80 / 31.07 |
| 7.1 reverb 10 s | 1.704 | 2.009 | 2.312 | 15.1% | 21.8% | 13.29 / 15.34 / 20.61 |

PFFFT also cost 11 to 32% less than Ooura at Latency 0 (jrp's summary
gave 15 to 32%; the table's long reverbs are the lower end). Accelerate was
cheaper than Ooura everywhere, by little for the long reverbs, where the
multiply-accumulate rather than the transforms takes the time. The builds
alternated in every round, so the comparison holds better than the
absolute figures, as on Linux.

**What a PFFFT instance costs on this Mac.** The same run, PFFFT, Latency 0,
64-frame callbacks: the 99th-percentile callback, preparation, and the
process's peak resident memory while playing and during a live replacement
(both filters and engines held over the 5.3 ms crossfade), including about
7 MiB for the empty benchmark process:

| Workload | CPU, % of one core | p99 callback, µs (% of period) | Preparation, ms | Peak memory, MiB, playing → replacing |
| --- | ---: | ---: | ---: | --- |
| Stereo correction, 48 kHz | 0.25 | 8.2 (0.6%) | 0.5 | 6 → 9 |
| Stereo correction, 96 kHz | 0.62 | 10.6 (1.6%) | 0.8 | 8 → 14 |
| 2-to-6 crossover, 48 kHz | 0.60 | 12.2 (0.9%) | 1.2 | 9 → 16 |
| 5.1 correction, 48 kHz | 0.80 | 21.5 (1.6%) | 1.4 | 11 → 20 |
| 7.1 correction, 48 kHz | 1.09 | 27.0 (2.0%) | 1.9 | 14 → 26 |
| 7.1 matrix, 48 kHz | 5.73 | 126.5 (9.5%) | 12.2 | 58 → 114 |
| 7.1 matrix, 96 kHz | 13.97 | 141.7 (21.3%) | 23.6 | 111 → 219 |
| Stereo reverb 10 s, 48 kHz | 0.42 | 20.2 (1.5%) | 3.5 | 23 → 42 |
| Stereo reverb 30 s, 48 kHz | 0.76 | 21.7 (1.6%) | 9.5 | 59 → 116 |
| True-stereo reverb 30 s, 48 kHz | 1.43 | 27.8 (2.1%) | 18.2 | 92 → 182 |
| Stereo reverb 60 s, 48 kHz | 1.29 | 27.6 (2.1%) | 21.1 | 114 → 226 |
| True-stereo reverb 60 s, 48 kHz | 2.61 | 66.6 (5.0%) | 37.3 | 180 → 358 |
| 7.1 reverb 10 s, 48 kHz | 1.70 | 35.9 (2.7%) | 13.3 | 80 → 157 |

The 5.1 and 7.1 memory pairs were reported together (11–14 → 20–26 MiB),
as were the two 60 s reverbs'; the table assigns the smaller figures to the
smaller workload.

**Latency 0 against 256.** Raising Latency from 0 to 256 frames cut PFFFT's
CPU by 30 to 40% for room correction, the crossover and the 7.1 matrix
(stereo correction 0.25 → 0.18%, crossover 0.60 → 0.38%, 7.1 matrix at
96 kHz 13.97 → 8.81%); the 30 and 60 s reverbs cost 5 to 20% more at
Latency 0 than at 256.

**Idle after the tail on Apple silicon.** `convolver_benchmark` with and
without `--silent` ([idle after the tail](#idle-after-the-tail)), PFFFT:
stereo correction (65,536 taps) 0.149 → 0.0061% of a core (96% less), true
stereo (65,536 taps) 0.236 → 0.0062% (97%), the 2-to-6 crossover 0.339 →
0.0068% (98%) and a 10.7 s stereo reverb (512k taps) 0.304 → 0.0061% (98%).

**Subnormals.** A 30 s reverb filter of noise decaying into the subnormal
range (`convolver_callback_benchmark --filter decaying`, Latency 0, 64-frame
callbacks), with the calling thread set to flush subnormals and to keep
IEEE gradual underflow (`--thread-denormals`), as a host might leave it
(PERF-15): PFFFT 152.5 and 152.7 ns per frame (p99 20.8 µs both),
Accelerate 186.0 and 186.6 ns (p99 24.1 and 24.3 µs).

**The noise estimate** behind Gain mode Estimated
(`convolver_estimate_benchmark`), off the audio and user-interface threads:
PFFFT / Accelerate / Ooura, 1.4 s stereo correction 13.2 / 16.6 / 19.8 ms;
10 s stereo reverb 110.5 / 101.0 / 157.2 ms; 30 s stereo 435 / 397 / 574 ms;
30 s true stereo 701 / 642 / 916 ms. Accelerate's large offline transforms
(65,536 points) were about 9% faster than PFFFT's for the 10 to 30 s
reverbs. The estimate's figure (`noise_attenuation_db`) agreed across the
backends within 2.4e-6 dB.

## October 2026, uniform engine

The first measurements, made with the uniformly partitioned engine between
18 and 24 October 2026, are archived as
[uniform-engine measurements](../archive/reviews/2026-10-18-uniform-engine-measurements.md).
The [FFT guide](fft-backends.md) keeps their conclusions; the commands to
repeat them are under [reproduce](#reproduce).

- <a id="processing-benchmark"></a>[Processing benchmark](../archive/reviews/2026-10-18-uniform-engine-measurements.md#processing-benchmark),
  with <a id="fftw-implementation-and-planning-comparisons"></a>[FFTW implementation and planning comparisons](../archive/reviews/2026-10-18-uniform-engine-measurements.md#fftw-implementation-and-planning-comparisons)
- <a id="fftw-tuning-on-x86-64-and-split-spectra"></a>[FFTW tuning on x86-64 and split spectra](../archive/reviews/2026-10-18-uniform-engine-measurements.md#fftw-tuning-on-x86-64-and-split-spectra),
  with <a id="where-the-time-goes"></a>[where the time goes](../archive/reviews/2026-10-18-uniform-engine-measurements.md#where-the-time-goes),
  <a id="fftw-build-and-planner-findings"></a>[FFTW build and planner findings](../archive/reviews/2026-10-18-uniform-engine-measurements.md#fftw-build-and-planner-findings),
  <a id="split-spectrum-storage"></a>[split spectrum storage](../archive/reviews/2026-10-18-uniform-engine-measurements.md#split-spectrum-storage)
  and <a id="shared-forward-transforms"></a>[shared forward transforms](../archive/reviews/2026-10-18-uniform-engine-measurements.md#shared-forward-transforms)
- [Overlap-add and overlap-save](../archive/reviews/2026-10-18-uniform-engine-measurements.md#overlap-add-and-overlap-save)
- <a id="compiler-flags-and-avx2-kernels"></a>[Compiler flags and AVX2 kernels](../archive/reviews/2026-10-18-uniform-engine-measurements.md#compiler-flags-and-avx2-kernels),
  with <a id="where-the-time-goes-1"></a>[where the time goes](../archive/reviews/2026-10-18-uniform-engine-measurements.md#where-the-time-goes-1)
  and <a id="avx2-kernel-measurements"></a><a id="speed"></a><a id="divergence"></a>[AVX2 kernel measurements](../archive/reviews/2026-10-18-uniform-engine-measurements.md#avx2-kernel-measurements)

## Startup, reset and filter loading

Measured 24 October 2026 (PERF-5, PERF-6) on a 4-vCPU Intel Xeon cloud VM at
2.10 GHz, Ubuntu 24.04, Clang 18.1.3, Ubuntu FFTW 3.3.10 (estimate plans) and
the AVX2+FMA kernels: Release builds of `main` at `0269064` (before) and of
PR #70 (after), alternated in each of three rounds of 2 s per run; the tables
give medians. It is a shared virtual machine: treat differences under about
10% as noise. [Raw data](../benchmarks/2026-10-24-x86-startup-reset-load.csv),
made with [`callback_scenarios.sh`](../../tests/native/benchmarks/callback_scenarios.sh)
and `convolver_callback_benchmark`.

The workload is the one in jrp's performance review of `0269064`: 65,536-tap
paths in a 6×6 matrix (36 paths, 6 shared input mixes), driven through
`HostProcessor` as the plug-ins drive it, with the host callback size chosen
apart from the partition size B. Four scenarios:

- **warm:** callbacks once the history is full (steady processing);
- **startup:** the first callbacks of a new processor;
- **reset:** `reset()`, then the callbacks after it;
- **replace:** `prepare()` and `publish()` of a new filter, then the callbacks
  after it: one block of warm-up and a 256-frame crossfade with both engines
  running, then the new engine alone.

The last three time the callbacks that cover the filter length plus two blocks,
long enough for the history to fill again; ns/frame is their average.

| Scenario | B | Callback | Before ns/frame | After ns/frame | Speed-up | Before p99.9 µs | After p99.9 µs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| warm | 256 | 64 | 5976 | 6206 | 0.96× | 2513 | 3024 |
| startup | 256 | 64 | 6032 | 3276 | 1.84× | 2636 | 2174 |
| reset | 256 | 64 | 6444 | 3181 | 2.03× | 3156 | 1978 |
| replace | 256 | 64 | 6009 | 3339 | 1.80× | 5531 | 2614 |
| warm | 257 | 64 | 7190 | 6986 | 1.03× | 2757 | 3138 |
| startup | 257 | 64 | 6828 | 4319 | 1.58× | 3656 | 2489 |
| reset | 257 | 64 | 7065 | 3870 | 1.83× | 2956 | 2148 |
| replace | 257 | 64 | 7146 | 4141 | 1.73× | 3754 | 3465 |
| warm | 1024 | 64 | 1488 | 1480 | 1.01× | 1989 | 1916 |
| startup | 1024 | 64 | 1527 | 920 | 1.66× | 1993 | 1845 |
| reset | 1024 | 64 | 1440 | 891 | 1.62× | 2101 | 1757 |
| replace | 1024 | 64 | 1568 | 974 | 1.61× | 3728 | 2021 |
| warm | 256 | 512 | 5986 | 6079 | 0.98× | 5588 | 6316 |
| startup | 256 | 512 | 6098 | 3162 | 1.93× | 5983 | 4275 |
| reset | 256 | 512 | 5863 | 2987 | 1.96× | 5985 | 4235 |
| replace | 256 | 512 | 6001 | 3014 | 1.99× | 12470 | 4983 |

- **Steady processing is unchanged**, as expected: PERF-5 skips only
  partitions that would meet the silence before the first block, so once the
  history is full the only new work is one `min`. Its 99.9th percentiles
  varied between rounds of the same build by up to 1.6 times (2.1–2.9 ms
  before and 2.3–3.7 ms after at B = 256 with 64-frame callbacks), so their
  differences in the table are this VM's variance.
- **The average over the refill about halves**, because the first blocks
  after a start, reset or replacement visit few partitions and the last visit
  all of them. The slowest callbacks fall less, since the end of the refill
  costs as much as steady processing.
- **Replacement gains most at the tail of the distribution**: while the old
  and new engines run together, the new one no longer pays for its whole
  filter, so the 99.9th-percentile callback at B = 256 falls from 5.5 to
  2.6 ms with 64-frame callbacks and from 12.5 to 5.0 ms with 512-frame ones.
- **`reset()` itself** took 143–165 µs at B = 256 and 257 and 152 µs at
  B = 1024 before; it now takes about 4 µs and 13 µs. What remains is
  clearing each path's overlap buffer (36 × B floats) and the host's buffers.
- **B = 257** costs about 1.17 times B = 256 when warm here, because the FFTW
  backend transforms 2B = 514 points. The Accelerate and Ooura backends round
  the transform up to a power of two (1024), which is why jrp measured about
  1.82 times on Accelerate. The plug-ins use B = 256; the planned Latency setting
  (PLUG-10) offers powers of two only.

Loading a 2→6 crossover whose six paths each name a channel of one six-channel
65,536-frame float WAV (as `examples/first-use/crossover` does at a smaller
size) took a median of 2.42 ms before and 0.86 ms after (2.8×), because the
file is opened and decoded once instead of six times (PERF-6). The remaining
time is parsing, path resolution and copying each path's channel.

## Long reverbs and zero latency

An experiment for PERF-2 (7 November 2026, at jrp's request): ways of
making long reverbs cheaper, zero latency above all, measured beside the
engine and beside KlangFalter's engine. None of it is in the product. Machine:
the 4-vCPU Intel Xeon cloud VM at 2.30 GHz, Ubuntu 24.04, GCC 13.3, Release,
Ubuntu FFTW 3.3.10 (estimate plans for Convolver's code, measure plans for
KlangFalter's), AVX2+FMA kernels. One run of 5 s of audio per workload; it
is a shared machine, and repeated workloads differed by up to about 30%,
so read the tables for their order of magnitude.
[Raw data](../benchmarks/2026-11-07-x86-long-reverb.csv), made with
[`run_long_reverb.sh`](../../tests/native/benchmarks/run_long_reverb.sh)
and [`long_reverb.cpp`](../../tests/native/benchmarks/long_reverb.cpp).

The candidates, each one input and one output per path:

- **Today's engine**: uniform partitions of the Latency block, at Latency
  256 (the default) and 1024.
- **Non-uniform partitions** (Gardner 1995; Garcia 2002), built from the
  engine's own FFT and multiply-accumulate kernels: blocks of 64, 256, 1024,
  4096 and then 8192 frames for the rest of the filter (growth 4, largest
  8192, chosen from the tuning runs below). At zero latency a direct
  time-domain sum covers the first 64 taps, so nothing is delayed. Each
  larger block has one block period of slack before its output is needed,
  and three schedules use it differently: **no spreading** (all of a block's
  work at its boundary), **spread** (its work divided by estimated cost over
  the boundaries of its slack, on the calling thread, with no thread at
  all), and **worker** (the multiply-accumulates and inverse transform on a
  worker thread; when a result is late, the calling thread computes it
  itself and never waits).
- **KlangFalter** (its FFTConvolver, MIT, at commit `f2cdeb0`, fetched by the
  script and never copied into the tree): head block = host callback, tail
  block 8192, as KlangFalter configures it; its tail run inline, and on a
  thread with KlangFalter's blocking wait.

Every candidate passed the direct double-precision oracle at irregular
callback sizes from 1 to 300 frames (`--mode check`, a 20,000-tap filter
with small blocks so that every stage boundary is crossed): worst error
2.3e-7 to 2.7e-7 of the output peak for the non-uniform candidates (−131 to
−133 dB), 4.9e-7 for the engine at B = 64 and 4.3e-7 for KlangFalter. The
worker schedule was checked both faster than real time, where most results
came from the calling thread's fallback, and paced, where most came from the
worker.

The workloads are a stereo reverb (two paths, each a decaying-noise filter)
at 48 kHz. CPU is the whole process's CPU time per second of audio (one core
= 100%), so it includes worker threads; p99.9 and max are the calling
thread's callback times. The callback periods are 1.33, 5.33 and 21.3 ms for
64, 256 and 1024 frames: a callback slower than its period is a dropout.

| Filter | Today, Latency 256: CPU, p99.9 at 64 / 256 / 1024 frames | Non-uniform, zero latency, spread: CPU, p99.9 at 64 / 256 / 1024 frames |
| --- | --- | --- |
| 10 s | 11–15%; 0.69 / 1.38 / 3.03 ms | 0.9–1.3%; 0.13 / 0.32 / 0.38 ms |
| 30 s | 30–47%; **3.43** / 1.85 / 7.89 ms | 1.6–1.9%; 0.16 / 0.24 / 0.60 ms |
| 60 s | 90–136%; **10.6 / 14.9 / 48.9** ms | 2.7–4.8%; 0.16 / 0.39 / 1.27 ms |

The bold values exceed the callback period. The 30 s filter's 4-path true
stereo at 256 frames: today 120% CPU, non-uniform 6.6%, KlangFalter inline
4.5%. At 96 kHz (30 s, 256 frames): today 235%, non-uniform 11.5%,
KlangFalter inline 10.3%.

All candidates at 30 s (CPU; p99.9 / max in ms):

| Candidate | Latency | 64 frames | 256 frames | 1024 frames |
| --- | --- | --- | --- | --- |
| Today, Latency 256 | 256 | 46.6%; 3.43 / 4.29 | 29.6%; 1.85 / 1.92 | 31.1%; 7.89 / 8.35 |
| Today, Latency 1024 | 1024 | 9.5%; 2.41 / 4.78 | 8.7%; 2.82 / 2.85 | 7.8%; 1.84 / 1.88 |
| Non-uniform, no spreading | 0 | 1.8%; 2.47 / 3.30 | 1.8%; 4.04 / 4.04 | 1.6%; 3.11 / 3.17 |
| Non-uniform, spread | 0 | 1.9%; 0.16 / 0.22 | 1.9%; 0.24 / 0.28 | 1.6%; 0.60 / 0.63 |
| Non-uniform, spread | 256 | 1.4%; 0.15 / 0.18 | 1.7%; 0.23 / 0.23 | 1.5%; 0.53 / 0.55 |
| Non-uniform, worker | 0 | 6.7%; 0.34 / 0.40 | 5.8%; 0.82 / 2.24 | 3.6%; 0.57 / 0.66 |
| KlangFalter, tail inline | 0 | 2.7%; 2.64 / 4.26 | 1.8%; 4.02 / 4.13 | 1.3%; 3.22 / 3.36 |
| KlangFalter, tail thread | 0 | 7.1%; 0.20 / 0.79 | 3.9%; 0.95 / 1.82 | 2.7%; 0.21 / 0.22 |

What this shows:

- **Non-uniform partitions cut CPU by about 15 to 35 times** for 30 and
  60 s filters (about 12 times at 10 s), as the edges plan's hypothesis
  expected, and make 60 s filters playable at all: today's engine needs
  more than one core for them at Latency 256.
- **Zero latency costs almost nothing extra** with non-uniform partitions:
  at most about half a percentage point of a core over the same layout at
  latency 256, within the run-to-run noise, because only the first 64 taps
  are summed directly.
- **Spreading is what removes the spikes.** Without it the largest blocks
  land in one callback (3 to 8 ms), as do KlangFalter's inline tail and
  today's engine with callbacks smaller than its block. Spread, the worst
  callback stays under a sixth of the period at 64 frames, with no thread.
- **A worker thread did not pay.** It took two to three and a half times
  the total CPU (thread wake-ups and cache traffic, not profiled) and
  lowered the calling thread's worst callbacks only for the 60 s filter at
  1024 frames. Within a 1024-frame callback the stage deadlines all fall
  inside the one call, so 56% of the jobs fell back to the calling thread. KlangFalter's thread lowers its peaks only by blocking the audio
  thread when the tail is late.
- **KlangFalter's mean cost is close to the non-uniform candidate's** (same
  8192 tail block, measured FFTW plans); its weakness is the spike of its
  inline tail or the blocking wait of its threaded one.

Layout tuning, 30 s at zero latency (largest block × growth; CPU, and p99.9
in ms at 64 / 256 frames; the full rows are in the raw data):

| Largest block | Growth 2 | Growth 4 |
| --- | --- | --- |
| 4096 | 3.2–3.3%; 0.12 / 0.35 | 3.1–3.8%; 0.25 / 0.42 |
| 8192 | 2.1–2.2%; 0.21 / 0.27 | 1.6–2.5%; 0.22 / 0.34 |
| 16384 | 1.8%; 0.44 / 0.47 | 1.1–1.9%; 0.41 / 0.39 |
| 32768 | 1.5–1.6%; 0.86 / 0.98 | 1.2–1.4%; 0.65 / 1.01 |

Larger final blocks cost less on average but make larger single transforms,
which no schedule can split; 8192 with growth 4 balances the two here.
jrp's sweep on Apple silicon (29 November 2026) found the same balance and
one step worth testing, 16,384
([largest block and Latency](#largest-block-and-latency-on-apple-silicon)).

## The non-uniform engine

PERF-2's engine (8 November 2026, draft pull request #139, for after the
first release) against the engine on `main`, each built separately from its
own commit by
[`compare_engines.py`](../../tests/native/benchmarks/compare_engines.py), so
that a later change to the engine cannot change the baseline. Baseline:
`main` at `5cc95cd`, uniform partitions at Latency 256 (the plug-ins'
default before PERF-2). Candidate: `b29f0d2` at Latency 0 (its default) and
256. Machine: the 4-vCPU Intel Xeon cloud VM at 2.30 GHz, Ubuntu 24.04,
Clang 18.1, Release, Ubuntu FFTW 3.3.10, AVX2+FMA kernels. Workload:
`convolver_callback_benchmark --scenario warm` (a prepared engine, warmed,
production routing in one engine), 1 s per run, three rounds with the two
builds taking turns case by case, the baseline first in every round (the
script has reversed the order in every other round since jrp's review of
`f983dfa`); the tables give the median of the three. Before timing,
both builds rendered the stereo and 2-to-6 crossover first-use examples
within the oracle tolerance of their direct double-precision references
(worst error 1.2e-7 for the baseline and 7.5e-8 for the candidate).
[Raw data](../benchmarks/2026-11-08-x86-engine-compare.csv).

The layouts are real routings in one engine, not independent mono
convolutions: **stereo** (2 in, 2 out, two paths), **true stereo** (2 in,
2 out, four paths) and **crossover** (2 in, 6 out, six paths).

Mean cost in ns per output frame at 64-frame callbacks (48 kHz: 1,000 ns per
frame is 4.8% of a core):

| Filter | Stereo: main 256 | PERF-2 0 | PERF-2 256 | True stereo: main 256 | PERF-2 0 | PERF-2 256 | Crossover: main 256 | PERF-2 0 | PERF-2 256 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 4,096 taps | 41 | 62 | 51 | 58 | 94 | 71 | 88 | 149 | 106 |
| 16,384 | 69 | 77 | 68 | 111 | 125 | 99 | 173 | 187 | 147 |
| 65,536 | 214 | 101 | 96 | 574 | 176 | 141 | 1,218 | 261 | 235 |
| 480,000 (10 s) | 2,172 | 202 | 193 | 6,920 | 311 | 294 | 7,874 | 590 | 449 |
| 1,440,000 (30 s) | 6,105 | 336 | 333 | 22,452 | 772 | 619 | 42,923 | 1,141 | 1,087 |

99th-percentile callback time in µs at 64-frame callbacks (the period is
1,333 µs):

| Filter | Stereo: main 256 | PERF-2 0 | True stereo: main 256 | PERF-2 0 | Crossover: main 256 | PERF-2 0 |
| --- | --- | --- | --- | --- | --- | --- |
| 65,536 taps | 78 | 21 | 176 | 50 | 316 | 55 |
| 480,000 | 649 | 59 | 1,834 | 60 | 2,139 | 101 |
| 1,440,000 | 1,649 | 61 | 5,844 | 120 | 11,806 | 122 |

At 512-frame callbacks the order is the same (all rows in the raw data).

- **Long filters cost far less.** Somewhere between 16,384 and 65,536 taps
  the new engine becomes cheaper, by 2 to 5 times at 65,536 taps and by 11 to 38 times at 10 and
  30 s, and its 99th-percentile callback stays near a tenth of the period
  where `main`'s exceeds it: `main` cannot play a 30 s true-stereo or
  crossover filter in real time on this machine at all.
- **Short filters cost more**, though little in absolute terms: at 4,096
  taps 20 to 25% more at Latency 256 and 50 to 70% more at Latency 0, all
  under 0.8% of a core. At Latency 256 the planner covers the first 256
  taps with 64-frame blocks, because a larger block is only allowed where it
  has a block period of slack to spread its work. The engine now computes a
  block no larger than the latency whole when it completes, as `main` does,
  where it has too little slack to spread it (after these measurements; see
  [the short-filter fix](#the-short-filter-fix) below).
- **Zero latency is not free in the production engine**, unlike the
  prototype above: the direct sum of the first 64 taps and three more
  64-frame partitions add 13 to 40% for filters up to 16,384 taps; for long
  filters the difference (up to 30% at 64-frame callbacks, either way at
  512) is within this VM's noise.
- **Worst callbacks** (the `max_us` column) vary by tens of milliseconds
  between rounds on this shared VM for both builds; judge them on a quiet
  machine, not here.

### The short-filter fix

The same comparison, rerun with the candidate at `662c0b7`, which may
compute a block no larger than the latency whole when it completes (same
machine and build, filters up to 480,000 taps, three rounds;
[raw data](../benchmarks/2026-11-08-x86-engine-compare-whole-blocks.csv)).
Mean ns per output frame at 64-frame callbacks:

| Filter | Stereo: main 256 | PERF-2 0 | PERF-2 256 | True stereo: main 256 | PERF-2 0 | PERF-2 256 | Crossover: main 256 | PERF-2 0 | PERF-2 256 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 4,096 taps | 43 | 79 | 41 | 56 | 101 | 55 | 88 | 141 | 83 |
| 16,384 | 71 | 76 | 53 | 110 | 121 | 74 | 171 | 189 | 117 |
| 65,536 | 257 | 108 | 85 | 587 | 165 | 122 | 926 | 259 | 181 |
| 480,000 (10 s) | 2,628 | 182 | 174 | 5,535 | 311 | 277 | 7,687 | 478 | 384 |

- **At the same latency the new engine is never slower** in these runs: at
  Latency 256 a 4,096-tap filter costs the same as `main` (one 256-frame
  stage, as `main` has), and from 16,384 taps it costs less.
- **Zero latency costs most on short filters**: at 4,096 taps 60 to 85% more
  than `main` at 256 (61 against 40 ns for stereo at 512-frame callbacks),
  under 0.7% of a core; from 65,536 taps it is cheaper than `main`. On this
  VM the cost at latency 0 also varies by up to about 30% between nearby
  filter lengths, in both revisions alike (most likely where buffers land in
  memory); measure several lengths before tuning it.

These are one cloud VM's figures. jrp asked (8 November 2026) that speed
claims be measured on his Mac before they are quoted; the next section
has those measurements.

### On Apple silicon

jrp's run of the same comparison (8 November 2026): the published preview
v0.12.12 (`7451d76`) at Latency 256 against the candidate `6cf7260`
(0.13.0) at 0 and 256. Machine: Apple M5 Max, 128 GB, macOS 27.2, separate
Release builds, Accelerate, baseline kernels, sanitizers off, on AC power
with Low Power Mode off, but with other applications running, so it was not
a quiet machine. Command:
`compare_engines.py --baseline v0.12.12 --candidate 6cf7260 --rounds 5`,
all 450 measurements, with the build order alternating between rounds.
Before timing, the fixtures rendered within tolerance (worst error 1.49e-7
for the baseline, 8.94e-8 for the candidate). The [archived CSV](../archive/test-results/2026-11-08-perf-2-engine/engines-mac.csv)
contains the individual timings for all five rounds.

Median over five rounds; each range covers the three layouts and both
callback sizes:

| Filter | v0.12.12 at 256 against 0.13.0 at 256 | 0.13.0 at 0: extra CPU over 0.13.0 at 256 |
| --- | --- | --- |
| 4,096 taps | 1.04 to 1.08× faster | 73 to 96% |
| 16,384 | 1.44 to 1.73× | 55 to 74% |
| 65,536 | 2.97 to 3.90× | 45 to 54% |
| 480,000 (10 s) | 9.81 to 12.08× | 28 to 34% |
| 1,440,000 (30 s) | 15.19 to 16.86× | 16 to 18% |

- **The engine is faster at the same latency** for every filter length,
  most of all for long reverbs.
- **Zero latency costs more on this machine than on the VM**, from 16% for
  a 30 s filter to nearly double for a 4,096-tap one (the absolute costs are
  in jrp's raw data).
- **Worst callbacks** (64-frame callbacks, period 1,333 µs): v0.12.12
  exceeded the period in seven rows, including all five 30 s crossover
  rows. The candidate at 256 exceeded it once (round 1, crossover, 65,536
  taps, maximum 1,511 µs against a 99th percentile of 16 µs); at 0 it never
  did. On a shared machine an isolated maximum neither shows a dropout nor
  identifies its cause.
- **Percentiles rest on unequal counts.** Up to 0.13.0 the benchmark started
  its timer before preparation and warm-up, so a slow case could leave only
  one batch of 64 timed callbacks, and p99.9 is not equally supported across
  rows. The benchmark now starts timing after warm-up, and each row reports
  its number of timed callbacks.

The engine's stress and soak tests passed on the same machine:
`convolver_engine_stress --trials 200 --seed 31 --longest 500000` (seven
spreading cases and 200 trials, worst error 5.07e-7 of the peak) and
`--soak 3600` (one hour of audio at Latency 0 and at 256, processed
offline, four paths of 480,000 taps; worst error 1.39e-6 and 3.76e-6 of the
callback peak, limit 1e-5; finite output and exact silence held).

### Largest block and Latency on Apple silicon

jrp's sweep of the engine's partition layout (29 November 2026), recorded
so that the question is not reopened: the
[layout tuning](#long-reverbs-and-zero-latency) above chose a largest block
of 8,192 frames and growth 4 on the Linux VM and left open whether Apple
silicon wants another value. Machine and build as in
[FFT-6](#pffft-accelerate-and-ooura-on-apple-silicon): Apple M5 Max,
`main` at 0.22.17, Release `-O3`, PFFFT 1.3.1 with NEON. Workloads: a 30 s
stereo reverb (1,440,000 taps of decaying noise at 48 kHz, two paths) and a
1.4 s stereo room correction (65,536 taps), through `HostProcessor` in
64-frame callbacks (period 1,333 µs), each layout forced with
`detail::force_partition_layout()`. jrp's sweep program and raw output stay
on his Mac; the figures are his summary.

**Uniform partitions, for comparison.** One block size `P` for the whole
30 s filter, so the latency is at least `P` and every `P / 64`th callback
does a whole block's transforms and multiply-adds at once:

| Block `P` | Latency at least | Partitions | CPU, % of one core | p99 callback, µs | p99.9 / longest, µs |
| ---: | ---: | ---: | ---: | ---: | --- |
| 256 | 5.3 ms | 5,625 | 11.00 | 614 | 636 / 690 |
| 1,024 | 21.3 ms | 1,407 | 3.22 | 693 | 749 / 1,079 |
| 4,096 | 85.3 ms | 352 | 0.89 | 691 | 792 / 1,013 |
| 8,192 | 170.7 ms | 176 | 0.53 | 2.7 | 875 / 2,629 |
| 16,384 | 341.3 ms | 88 | 0.31 | 1.0 | 899 / 1,388 |
| 65,536 | 1,365.3 ms | 22 | 0.15 | 1.0 | 18 / 1,496 |

From 8,192 frames up, the callback that carries the block takes longer than
the period: a dropout, as well as 171 ms or more of delay.

**The engine's layout.** Non-uniform blocks from 64 frames growing by 4 to a
largest block, the first 64 taps summed directly at Latency 0, every larger
block's work spread over the callbacks of its slack (the shipped layout is
the 8,192 row). CPU at five Latency settings; the 99th, 99.9th percentile
and longest callback at Latency 0; preparation; the engine's buffers; and
the number of partitions at Latency 0:

| Largest block | Latency 0 | 64 | 256 | 1,024 | 4,096 | p99 / p99.9 / longest at Latency 0, µs | Preparation, ms | Buffers, MiB | Partitions |
| ---: | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: | ---: |
| 256 | 12.37 | 12.31 | 11.15 | — | — | 206 / 296 / 349 | 5.0 | 44.1 | 5,630 |
| 1,024 | 3.42 | 3.44 | 3.25 | 3.26 | — | 62 / 116 / 162 | 5.5 | 44.1 | 1,418 |
| 4,096 | 1.14 | 1.06 | 1.02 | 0.97 | 0.90 | 24 / 55 / 129 | 6.8 | 44.5 | 369 |
| 8,192 (shipped then) | 0.76 | 0.69 | 0.61 | 0.63 | 0.60 | 20.5 / 26.2 / 43.0 | 7.5 | 45.0 | 195 |
| 16,384 | 0.51 | 0.47 | 0.42 | 0.39 | 0.36 | 42.8 / 47.6 / 69.4 | 8.9 | 45.8 | 111 |
| 32,768 | 0.44 | 0.39 | 0.35 | 0.33 | 0.29 | 51.5 / 118.5 / 140.9 | 9.1 | 48.0 | 69 |
| 65,536 | 0.39 | 0.36 | 0.32 | 0.29 | 0.25 | 38.7 / 191.5 / 230.2 | 9.9 | 51.0 | 51 |

At a largest block of 4,096 and Latency 4,096 every partition fell into one
whole-block stage (p99 700 µs); at 8,192 and Latency 4,096 the tail stayed
spread (p99 28.6 µs).

What the sweep shows:

- **A larger largest block lowers the mean and raises the peak.** One
  transform of twice the largest block cannot be split across callbacks, so
  the p99.9 callback rose from 26 µs at 8,192 to 48, 119 and 192 µs at
  16,384, 32,768 and 65,536. From 4,096 to 8,192 both improved (33% less
  CPU, p99.9 55 → 26 µs).
- **16,384 is the one step worth testing.** From 8,192 it cost 33% less CPU
  on the 30 s reverb (0.76 → 0.51% at Latency 0, 0.61 → 0.42% at 256) for
  0.8 MiB more and 1.4 ms more preparation, with a p99.9 of 48 µs, 3.6% of
  the period on this Mac. The next steps saved only 14 and 11% while the
  p99.9 rose 2.5 and 1.6 times. A slower x86-64 machine at 96 kHz in
  64-frame callbacks (667 µs) has a much smaller margin for one large
  transform, so PERF-49 measured there before the change
  ([on the x86-64 runners](#largest-block-on-the-x86-64-runners)).
- **Shorter filters do not reach the cap.** For the 1.4 s room correction
  the planner chose the same stages (direct 64, then blocks of 64, 256,
  1,024 and 4,096 frames) for every largest block from 4,096 to 32,768:
  0.26% of a core at Latency 0, 0.18% at 256, 0.15% at 1,024.
- **Growth 4 stays.** It cost less than growth 2 at every largest
  block (0.76 against 0.81% at 8,192; 0.51 against 0.58% at 16,384), as on
  the Linux VM: fewer intermediate stages, fewer transforms.
- **What Latency saves.** The tail uses the large blocks at every Latency,
  so raising it removes only the small early stages: 30 to 40% less CPU on
  the 1.4 s room correction (0.26 → 0.15%) and about 20% on the 30 s
  reverb (0.76 → 0.61% at 256), with little more beyond 256.
- **No partition setting and no measurement at load** (jrp's
  [decision](../project/decisions.md#plug-in-behaviour)): the planner
  (`Planner::best` in `portable/partitions.cpp`) already chooses the
  cheapest stages for each filter length and Latency at every load, and the
  offline engine already uses 65,536-frame blocks, having no callback
  deadline; the balance between mean cost and the largest callback depends
  on the host's buffer, rate, processor and other plug-ins, which neither
  the planner nor the noise estimate knows, and timing at load would vary
  with the machine's load and between sessions. Latency is the user's
  setting for this trade-off.

### Largest block on the x86-64 runners

PERF-49 (1 December 2026) measured a largest block of 8,192 against 16,384
frames where one 32,768-point transform has the least room: 96 kHz in
64-frame callbacks (667 µs), Latency 0, warm, on GitHub's `ubuntu-latest`
(AMD EPYC 9V74, 4 logical CPUs, GCC 15.2) and `windows-latest` (AMD EPYC
7763, MSVC 19.52) runners: Release builds of `main` at `30ca632` with
PFFFT 1.3.2 and the AVX2+FMA kernels, in Actions run 46767280045 of an
experiment branch (commit `2b81910`). Each job ran the
[supported workloads](#supported-workloads) four times on one machine, in the
order 8,192, 16,384, 16,384, 8,192, so that neither size had the machine
alone or first; three rounds each, so six results per size, of which the
medians are below ([rows](../benchmarks/2026-12-01-perf49-largest-block.csv),
only the 96 kHz, 64-frame, warm results; the experiment branch, not kept,
forced the layout through a `--largest` option of the workloads script). A first run without the pairing put each
size on a different processor model and was discarded.

| Workload | Linux CPU, ns/frame (8,192 → 16,384) | Linux p99, µs | Windows CPU, ns/frame | Windows p99, µs |
| --- | --- | --- | --- | --- |
| Stereo, 5.1 and 7.1 correction, 2-to-6 crossover | within 1% | unchanged | within 5% | unchanged |
| 7.1 matrix | 2,283 → 2,280 | 165 → 166 | 3,000 → 2,982 | 287 → 291 |
| Stereo reverb 10 s | 192 → 137 (−28%) | 31 → 48 | 246 → 207 (−16%) | 57 → 83 |
| Stereo reverb 30 s | 525 → 298 (−43%) | 48 → 48 | 504 → 344 (−32%) | 67 → 79 |
| Stereo reverb 60 s | 990 → 531 (−46%) | 81 → 58 | 909 → 551 (−39%) | 90 → 88 |
| True stereo reverb 10 s | 387 → 252 (−35%) | 43 → 54 | 430 → 340 (−21%) | 68 → 92 |
| True stereo reverb 30 s | 1,015 → 555 (−45%) | 84 → 66 | 944 → 604 (−36%) | 97 → 103 |
| True stereo reverb 60 s | 1,919 → 1,013 (−47%) | 145 → 87 | 1,763 → 997 (−43%) | 158 → 114 |
| 7.1 reverb 10 s | 902 → 605 (−33%) | 80 → 70 | 1,067 → 828 (−22%) | 116 → 121 |

- **Every reverb's p99 stayed well under the 50% ceiling (333 µs).** The
  worst at 16,384 was 121 µs (7.1 reverb on Windows). The 7.1 matrix, which
  does not reach the cap, is the costliest at either size: p99 291 µs on
  Windows, 87% of the ceiling, and 28.6% of a core there, over the 25%
  mean ceiling at either size, on a different processor from the runs of
  [again at 0.22.17](#again-at-02217-with-pffft).
- **Short reverbs' peaks rose and long ones' fell.** One transform of
  32,768 points cannot be split across callbacks, so the stereo and true
  stereo 10 s reverbs' p99 and p99.9 rose (stereo p99.9 37 → 61 µs on Linux, 79 → 112 µs on
  Windows); a 60 s reverb had fewer 8,192-frame partitions to sum, so its
  p99.9 fell (true stereo 157 → 97 µs on Linux, 210 → 148 µs on Windows).
- **Single callbacks above the period** (667 µs) were as rare at either
  size: 4 of 72 results at 8,192 and 2 of 72 at 16,384 on Windows, none
  on Linux; the shared runners' outliers, as in the
  [supported workloads](#supported-workloads).
- **Memory and accuracy.** Peak memory rose by at most 2 MiB. The direct
  double-precision oracle tests' worst error was 5.17 × 10⁻⁷ of the output
  peak (4.34 float epsilons) at both sizes.

The engine's largest block is 16,384 frames since (jrp's decision of
2 December 2026). The offline engine kept its measured 65,536-frame blocks,
now four times the largest real-time block rather than eight
([offline blocks](#offline-blocks)).

## Compiler flags on Apple silicon

jrp's measurement on his M5 Max (1 December 2026), of `main` at
`e31af0e` (0.22.58): `-O2`, the shipped `-O3`, and `-O3` with link-time
optimisation, each built with Apple Clang 21 and Accelerate for the
macOS 14 deployment target. Median processing time over six interleaved
rounds, Latency 0, 64-frame callbacks; lower is better. The raw files are
on jrp's Mac, not in the repository.

| Workload | `-O2` | `-O3` (shipped) | `-O3` + LTO |
| --- | ---: | ---: | ---: |
| Stereo room correction | 72.7 ns/frame | 72.7 | 75.7 |
| 2-to-6 crossover | 164.8 | 165.3 | 168.1 |
| 30 s stereo reverb | 185.9 | 185.6 | 187.0 |

- **No flag was consistently faster than `-O3`.** For the 30 s reverb the
  99th-percentile callback was 22.1 µs with `-O3`, 23.7 µs with `-O2` and
  22.2 µs with LTO. Over nine more engine workloads `-O2` and `-O3` were
  within 0.1% in geometric mean time.
- **The same accuracy.** All three builds passed the engine and host-report
  tests, with the same worst engine error of 3.61 × 10⁻⁷ of the output peak.
- **The x86-64 fallback.** The Intel Mac core, built with and without the
  AVX2 kernels (only `portable/kernels_avx2.cpp` given AVX2 and FMA), chose
  the baseline kernels under Rosetta and passed the engine and numerical
  comparison tests, as did the build without them. Older Intel and AMD
  machines themselves are not tested.
- **Decision.** jrp kept the release flags (`-O3`, no link-time
  optimisation) and the x86-64 baseline, with AVX2 and FMA only in the
  kernels chosen at run time; the release check now enforces the last
  (REL-29), and the Linux and Windows flags can be compared again with the
  [Workload measurements](../../.github/workflows/workloads.yml) workflow's
  "flags" run (PERF-65, [reproduce](#compiler-flags)).

## Compiler flags on the Linux and Windows runners

PERF-65's first [flags run](#compiler-flags) (1 December 2026, Workload
measurements run 46774458849 on `1d6b741`, PR #487's branch): Release
builds with PFFFT on the candidates' images, AMD EPYC 7763 runners with
4 logical CPUs, six interleaved rounds, 48 kHz, Latency 0, 64-frame
callbacks. Median mean time in ns a frame, then the median p99 callback in
µs; lower is better. Shared runners: differences of a few percent are
within their noise.

Ubuntu 22.04, GCC 12.3.0:

| Workload | `-O2` | `-O3` (shipped) | `-O3` + LTO |
| --- | ---: | ---: | ---: |
| Stereo room correction | 155.0, 26.6 | 109.0, 19.7 | 107.2, 19.6 |
| 2-to-6 crossover | 366.5, 38.5 | 231.5, 26.1 | 229.3, 26.0 |
| 30 s stereo reverb | 341.5, 49.2 | 283.2, 42.6 | 281.3, 42.2 |

Windows Server 2022, MSVC 19.44:

| Workload | `/O2 /Ob2` (shipped) | `/O2 /Ob3` | `/O2 /Ob2` + LTCG |
| --- | ---: | ---: | ---: |
| Stereo room correction | 136.2, 26.2 | 136.9, 26.3 | 135.6, 26.1 |
| 2-to-6 crossover | 286.1, 33.8 | 285.3, 33.8 | 290.8, 34.4 |
| 30 s stereo reverb | 332.9, 48.2 | 325.5, 48.6 | 328.9, 48.4 |

- **GCC needs `-O3`.** `-O2` was 1.2 to 1.6 times slower, as in
  October; link-time optimisation was 0.7 to 1.7% faster, within the
  runners' noise and not worth a release change on one run.
- **MSVC's options make no difference.** `/Ob3` and link-time code
  generation were within 2.3% of the shipped settings either way.
- **The same accuracy.** Every build passed the oracle tests with the same
  worst error: 4.13 × 10⁻⁷ of the output peak on Linux (layouts,
  AVX2+FMA) and 3.64 × 10⁻⁷ on Windows (history_validity, baseline).
- Each job took 4 to 6 minutes.

## Idle after the tail

EDGE-11's first candidate (18 November 2026): once silent input has
outlasted everything that can reach the outputs, `Engine::process` writes
zeros for each further silent chunk instead of convolving it, with output
bit-identical to processing the silence
([how it works](architecture.md#processing-data-flow), step 7). The
[plan](../project/plans/2026-11-06-edges-over-other-convolvers.md#2-savings-in-todays-engine)
asked for 50% less CPU on silent input with no p99 regression on music.
Kept: silent input after the tail costs 93 to 99% less, and music is
unchanged within the run-to-run spread. The saving is for silence after the
tail has ended only; normal playback costs what it did. These figures are
from Linux; on jrp's M5 Max (29 November 2026) silence after the tail cost
96 to 98% less ([FFT-6](#pffft-accelerate-and-ooura-on-apple-silicon)).
Windows is not yet measured.

Baseline: `main` at `b08fe37`. Candidate: the EDGE-11 branch after its
independent review. Both were built with the branch's `convolver_benchmark`
source, which gained `--silent`: it feeds silence for twice the filter
length plus 65,536 frames before timing. Machine: the 4-vCPU Intel Xeon
cloud VM at 2.10 GHz, Ubuntu 24.04, Clang 18.1, Release, Ubuntu FFTW
3.3.10, AVX2+FMA kernels. Each case runs at Latency 256 in 256-frame
callbacks, 1 s per run, for five rounds alternating baseline and
candidate. The table gives medians of the five runs, with the lowest and
highest run in brackets where the plan's music test needs the spread
([raw data](../benchmarks/2026-11-18-x86-edge11-idle.csv)).

| Case | Music, ns per frame | Music p99 callback, µs | Silence after the tail, ns per frame | Saving on silence | Silence p99 callback, µs |
| --- | --- | --- | --- | --- | --- |
| `mono_room` (4096 taps) | 14.9 → 14.9 | 5.9 [4.2–7.5] → 7.6 [6.7–8.7] | 15.2 → 1.1 | 93% | 7.2 → 0.3 |
| `room_stereo_4k` | 30.8 → 30.4 | 20.6 [15.4–36.7] → 19.0 [14.7–42.8] | 30.1 → 2.2 | 93% | 20.2 → 0.6 |
| `stereo_long` (65,536 taps) | 79.1 → 80.8 | 55.7 [54.8–64.0] → 59.7 [54.1–61.4] | 79.0 → 2.2 | 97% | 61.1 → 0.7 |
| `room_true_stereo_64k` | 130.0 → 126.8 | 80.1 [73.1–80.9] → 78.3 [70.0–83.4] | 125.3 → 2.2 | 98% | 75.2 → 0.6 |
| `room_crossover6_64k` (2 in, 6 out) | 182.9 → 188.8 | 94.5 [81.6–129.2] → 98.0 [91.8–116.7] | 182.3 → 2.3 | 99% | 89.3 → 0.6 |
| `room_reverb_512k` (11 s at 48 kHz) | 175.0 → 172.8 | 106.7 [104.6–127.7] → 111.5 [102.1–244.8] | 173.0 → 2.2 | 99% | 105.3 → 0.6 |

Before the change silence cost as much as music, since every block was
convolved. On music the candidate's medians move both ways, by at most 3%
in time per frame, and every p99 range overlaps the baseline's. The one
case whose candidate p99 runs were all above the baseline's median,
`mono_room`, was below it in an earlier run of the same comparison (4.5
against 4.7 µs), before the review's one-line change. The work added on
music is one test per 64-frame chunk of whether the input is zero, which
stops at the first nonzero sample, and one addition of +0 per output
sample. Valgrind counted instructions for 2,080 callbacks of 4096-tap
stereo and 2,320 of 65,536-tap true stereo, each count including the
filter's preparation, which now checks that its spectra are finite. The
counts rose by 0.2% and 0.5%.

The engine idles once the input has been silent for a structural bound
rather than the filter's mathematical tail, so it keeps processing for a
while after the tail. At 48 kHz and Latency 256 that is about 12 ms beyond
the latency and tail for 4096 taps, 250 ms for 65,536 and 0.5 s for an
11 s or 30 s reverb. Larger latencies lengthen it, to about 170 ms for
4096 taps and 340 ms for 65,536 at Latency 16384. The longest found is
just over 0.5 s (512k taps at Latency 64).

## Offline blocks

PERF-23 (26 November 2026): the noise estimate behind Gain mode Estimated
(`estimate_attenuation`) runs a convolution of ten filter lengths of noise
offline. Its engine asked for a latency near the filter length so that a
long filter would be summed in large blocks, which the uniform engine gave.
The non-uniform engine (PERF-2) capped its stages at 8,192 frames then (16,384
since PERF-49) and turns any
further latency into a plain delay, so a 30-second filter was summed as 176
partitions of 8,192 frames, and its whole spectrum was read again for every
block. The estimate now uses an offline engine whose stages grow to eight
times the largest real-time block, 65,536 frames
(`portable/offline_engine.hpp`; four times
since PERF-49 raised the real-time block, so still 65,536). Real-time
processing is unchanged. The figure changes by float rounding only: by at
most 0.0000016 dB below. PLUG-87 (8 December 2026) replaced the noise run
with a closed form and removed the offline engine.

Larger stages need more memory while the estimate runs, beside the playing
engine: longer input and output rings, and up to one more 65,536-frame
partition per path. One 65,536-tap path needs about 8 MiB more, and 512 such
paths about 232 MiB (accounted storage, from the independent review). A
filter that fits the real-time stages but not the larger ones within the
engine's storage limit, or the machine's memory, is estimated with the
real-time stages instead: slower, with the same figure up to float rounding. `native.engine`'s
`offline_blocks` case checks both, against the oracle.

Baseline: `main` at `7bd024f`. Candidate: the PERF-23 branch. Machine: the
4-vCPU Intel Xeon cloud VM at 2.10 GHz, Ubuntu 24.04, Clang 18.1, Release,
AVX2+FMA kernels. Each case ran
[`convolver_estimate_benchmark`](../../tests/native/benchmarks/estimate.cpp)
(stereo or true-stereo filters of decaying noise at 48 kHz) three times,
alternating baseline and candidate; the table gives the median. The Ooura
runs, the plug-ins' backend on Linux and Windows, ran twice each (the table
gives the mean) while a sanitizer build shared the machine, so read only
their ratio.

| Filter | FFTW, before → after | Ooura, before → after |
| --- | ---: | ---: |
| 65,536 taps (1.4 s) stereo | 42.7 → 44.2 ms | |
| 10 s stereo | 620 → 321 ms (1.9×) | 727 → 454 ms (1.6×) |
| 30 s stereo | 4,093 → 1,284 ms (3.2×) | 4,483 → 1,617 ms (2.8×) |
| 30 s true stereo | 7,682 → 2,013 ms (3.8×) | 8,389 → 2,731 ms (3.1×) |

Most of the gain is memory traffic: the filter's spectra are read once per
block, so eight times larger blocks read them an eighth as often. Short
filters gain nothing: a 65,536-tap filter, before summed as eight partitions
of 8,192 frames, is now one block of 65,536, at about the same cost (0 to
15% slower across runs, within this machine's noise). Everything else a plug-in does to load a 30-second stereo
filter took about 100 ms on the same machine (preparing the engine 49 ms,
the worst-case peak 12 ms, encoding the state 13 ms), so before PERF-23 a
load in Gain mode Estimated was mostly the estimate.

**A larger first block offline was not adopted** (PERF-32, 1 December 2026).
The offline engine kept the real-time first block of 64 frames, so the
estimate of a 30-second filter steps through its noise in about 225,000
pieces of 64 frames. A candidate gave it a first block of 64 times the
real-time one, at most the latency (4,096 frames for every filter above), so
it would step 4,096 frames at a time. It saved nothing: the work per frame
is the same whatever the step, and these latencies already make the planner
choose the same stages, so the transforms and multiply-adds did not change.
Under Callgrind the 10-second stereo estimate ran 2,268 million
instructions before and 2,269 million after. The same machine and build as
above (baseline `main` at `fcd4f46`), runs alternating, medians of three
(seven for true stereo):

| Filter | FFTW, before → after |
| --- | ---: |
| 65,536 taps (1.4 s) stereo | 46 → 39 ms |
| 10 s stereo | 291 → 296 ms |
| 30 s stereo | 1,154 → 1,157 ms |
| 30 s true stereo | 2,426 → 2,397 ms |

Every difference is within this machine's run-to-run spread (the 30 s
true-stereo runs ranged 2,180 to 2,770 ms), and the figures were identical
to ten digits. What remains of the estimate's time is the per-frame work
(mixing the input and reading the output rings, 28% of instructions), the
noise itself (14%) and the transforms and multiply-adds.

## Command-line renders

PERF-76 (13 December 2026): a file render without `--block-size`, planned
by estimate without wisdom, uses a latency of 16,384 frames, trimmed from the
output, unless every path's taps, without trailing zeros, fall within
Latency 0's direct sum (64 taps), which is exact, or 16,384 would pass the
storage limit. Measured planning stays at 0: planning the larger transforms
cost more than it saved (a 20,000-tap filter with 1 s of input took 11.3 s
with `--fft-plan patient` against 3.3 s at 0, in a sanitizer build), and
wisdom tuned before 2 December 2026 may lack them. Pipes stay at 0 so that
output starts without waiting for 16,384 input frames.
At Latency 0, the plug-ins' default, every tap before the first block's
result is due is summed directly and the small stages run on every 64-frame
step; offline nothing needs either. `--block-size 0` still gives the
plug-ins' output sample for sample.

Machine: the 4-vCPU Intel Xeon cloud VM at 2.10 GHz, clang++ 23.1, Release,
FFTW 3.3.10, AVX2+FMA kernels. Each render filtered 60 s of stereo noise at
48 kHz into a float WAV through a stereo filter of decaying noise; the time
is the whole command, reading and writing included, best of two runs (best of
three for the candidate).

| Filter | Latency 0 | 4,096 | 8,192 | 16,384 | 32,768 | 16,384 against 0 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 512 taps | 0.124 s | 0.079 s | 0.081 s | 0.084 s | 0.083 s | 1.5× |
| 4,096 taps | 0.183 s | 0.092 s | 0.092 s | 0.095 s | 0.094 s | 1.9× |
| 65,536 taps | 0.344 s | 0.170 s | 0.176 s | 0.145 s | 0.150 s | 2.4× |
| 1 s | 0.338 s | 0.159 s | 0.159 s | 0.148 s | 0.148 s | 2.3× |
| 30 s | 1.074 s | 0.784 s | 0.775 s | 0.652 s | 0.677 s | 1.6× |

A larger read and write chunk (16,384 frames rather than 4,096) gave
nothing further. Against `--block-size 0`, the largest difference in these
renders was 4.8e-7 to 7.6e-6, 127 to 130 dB below the output's peak
(`convolver --compare`).

jrp measured the PR's head (9728092) on macOS with Accelerate on 14 December
2026, Release builds, 60 s of stereo, seven alternating runs a case:

| Filter | Latency 0 | Default (16,384) | Speed-up |
| --- | ---: | ---: | ---: |
| 65 taps | 62.6 ms | 37.0 ms | 1.69× |
| 512 taps | 63.8 ms | 53.7 ms | 1.19× |
| 4,096 taps | 127.9 ms | 42.6 ms | 3.01× |
| 65,536 taps | 228.2 ms | 73.1 ms | 3.12× |

The rounding difference is about the size of the input's own float
rounding, so it is far below the output's peak only when the output is about
as loud as the input. A filter that cancels most of its input leaves it
closer: a 4,096-tap moving average (taps of 1/512) fed a 0.5-amplitude
12 kHz tone for 1 s has an output peak of 0.00122, 52 dB below the input's,
and the two renders differed by 5.2e-8, 87 dB below that peak (Linux, FFTW,
sanitizer build; jrp found 86.5 dB on macOS with 5.3e-9 absolute).

## Many estimates at once

PLUG-87 (8 December 2026) removed the searches this section measured:
every load now finds the estimate in closed form, on the thread that loads
the filter, so nothing searches in the background or queues for a slot.
The evidence is kept as it was measured.

PERF-54 (2 December 2026): opening a project whose instances are all in
Gain mode Estimated, each with a different long filter, starts every
instance's search at once, each on its own thread (PLUG-74), each holding a
scaled copy of its filter and an offline engine. Audacity makes fresh
instances at every Play, so a project of more filters than the figure cache
keeps (eight) may search again at every Play.
`convolver_estimates_at_once_benchmark` (`tests/native/benchmarks/estimates_at_once.cpp` before PLUG-87)
loads one stereo 30 s filter of decaying noise per instance, one after
another as a host restores them, starts each search, and times the last
estimate; then it plays twice with fresh instances. Machine: the 4-vCPU
Intel Xeon cloud VM at 2.10 GHz, Ubuntu 24.04, Clang 18.1, Release, FFTW
with AVX2+FMA kernels and estimated plans, the default (PFFFT, the Linux
plug-ins' backend, could not be downloaded there), `main` at `1a63699`.
Four, eight and sixteen filters in Estimated ran three times and the table
gives the median; one filter, Manual and the two later Plays ran once (the
Plays' mean) ([rows](../benchmarks/2026-12-02-perf54-estimates-at-once.csv);
the `run` column was added to the program's output).

| Filters | Last estimate | Host's loads | Peak memory | In Manual | At each later Play |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 1.23 s | 23 ms | 88 MiB | 37 MiB | cached, 18 ms |
| 4 | 1.45 s | 93 ms | 346 MiB | 109 MiB | cached, 61 ms |
| 8 | 3.01 s | 200 ms | 668 MiB | 197 MiB | cached, 116 ms |
| 16 | 6.74 s | 925 ms | 1,312 MiB | 372 MiB | 16 searches, 6.3 s |

- **Searches running together add about 59 MiB per instance** for a 30 s
  stereo filter: the peak resident memory in Estimated less that in Manual,
  per instance (51 MiB for a single filter). Each search holds an offline
  engine, and a scaled copy of the filter (11 MiB) until that engine is
  built, so removing the copy lowers the peak only as far as the searches'
  preparations overlap. Sixteen at once peaked 940 MiB above the same
  instances in Manual.
- **Running them all at once does not bring the last estimate sooner.**
  The searches share the 4 vCPUs: four took 1.45 s, eight 3.0 s and
  sixteen 6.7 s, where four at a time would take about 4 × 1.45 = 5.8 s
  for sixteen (an extrapolation, not measured). Meanwhile the host's
  own loading slowed: sixteen loads took 925 ms beside the searches against
  328 ms in Manual.
- **Past eight filters the cache helps only some fresh instances.** With
  sixteen 30 s filters both Plays searched all sixteen again (6.3 s of all
  4 vCPUs); with eight or fewer every Play took the cached figures. Between
  the two, estimates reach the cache in the order they finish, so the hits
  depend on timing: in the independent review's shorter runs, nine filters
  of 3 s searched 3 and then 7 again, twelve searched 12 and then 9.

### With a larger cache and a limit on searches

PERF-54's remedies (2 December 2026): the figure cache keeps 64 filters
rather than eight, and the estimators' threads run no more searches at once
than there are processors (four here), the rest waiting queued. The same
benchmark ran three times, alternating a build of the branch before the
remedies (`a518e6c`) with one after, on the same 4-vCPU VM (restarted
since the runs above, and slower: one search took 1.35 s rather than 1.23);
the table gives the medians
([rows](../benchmarks/2026-12-02-perf54-remedies.csv)). Both builds' benchmark
hands each filter to the instance as a host does; the runs above copied it
once more, which added 11 MiB a filter while it loaded (jrp's review): in
Manual (run once with the build after; the last rows), sixteen filters now
peak at 356 MiB, one at 26.

| Filters | Last estimate | Host's loads | Peak memory | Next Play |
| ---: | ---: | ---: | ---: | ---: |
| 4 | 1.72 → 1.71 s | 91 → 80 ms | 296 → 297 MiB | cached either way |
| 8 | 3.47 → 3.10 s | 297 → 162 ms | 619 → 437 MiB | cached either way |
| 12 | 5.18 → 4.73 s | 526 → 300 ms | 941 → 579 MiB | 10 or 11 searches, 4.2 s → cached, 0.13 s |
| 16 | 6.65 → 6.26 s | 882 → 521 ms | 1,263 → 722 MiB | 16 searches, 7.0 s → cached, 0.19 s |

- **The last estimate comes no later** (6 to 11% sooner from eight
  filters up), as expected with the processors busy either way.
- **The host's own loads took 41 to 46% less time** from eight filters up,
  as the searches no longer crowd them out.
- **Peak memory fell by 29 to 43%** from eight filters up. It stays above
  four searches' worth (about 590 MiB for sixteen) because memory a
  finished search freed stays resident for the next one, as the allocator
  keeps it.
- **A later Play takes the cached figures** with twelve or sixteen filters,
  where it searched again for 4 to 7 s of all four processors.
- **These filters are all different.** Since jrp's review, a search that
  finds another instance searching for the same filter gives its slot back
  while it waits, so a project with repeated filters is not held up behind
  the duplicates; `native.host`'s `estimates_limited` checks it.

## One filter shared by several paths

PERF-35 (7 December 2026): paths whose impulses hold the same bits up to
their last nonzero tap share one prepared filter, its partition spectra and
directly summed taps, as a mono filter played on each channel of a wider
track does ([how it works](architecture.md#processing-data-flow), step 4).
Output is bit-identical. Each channel keeps its own input history, which is
as large as the filter's spectra, so the engine holds about one set of
spectra more than the channel count instead of twice the channel count:
memory falls by less than the channel count. Paths with different filters
are unchanged.

Baseline: `main` at `052e262`. Candidate: the PERF-35 branch. Both were
built with the branch's `convolver_callback_benchmark` source, which gained
`--layout each` (one mono filter laid out on each channel by
`HostProcessor`, as the plug-ins play it) and a `prepared_mib` column (the
heap the processor holds once prepared, from glibc's `mallinfo2`). Machine:
a 4-vCPU Intel Xeon cloud VM at 2.30 GHz, Ubuntu 24.04, Clang 18.1,
Release, PFFFT 1.3.2 (the Linux and Windows plug-ins' FFT), AVX2+FMA
kernels. A 30 s filter at 48 kHz (1,440,000 taps of noise), Latency 0,
64-frame callbacks, 2 s per run, five rounds alternating baseline and
candidate. The table gives medians of the five runs: preparation from the
`startup` scenario, callbacks from `warm`
([raw data](../benchmarks/2026-12-07-perf35-shared-filters.csv)).

| Channels | Filter | Preparation, ms | Prepared heap, MiB | Warm, ns per frame | Warm p99 callback, µs |
| --- | --- | --- | --- | --- | --- |
| 1 | mono | 16.5 → 16.3 | 23.1 → 23.1 | 111 → 108 | 54.5 → 54.2 |
| 2 | mono on each channel | 35.0 → 24.4 | 45.5 → 34.5 | 216 → 214 | 73.8 → 74.2 |
| 2 | a different filter per channel | 20.6 → 20.5 | 45.5 → 45.5 | 225 → 225 | 75.3 → 77.1 |
| 8 | mono on each channel | 158 → 80 | 180 → 103 | 1,364 → 1,146 | 162 → 146 |
| 8 | a different filter per channel | 137 → 126 | 180 → 180 | 1,334 → 1,275 | 155 → 153 |

On eight channels a mono filter prepares in half the time and holds 43%
less, and its callbacks cost 16% less, since the multiply-adds read one
filter's spectra instead of eight. On two channels the saving is a third of
the preparation and a quarter of the memory, with callbacks unchanged within
the spread. The different-filter rows change only within the run-to-run
spread (the eight-channel candidate's runs span 1,132 to 1,397 ns per frame).
Before the change, a mono filter on each channel took longer to prepare than
different filters, because `on_each_channel` copies the taps for each
channel first; that copy remains, only while preparing.

The filter's own spectra and their transforms fall by the channel count,
eight sets to one, but the totals cannot: each channel's input history is
allocated and cleared as before, and is as large as the spectra, and the
per-channel tap copy remains. The independent review timed the parts on the
same machine with FFTW: the copy took about 13 ms of an eight-channel
preparation, and building the shared eight-channel engine took 53 ms
against 16 ms for one channel, most of the difference the histories and
comparing the copies. Removing the copy would mean preparing straight from
the mono filter, a change to how `HostProcessor` lays a filter out, worth
doing only if a measurement shows the 13 ms matters.

The same change skips a delay line of zero frames. Against the branch
without that skip (filter sharing in both), with a 4,096-tap mono filter on
eight channels (Latency 0, 64-frame callbacks, `warm`, six alternating
rounds of 2 s), warm callbacks cost 202 → 198 ns per frame (medians), lower
in every round ([raw data](../benchmarks/2026-12-07-perf35-zero-delay.csv)).

## Finding shared filters

PERF-78 (14 December 2026). With 1,024 distinct filters, finding a match by
binary search saved 0.92 ms of engine preparation on a published Eigenmike
matrix. All 16 pairs favoured the change. The whole command took 1.7% less
time. The small binaural case cost an extra 71 ns to prepare. This change
does no work during playback.

| Filter | Inputs × outputs | Taps per path | Preparation, ms | Whole command, ms |
| --- | --- | ---: | ---: | ---: |
| KEMAR | 5 × 2 | 128 | 0.00255 → 0.00262 | 5.96 → 6.03 |
| Eigenmike first order | 32 × 4 | 1,024 | 0.272 → 0.270 | 15.89 → 15.80 |
| Eigenmike surround | 32 × 6 | 2,048 | 1.288 → 1.277 | 27.07 → 27.02 |
| Eigenmike third order | 32 × 16 | 2,048 | 3.593 → 3.409 | 58.85 → 58.57 |
| Eigenmike cardioid | 32 × 32 | 2,048 | 7.792 → 6.873 | 111.59 → 109.69 |
| Synthetic mono on eight channels | 8 × 8 diagonal | 48,000 | 0.255 → 0.255 | 17.64 → 17.63 |
| Synthetic noise | 32 × 32 | 2,048 | 7.764 → 6.894 | 110.55 → 109.40 |
| Synthetic noise after 480 zeros | 32 × 32 | 2,048 | 38.131 → 7.418 | 142.18 → 109.76 |

Every Eigenmike path starts with a nonzero sample. If many impulses start
with the same long stretch of silence, each comparison reads more samples
and avoiding comparisons matters more, as the last two rows show.

**Sources.** Angelo Farina's X-volver Filter-Matrices/Eigenmike archive,
retrieved 14 December 2026. In table order, `1Order-Ambisonics-encoding.wav`,
`Surround-51-Type1-OSX.wav`, `Ambisonic-3rdOrder-OSX.wav` and
`Matrix-32x32-4thOrderCard-2048-OSX.wav`. Each WAV channel holds one
output. Split the 48 kHz float data into 32 equal consecutive blocks,
one multichannel WAV per input. In the `.cfg`, route each input through
each of its WAV channels to the corresponding output at unity gain,
in input order. Rejoining the sample bytes reproduced the original data.

The five-input layout uses Bill Gardner and Keith Martin's MIT Media Lab
*HRTF Measurements of a KEMAR Dummy-Head Microphone* (1994), `compact.zip`,
at 44.1 kHz. Use the two ear channels at zero elevation and azimuths
30°, 0° and 110°, swapping ears for the two mirrored positions. The
routing is ours. The three synthetic controls use 48 kHz PCM16 noise.

**Method.** Apple M5 Max, macOS arm64, AppleClang 21, Release, Accelerate,
`0c81d257` → PR #671. Medians of 16 alternating pairs after two warm-up
pairs ([raw times](../benchmarks/2026-12-14-perf78-filter-lookup.csv)).
Time construction of `Engine(config, 0)` from a decoded configuration,
excluding destruction. After one untimed construction, average 200, 10,
6, 3, 2, 20, 2 and 2 constructions per observation in table order.
Separately time a fresh CLI process rendering 100 ms of low-level PCM16
noise to raw float at the same latency, including file I/O. The complete
outputs matched byte for byte in every pair.

## Staggered instances

PERF-55 (7 December 2026): every block size's last spread boundary falls
on the same 64-frame callback, the one before each largest-block boundary,
so an instance's costliest callbacks come once per largest block, and
instances that start together have them on the same callbacks. Each
`HostProcessor` now starts its engines' schedules at a point set by its
place among the processors living at that moment, a multiple of 64 frames
within the largest block
([how it works](architecture.md#processing-data-flow), step 8). The first,
or only, living instance is not shifted, so it plays exactly as the command
line does; others, and a lone instance after a Latency change, differ by
float rounding only, since the shift matches having played that much
silence first.

Baseline: the PERF-35 branch at `3c3cc91`. Candidate: the PERF-55 branch.
Machine: the 4-vCPU Intel Xeon cloud VM at 2.30 GHz of
[one filter shared](#one-filter-shared-by-several-paths), Clang 18.1,
Release, PFFFT 1.3.2. Each instance played a stereo filter of noise
(65,536 taps, as room correction) or a 30 s stereo reverb (1,440,000 taps
fading at 35 dB a second), one path per channel, at Latency 0. All
instances ran in series on one thread once every period of real time, as a
host's audio thread does, for 4 s a run, three rounds alternating baseline
and candidate. The table gives medians of the three rounds for the time of
one callback of all the instances
([raw data](../benchmarks/2026-12-07-perf55-staggered-instances.csv), from the
prototype the repository's `convolver_instances_benchmark` came from).

| Instances | Filter | Callback, frames | p99 callback, µs | p99.9, µs | Longest, µs | Mean, ns per frame and instance |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | correction | 64 | 38 → 41 | 84 → 104 | 187 → 299 | 193 → 181 |
| 8 | correction | 64 | 293 → 164 | 525 → 308 | 1,711 → 1,538 | 188 → 175 |
| 16 | correction | 64 | 561 → 323 | 867 → 440 | 2,043 → 611 | 196 → 176 |
| 32 | correction | 64 | 1,031 → 665 | 1,422 → 2,132 | 2,407 → 4,718 | 177 → 203 |
| 1 | 30 s reverb | 64 | 114 → 114 | 160 → 185 | 311 → 464 | 397 → 394 |
| 8 | 30 s reverb | 64 | 917 → 432 | 1,263 → 840 | 3,545 → 1,920 | 386 → 435 |
| 8 | 30 s reverb | 128 | 1,124 → 706 | 1,394 → 1,421 | 2,001 → 3,498 | 376 → 386 |

The period is 1,333 µs at 64 frames and 2,667 µs at 128. Staggering lowered
the p99 of every many-instance row, in every round: by 35–53% at 64 frames
and 37% at 128. A lone instance is unchanged within the spread, since its
schedule is not shifted. The p99.9, the longest callback and the mean
moved both ways between rounds on this shared machine, so they show no
effect either way; the 32-instance rows' worse p99.9 and longest came from
two of the three candidate rounds. The repository's benchmark gave the same
picture in a second run, with three more alternating rounds: 32
correction instances 1,130 → 689 µs p99 and 11 → 7 late callbacks in 4 s,
eight reverbs 1,079 → 456 µs and 9 → 3 late, with the mean 195 → 200 and
476 → 459 ns per frame
([raw data](../benchmarks/2026-12-07-perf55-instances-benchmark.csv)).

A lone instance's costliest callback is set by its largest transforms,
which staggering cannot move. A prototype that finished each block size's
spread work a different number of boundaries early lowered a lone 30 s
stereo reverb's costliest callback position (the mean over 4 s of each
position in the largest block) at 64 frames by 9% in six alternating
rounds, medians 99.9 → 90.7 µs, while the median of each round's mean
callback rose from 16.5 to 18.3 µs (lower in two rounds) ([raw data](../benchmarks/2026-12-07-perf68-early-finish.csv)); a
first run of three rounds that morning, not kept, gave 96–102 → 78–81 µs.
It changes the command line's output by float rounding too.

A simpler rule, tried on 13 December 2026, does each spread unit (a
transform, or a run of partitions) once half its cost is due rather than
all of it, so that a stage's last inverse transform no longer always waits
for the boundary before the next block. In the engine's own cost weights
over 4,096 callbacks of 64 frames (deterministic, from the PERF-2 work
probe), it lowered the costliest callback of a lone 30 s stereo reverb by
16% at Latency 0 and 12% at 256, of a 10 s reverb by 18%, and of an
eight-channel room correction by 11%, but raised a stereo room
correction's by 2% at Latency 0 and 17% at 256, where another stage's
transform now lands with the largest one; the mean is unchanged, and the
reverbs' p99 rose by about 1%
([cost model](../benchmarks/2026-12-13-perf68-cost-model.csv)). Timed on
the Linux cloud VM (PFFFT 1.3.2, Clang 23, Release, alternating rounds of
8 s), the 30 s reverb's costliest callback position fell 13%, medians of
six rounds 153.7 → 134.2 µs, with the mean 24.9 → 24.5 µs and the p99
122.6 → 121.0 µs; the stereo room correction's rose 37.0 → 49.0 µs, medians
of twelve noisy rounds
([raw data](../benchmarks/2026-12-13-perf68-half-cost.csv)). A lone
instance's p99 cannot fall much under any placement, since it is set by
the largest stage's transforms, each one indivisible unit. Neither design
is in the engine. A third, which moves whole transforms and keeps the
output bit for bit, is:
[avoiding simultaneous transforms](#avoiding-simultaneous-transforms).

## Avoiding simultaneous transforms

**Result:** letting the largest stage do a transform one 64-frame boundary
early when the model predicts a lower peak (PERF-68)
lowered a lone instance's busiest recurring 64-frame callback by 3.8–22% in nine of
twelve workloads with PFFFT and with FFTW on Linux, left the other three
within 1.5% (medians of four trials), kept the mean time per callback within −0.2% to +1.0%, and
left the output the same bit for bit.

Measured on 16 December 2026 on a 4-core Intel Xeon cloud VM at 2.30 GHz
(no SMT), Clang 23 Release builds of PFFFT 1.3.2 (SSE) and Ubuntu's FFTW
3.3.10, AVX2+FMA kernels, Latency 0 unless stated, 64-frame callbacks,
pinned to one core.

**Why.** At the end of each largest block, the engine's spread stages can
all reach a large transform on the same callback. The first version of
this change (PR #686, 15 December 2026) moved one of the largest stage's
transforms a boundary early whenever that stage had a spare share, but its
test ignored the work the smaller stages had already done on the callback.
For a 2-to-6 crossover it moved 12 of 28 transforms onto the busier
callback, and jrp measured that crossover 4.7% (Accelerate) and 9.6%
(PFFFT) worse on his M5 Max although the engine's cost model predicted
3.2% better. The engine now records the smaller stages' work for one cycle
of the second-largest block (it repeats with that period), predicts the
largest stage's own share of the next boundary, and moves a transform only
when this boundary with the transform stays below the next
([processing data flow](architecture.md#processing-data-flow)). In the cost model no
callback then rises above the larger of itself and the next. The total FFT
and multiply-add weights stay the same. The original rule also charged
for a copy when deciding whether to move an inverse. Writing directly to
the spent sum removes that charge. `native.engine_stress` checks both
properties and that the output is unchanged, for four workloads including
that crossover. The comparison is
between neighbouring 64-frame boundaries, so it holds only when each host
call is at most 64 frames: the independent review found that in 192-frame
calls the first version of this rule made a crossover's busiest call 8.7%
heavier in the cost model. In longer calls the engine keeps the old
schedule, and the test checks that for 128-, 192- and 256-frame calls.

**Method.** `convolver_callback_peaks_benchmark` plays each workload
through one engine, alternating schedules every 256 callbacks. Even
cycles use the original schedule and odd cycles the corrected one.
The engine storage is shared. Each schedule uses its own output buffer.
See the [Mac controls](#tracing-the-mac-regressions) for a check with
balanced order and a shared buffer. Each callback is timed with the
steady clock. The busiest recurring position is the highest, over the 256
positions, of the median time at that position over 192 cycles of each
schedule; the mean covers every callback. Four trials alternated the two
backends ([raw data](../benchmarks/2026-12-16-perf68-peaks.csv)). The
cost-model column is the same benchmark's `--model` run, which also feeds
two engines the same input and requires the same output bits.

Busiest recurring position in µs, before → after (median change of four
trials), and the median change in mean time per callback:

| Workload | Latency | Cost model | PFFFT busiest | PFFFT mean | FFTW busiest | FFTW mean |
| --- | ---: | ---: | --- | ---: | --- | ---: |
| Stereo, 2,048 taps | 0 | 0% | 3.3 → 3.3 (−0.2%) | +0.2% | 4.0 → 4.0 (−0.1%) | +0.0% |
| Stereo correction, 65,536 taps | 0 | −15.8% | 19.0 → 16.7 (−13.5%) | +1.0% | 19.3 → 18.4 (−8.6%) | +0.1% |
| Stereo correction, 65,536 taps | 256 | −5.4% | 15.5 → 14.0 (−10.1%) | +0.8% | 19.0 → 15.5 (−17.2%) | +0.9% |
| 2-to-6 crossover, 65,536 taps | 0 | −8.6% | 24.3 → 24.6 (+0.4%) | +0.3% | 26.4 → 26.0 (−1.4%) | +0.8% |
| 6×6, 6 paths, 65,536 taps | 0 | −11.6% | 28.6 → 27.8 (−4.0%) | +0.4% | 29.8 → 28.6 (−3.8%) | +0.2% |
| 8×8, 8 paths, 65,536 taps | 0 | −12.8% | 36.4 → 29.5 (−16.6%) | +0.2% | 37.2 → 30.9 (−16.3%) | +0.5% |
| 8×8, 64 paths, 65,536 taps | 0 | 0% | 179.7 → 181.9 (+0.1%) | +0.2% | 190.4 → 189.4 (+0.2%) | +0.2% |
| Stereo reverb, 10 s | 0 | −20.0% | 85.8 → 70.3 (−16.4%) | +0.3% | 102.8 → 87.7 (−16.0%) | −0.1% |
| 2-to-6, 10 s | 0 | −14.9% | 95.8 → 85.4 (−11.8%) | +0.3% | 109.7 → 96.0 (−13.1%) | −0.2% |
| Stereo reverb, 30 s | 0 | −16.8% | 83.9 → 65.5 (−22.0%) | +0.3% | 96.8 → 78.2 (−18.9%) | +0.2% |
| Stereo reverb, 30 s | 256 | −17.2% | 79.8 → 62.6 (−22.2%) | −0.2% | 97.8 → 79.3 (−18.5%) | +0.0% |
| True stereo, 30 s | 0 | −19.5% | 85.1 → 73.8 (−13.4%) | +0.2% | 92.9 → 77.7 (−16.4%) | +0.1% |

"Stereo" filters have two paths, one for each channel; the 64-path 8×8
matrix and the true-stereo reverb (four paths) route every input to every
output. Changes of a few tenths of a percent are within the spread between
trials.

The 2-to-6 crossover's peak did not fall, although the model predicted
8.6%. Its costliest positions in the model did halve, but other positions,
which the model puts 9% lower, took as long on this machine, and no
transform can move off them. It no longer rises either. An earlier run
that used two engines, one for each schedule, gave similar peaks except
for the 8×8 matrix, but its means differed by up to 20% between engines
doing the same work, so the comparison now uses one engine.

**The direct filter.** An earlier version of this pull request also
changed the AVX2 kernel's direct sum. That change was split out as PERF-81
and is measured in [the direct sum of full chunks](#the-direct-sum-of-full-chunks).

To repeat the comparison locally, configure a Release build with
`-DCONVOLVER_BUILD_BENCHMARKS=ON` and the FFT backend to test, then:

```sh
cmake --build build --target convolver_callback_peaks_benchmark
build/convolver_callback_peaks_benchmark --model
build/convolver_callback_peaks_benchmark --cycles 384
```

### Hosted callback comparisons

Use the [Workload measurements](../../.github/workflows/workloads.yml)
workflow with `peaks` selected. For example, on the PERF-68 branch run

```sh
gh workflow run workloads.yml --ref perf/68-peaks -f peaks=true -f rounds=4
```

After the branch is merged, omit `--ref perf/68-peaks`. Each job builds
the core in Release mode, checks the engine and stress tests and runs
`--model` for sample equality. The model checks the two schedules on
identical inputs. Its cost weights stay out of the timing data. Each timed
trial uses the same 384-cycle method as above. The
[driver](../../tests/native/benchmarks/callback_peaks.py) writes the
per-workload medians to the job summary. Each `peaks-*` artifact holds
`configure.txt`, `tests.txt`, `model.csv`, `trials.csv` and `summary.md`
for a successful job. The times are in nanoseconds. A failed check stops
that job before timing. The results describe a single engine at 48 kHz
with 64-frame callbacks. A shared runner cannot tell us whether a live
host meets each deadline.

The [initial 11-job matrix](https://github.com/jrp2014/convolver/actions/runs/49817560845)
used commit `ffeebea` on 16 December 2026. See the
[raw trials](../benchmarks/2026-12-16-perf68-hosted.csv) for each run,
including successful jobs from earlier attempts. The runner column
names the image, target
and backend. Each row records the two schedules on one workload in one
trial. The percentage change is 100 × (after / before − 1), so a negative
number means faster.

For each workload, take the median of the four paired percentage
changes. The first four columns of figures below give the median across
the twelve workloads. The last gives just the busiest recurring callback
for the 65,536-tap 2-to-6 crossover that regressed on the M5 Max with
the earlier scheduler.

| Runner | FFT | Peak % | Mean % | p99 % | p99.9 % | Crossover peak % |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Linux ARM64 | FFTW | −12.8 | +0.1 | −5.8 | −7.7 | −8.9 |
| Linux ARM64 | PFFFT | −14.0 | +0.2 | −2.1 | −7.0 | −7.1 |
| Linux x64 | FFTW | −12.5 | +0.2 | −3.7 | −5.4 | −5.8 |
| Linux x64 | PFFFT | −13.0 | +0.2 | −1.6 | −5.1 | −3.8 |
| Windows ARM64 | PFFFT | −12.5 | +0.3 | −4.0 | −3.8 | −4.1 |
| Windows x64 | PFFFT | −15.3 | +0.1 | −8.5 | −12.2 | −9.2 |
| Windows x86 | PFFFT | −15.6 | +0.1 | −7.8 | −15.1 | −8.9 |
| macOS ARM64 | Accelerate | −12.8 | −0.8 | −3.7 | −3.9 | −1.1 |
| macOS ARM64 | PFFFT | −11.2 | +0.4 | −3.9 | +0.8 | −2.3 |
| macOS Intel | Accelerate | −14.0 | +0.5 | −6.7 | −2.5 | −0.6 |
| macOS Intel | PFFFT | −11.9 | −0.9 | −4.4 | −2.9 | −6.2 |

**All 11 jobs passed** the three native tests and bit comparison.
The 528 timed rows give 132 workload and backend comparisons. Across
those 132 medians, the recurring peak fell 13.3%, mean time rose 0.2%,
p99 fell 4.3% and p99.9 fell 5.0%. Using the same 1.5% band as above
to describe the spread, 107 peaks fell by more than 1.5% and 25 were
within the band. None rose by more than 1.5%. This band describes the
data and is not a threshold for accepting the change.

**Nine p99s and seven means rose by more than 1.5%, all on macOS.**
On the Intel Mac with Accelerate, the full 8×8 matrix's p99 rose 13.9%
even though the model predicts no moves for it. The eight-channel
correction with one path per output had a higher mean in all three runs
(+1.9%, +3.3%, +6.7%). With PFFFT on Intel macOS the six-channel
correction's p99 rose 10.9% and 7.1% in the two completed runs.
Check these on a quiet Intel Mac before attributing them to the scheduler.

The Apple silicon runner reported a virtual M1. The original M5 Max
crossover peak regression did not recur there. However, the crossover's
**mean** with Accelerate rose in 9 of 12 individual trials. The three
runs' median changes were +0.2%, +1.8% and +4.8%. For the 30 s stereo
reverb at Latency 0 with PFFFT the mean changed by +2.4%, +2.2% and
−1.1%, while the peak and p99 fell in all three runs. Both workloads are in the
[M5 Max comparison](#m5-max-scheduler-results). This experiment compares schedules within Convolver.
It does not measure the remaining p99 gap against Zita.

The [first run](https://github.com/jrp2014/convolver/actions/runs/49814556585)
and [repeat](https://github.com/jrp2014/convolver/actions/runs/49815703036)
used the same engine. The first required the engine and stress tests,
and subsequent runs also required the standalone FFT test. Two build
choices matter when reproducing this result.

- Windows ARM64 with MSVC 19.52 and PFFFT 1.3.2
  [failed 34 of 70 engine cases](https://github.com/jrp2014/convolver/actions/runs/49814556585/job/153480258701)
  in the small test layouts. The stress test passed. The Windows ARM64
  timings in those runs used ClangCL, which passed all three tests. The same failures
  [recurred without PERF-68](https://github.com/jrp2014/convolver/actions/runs/49823073207/job/153510549542).
  [PR #691](https://github.com/jrp2014/convolver/pull/691) fixed the [short transforms](fft-backends.md#windows-arm64-and-msvc-1952).
- On Linux ARM64, Ubuntu's FFTW 3.3.10 exceeded the 300 s engine test
  limit [twice](https://github.com/jrp2014/convolver/actions/runs/49815703036/job/153484294099).
  The second run's stress and FFT tests passed. For the 11-job run we
  built upstream FFTW 3.3.11 in single precision with NEON and the ARMv8 timer,
  keeping the same test and timeout. The test finished in 2.08 s.
  Both the build options and library version changed.

As a separate [local check](../benchmarks/2026-12-16-perf68-epyc.csv),
a Linux VM on an AMD EPYC 9V74 ran the same four trials on CPU 4
(GCC 14.2, Release, engine at `abc65a4`). The median peak change across
workloads was −13.1% for PFFFT and −8.1% for FFTW. The corresponding
p99 changes were −2.5% and −2.7%. Individual means varied more than the
peaks. The crossover's peak fell 8.9% with FFTW but its mean rose 5.5%.
These trials are separate from the GitHub figures.

#### Visual Studio 2022 and 2026 on Windows

The [expanded run](https://github.com/jrp2014/convolver/actions/runs/49822498793)
on 16 December 2026 at `6843bd8` adds VS 2026 x64 and Win32 beside
the two VS 2022 builds used for the Windows packages. Each Windows job
builds PFFFT 1.3.2. This run used ClangCL on Windows ARM64. See the
[raw trials](../benchmarks/2026-12-16-perf68-vs.csv) for the CPU,
compiler and all four trials of each workload on all platforms.

| Target | Visual Studio | MSVC | Peak % | Mean % | p99 % | p99.9 % | Crossover peak % |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| x64 | 2022 | 19.44.35230 | −16.3 | +0.3 | −8.3 | −15.6 | −8.9 |
| x64 | 2026 | 19.52.37029 | −15.1 | +0.1 | −5.5 | −7.8 | −9.6 |
| Win32 | 2022 | 19.44.35230 | −15.7 | +0.1 | −8.0 | −9.9 | −9.1 |
| Win32 | 2026 | 19.52.37032 | −15.6 | +0.1 | −4.9 | −8.4 | −9.1 |

All four MSVC builds passed the engine, stress, FFT and bit checks. In
each build the recurring peak fell by more than 1.5% in nine of twelve
workloads. The other three were within 1.5%. No workload's mean or p99
rose by more than 0.7%. For the short filter on VS 2026 x64, p99.9 rose 3.2%.
The percentages compare schedules inside each build.
GitHub supplied different Windows images and two EPYC models,
so these data do not isolate the effect of changing compiler. The
[release compiler choice](build.md#compilers-and-ci-machines) is unchanged.

Across all 13 jobs (624 trials, 156 workload medians), the median
recurring peak fell 13.2%, p99 fell 4.7% and mean time rose 0.2%.
Of those peaks, 125 fell by more than 1.5%, 30 stayed within 1.5%
and one rose 1.7% (Intel macOS, Accelerate, the full 8×8 matrix).
The virtual M1 also merits a repeat on hardware. With Accelerate
the mean rose 6.5% for 65,536-tap stereo correction at Latency 0.

#### Tracing the Mac regressions

The [M5 Max review](https://github.com/jrp2014/convolver/pull/686#issuecomment-7752152040)
and the later hosted runs measured different scheduler revisions and
different symptoms. The former found a higher **recurring peak** for the
crossover. The hosted runs raised questions about **mean time and p99**
with the corrected rule. See the
[investigation notes](https://github.com/jrp2014/convolver/pull/686#issuecomment-7776039460).

**Where work moved.** A local trace replayed the predicate from
`2957fad` and the one in `d988337` on the same engine, counting moves in
`advance` after warm-up. For each move it compared the larger of the two
adjacent weights before and after. The first rule made three pairs
heavier per 4,096 frames on the crossover, or 12 of 28 moves over
16,384 frames. The corrected rule made none heavier in these six
[traces](../benchmarks/2026-12-16-perf68-moves.csv). This checks the
scheduling decision. Neither the weights nor the hosted Macs can
establish the time saved on an M5 Max.

The [copy hypothesis](https://github.com/jrp2014/convolver/pull/686#issuecomment-7752152040)
also needs the actual block size. For 65,536 taps the largest active
stage is 4,096 frames. The 16,384-frame layout limit is the benchmark
cycle. Before the [direct write](#writing-early-inverses-directly),
each early inverse copied 8,192 floats (32 KiB) from shared FFT scratch
into the two halves of the spent sum. The next callback read them back
with two output calls. The move predicate charged for the copy. The
reported work total counts FFTs and partition products only.

| Latency 0 workload | Stage frames | Forward moves | Inverse moves | KiB copied per stage period |
| --- | ---: | ---: | ---: | ---: |
| Stereo correction | 4,096 | 1 | 1 | 32 |
| 2-to-6 crossover | 4,096 | 1 | 3 | 96 |
| Six channels | 4,096 | 3 | 1 | 32 |
| Eight channels | 4,096 | 5 | 7 | 224 |
| Full 8×8 matrix | 4,096 | 0 | 0 | 0 |
| Stereo reverb, 30 s | 16,384 | 1 | 2 | 256 |

**What the controls measure.** Two on-demand runs used native Release
builds on the virtual M1 and Intel Core i7-8700B with Accelerate and
PFFFT. All eight jobs passed the FFT, engine, stress and sample checks.
The runs produced 384 order trials and 320 component trials.
Each trial timed 384 cycles with one engine, 49,152 callbacks per arm.
Each condition ran four times, rotating which condition ran first.
The [raw timings](../benchmarks/2026-12-16-perf68-mac.csv) are in
nanoseconds. The suffixes `0` and `1` denote the baseline and comparison
arms. For each workload take the median of four percentage changes,
100 × (comparison / baseline − 1).

- [Order controls](https://github.com/jrp2014/convolver/actions/runs/49832455066)
  (`series=order`). Variant 0 assigns the new schedule to odd cycles,
  1 assigns it to even cycles, 2 uses the original schedule on **both**
  sides, and 3 balances the schedules in seeded groups of ABBA or BAAB
  with one output buffer. Variant 3 changes both cycle order and buffer
  sharing, so it cannot identify either effect alone.
- [Component controls](https://github.com/jrp2014/convolver/actions/runs/49833607409)
  (`series=parts`). All comparisons use the balanced design. Variant 0
  allows both moves, 1 only forwards, 2 only inverses and 3 saves and
  restores the selected inverses at their original deadline without
  moving any FFT. The last control includes the decision, the copy and
  split output additions. It cannot measure cache effects from holding
  the result across callbacks. The full matrix has no moves and is
  omitted here.
- `mean` includes every callback. `cpu` uses process CPU time for each
  cycle including the timer loop. `typical` averages the 256 position
  medians, and `capped` caps each observation at twice its position's
  median within that arm. These two diagnostics locate sensitivity to
  unusually long calls. They do not replace the raw mean, peak, p99,
  p99.9 or maximum when assessing real-time risk.

**The repeatable cost is in saving an inverse.** On the virtual M1 with
Accelerate, the crossover, stereo and eight-channel corrections all
took more typical time in every trial of the full and copy-at-deadline
variants. Leaving the inverse at its deadline and doing the extra buffer
work reproduced the slowdown. Moving forwards alone did not. The
crossover's extra time with the copy control was 152 ns per callback,
about 3.2 µs per saved inverse (64 callbacks and three saves). This
estimates the whole operation including the split additions.

Median change in the mean of position medians on M1 Accelerate, in %:

| Workload | Both moves | Forward only | Inverse only | Copy at deadline |
| --- | ---: | ---: | ---: | ---: |
| Stereo correction | +1.03 | +0.13 | +0.94 | +0.86 |
| 2-to-6 crossover | +0.94 | −0.18 | +1.01 | +1.08 |
| Six channels | +0.37 | +0.13 | +0.10 | +0.37 |
| Eight channels | +1.07 | −0.22 | +1.13 | +0.92 |
| Stereo reverb, 30 s | +0.32 | −0.20 | +0.01 | +0.59 |

Reversing the cycle order kept the M1 Accelerate crossover's typical
increase (+1.16% original, +0.97% reversed, +0.89% balanced).
With PFFFT on the same architecture the full component run gave
+0.15% for the crossover and +0.01% for eight channels. The size of
the penalty depends on the workload and backend.

**Intel was less consistent.** With Accelerate, eight-channel correction
gave +0.43% mean in the balanced order run and +7.48% in the full
component run. In the latter, process CPU time rose 1.45%, typical
time fell 0.73% and the capped mean rose 0.20%. The raw difference
was concentrated in long calls. Six-channel typical time rose 3.03%
in the full component run and 0.53% in the balanced order run. The
copy control alone gave +1.00% for six channels and −0.07% for eight.
The Intel data do not establish the same consistent cause as on M1.

**Large swings in the raw mean and p99 also occur with no scheduler
change.** On the virtual M1 with PFFFT, trial 1 of the stereo correction
control ran the same schedule twice. The raw mean rose 17.1%, process
CPU time rose 2.0% and typical time fell 0.15%. A single 46.5 ms
callback on one side versus 9.7 ms on the other accounted for two
thirds of the gap between the means. On Intel with PFFFT the full
matrix's four-trial p99 rose 21.2% in the same-schedule control.
These timings cannot distinguish preemption, clock changes or other
shared-runner effects. An isolated spike does not establish extra DSP
work.

Across the 96 same-schedule trials, 41 raw means and 58 p99s varied by
more than 1.5% in either direction. Only three typical times did.
In the balanced comparison, taking the median across 24 combinations of
machine, backend and workload gave −8.54% recurring peak, −3.24% p99,
+0.22% mean and +0.35% process CPU time. No recurring peak rose by more
than 1.5%. Four means did:

| Machine | Backend | Workload | Mean % | CPU % | Typical % | Peak % |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| Intel | Accelerate | 2-to-6 | +3.17 | +0.63 | +0.62 | −3.65 |
| Intel | PFFFT | 2-to-6 | +5.08 | +0.45 | +0.13 | −6.24 |
| Intel | PFFFT | Eight channels | +2.50 | −0.20 | +0.51 | −18.05 |
| Virtual M1 | Accelerate | Six channels | +1.77 | +1.40 | +0.31 | −12.12 |

Intel Accelerate's full matrix still showed a 12.34% p99 increase
with **zero** moves. The earlier six-channel PFFFT p99 rise on Intel
did not repeat (−2.31%). On the M1 with PFFFT the 30 s stereo reverb
had a 0.45% higher mean and a 12.66% lower peak. Check these on
physical machines. The [next experiment](#writing-early-inverses-directly)
kept inverse moves and eliminated the extra output copy.

**Reproduce on a Mac.** From a checkout with the history of
[PR #686](https://github.com/jrp2014/convolver/pull/686), export the
two diagnostic revisions to a temporary directory. The second revision
applies the component controls only to that export. Keep the machine
quiet and retain both CSVs for each build. The order run in Actions
used 64 model cycles. Four are enough here after warm-up to compare
bits over the whole schedule.

```sh
set -eu
out=$(mktemp -d)
echo "$out"
for rev in 84e6ee3 1c2b29c; do
    src="$out/$rev"
    mkdir "$src"
    git archive "$rev" | tar -xf - -C "$src"
    if [ "$rev" = 1c2b29c ]; then
        (cd "$src" && python3 tests/native/benchmarks/callback_components.py)
    fi
    for fft in ACCELERATE PFFFT; do
        build="$out/$rev-$fft"
        cmake -S "$src" -B "$build" -DCMAKE_BUILD_TYPE=Release \
            -DCONVOLVER_BUILD_BENCHMARKS=ON -DCONVOLVER_FFT_BACKEND="$fft" \
            -DCONVOLVER_BUILD_IO=OFF -DCONVOLVER_LEGACY_TESTS=OFF
        cmake --build "$build" --parallel --target convolver_callback_peaks_benchmark
        exe="$build/convolver_callback_peaks_benchmark"
        "$exe" --model --cycles 4 > "$build/model.csv"
        "$exe" --diagnose --cycles 384 > "$build/timings.csv"
    done
done
```

In each `timings.csv`, `order` is the variant number described above.
The component run emits four successive sets of 12 rows to `model.csv`
in variant order. The measured rows rotate the variant order from one
trial to the next. The [M5 Max comparison](#m5-max-scheduler-results) repeats
the cases flagged on the virtual M1.

#### Writing early inverses directly

[Commit 47971df](https://github.com/jrp2014/convolver/commit/47971dfc7691826b3018a2265e9fbf515615b589)
stores a stage's two sums in one aligned array of the same total size.
The [FFT backend](fft-backends.md#selection-and-contract) writes an early
inverse there. The original callback still adds it to the ring, now in
one call. Forward and inverse moves use the same test. Removing the copy
charge left all 12 modeled peaks and work totals unchanged. Only the
10 s 2-to-6 reverb's modeled p99 changed (−3.3% to −4.6% vs moves off).

**Sample check.** On Linux x64, link the same callback benchmark against
`d988337` and `47971df` in turn. In the model loop, write the bytes of
`out[1]` to a file after each cycle, including warm-up. With
`--model --cycles 4`, `cmp` found all 19,955,712 samples identical
between revisions for each of PFFFT and FFTW. The FFT test also compares
the direct result with an ordinary inverse after reusing the scratch.
After integrating FFT-10, the same Linux PFFFT comparison against
`93e00f4` matched all 19,955,712 samples. The timings below predate
the switch to PFFFT's own bin order on this branch. See the
[comparison after FFT-10](#callback-comparison-after-fft-10) for the
merged engine.

**Hosted rerun.** [Run 49841620796](https://github.com/jrp2014/convolver/actions/runs/49841620796)
compared moves on with moves off in the **same new build**. All 13 jobs
ran the native FFT, engine and stress tests and the model's bit check.
For each of 12 workloads per job, take the median paired change over
four trials of 384 cycles ([624 trials](../benchmarks/2026-12-16-perf68-direct.csv)).

Across the 156 comparisons, the median recurring peak fell 14.1%,
p99 fell 6.7% and p99.9 fell 7.5%. The median change in mean time was
zero. Of the peaks, 124 fell by more than 1.5%, 32 stayed within 1.5%
and none rose by more than 0.5%. Seven means rose by more than 1.5%,
all on macOS. The largest increase was 5.85% on Intel PFFFT with
six channels. Seven p99s rose by more than 1.5% across all platforms.

| Runner | Backend | Peak | Mean | p99 |
| --- | --- | ---: | ---: | ---: |
| Linux x64 | PFFFT | −12.28% | −0.03% | −6.20% |
| Linux x64 | FFTW | −14.13% | −0.03% | −2.98% |
| Linux ARM64 | PFFFT | −14.38% | 0.00% | −2.65% |
| Linux ARM64 | FFTW | −12.28% | 0.00% | −7.93% |
| Virtual M1 | Accelerate | −13.23% | +0.15% | −6.35% |
| Virtual M1 | PFFFT | −11.55% | −0.08% | −5.85% |
| Intel Mac | Accelerate | −14.20% | −0.33% | −7.18% |
| Intel Mac | PFFFT | −12.55% | +0.25% | −7.85% |
| VS 2022 x64 | PFFFT | −15.60% | +0.05% | −10.03% |
| VS 2022 Win32 | PFFFT | −16.53% | 0.00% | −9.55% |
| VS 2026 x64 | PFFFT | −15.58% | −0.03% | −7.13% |
| VS 2026 Win32 | PFFFT | −14.68% | +0.05% | −6.53% |
| Windows ARM64 ClangCL | PFFFT | −13.93% | +0.08% | −8.25% |

**Mac controls.** After the regular trials, the four Mac jobs rebuilt only
the benchmark with the order driver from `84e6ee3`, using the new engine.
It repeated the [four orders](#tracing-the-mac-regressions) with
`--diagnose --cycles 384` ([384 trials](../benchmarks/2026-12-16-perf68-direct-mac.csv)).
The table compares balanced order runs on the virtual M1 with Accelerate.
Each column compares moving transforms with leaving them in place.
Typical time is the average of the 256 position medians.

| Workload | Previous typical | New typical | New mean | New peak |
| --- | ---: | ---: | ---: | ---: |
| Stereo correction | +0.98% | +0.17% | +0.87% | −4.26% |
| 2-to-6 crossover | +0.89% | +0.28% | +0.47% | +1.60% |
| Six channels | +0.31% | 0.00% | −0.36% | −12.63% |
| Eight channels | +1.00% | +0.23% | −0.30% | −16.12% |
| Full 8×8 matrix | −0.07% | +0.04% | +0.04% | −0.46% |
| Stereo reverb, 30 s | +0.51% | +0.05% | +0.70% | −22.14% |

The smaller typical increases are consistent with removing the copy.
The crossover peak rose in three of four balanced trials, by roughly
0.3 µs in each. Its median change in the regular matrix was −0.05%.
See the [physical M5 Max results](#m5-max-scheduler-results).

On M1 PFFFT, eight-channel correction's mean rose 1.85% in the
matrix and 4.75% in balanced order, with a 17.05% lower balanced peak.
The balanced typical time rose 0.09%, capped time rose 0.60%, and mean
time fell in the two fixed orders (−1.62% and −0.90%).

Intel PFFFT's crossover and six-channel mean increases (+4.25%, +5.85%)
did not recur in balanced order (−0.13%, −0.91%). Across the 24 balanced
Mac comparisons, the median peak fell 10.17% and p99 fell 3.97%. Mean
time rose 0.54%, CPU time rose 0.19% and typical time rose 0.11%.

**CPU, memory and throughput against Zita.** On a Linux x64 EPYC 9V74
VM, link [the same driver from PR #689](https://github.com/jrp2014/convolver/blob/e229027f29d3c795aaefde47ad24add69fc4e9bb/tests/native/benchmarks/zita.cpp)
to each revision's Release library (GCC 14.2, FFTW or PFFFT).
For every workload from `--cases`, run each binary with `core CASE 64`
and one with `zita CASE 64` (Zita 4.0.3). Each process checks the
impulse response, warms up, processes 49,152 paced frames at 48 kHz
and then times 524,288 offline frames. Rotate the five runs over three
trials. The [raw rows](../benchmarks/2026-12-16-perf68-zita.csv) label
`d988337` as old and `47971df` as new.

Take each workload's median for each build, then the median of the
eight percentage differences. CPU includes worker threads. RSS is
peak resident memory for the whole process. Throughput is offline
frames per second. Negative is better except for throughput.

| Direct write vs | Paced CPU | Peak RSS | Offline CPU | Throughput |
| --- | ---: | ---: | ---: | ---: |
| PFFFT vs Zita | −45.7% | −7.4% | −72.7% | +185.7% |
| FFTW vs Zita | −27.5% | +0.6% | −72.5% | +145.8% |
| PFFFT vs previous PFFFT | −24.3% | 0.0% | −1.7% | +1.8% |
| FFTW vs previous FFTW | −14.9% | 0.0% | +3.4% | −3.3% |

PFFFT and FFTW both used less offline CPU than Zita on all eight
workloads. Both finished sooner on seven. Zita finished the full 8×8
matrix faster. Only PFFFT consistently used less memory than Zita.
The VM's paced p99 still favoured Zita on four workloads with PFFFT
and seven with FFTW. The hosted scheduler percentages above do not
measure that gap.

**Check against the previous build.** The separate processes gave
different answers on throughput. For a closer comparison, load both
revisions as separate libraries in one process with their own symbols.
Use the same eight fixtures in order, two engines with moves enabled
and a common output buffer. Feed both the same noise (seed 314159)
in 64-frame calls. Alternate which runs first every 16,384 frames.
Compare the full output bytes after each group. They matched throughout.

After floor(taps / 16,384) + 3 warm-up groups, time 96 groups per
workload with the thread CPU and monotonic clocks. Sum adjacent groups
so each engine goes first once per pair. Take the median of the 48
percentage changes. The [160 results](../benchmarks/2026-12-16-perf68-paired.csv)
include total nanoseconds and those paired medians. Take the median of
five runs in each construction order, average the two orders for each
workload, then take the median across workloads.

| Backend | Thread CPU time | Elapsed time |
| --- | ---: | ---: |
| PFFFT | −0.44% | −0.44% |
| FFTW | −0.45% | −0.51% |

These small differences give little evidence of an overall speed change.
Individual results depended on construction order. The four-path 30 s
reverb with PFFFT took 6.46% more CPU with the old engine allocated
first and 0.46% more in reverse order. The 60 s stereo reverb went
from −5.08% to +5.40%. Check the four-path case again on a quiet host.

#### Callback comparison after FFT-10

[Run 49912769776](https://github.com/jrp2014/convolver/actions/runs/49912769776)
on `d54cfb8` repeats [run 49841620796](https://github.com/jrp2014/convolver/actions/runs/49841620796)
on `983c018` with [PFFFT's own bin order](#pffft-bin-order) enabled.
Both include direct inverse writes. The later run also includes the
C++20 cleanup (#692) and the optional Linux Zita benchmark (#689).
The workflow and timing driver were identical. Each job ran the FFT,
engine and stress tests and checked sample equality. All 13 passed.
The [first Intel Mac PFFFT job](https://github.com/jrp2014/convolver/actions/runs/49912769776/job/153830196781)
hit the 30-minute limit during the build and test step. No log or
timings were available. Only that job was [repeated](https://github.com/jrp2014/convolver/actions/runs/49912769776/job/153854921859),
with the same commit and limits.

**What the scheduler saves.** For each of 13 jobs and 12 workloads,
take the median percentage change with moves on versus off over four
384-cycle trials, then the median over 12 workloads per job or
all 156 comparisons for the last row. Negative is faster.
These percentages compare schedules within each build. They cannot by
themselves tell us how much faster the new engine runs.
[Previous trials](../benchmarks/2026-12-16-perf68-direct.csv) ·
[New trials](../benchmarks/2026-12-16-perf68-fft10.csv)

Each cell gives **previous / new**. A dagger marks a change in the
reported CPU model.

| Runner | Backend | Recurring peak | Mean | p99 |
| --- | --- | ---: | ---: | ---: |
| Linux x64 † | FFTW | −14.13% / −7.85% | −0.03% / 0.00% | −2.98% / −10.50% |
| Linux x64 | PFFFT | −12.28% / −14.58% | −0.03% / 0.00% | −6.20% / −6.85% |
| Linux ARM64 | FFTW | −12.28% / −12.78% | 0.00% / +0.03% | −7.93% / −8.28% |
| Linux ARM64 | PFFFT | −14.38% / −13.53% | 0.00% / +0.08% | −2.65% / −3.55% |
| Virtual M1 | Accelerate | −13.23% / −12.83% | +0.15% / −0.33% | −6.35% / −2.45% |
| Virtual M1 | PFFFT | −11.55% / −12.48% | −0.08% / +1.05% | −5.85% / −4.43% |
| Intel Mac | Accelerate | −14.20% / −10.55% | −0.33% / −0.28% | −7.18% / −5.73% |
| Intel Mac | PFFFT | −12.55% / −12.83% | +0.25% / +0.73% | −7.85% / −4.70% |
| VS 2022 x64 † | PFFFT | −15.60% / −7.25% | +0.05% / −0.08% | −10.03% / −7.73% |
| VS 2022 Win32 † | PFFFT | −16.53% / −8.95% | 0.00% / +0.13% | −9.55% / −7.60% |
| VS 2026 x64 † | PFFFT | −15.58% / −6.40% | −0.03% / −0.08% | −7.13% / −6.33% |
| VS 2026 Win32 † | PFFFT | −14.68% / −11.45% | +0.05% / −0.05% | −6.53% / −4.88% |
| Windows ARM64 ClangCL † | PFFFT | −13.93% / −11.65% | +0.08% / 0.00% | −8.25% / −5.93% |
| All | All | −14.08% / −10.95% | 0.00% / 0.00% | −6.70% / −6.10% |

The median peak reduction was smaller, but more workloads improved
by over 1.5% (128 vs 124). One peak rose by more than 1.5%, the
2,048-tap stereo filter on Intel Mac PFFFT (+1.70%, p99 +8.65%).
Its modeled peak was unchanged. Nine means rose by more than 1.5%
versus seven previously, all on Macs. Median p99.9 fell 5.70%
versus 7.53% previously.

Six jobs changed CPU model, including all five Windows jobs. For the
four PFFFT jobs with matching CPU and compiler labels, the median
peak reduction grew from 12.45% to 13.40% across 48 comparisons.
Even matching labels do not control for VM load. With moves enabled,
take each workload's median time in each run and compare those two
times. The median change in mean time was +18.94% on M1 PFFFT and
+26.06% on M1 Accelerate, which does not use FFT-10. On Intel Mac
PFFFT it was −33.36%. Use the paired Linux check below to compare
builds on one host.

**Mac follow-up.** The four jobs repeated the [order controls](#tracing-the-mac-regressions)
using the same diagnostic driver from `84e6ee3`. Each figure below
is the median of four trials in balanced order. The Apple silicon
runners reported a virtual M1.
[Previous controls](../benchmarks/2026-12-16-perf68-direct-mac.csv) ·
[New controls](../benchmarks/2026-12-16-perf68-fft10-mac.csv)

| Machine and backend | Workload | Peak | Mean | CPU | Typical |
| --- | --- | ---: | ---: | ---: | ---: |
| M1 Accelerate | 2-to-6 crossover | +1.60% / +1.10% | +0.47% / −0.24% | +0.20% / +0.07% | +0.28% / +0.12% |
| M1 PFFFT | Eight channels | −17.05% / −20.83% | +4.75% / −0.17% | +1.63% / −0.35% | +0.09% / +0.21% |
| M1 PFFFT | 30 s stereo reverb | −13.01% / −17.31% | +1.11% / +0.94% | +1.14% / +0.94% | −0.13% / −0.27% |
| Intel PFFFT | 2-to-6 crossover | −3.75% / −5.65% | −0.13% / −0.75% | −0.11% / −0.75% | −0.11% / −0.34% |
| Intel PFFFT | Six channels | −6.57% / −1.41% | −0.91% / +1.40% | −0.83% / +1.54% | −0.07% / +0.32% |

On M1 Accelerate the crossover's balanced peak rose in three of four
trials in each run. The regular matrix gave −0.05% and −2.25%.
On M1 PFFFT the eight-channel mean increase disappeared in balanced
order, but recurred in the main matrix (+1.85%, +1.70%). The 10 s
stereo reverb also had higher means in both matrices (+2.20%, +2.50%),
in seven of eight trials. Its peak and p99 fell in all eight. The
order controls omit this reverb. The [M5 Max controls](#m5-max-scheduler-results)
cover all three cases.

Across the 24 balanced comparisons the median peak fell 10.36%
(previously 10.17%) and p99 fell 3.24% (previously 3.97%). Mean time
changed by −0.03% (previously +0.54%) and CPU time by +0.06%
(previously +0.19%). On Intel PFFFT the crossover and six-channel
means rose 0.85% and 0.75% in the main matrix, down from 4.25% and
5.85%. The balanced 30 s stereo reverb mean on Intel PFFFT rose
1.82%, after 1.64% previously.

**Linux comparison with Zita.** On the same EPYC 9V74 VM, link the
[merged driver](../../tests/native/benchmarks/zita.cpp) against both
revisions (GCC 14.2, Release). Repeat the [64-frame comparison](#writing-early-inverses-directly)
with Zita 4.0.3, three trials of eight workloads. The
[120 rows](../benchmarks/2026-12-16-perf68-fft10-zita.csv) label
`983c018` as old and the new engine as new. The previous rows below come
from the earlier Linux run. Each row compares with Zita in that run,
taking the median of the eight workload percentage differences. Higher throughput is better.

| Engine | Paced CPU | Peak RSS | Offline CPU | Throughput |
| --- | ---: | ---: | ---: | ---: |
| Previous PFFFT run | −45.7% | −7.4% | −72.7% | +185.7% |
| New PFFFT run | −35.4% | −7.2% | −74.6% | +137.5% |
| Previous FFTW run | −27.5% | +0.6% | −72.5% | +145.8% |
| New FFTW run | −43.1% | +0.3% | −71.9% | +144.4% |

Both backends again used less offline CPU on all eight workloads and
finished sooner on seven. Zita finished the full 8×8 matrix faster.
Zita had lower paced p99 in six of eight cases against each backend,
up from four against PFFFT and down from seven against FFTW. The paced
results varied widely on the shared VM. In separate processes,
the new PFFFT build was 0.8% slower offline than the previous one.
Peak RSS changed by less than 0.1% for both backends.

**Direct check between revisions.** On Linux x64, the model's
four cycles plus warm-up gave identical output bytes across revisions
for all 19,955,712 samples per backend. For timings we also repeated the
[same-process comparison](#writing-early-inverses-directly). The
[160 results](../benchmarks/2026-12-16-perf68-fft10-paired.csv) use
five runs in each engine construction order, with moves enabled on
both sides. All output bytes matched. PFFFT used 2.17% less thread
CPU time and 2.43% less elapsed time. FFTW changed by −0.26% and
−0.24%. Individual cases still depended on construction order.
For the four-path 30 s reverb, PFFFT thread CPU changed by −2.20%
with the old engine built first and +2.31% in reverse order.

#### Last boundary and Ooura

[Run 50060751047](https://github.com/jrp2014/convolver/actions/runs/50060751047)
at [e37642a](https://github.com/jrp2014/convolver/commit/e37642a7fe7afe740f2371aca6d5c63d3a6bbc95)
repeats the [FFT-10 matrix](#callback-comparison-after-fft-10) at
`d54cfb8`. At a stage's last boundary all remaining work is due.
Rounding the fraction due can no longer prevent a move to the
preceding boundary. Ooura now takes the number of bins in an inverse
from the transform length.

The timing driver and settings were unchanged. The jobs used PFFFT
1.3.2, macOS 26 Accelerate or FFTW with estimate planning (3.3.10 on
x64, 3.3.11 on ARM64). Each cell gives the
effect of enabling moves, **previous / new**, as a percentage of time
with moves off. Take the median of four trials of 384 cycles per
workload, then the median of the 12 workloads per job or all 156
comparisons. Negative is faster. A dagger marks a change in the
reported CPU or compiler. The previous run's extra Mac controls and
separate Linux comparison with Zita are outside this matrix.
[Previous trials](../benchmarks/2026-12-16-perf68-fft10.csv) ·
[New trials](../benchmarks/2026-12-17-perf68-boundary.csv)

| Runner | Backend | Recurring peak | Mean | p99 |
| --- | --- | ---: | ---: | ---: |
| Linux x64 † | FFTW | −7.85% / −12.08% | 0.00% / +0.03% | −10.50% / −3.58% |
| Linux x64 † | PFFFT | −14.58% / −13.98% | 0.00% / −0.03% | −6.85% / −6.23% |
| Linux ARM64 † | FFTW | −12.78% / −13.45% | +0.03% / 0.00% | −8.28% / −6.60% |
| Linux ARM64 | PFFFT | −13.53% / −14.15% | +0.08% / +0.10% | −3.55% / −3.73% |
| Virtual M1 | Accelerate | −12.83% / −11.75% | −0.33% / −0.13% | −2.45% / −3.10% |
| Virtual M1 | PFFFT | −12.48% / −12.15% | +1.05% / +0.05% | −4.43% / −3.23% |
| Intel Mac | Accelerate | −10.55% / −12.60% | −0.28% / −0.03% | −5.73% / −6.88% |
| Intel Mac | PFFFT | −12.83% / −12.23% | +0.73% / +1.15% | −4.70% / −6.25% |
| VS 2022 x64 † | PFFFT | −7.25% / −8.90% | −0.08% / −0.03% | −7.73% / −8.00% |
| VS 2022 Win32 † | PFFFT | −8.95% / −9.28% | +0.13% / 0.00% | −7.60% / −8.15% |
| VS 2026 x64 † | PFFFT | −6.40% / −6.13% | −0.08% / 0.00% | −6.33% / −5.83% |
| VS 2026 Win32 † | PFFFT | −11.45% / −12.63% | −0.05% / +0.10% | −4.88% / −5.18% |
| Windows ARM64 ClangCL | PFFFT | −11.65% / −11.58% | 0.00% / 0.00% | −5.93% / −7.33% |
| All | All | −10.95% / −11.20% | 0.00% / 0.00% | −6.10% / −6.00% |

All 13 jobs passed the FFT, engine, stress and sample checks. In
both runs 128 of 156 peaks fell by more than 1.5%. None rose by more
than 1.5% this time (one previously). Eight means rose by more than
1.5% (nine previously), all on Macs. Only virtual M1 PFFFT
eight-channel correction crossed that threshold in both runs.
Median p99.9 fell 6.18%, previously 5.70%.

Seven jobs changed CPU model. Both VS 2026 jobs also changed MSVC
patch version. For the six jobs with unchanged CPU and compiler
labels, the median peak reduction went from 12.70% to 12.35% and
p99 from 4.90% to 5.43% across 72 comparisons.

**Virtual M1.** All figures below are for Latency 0. See also the
[physical M5 Max](#m5-max-scheduler-results). The Accelerate crossover peak fell
in all four trials this time, but rose 1.10% in the previous
[balanced comparison](#callback-comparison-after-fft-10).

| Backend and workload | Previous mean change | New mean change | New recurring peak | New p99 |
| --- | ---: | ---: | ---: | ---: |
| Accelerate 2-to-6 crossover | +2.10% | −2.45% | −2.15% | −5.25% |
| Accelerate 10 s stereo reverb | −2.90% | +1.80% | −16.95% | +2.00% |
| PFFFT 2-to-6 crossover | +1.15% | +6.75% | −0.20% | −1.75% |
| PFFFT six channels | +1.10% | +1.85% | −5.80% | −0.20% |
| PFFFT eight channels | +1.70% | +2.30% | −20.10% | −5.40% |
| PFFFT 10 s stereo reverb | +2.50% | +1.25% | −16.45% | −8.25% |

With PFFFT, the crossover's mean changed by +6.3%, −2.7%, +20.3%
and +7.2%. Its p99.9 rose 25% across the four trials. The six-channel
mean rose in all eight trials across both runs. The eight-channel
mean rose in six of eight, while its recurring peak fell in every
trial of this run. The previous balanced comparison gave a −0.17%
mean change for eight channels. The hosted runs alone cannot settle
these cases.

**Intel Mac PFFFT.** The 2,048-tap peak increase did not recur
(+1.70% to −0.95%). Its p99 still rose (+8.65% to +4.60%) and the
mean rose 4.60% this time, including one trial at +26%. The 30 s
stereo mean was almost unchanged (−0.05% to +0.05% at Latency 0).
The eight-channel mean rose in all eight trials (+1.05% to +1.90%).
The full 8×8 mean rose 4.15% after falling 1.25% previously.

**Check between revisions.** In Linux x64 Release builds on an
EPYC 9V74 (GCC 14.2, PFFFT 1.3.2, FFTW 3.3.10 with estimate planning),
PFFFT, FFTW and standalone Ooura passed the FFT, engine and stress tests.
For each backend compare `d54cfb8` with `e37642a` using the
[output byte check](#writing-early-inverses-directly) with
`--model --cycles 4`. All 19,955,712 samples per backend matched
across revisions. To check the schedule too, log the cycle, schedule
and callback index before each call and every field of each
`StageWork` record in the probe, using hexadecimal floating point.
The traces matched over 218,624 calls per backend, counting both
schedules and warm-up. These 12 workloads showed no change in the
work assigned to each callback on this machine. The hosted
percentages measure the effect of enabling moves in each build.
Differences between runs cannot be attributed to the code change alone.

#### Native Windows ARM64 MSVC after FFT-11

[Run 50124834052](https://github.com/jrp2014/convolver/actions/runs/50124834052)
at [c07a01b](https://github.com/jrp2014/convolver/commit/c07a01b45c8a3691f4f2b109c2fc2bebfe25f8ba)
compares with the [last 13 jobs](https://github.com/jrp2014/convolver/actions/runs/50060751047)
at `e37642a`. The matrix now includes native Windows ARM64 MSVC
beside ClangCL. [#691](https://github.com/jrp2014/convolver/pull/691)
[fixed short inverses](fft-backends.md#windows-arm64-and-msvc-1952)
by applying `/fp:strict` to Ooura on MSVC ARM64. PFFFT uses Ooura
for short transforms. [#698](https://github.com/jrp2014/convolver/pull/698)
changed the AVX2 direct sum. The scheduling rule stayed the same.

The table gives the percentage change with early transforms on versus
off, **previous / latest**. Negative is faster. Each workload contributes
the median of four 384-cycle trials (64 frames at 48 kHz). Each job
summarises 12 workloads. The matched row covers the same 13 jobs in
both runs, pairing the old Windows ARM64 row with ClangCL. The last
row includes MSVC too. A dagger marks a different CPU or compiler.
[Previous trials](../benchmarks/2026-12-17-perf68-boundary.csv) ·
[Latest trials](../benchmarks/2026-12-17-perf68-arm64.csv)

| Runner | Backend | Recurring peak | Mean | p99 | p99.9 |
| --- | --- | ---: | ---: | ---: | ---: |
| Linux ARM64 | FFTW | −13.45% / −13.30% | 0.00% / 0.00% | −6.60% / −6.88% | −12.53% / −12.50% |
| Linux ARM64 | PFFFT | −14.15% / −14.30% | +0.10% / +0.03% | −3.73% / −2.93% | −3.93% / −7.05% |
| Linux x64 † | FFTW | −12.08% / −8.15% | +0.03% / +0.03% | −3.58% / −13.58% | −7.95% / −3.28% |
| Linux x64 † | PFFFT | −13.98% / −13.95% | −0.03% / 0.00% | −6.23% / −3.13% | −8.48% / −5.70% |
| Virtual M1 | Accelerate | −11.75% / −13.28% | −0.13% / +0.55% | −3.10% / −4.05% | +2.50% / −5.75% |
| Virtual M1 | PFFFT | −12.15% / −11.75% | +0.05% / +0.10% | −3.23% / −4.85% | −4.48% / −7.63% |
| Intel Mac | Accelerate | −12.60% / −12.23% | −0.03% / +0.08% | −6.88% / −1.58% | −8.75% / −0.60% |
| Intel Mac | PFFFT | −12.23% / −13.65% | +1.15% / +0.85% | −6.25% / −6.60% | +8.08% / +2.90% |
| Windows ARM64 ClangCL † | PFFFT | −11.58% / −13.70% | 0.00% / −0.03% | −7.33% / −8.38% | −9.65% / −11.73% |
| Windows ARM64 MSVC | PFFFT | — / −6.23% | — / +0.03% | — / −9.70% | — / −5.68% |
| VS 2022 Win32 † | PFFFT | −9.28% / −10.40% | 0.00% / +0.08% | −8.15% / −5.35% | −10.13% / −3.73% |
| VS 2022 x64 † | PFFFT | −8.90% / −8.10% | −0.03% / −0.13% | −8.00% / −7.53% | −6.83% / −7.75% |
| VS 2026 Win32 † | PFFFT | −12.63% / −13.70% | +0.10% / +0.03% | −5.18% / −4.93% | −7.20% / −5.05% |
| VS 2026 x64 † | PFFFT | −6.13% / −5.50% | 0.00% / +0.03% | −5.83% / −5.50% | −5.25% / −5.65% |
| Matched jobs | All | −11.20% / −11.83% | 0.00% / +0.03% | −6.00% / −5.68% | −6.18% / −4.88% |
| All jobs | All | — / −10.78% | — / +0.03% | — / −6.05% | — / −4.88% |

All 14 jobs passed, including sample equality. The 672 trials
reproduce the 168 workload summaries. Among the 156 comparisons
common to both runs, 123 peaks fell by more than 1.5% (128 before)
and none rose by that much in either run. Nine means rose by more
than 1.5% (eight before), all on Macs. The number of p99 reductions
over 1.5% rose from 112 to 119, and increases from nine to eleven.

Seven of the 13 jobs changed CPU model. For the 72 comparisons with
the same CPU and compiler labels, the median peak reduction went
from 12.85% to 12.83% and the p99 reduction from 5.43% to 4.60%.
These figures measure scheduler gains within a build. They cannot
isolate the effect of a code change across shared runners.

**Two earlier runs during integration.** All 14 jobs [passed at
acbad18](https://github.com/jrp2014/convolver/actions/runs/50119933745)
before #698. At [c1ca3ee](https://github.com/jrp2014/convolver/actions/runs/50122271331)
after #698, all tests and timings completed, but the
[Intel Mac Accelerate job](https://github.com/jrp2014/convolver/actions/runs/50122271331/job/154547301427)
failed to upload its artifact (`ENOTFOUND`). Its log supplied all 48
trials, which reproduced the 12 summaries. The final run at `c07a01b`
uses the same engine as `c1ca3ee`, with stricter cycle argument checks
and a stress test comparing equal-sized calls.

| Run and trials | Jobs | Recurring peak | Mean | p99 | p99.9 |
| --- | ---: | ---: | ---: | ---: | ---: |
| [acbad18](../benchmarks/2026-12-17-perf68-fft11.csv) | 14 | −11.03% | +0.05% | −5.85% | −4.78% |
| [c1ca3ee](../benchmarks/2026-12-17-perf68-perf81.csv) | 14 | −10.90% | 0.00% | −5.80% | −6.45% |

**Windows ARM64.** [MSVC 19.52.37032](https://github.com/jrp2014/convolver/actions/runs/50124834052/job/154556314025)
and [ClangCL 22.1.3](https://github.com/jrp2014/convolver/actions/runs/50124834052/job/154556314101)
both passed the FFT, engine and stress tests and the output bit check.
The jobs used PFFFT 1.3.2 with Visual Studio 2026. MSVC ran on a
Cobalt 100 and ClangCL on a Cobalt 200. With MSVC, ten peaks fell,
one was unchanged and the full 8×8 peak rose 0.30%. Its p99.9 rose
4.70%. No mean rose by more than 0.20%.

MSVC's median peak reductions over the three runs were 5.53%, 5.50%
and 6.23%. Its p99 reductions were 9.60%, 9.45% and 9.70%. There is
no native MSVC timing for the original 13 jobs.

**Absolute times on Cobalt 100.** In both earlier runs both compilers
ran on Cobalt 100 CPUs. With moves enabled, ClangCL recorded lower
peak, mean and p99 times on all 12 workloads each time. For each
workload, divide MSVC's median time over four trials by ClangCL's.
The table gives the median percentage difference over the 12 workloads.

| MSVC relative to ClangCL | Recurring peak | Mean | p99 |
| --- | ---: | ---: | ---: |
| acbad18, moves off | +47.56% | +24.70% | +41.20% |
| acbad18, moves on | +54.86% | +24.46% | +37.38% |
| c1ca3ee, moves off | +50.20% | +25.63% | +44.00% |
| c1ca3ee, moves on | +59.33% | +25.67% | +39.77% |

The gap also appears with early moves disabled. The jobs ran on
separate VMs. A comparison on one machine would be needed to
isolate the compiler's contribution.

The figures below give **ClangCL / MSVC** for the percentage change
when enabling moves within each build at `c07a01b`. Latency is zero
unless shown.

| Workload | Recurring peak | Mean | p99 | p99.9 |
| --- | ---: | ---: | ---: | ---: |
| Short stereo | 0.00% / 0.00% | +0.05% / 0.00% | 0.00% / 0.00% | +0.90% / +2.65% |
| Stereo correction | −16.70% / −0.90% | +0.15% / +0.15% | −16.45% / −1.25% | −13.15% / −1.35% |
| Stereo correction at Latency 256 | −8.70% / −8.80% | +0.10% / +0.20% | −8.40% / −9.50% | −10.30% / −13.95% |
| 2-to-6 crossover | −8.40% / −1.20% | 0.00% / 0.00% | −8.35% / −1.30% | −3.70% / −1.25% |
| Six channels | −6.15% / −10.60% | +0.05% / +0.05% | −5.60% / −9.90% | −4.85% / −3.05% |
| Eight channels | −13.95% / −10.95% | 0.00% / +0.10% | −13.75% / −7.40% | −4.00% / −12.10% |
| Full 8×8 | −0.15% / +0.30% | −0.05% / +0.10% | +0.15% / +0.25% | −2.10% / +4.70% |
| 10 s stereo | −18.95% / −2.75% | −0.10% / −0.15% | −2.55% / −17.65% | −18.50% / −2.95% |
| 10 s 2-to-6 | −13.45% / −12.20% | −0.20% / +0.10% | −11.10% / −12.60% | −13.35% / −8.65% |
| 30 s stereo | −20.95% / −17.60% | −0.15% / −0.05% | −19.10% / −32.50% | −21.55% / −17.05% |
| 30 s stereo at Latency 256 | −21.90% / −18.10% | −0.10% / −0.05% | −19.55% / −33.65% | −22.90% / −17.75% |
| 30 s true stereo | −17.25% / −3.65% | −0.15% / −0.10% | −1.70% / −13.90% | −15.60% / −8.30% |
| Median | −13.70% / −6.23% | −0.03% / +0.03% | −8.38% / −9.70% | −11.73% / −5.68% |

**Intel Mac PFFFT.** The short filter mean fell this time. Its p99
and the eight-channel mean rose again. Both have varied in sign.
The eight-channel mean changed by +5.4%, −0.1%, +5.1% and −0.1%
across the latest trials. Its recurring peak fell 20.85% and its
p99 fell 3.95%. Repeat on a quiet Intel Mac to settle these cases.
The [M5 Max decision](#m5-max-scheduler-results) stands.

| Latency 0 | e37642a | acbad18 | c1ca3ee | c07a01b |
| --- | ---: | ---: | ---: | ---: |
| 2,048 taps, mean | +4.60% | −0.65% | −0.90% | −0.75% |
| 2,048 taps, p99 | +4.60% | −0.80% | −2.00% | +1.70% |
| Eight channels, mean | +1.90% | +1.80% | −0.50% | +2.50% |

On the virtual M1 with PFFFT, mean times for six and eight channels
rose 2.85% and 3.05% at Latency 0. In the preceding `c1ca3ee` run
they fell 3.20% and 1.40%. On the physical M5 Max at that revision
they fell 0.10% and 0.45%. The two revisions use the same engine.

**Output across revisions.** In Release builds on a Linux x64 EPYC
9V74 (GCC 14.2), PFFFT 1.3.2, FFTW 3.3.10 with estimate planning and
standalone Ooura passed the FFT, engine and stress tests. Using the
[byte check](#writing-early-inverses-directly) with four model cycles
plus warm-up, all 19,955,712 samples per backend matched between
`e37642a` and `c07a01b`.

#### M5 Max scheduler results

On 17 December 2026 jrp accepted a small increase for the 2-to-6
crossover to keep the gains elsewhere. The same scheduling rule applies
on all machines. On the M5 Max the 65,536-tap crossover's recurring peak
with Accelerate rose in 29 of 36 paired comparisons. The median increase
was **167 ns (+1.27%)**, about 0.013% of a 64-frame period at 48 kHz.
With moves disabled on both sides the median difference was 0.5 ns.
The model predicted an 8.6% reduction for this crossover.

**Method.** At `8f19001`, macOS 27.3 arm64, Apple Clang 21 Release,
Accelerate and PFFFT 1.3.2, one engine alternated schedules at 48 kHz
in 64-frame calls. The recurring peak is the highest median time at
any of 256 positions in the cycle. For each metric take the median
paired percentage change over four 384-cycle trials for each workload,
then the median over all 12 workloads. Times in the [two sets of 96 trials](../benchmarks/2026-12-17-perf68-m5.csv)
are in ns. Compute changes from the times before rounding. Negative
is faster. Both schedules returned identical sample bits in all 24
model comparisons. These are back-to-back engine calls. They do not
measure glitches in a live host.

| Backend | Recurring peak | Mean | p99 | p99.9 |
| --- | ---: | ---: | ---: | ---: |
| Accelerate | −7.29% | +0.08% | −6.86% | −2.73% |
| PFFFT | −10.95% | −0.04% | −8.82% | −9.87% |

**Focused repeats at `8f19001`.** Link the [order driver at `84e6ee3`](https://github.com/jrp2014/convolver/blob/84e6ee3ca802537d07f4a9766d15f66fabd11e28/tests/native/benchmarks/callback_peaks.cpp)
to the same engine. In its diagnostic loop use 12 trials, case index
3 for Accelerate and indices 5 and 7 for PFFFT. Run `--diagnose --cycles 384`.
In the [144 comparisons](../benchmarks/2026-12-17-perf68-m5-orders.csv),
orders 0 and 1 alternate in opposite directions, 2 disables moves
on both sides and 3 balances the order with one output buffer. The
167 ns figure pools orders 0, 1 and 3. The table shows order 3 alone.
The PFFFT mean increases on the virtual M1 did not recur here.

| Workload at Latency 0 | Recurring peak | Mean | p99 |
| --- | ---: | ---: | ---: |
| Accelerate 2-to-6 crossover | +1.26% | +0.23% | −0.62% |
| PFFFT eight channels | −17.29% | −0.47% | −15.11% |
| PFFFT 10 s stereo reverb | −15.07% | −0.09% | −2.36% |

**After integration.** With the engine at `c1ca3ee8` (including the
last-boundary fix and the separate AVX2 change from #698), the same
four-trial comparison gave the following results. All 24 cost summaries
matched the earlier run and the two schedules again gave identical samples. The Accelerate crossover
peak rose 1.26%. With PFFFT at Latency 0, mean time fell 0.24% for
the crossover, 0.10% for six channels, 0.45% for eight channels and
0.13% for the 10 s stereo reverb. These are within-build comparisons.
AVX2 does not run on Apple silicon.

| Backend | Recurring peak | Mean | p99 | p99.9 |
| --- | ---: | ---: | ---: | ---: |
| Accelerate | −8.34% | +0.11% | −6.23% | −5.61% |
| PFFFT | −11.24% | −0.10% | −9.81% | −8.68% |

#### Repeat on the M5 Max

Use a native arm64 terminal with the Xcode command line tools, CMake
3.20 or later and Python 3. CMake downloads PFFFT. From the repository
root on an idle machine, run the following to test the same revision
as the matrix without changing the checkout. Build both backends
before timing either one. Each has its own `results` directory.

```sh
(
  set -eo pipefail
  test "$(uname -m)" = arm64
  git fetch origin perf/68-peaks
  rev=$(git rev-parse --verify 'c07a01b45c8a3691f4f2b109c2fc2bebfe25f8ba^{commit}')
  out=$(mktemp -d "$HOME/perf68.XXXXXX")
  echo "Saving results in $out"
  mkdir "$out/src"
  git archive "$rev" | tar -xf - -C "$out/src"
  for fft in ACCELERATE PFFFT; do
    b="$out/$fft"
    cmake -S "$out/src" -B "$b" -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release \
      -DCONVOLVER_FFT_BACKEND="$fft" -DCONVOLVER_BUILD_BENCHMARKS=ON \
      -DCONVOLVER_BUILD_IO=OFF -DCONVOLVER_LEGACY_TESTS=OFF
    cmake --build "$b" --parallel --target convolver_callback_peaks_benchmark \
      convolver_engine_tests convolver_engine_stress convolver_fft_tests
    ctest --test-dir "$b" --no-tests=error --output-on-failure \
      -R '^native\.(engine(_stress)?|fft)$' | tee "$b/tests.txt"
  done
  for fft in ACCELERATE PFFFT; do
    cd "$out/$fft"
    GITHUB_SHA="$rev" python3 "$out/src/tests/native/benchmarks/callback_peaks.py" \
      ./convolver_callback_peaks_benchmark "$fft" --rounds 4 --cycles 384 | tee summary.md
  done
  cd "$out"
  tar -czf perf68-m5.tar.gz */summary.md */tests.txt */results/*.csv
  echo "$out/perf68-m5.tar.gz"
)
```

Keep the archive printed at the end. Each summary gives the median
percentage change with moves enabled. Check the individual trials in
`results/trials.csv` for any increase in recurring peak or mean. Repeat
those measurements on an idle machine to see whether the increase
persists. The model run checks that the output bits match.

## Mixing in the steady state

**Result:** reading the wet and dry shares as constants when nothing ramps
(PERF-85), instead of copying the first frame's shares through each
1,024-frame chunk, took 4.2–8.4% less time per frame and instance where
the mix is a large part of the work (short filters), with the output the
same bit for bit. With a 65,536-tap filter the mix is a small part, and the
difference was within the machine's noise.

Measured on 21 December 2026 on the 4-core Intel Xeon cloud VM at 2.30 GHz,
Clang 23 Release builds with Ubuntu's FFTW 3.3.10, `convolver_instances_benchmark
--flat-out`: eight instances of a stereo or multichannel filter of noise,
one path per channel, at 48 kHz, played in series as fast as they could
for 2 s a run. Baseline `main` at `be8165c`; candidate the PERF-85 branch.
Six rounds alternated the builds (five for Latency 256). The figures are
medians of the rounds, in ns per frame and instance
([raw data](../benchmarks/2026-12-21-perf85-steady-mixing.csv), session 2
and 3).

| Filter | Channels | Callback, frames | Latency, frames | Baseline | PERF-85 | Change |
| --- | --- | --- | --- | --- | --- | --- |
| 256 taps | 2 | 64 | 0 | 25.6 | 24.5 | −4.2% |
| 256 taps | 8 | 1,024 | 0 | 99.1 | 94.8 | −4.3% |
| 256 taps | 8 | 1,024 | 256 | 71.2 | 67.5 | −5.3% |
| 64 taps | 16 | 1,024 | 0 | 108.8 | 99.7 | −8.4% |
| 65,536 taps | 2 | 512 | 0 | 124.6 | 119.0 | −4.5%, noise |

The 65,536-tap runs fell into two groups, about 100 and 130 ns, in both
builds (from 97 to 142 ns), so that row shows no difference. Two other ways
were measured and not taken: only dropping the copy of the outgoing
filter's share, which nothing read in the steady state, changed the short
filters by −1.8% to −0.2% (session 2); and reading every frame's share
through a step of 0 or 1 made them 1.1–4.3% slower (session 1).

Bit for bit: `native.host`'s `long_callbacks_chunked` compares, bit for
bit, the same audio played in callbacks of different lengths through a
replacement and new settings, so it fails if the steady chunks mix
differently from the ramping ones. In addition, a scratch program played 400 callbacks of 1 to 4,096 frames
through a stereo filter with a dry signal, in float at Latency 0 and 256 and
in double at Latency 0 and 128, while changing Gain, Mix, bypass and mute
and replacing the filter. All 21 MB of output from the baseline and
candidate libraries were the same.

## Supported workloads

PERF-3's one measurement exercise (21 November 2026): callback times,
memory and preparation for long and multichannel filters, played through
`HostProcessor` as the plug-ins drive the engine, on the Linux cloud VM and
on GitHub's Linux, macOS arm64 and Windows runners, each with the FFT
library its plug-ins ship. These are shared machines, so the figures are
indicative: they show the size of each cost and how it grows, not the exact
figures a quiet desktop such as jrp's M5 Max would give, and they are no
real-time guarantee. The user guides' statement of what a plug-in handles
([limits](../use/limits.md#filter-length-channels-and-processor-load)) rests
on this section.

**Source.** `main` at `16cc484` (0.17.0) with PERF-3's
[`workloads.py`](../../tests/native/benchmarks/workloads.py), which runs
`convolver_callback_benchmark` once per measurement, in its own process, and
records the process's peak resident memory. Release builds, sanitizers off.
The runner figures come from the
[Workload measurements](../../.github/workflows/workloads.yml) workflow's run
44908995160 on `4b17fa4`. That run's Linux job asked the newest-compiler
action for Clang, but CMake still took the image's plain `c++`, GCC 15.2.0
(the action puts `clang++` first on the path, not `c++`); GCC 15.2.0 is
also the newest GCC on the image, which the candidates build with, so the
workflow now asks for GCC. A second run (44910521347 on `ab321ee`) drew
other CPUs: an AMD EPYC 9V45 for Linux and an EPYC 9V74 for Windows. It
cost 14 to 32% less on Linux and 20% less to 15% more on Windows. The
overall verdict below did not change, though the 7.1 matrix at 96 kHz fell
just under 25% of a core on the faster Linux CPU. The tables use the first,
slower run; the raw data holds both.

| Machine (`run` in the raw data) | CPU | System | Compiler | FFT, kernels |
| --- | --- | --- | --- | --- |
| Cloud VM (`cloud-vm-ooura`, `cloud-vm-fftw`) | Intel Xeon @ 2.30 GHz (KVM), 4 vCPUs | Ubuntu 24.04 | Clang 18.1.3 | Ooura, AVX2+FMA; FFTW 3.3.10 in the comparison below |
| Linux runner (`linux-runner`) | Intel Xeon 6973P-C, 4 vCPUs | Ubuntu 26.04 image 20261116.202.1 | GCC 15.2.0 | Ooura, AVX2+FMA |
| macOS runner (`macos-runner`) | Apple M1 (Virtual), 3 vCPUs | macOS 26.7.2, image 20261117.0516.1 | AppleClang 21.0.0 (Xcode 26.6) | Accelerate, baseline |
| Windows runner (`windows-runner`) | AMD EPYC 7763, 4 vCPUs | Windows Server 2025, image 20261116.315.1 | MSVC 19.52 | Ooura, AVX2+FMA |
| Second run (`linux-runner-2`, `windows-runner-2`) | AMD EPYC 9V45 (Linux), EPYC 9V74 (Windows), 4 vCPUs | As above | As above | As above |

**Workloads.** Noise filters, whose cost does not depend on their content:
room correction and crossovers at 65,536 taps (1.4 s at 48 kHz, typical of
DRC and Audiolense output), stereo correction (2 paths), a 2-to-6 crossover
(6), 5.1 and 7.1 correction (6 and 8, one per channel) and a full 7.1
matrix (64); reverbs of 10, 30 and 60 s in stereo (2 paths) and true stereo
(4), and a 10 s 7.1 reverb (8). Each at 48 and 96 kHz: the benchmark always
builds 48 kHz filters, and the engine's work does not depend on the rate,
so a 96 kHz workload is the same filter with twice the taps, and its share
of a core and its callback period are given at 96 kHz. Each ran warm (a
full history) at Latency 0, the plug-ins' default, and 256, in 64- and
512-frame callbacks, 1 s timed per run; a first load (`startup`) and a live
replacement (`replace`) ran at Latency 0 in 512-frame callbacks. Three
rounds, every other one in reverse order; the tables give medians. The
true-stereo 60 s filter at 96 kHz (88 MiB of samples) is over the plug-ins'
64 MiB saved-state limit, so it is command-line work only; every other
workload fits.
[Raw data](../benchmarks/2026-11-21-perf3-workloads.csv): every run, labelled
as in the machine table, with the columns these tables need (the script's
own CSV also repeats the machine's description, routing and saved-state
size on every row).

Mean processing time as a percentage of one core, Latency 0, 64-frame
callbacks. 512-frame callbacks are within about 15% of these on the runners
and up to 26% on the VM. Every percentage that a later sentence or the
user guide gives as "up to" is rounded up. Latency 0 costs 20 to 40% more than Latency 256 for
the room-correction filters on the Linux and Windows runners (up to 60% on
the VM and the virtual Mac), and 0 to 15% more for the reverbs on the Linux
runner, the quietest machine:

| Workload | Taps | Paths | Cloud VM | Linux | macOS | Windows |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| stereo correction, 48 kHz | 65,536 | 2 | 0.7 | 0.6 | 0.7 | 1.0 |
| stereo correction, 96 kHz | 131,072 | 2 | 1.8 | 1.4 | 1.5 | 2.1 |
| 2-to-6 crossover, 48 kHz | 65,536 | 6 | 1.6 | 1.3 | 1.4 | 2.1 |
| 2-to-6 crossover, 96 kHz | 131,072 | 6 | 3.9 | 3.2 | 3.2 | 4.6 |
| 5.1 correction, 48 kHz | 65,536 | 6 | 2.3 | 1.8 | 1.6 | 2.9 |
| 5.1 correction, 96 kHz | 131,072 | 6 | 5.4 | 4.2 | 4.1 | 6.1 |
| 7.1 correction, 48 kHz | 65,536 | 8 | 3.2 | 2.4 | 2.3 | 3.8 |
| 7.1 correction, 96 kHz | 131,072 | 8 | 7.1 | 5.6 | 5.7 | 8.2 |
| 7.1 matrix, 48 kHz | 65,536 | 64 | 18.1 | 12.2 | 10.7 | 18.6 |
| 7.1 matrix, 96 kHz | 131,072 | 64 | 44.7 | 31.5 | 27.3 | 40.4 |
| stereo reverb 10 s, 48 kHz | 480,000 | 2 | 1.2 | 1.0 | 1.0 | 1.4 |
| stereo reverb 10 s, 96 kHz | 960,000 | 2 | 3.4 | 2.6 | 2.7 | 3.3 |
| stereo reverb 30 s, 48 kHz | 1,440,000 | 2 | 2.1 | 1.6 | 1.7 | 2.0 |
| stereo reverb 30 s, 96 kHz | 2,880,000 | 2 | 7.3 | 5.3 | 5.5 | 5.5 |
| stereo reverb 60 s, 48 kHz | 2,880,000 | 2 | 3.6 | 2.7 | 2.8 | 2.7 |
| stereo reverb 60 s, 96 kHz | 5,760,000 | 2 | 16.4 | 10.8 | 10.4 | 9.1 |
| true stereo reverb 10 s, 48 kHz | 480,000 | 4 | 2.1 | 1.6 | 1.7 | 2.2 |
| true stereo reverb 10 s, 96 kHz | 960,000 | 4 | 6.9 | 4.7 | 4.6 | 5.3 |
| true stereo reverb 30 s, 48 kHz | 1,440,000 | 4 | 4.0 | 2.9 | 3.0 | 3.2 |
| true stereo reverb 30 s, 96 kHz | 2,880,000 | 4 | 14.3 | 10.3 | 10.3 | 10.5 |
| true stereo reverb 60 s, 48 kHz | 2,880,000 | 4 | 8.6 | 5.2 | 5.6 | 5.2 |
| true stereo reverb 60 s, 96 kHz | 5,760,000 | 4 | 28.3 | 22.8 | 19.5 | 17.2 |
| 7.1 reverb 10 s, 48 kHz | 480,000 | 8 | 5.2 | 4.0 | 3.8 | 5.9 |
| 7.1 reverb 10 s, 96 kHz | 960,000 | 8 | 18.1 | 11.4 | 10.4 | 15.0 |

The 99th-percentile callback, as a percentage of its period (1,333 µs for 64
frames at 48 kHz, 667 µs at 96 kHz), the highest over the four settings; and
the worst single callback of all rounds on the Linux runner, the quietest
machine, over the same settings, also as a percentage of its period:

| Workload | Cloud VM | Linux | macOS | Windows | Worst on Linux |
| --- | ---: | ---: | ---: | ---: | ---: |
| stereo correction, 48 kHz | 3 | 3 | 2 | 4 | 19 |
| stereo correction, 96 kHz | 8 | 5 | 6 | 8 | 21 |
| 2-to-6 crossover, 48 kHz | 5 | 3 | 4 | 5 | 8 |
| 2-to-6 crossover, 96 kHz | 14 | 7 | 8 | 11 | 28 |
| 5.1 correction, 48 kHz | 7 | 4 | 3 | 7 | 42 |
| 5.1 correction, 96 kHz | 14 | 8 | 11 | 13 | 14 |
| 7.1 correction, 48 kHz | 8 | 5 | 5 | 8 | 13 |
| 7.1 correction, 96 kHz | 16 | 10 | 14 | 16 | 46 |
| 7.1 matrix, 48 kHz | 32 | 17 | 29 | 33 | 21 |
| 7.1 matrix, 96 kHz | 68 | 41 | 63 | 67 | 52 |
| stereo reverb 10 s, 48 kHz | 7 | 5 | 3 | 8 | 10 |
| stereo reverb 10 s, 96 kHz | 15 | 10 | 7 | 17 | 19 |
| stereo reverb 30 s, 48 kHz | 7 | 5 | 5 | 9 | 10 |
| stereo reverb 30 s, 96 kHz | 18 | 12 | 12 | 18 | 28 |
| stereo reverb 60 s, 48 kHz | 9 | 6 | 7 | 10 | 21 |
| stereo reverb 60 s, 96 kHz | 32 | 17 | 30 | 22 | 38 |
| true stereo reverb 10 s, 48 kHz | 8 | 6 | 5 | 10 | 11 |
| true stereo reverb 10 s, 96 kHz | 19 | 14 | 10 | 20 | 20 |
| true stereo reverb 30 s, 48 kHz | 9 | 6 | 6 | 10 | 10 |
| true stereo reverb 30 s, 96 kHz | 31 | 16 | 24 | 24 | 23 |
| true stereo reverb 60 s, 48 kHz | 15 | 8 | 14 | 12 | 13 |
| true stereo reverb 60 s, 96 kHz | 53 | 29 | 60 | 38 | 75 |
| 7.1 reverb 10 s, 48 kHz | 12 | 8 | 10 | 14 | 11 |
| 7.1 reverb 10 s, 96 kHz | 32 | 19 | 25 | 37 | 39 |

Peak resident memory beyond an empty processor (19 MiB on the Linux
runner), in MiB, while playing and during a live replacement (two filters
and two engines). The four machines agree to within a few MiB; these are
the Linux runner's. Below about 10 MiB the figure is lost in the empty
process's own pages. The figure includes the filter's samples, which a
plug-in also keeps, and the benchmark's record of its callback times (8
bytes a callback), which raises the empty process's figure on the macOS and
Windows runners when many short callbacks are timed. Correction (29
November 2026): on Linux the measured peak includes the pages of the Python
script that starts each run, about 19 MiB, because the peak a process
reports carries over when it starts another program; the Linux figures
below therefore understate what a large filter adds by roughly that much,
and the claim that the four machines agree does not hold. The Windows
runner, whose empty run is about 6 MiB, gives the better figure
([again at 0.22.17](#again-at-02217-with-pffft)):

| Workload | Filter samples | Playing | Replacing |
| --- | ---: | ---: | ---: |
| stereo correction, 48 kHz | 0.5 | < 10 | < 10 |
| stereo correction, 96 kHz | 1.0 | < 10 | < 10 |
| 2-to-6 crossover, 48 kHz | 1.5 | < 10 | < 10 |
| 2-to-6 crossover, 96 kHz | 3.0 | < 10 | 10 (3.4×) |
| 5.1 correction, 48 kHz | 1.5 | < 10 | < 10 |
| 5.1 correction, 96 kHz | 3.0 | < 10 | 18 (6.1×) |
| 7.1 correction, 48 kHz | 2.0 | < 10 | < 10 |
| 7.1 correction, 96 kHz | 4.0 | < 10 | 29 (7.2×) |
| 7.1 matrix, 48 kHz | 16.0 | 40 (2.5×) | 94 (5.9×) |
| 7.1 matrix, 96 kHz | 32.0 | 92 (2.9×) | 198 (6.2×) |
| stereo reverb 10 s, 48 kHz | 3.7 | < 10 | 25 (6.9×) |
| stereo reverb 10 s, 96 kHz | 7.3 | 25 (3.4×) | 62 (8.5×) |
| stereo reverb 30 s, 48 kHz | 11.0 | 43 (3.9×) | 99 (9.0×) |
| stereo reverb 30 s, 96 kHz | 22.0 | 98 (4.4×) | 209 (9.5×) |
| stereo reverb 60 s, 48 kHz | 22.0 | 98 (4.4×) | 209 (9.5×) |
| stereo reverb 60 s, 96 kHz | 43.9 | 208 (4.7×) | 429 (9.8×) |
| true stereo reverb 10 s, 48 kHz | 7.3 | 17 (2.3×) | 48 (6.5×) |
| true stereo reverb 10 s, 96 kHz | 14.6 | 47 (3.2×) | 106 (7.3×) |
| true stereo reverb 30 s, 48 kHz | 22.0 | 76 (3.4×) | 165 (7.5×) |
| true stereo reverb 30 s, 96 kHz | 43.9 | 164 (3.7×) | 341 (7.8×) |
| true stereo reverb 60 s, 48 kHz | 43.9 | 164 (3.7×) | 341 (7.8×) |
| true stereo reverb 60 s, 96 kHz | 87.9 | 340 (3.9×) | 693 (7.9×) |
| 7.1 reverb 10 s, 48 kHz | 14.6 | 62 (4.3×) | 138 (9.4×) |
| 7.1 reverb 10 s, 96 kHz | 29.3 | 136 (4.6×) | 286 (9.7×) |

Preparation (transforming the filter for the engine, off the audio thread),
in ms; decoding the file or saved state comes on top:

| Workload | Cloud VM | Linux | macOS | Windows |
| --- | ---: | ---: | ---: | ---: |
| stereo correction, 48 kHz | 3 | 2 | 3 | 2 |
| stereo correction, 96 kHz | 5 | 3 | 3 | 4 |
| 2-to-6 crossover, 48 kHz | 5 | 4 | 5 | 5 |
| 2-to-6 crossover, 96 kHz | 11 | 8 | 6 | 10 |
| 5.1 correction, 48 kHz | 6 | 4 | 4 | 6 |
| 5.1 correction, 96 kHz | 13 | 10 | 8 | 11 |
| 7.1 correction, 48 kHz | 8 | 7 | 5 | 8 |
| 7.1 correction, 96 kHz | 17 | 13 | 8 | 15 |
| 7.1 matrix, 48 kHz | 52 | 40 | 31 | 54 |
| 7.1 matrix, 96 kHz | 111 | 80 | 47 | 106 |
| stereo reverb 10 s, 48 kHz | 16 | 13 | 8 | 14 |
| stereo reverb 10 s, 96 kHz | 32 | 26 | 18 | 28 |
| stereo reverb 30 s, 48 kHz | 49 | 38 | 24 | 41 |
| stereo reverb 30 s, 96 kHz | 107 | 71 | 35 | 84 |
| stereo reverb 60 s, 48 kHz | 100 | 77 | 38 | 84 |
| stereo reverb 60 s, 96 kHz | 198 | 151 | 92 | 162 |
| true stereo reverb 10 s, 48 kHz | 29 | 24 | 19 | 27 |
| true stereo reverb 10 s, 96 kHz | 57 | 43 | 24 | 53 |
| true stereo reverb 30 s, 48 kHz | 85 | 62 | 45 | 79 |
| true stereo reverb 30 s, 96 kHz | 181 | 132 | 79 | 160 |
| true stereo reverb 60 s, 48 kHz | 194 | 134 | 83 | 161 |
| true stereo reverb 60 s, 96 kHz | 392 | 280 | 146 | 311 |
| 7.1 reverb 10 s, 48 kHz | 63 | 48 | 31 | 56 |
| 7.1 reverb 10 s, 96 kHz | 133 | 102 | 75 | 114 |

What the runs show:

- **Every workload that fits the saved-state limit keeps up with room to
  spare, except the full 7.1 matrix at 96 kHz,** by jrp's criteria for
  supported workloads ([decisions](../project/decisions.md#releases)): mean at most 25% of one core and
  99th-percentile callback at most half its period on every machine
  measured, at both latencies and both callback sizes. Every other
  workload used at most 20% of a core (the 60 s stereo reverb at 96 kHz on
  the VM) and its 99th percentile at most 37% of the period. The 7.1
  matrix at 96 kHz used 18 to 52% of a core over the settings (27 to 45% at
  Latency 0 in 64-frame callbacks), with 99th percentiles up to 68% of the
  period; at Latency 256 it met the criteria on the Linux and macOS
  runners.
- **The longest callbacks are outliers whose cause is not established.**
  The benchmark records wall-clock time only, so it cannot separate the
  engine's own work from time the machine spent elsewhere, such as
  scheduling, interrupts or the hypervisor; telling them apart would need a
  system trace of the audio thread (such as `perf sched` on Linux or
  Instruments on macOS). On the first Linux runner the longest callback
  stayed within 46% of the period for every supported workload (52% for
  the 7.1 matrix at 96 kHz, 75% for the command-line-only filter); on the
  second it reached 1.3 periods. On the VM an empty 64-tap filter's longest
  callback took 2.2 periods, and 1.3 on the Windows runner; that filter
  does almost no work, which suggests the machine rather than the engine
  but does not show it. The largest outlier in the data is on the macOS
  runner: one 7.1 correction run at
  96 kHz (Latency 256, 64-frame callbacks, round 2) had a 99th percentile
  of 69 µs and a longest callback of 23.7 ms, against a period of 0.667 ms.
  The criteria judge the 99th percentile, not the longest callback, so
  such outliers do not decide whether a workload is supported.
- **Cost grows in proportion to length beyond about 30 s at 48 kHz.**
  Doubling 2,880,000 taps to 5,760,000 cost 1.65 to 2.25 times as much,
  where tripling 480,000 to 1,440,000 cost 1.45 to 1.9 times as much: the
  engine's largest block was 8,192 frames, so beyond that every further
  8,192 taps add the same work (16,384 since
  [PERF-49](#largest-block-on-the-x86-64-runners)).
- **Memory is about 2.3 to 5 times the filter's samples while playing, and
  6 to 10 times during a replacement,** for the filters of 7 MiB and more,
  large enough to measure. One filter per channel costs the most and true
  stereo and the 7.1 matrix less, consistent with each path keeping an input
  history unless it shares its input with others. A 30 s true-stereo filter at 48 kHz (22 MiB of samples) used
  76 MiB playing and 165 MiB while being replaced.
- **Preparation takes about 10 to 17 ms per million samples** on the x86
  machines (up to 21 for the shortest filters on the VM; 6 to 10 on the
  virtual M1), so a 30 s stereo filter at 48 kHz
  prepares in 24 to 49 ms. The [load-timing limits](load-timing.md) were
  set for stereo filters: 100 ms for filters up to 10 s and 250 ms for
  30 s. The 10 s 7.1 reverb at 96 kHz prepares in 75 to 133 ms, over the
  first on three of the four machines, and the 60 s filters that fit in up
  to 198 ms, before decoding is counted.
- **FFTW against Ooura on the cloud VM** (the same build otherwise; Ubuntu's
  FFTW 3.3.10 with estimate plans, as the command-line tool uses on Linux):
  FFTW cost 15 to 40% less for the room-correction and crossover filters
  (the 7.1 matrix at 96 kHz was level) and for most of the 10 s reverbs.
  For the 30 and 60 s reverbs the two were level within the VM's spread,
  often 30% or more between rounds: there the multiply-accumulate, not the
  transforms, takes the time. FFTW prepared short filters more slowly (6
  against 3 ms for stereo correction at 48 kHz: its planning) and long ones
  faster (144 against 194 ms for the 60 s true-stereo filter at 48 kHz).
- **Windows is the slowest of the runners on short multichannel filters**
  (Ooura, MSVC on an EPYC 7763: up to 1.7 times the Linux runner) and the
  fastest on the longest reverbs. The CPU and compiler both differ, so this
  does not separate the two.

What this means for the items waiting on PERF-3:

- **FFT-2** (another FFT library): where the transforms matter
  (room correction and crossovers), FFTW cost up to 40% less than the
  plug-ins' Ooura on the VM, so a faster library for the Linux and Windows
  plug-ins could save up to about a third there; for long reverbs it would
  save nothing measurable. Those filters already use at most 4% of a core
  at 48 kHz and 9% at 96 kHz (the 7.1 matrix aside), so no supported workload needs it, and FFT-2
  stays parked.
- **PLUG-11** (FFTW planning in FFTW-built plug-ins): FFTW with estimate plans is
  already the cheaper library where the transforms matter; measured plans
  could add to that only in plug-ins built with FFTW, which no release
  ships. Not shown to be needed.
- **VST3-5** (progress for slow preparation): for the stereo filters up to
  30 s the load-timing tests already judge, preparation stays well inside
  the limits. The 10 s 7.1 reverb and the 7.1 matrix at 96 kHz pass the
  100 ms limit on preparation alone on the slower machines, and the 60 s
  filters approach 250 ms (no limit is set for them), so they may hold a
  host's thread too long. Running the load-timing tests with those filters
  would show whether they do, and decide VST3-5.
- **PERF-2's tuning:** a largest block above 8,192 frames was the evident
  experiment for filters longer than about 30 s; PERF-49 raised it to
  16,384 ([on the x86-64 runners](#largest-block-on-the-x86-64-runners)). Latency 0's extra cost on
  room-correction filters (20 to 40% on the quieter runners) is the other, and needs jrp's Apple
  silicon measurements; the virtual M1 here is indicative only.
- **EDGE-11's other candidates:** no supported workload needs them to play
  in real time. The one that falls short, the full 7.1 matrix at 96 kHz,
  is what the shared-mix candidates (fused accumulation and one inverse
  transform per output) target; it is a measured limitation only if users
  need full matrices at 96 kHz.
- **Threads** ([architecture](architecture.md#threads-and-cores)): the
  architecture page revisits a helper thread if one instance needs a large
  share of a core. Only the 7.1 matrix at 96 kHz did (up to 52% on the VM);
  like EDGE-11's candidates, that is a reason only if users need it.

### The everyday budget

Beside the supported ceiling, the two most common uses have a budget of
their own (PERF-21, [decisions](../project/decisions.md#releases)): stereo
room correction and the 2-to-6 crossover, with 65,536-tap filters, stay at
or under **3% of one core** at 48 kHz, Latency 0 and 64-frame callbacks,
the median over rounds of the mean processing time. That keeps everyday
listening cheap enough to leave the host room for everything else, and
catches an engine change that makes it dearer long before the ceiling
would. On 21 November 2026 the four machines above measured 0.6 to 1.0%
for stereo correction and 1.3 to 2.1% for the crossover, the most on the
Windows runner: about a third of the budget to spare there.

[`workloads.py`](../../tests/native/benchmarks/workloads.py) opens every
summary with both verdicts: each budgeted workload against the budget, and
each workload measured at all four warm settings against the ceiling. It
exits with status 1 when a budgeted workload is over the budget, after
writing the summary; a workload over the ceiling is reported only, since
the full 7.1 matrix at 96 kHz is known to be over it. With `--budget` it
measures only the two workloads at the budget's setting, five rounds, in
about ten seconds on the cloud VM. Before each preview the
[release steps](releasing.md#candidates) run it on the tag, on the Linux,
macOS and Windows runners. The cloud VM and jrp's Mac run it when someone
measures there.

On 25 November 2026 (`main` at `eb79d6e`, 0.18.18; the cloud VM, now an
Intel Xeon @ 2.10 GHz, 4 vCPUs, Clang 18.1.3, Ooura with AVX2+FMA),
`--budget` gave 0.90% for stereo correction (0.86 to 0.93 over five
rounds) and 1.95% for the crossover (1.86 to 2.38). The workflow's budget
run the same day (45656957150, on `4f286bc`) gave 0.79 and 1.65% on the
Linux runner (AMD EPYC 7763) and 1.02 and 2.19% on the Windows runner;
the macOS runner's job passed, so both were within the budget there too.

### Again at 0.22.17, with PFFFT

The same measurement repeated on 29 November 2026 after the Linux and
Windows plug-ins changed from Ooura to PFFFT (FFT-2): the
[Workload measurements](../../.github/workflows/workloads.yml) run
46208651129 on `main` at `4656486` (0.22.17), three rounds, each runner
with the FFT library its plug-ins ship. The runners drew different CPUs
from 21 November, so the change since then mixes the FFT library, the
engine changes in between and the machine; the three columns of this run
are comparable with each other only as far as their CPUs are.
[Raw data](../benchmarks/2026-11-29-workloads-0.22.17.csv), in the same
columns as the first run's.

| Machine (`run` in the raw data) | CPU | System | Compiler | FFT, kernels |
| --- | --- | --- | --- | --- |
| Linux runner (`linux-runner`) | AMD EPYC 9V74, 4 vCPUs | Ubuntu 26.04 image 20261122.9.1 | GCC 15.2.0 | PFFFT, AVX2+FMA |
| macOS runner (`macos-runner`) | Apple M1 (Virtual), 3 vCPUs | macOS 26 arm64 image 20261123.0526.1 | AppleClang (Xcode 26.6) | Accelerate, baseline |
| Windows runner (`windows-runner`) | AMD EPYC 9V45, 4 vCPUs | Windows Server 2025 image 20261123.321.1 | MSVC 19.52 | PFFFT, AVX2+FMA |

Mean processing time as a percentage of one core, Latency 0, 64-frame
callbacks, with the 21 November figures for the Linux and Windows runners
(Ooura then) beside them:

| Workload | Linux | macOS | Windows | Linux, 21 Nov | Windows, 21 Nov |
| --- | ---: | ---: | ---: | ---: | ---: |
| stereo correction, 48 kHz | 0.34 | 0.51 | 0.39 | 0.6 | 1.0 |
| stereo correction, 96 kHz | 0.78 | 1.2 | 0.88 | 1.4 | 2.1 |
| 2-to-6 crossover, 48 kHz | 0.79 | 1.4 | 0.89 | 1.3 | 2.1 |
| 2-to-6 crossover, 96 kHz | 1.9 | 2.9 | 2.0 | 3.2 | 4.6 |
| 5.1 correction, 48 kHz | 1.0 | 1.5 | 1.1 | 1.8 | 2.9 |
| 5.1 correction, 96 kHz | 2.3 | 3.3 | 2.6 | 4.2 | 6.1 |
| 7.1 correction, 48 kHz | 1.3 | 2.0 | 1.5 | 2.4 | 3.8 |
| 7.1 correction, 96 kHz | 3.1 | 5.0 | 3.8 | 5.6 | 8.2 |
| 7.1 matrix, 48 kHz | 8.2 | 9.9 | 9.6 | 12.2 | 18.6 |
| 7.1 matrix, 96 kHz | 22.5 | 29.7 | 23.4 | 31.5 | 40.4 |
| stereo reverb 10 s, 48 kHz | 0.58 | 0.89 | 0.64 | 1.0 | 1.4 |
| stereo reverb 10 s, 96 kHz | 2.0 | 2.4 | 2.2 | 2.6 | 3.3 |
| stereo reverb 30 s, 48 kHz | 1.5 | 1.6 | 1.4 | 1.6 | 2.0 |
| stereo reverb 30 s, 96 kHz | 5.3 | 4.9 | 4.6 | 5.3 | 5.5 |
| stereo reverb 60 s, 48 kHz | 2.6 | 2.3 | 2.4 | 2.7 | 2.7 |
| stereo reverb 60 s, 96 kHz | 9.9 | 9.0 | 8.8 | 10.8 | 9.1 |
| true stereo reverb 10 s, 48 kHz | 1.1 | 1.5 | 1.2 | 1.6 | 2.2 |
| true stereo reverb 10 s, 96 kHz | 3.9 | 4.3 | 3.5 | 4.7 | 5.3 |
| true stereo reverb 30 s, 48 kHz | 2.7 | 2.8 | 2.4 | 2.9 | 3.2 |
| true stereo reverb 30 s, 96 kHz | 10.3 | 9.9 | 8.8 | 10.3 | 10.5 |
| true stereo reverb 60 s, 48 kHz | 5.1 | 4.9 | 4.4 | 5.2 | 5.2 |
| true stereo reverb 60 s, 96 kHz | 19.4 | 16.1 | 16.4 | 22.8 | 17.2 |
| 7.1 reverb 10 s, 48 kHz | 2.9 | 3.1 | 3.0 | 4.0 | 5.9 |
| 7.1 reverb 10 s, 96 kHz | 9.1 | 9.4 | 8.6 | 11.4 | 15.0 |

The 99th-percentile callback as a percentage of its period, the highest
over the four settings:

| Workload | Linux | macOS | Windows |
| --- | ---: | ---: | ---: |
| stereo correction, 48 kHz | 1 | 1 | 1 |
| stereo correction, 96 kHz | 2 | 3 | 3 |
| 2-to-6 crossover, 48 kHz | 1 | 3 | 2 |
| 2-to-6 crossover, 96 kHz | 3 | 5 | 4 |
| 5.1 correction, 48 kHz | 2 | 2 | 2 |
| 5.1 correction, 96 kHz | 4 | 6 | 5 |
| 7.1 correction, 48 kHz | 2 | 4 | 3 |
| 7.1 correction, 96 kHz | 5 | 11 | 7 |
| 7.1 matrix, 48 kHz | 10 | 13 | 13 |
| 7.1 matrix, 96 kHz | 28 | 57 | 34 |
| stereo reverb 10 s, 48 kHz | 2 | 3 | 3 |
| stereo reverb 10 s, 96 kHz | 5 | 6 | 7 |
| stereo reverb 30 s, 48 kHz | 3 | 4 | 3 |
| stereo reverb 30 s, 96 kHz | 8 | 15 | 8 |
| stereo reverb 60 s, 48 kHz | 4 | 8 | 6 |
| stereo reverb 60 s, 96 kHz | 13 | 20 | 14 |
| true stereo reverb 10 s, 48 kHz | 3 | 6 | 3 |
| true stereo reverb 10 s, 96 kHz | 7 | 10 | 7 |
| true stereo reverb 30 s, 48 kHz | 4 | 9 | 4 |
| true stereo reverb 30 s, 96 kHz | 13 | 19 | 13 |
| true stereo reverb 60 s, 48 kHz | 7 | 9 | 11 |
| true stereo reverb 60 s, 96 kHz | 23 | 36 | 22 |
| 7.1 reverb 10 s, 48 kHz | 4 | 5 | 5 |
| 7.1 reverb 10 s, 96 kHz | 12 | 14 | 19 |

Preparation in ms (startup, Latency 0, 512-frame callbacks):

| Workload | Linux | macOS | Windows |
| --- | ---: | ---: | ---: |
| stereo correction, 48 kHz | 1 | 2 | 1 |
| stereo correction, 96 kHz | 3 | 4 | 2 |
| 2-to-6 crossover, 48 kHz | 3 | 4 | 2 |
| 7.1 correction, 96 kHz | 10 | 13 | 6 |
| 7.1 matrix, 96 kHz | 52 | 80 | 41 |
| stereo reverb 10 s, 48 kHz | 9 | 15 | 6 |
| stereo reverb 30 s, 48 kHz | 26 | 23 | 16 |
| stereo reverb 60 s, 96 kHz | 104 | 81 | 59 |
| true stereo reverb 30 s, 48 kHz | 44 | 85 | 29 |
| true stereo reverb 60 s, 96 kHz | 168 | 137 | 109 |
| 7.1 reverb 10 s, 96 kHz | 70 | 48 | 44 |

What changed:

- **Every workload that fits the saved-state limit is now within the
  ceiling on the Linux and Windows runners, the full 7.1 matrix at 96 kHz
  included** (18.6 to 23.6% of a core over the four settings, p99 at most
  34% of the period). On the virtual M1, with Accelerate, the matrix at
  96 kHz is still over: 29.7% of a core at Latency 0 in 64-frame callbacks
  and a p99 of 57% of the period.
- **On the Linux and Windows runners room correction and crossovers cost
  39 to 61% less than on 21 November** (the 7.1 matrix 29 to 48% less),
  where the transforms take much of the time; the 10 s reverbs 17 to 54%
  less, and the 30 and 60 s reverbs, where the multiply-accumulate takes
  most of it, 0 to 30% less. The everyday budget's two workloads used 0.34
  to 0.51% (stereo correction) and 0.79 to 1.36% (crossover) of a core on
  the three runners, against 0.6 to 1.0% and 1.3 to 2.1% on 21 November.
- **Memory, from the Windows runner.** On Linux the peak a run reports
  includes the starting Python script's 19 MiB or so, so the Windows runner
  (an empty run, 512-frame callbacks: 6 MiB) gives what a filter adds. The
  30 s stereo filter at 48 kHz added 54 MiB playing and 110 MiB during a
  replacement, the 30 s true-stereo filter 87 and 176 MiB, the 7.1 matrix
  51 and 104 MiB; the M5 Max's figures (FFT-6, less its 7 MiB empty
  process) agree within a few MiB. The memory does not depend on the FFT
  library.
- **Preparation is faster on the x86 runners:** a 30 s stereo filter at
  48 kHz prepared in 26 ms on Linux and 16 ms on Windows, against 38 and
  41 ms, and every filter that fits in at most 104 ms on every runner.

### 32-bit x86 against x86-64

For the 32-bit Windows package (REL-28), the budget's two workloads on
30 November 2026, on the 4-core Linux cloud VM (Intel Xeon @ 2.10 GHz,
Ubuntu 24.04, GCC 13.3.0, Release, PFFFT 1.3.2, `main` at `420dbc2` with
the REL-28 branch's documentation only), `workloads.py --budget`, five
rounds each, the three builds one after another. The 32-bit build is the
same source with `-m32 -msse2 -mfpmath=sse` and a 32-bit static
libsndfile; GitHub's Windows runners have not measured a 32-bit build yet.
[Raw data](../benchmarks/2026-11-30-x86-32-bit-budget.csv), with a `run`
column naming the build.

| Build (`run`) | Kernels | Stereo correction, % of one core [rounds] | 2-to-6 crossover, % [rounds] |
| --- | --- | ---: | ---: |
| x86-64 (`x86-64`) | AVX2+FMA | 0.66 [0.60 to 0.67] | 1.62 [1.41 to 1.81] |
| x86-64, AVX2 kernels off (`x86-64-baseline`) | baseline | 0.78 [0.67 to 0.89] | 1.69 [1.47 to 1.94] |
| 32-bit x86 (`x86-32`) | baseline | 0.83 [0.78 to 1.12] | 1.75 [1.68 to 2.21] |

The 32-bit build took 26% more than x86-64 for stereo correction and 8%
more for the crossover; switching off the AVX2 kernels alone accounts for
most of it. The rounds overlap, so the differences are indicative, and
all three stay far within the 3% budget.

## Performance then and now

jrp's comparison of the 2006 release with the current engine (22 November
2026). The Apple M5 Max figures were measured on jrp's Mac.

In 2006, a Pentium 4 PC running Convolver could apply a stereo
room-correction filter to a minute of music in **1.5 seconds**. On an Apple
M5 Max, the old Convolver code did the equivalent work in **about 0.039
seconds**. The new computer was roughly **39 times as fast** on this task.

### Old computer versus new computer

| Computer | Convolver software | Processing speed | Time to process one minute of audio |
| --- | --- | ---: | ---: |
| Pentium 4, 2006 | Original Windows release | 40× real time | 1.5 seconds |
| Apple M5 Max | Historical 4.3 engine, rebuilt for the Mac | 1,544× real time | 0.039 seconds |
| Apple M5 Max | Current 0.18.8 engine | 1,535× real time | 0.039 seconds |

The Pentium figure comes from the 2006 release notes. The Mac tests used
`32bitFilterDRC.wav`, the only WAV in that release matching the published
description of a 65,536-tap stereo filter at 44.1 kHz. The original notes
leave the filename and buffering settings unspecified, so the comparison
across twenty years is approximate.
[Original release notes](https://sourceforge.net/p/convolver/news/2006/01/convolver-219-released/) ·
[Archived filter](https://github.com/jrp2014/convolver/blob/convolver2-19/convolver/Media/32bitFilterDRC.wav)

### Old algorithm versus new algorithm

The two Mac results are almost identical because the historical benchmark
gave both engines about **186 milliseconds of audio** to collect at a time.
The old algorithm was already efficient when it could work in large batches.

Smaller batches matter when recording. A singer listening through headphones
would hear a delay of nearly a fifth of a second. With Convolver's added
delay reduced to **5.8 milliseconds**, the old engine processed **154 seconds
of audio per second**. On the same Mac, with the same filter and the same
single-precision FFTW 3.3.11 library, the new engine processed **694
seconds per second**: **4.5 times as much audio in the same time**. Using Apple's Accelerate library,
the default in the Mac plug-in, the new engine reached **523× real time**,
or **3.4 times the old engine's speed** at the same delay.

For someone playing an album, either engine has ample capacity for this
filter. For someone recording through effects, the new algorithm's advantage
is that it can return the sound promptly while leaving more processing time
for the other tracks and effects.

**Source.** The 2006 notes for Convolver 2.19 give 40 times real time, a 3%
processor load, for a stereo 65,536-tap filter on a 3.4 GHz Pentium 4. The
Mac rows ran 4.3, released six months later; the history between the tags
`convolver2-19` and `convolver4-3` includes "Speed improvements,
particularly for shorter filters" and a newer FFTW, so the 39 times is not
the hardware alone. The archived filter at tag `convolver2-19` is 65,536
frames of stereo 32-bit float at 44.1 kHz. At 44.1 kHz, 186 milliseconds is about 8,192 frames and
5.8 milliseconds is 256 frames, a [Latency](../use/plugin-settings.md#latency-and-tail)
of 256. The current engine is 0.18.8 (`9cbcb6b`); 0.18.9 changed no engine
code. The harness compiled the historical DSP from the
`convolver4-3` tag (`ee3323f2`), before the recovered fixes in
[`historical/`](../../historical/). It used the repository's regression
harness to supply macOS types and in-memory input and routing, with two
extra zeroed floats for the old padded buffer copy. Both FFTW runs used the
same ARM NEON build. The historical score includes noise generation,
filtering and the peak scan. The playback timing uses warmed filters and
64-frame calls. The
[Mac benchmark commands and raw timings](#reproducing-the-historical-stereo-comparison)
give the settings, output checks and measurements from each round.

## Extreme levels and the FFTW plan

FFT-5, 25 November 2026, Linux cloud VM (4 x86-64 cores), Clang 18 Debug
build with the sanitizers, FFTW 3.3.10 single precision from Ubuntu 24.04.
A 3e38 tap had got no noise estimate in one such build and an estimate in
another and in the Linux Release candidate (21 November 2026, PR #261), so
this asked whether the plan FFTW chooses changes results at extreme levels.
Each run filtered 65,536 frames of the estimate's seeded noise through one
input and output, with `FftPlanning::estimate`, `measure` and `patient`.

- **Rounding:** at ordinary levels and at 1e30 alike, `measure` and
  `patient` changed up to 55,408 of the 65,536 output samples' bits against
  `estimate`, by float rounding only (the peaks agreed to five figures).
  Which runs differed changed from run to run, as `measure` times its
  candidates. The level made no difference beyond overflow.
- **Overflow:** with Latency 256 or 4096 (stages of 256 and 4096 frames),
  one tap gave infinite output from 2^127 (about 1.7e38, half the largest
  float) with every plan; at 1e37 none did. With a 65,536-frame stage no tap
  up to 3e38 overflowed, and at zero latency a single tap goes through the
  direct sum. The 3e38 tap's estimate on 21 November ran at a block of 256,
  so this machine reproduces its failure; the builds that found an estimate
  were not available to compare, so what made them differ is not known.
- **What changed:** `estimate_attenuation()` now filters the noise through
  a copy of the filter whose taps and route gains are scaled by powers of
  two to fixed levels well inside the float range, and scales the peak
  back in double; it then
  overflows only when the peak itself is beyond the largest float, which
  only a filter whose bound is beyond it can reach. Twelve random 3,000- and
  48,000-tap two-channel filters gave bit-identical noise peaks before and
  after. Playing such a filter is unchanged: one tap above 2^127 still
  overflows in the FFT stages, and the plug-ins count it as an output
  overflow (the [adapter contract](plugin-contract.md)'s processing
  faults). The command line with a block of 256 or more now passes
  `--gain-db auto` for it, as `no-clip` already did, and then stops
  mid-render with its output-overflow error, whose advice to lower
  `--gain-db` does not help there; its default zero latency uses the
  direct sum for such short filters.

## Reproduce

The benchmark programs and scripts are in
[`tests/native/benchmarks/`](../../tests/native/benchmarks/), where the
formatting checks cover them, and the dated results stay in
[`docs/benchmarks/`](../benchmarks/). The exceptions are kits pinned to an
old revision, such as the PERF-2 driver and the historical stereo kit,
which stay with their results in `docs/benchmarks/`: ruff and ShellCheck
check them, clang-format does not.

### Reproducing the historical stereo comparison

On a Mac with Apple silicon, from the root of a full Convolver clone with
the Xcode Command Line Tools, CMake, Python 3 and libsndfile installed, run
the command below. Its last argument must name a new directory. The
[script](../benchmarks/2026-11-22-macos-stereo/kit/reproduce.sh) builds
0.18.8 (`9cbcb6b`) with CMake, twice (FFTW and Accelerate), and compiles the
4.3 DSP straight from the `convolver4-3` tag into the same benchmark
programs. It downloads FFTW 3.3.11 and the Boost 1.33.1 headers and checks
their archive hashes; Boost 1.33.1 is the period version because the 2006
attenuation test's `lagged_fibonacci607` noise must match. Each measurement
first checks the output against independent double-precision sums through
the filter's tail. The CSVs, `fixtures.txt` and `provenance.txt` land in
the new directory, and `kit/check.py` prints the medians at the end.

```sh
sh docs/benchmarks/2026-11-22-macos-stereo/kit/reproduce.sh "$PWD" /tmp/convolver-stereo-run
```

The CSV files below contain the original measurements on an M5 Max with
macOS 27.2.1 and Apple Clang 21.0.0. Both engines are Release builds at
`-O3`, linked against one static FFTW 3.3.11 configured with
`--enable-float --enable-neon --enable-threads`. Warm playback (`warm` and
`warm-long`) plans every FFTW transform with `FFTW_ESTIMATE`, for both
engines; the historical scoring method and the six-channel sweep plan with
`FFTW_MEASURE`, sharing one `plans.wisdom` file across runs. Accelerate has
no planner.

The `realtime` column is seconds of audio processed per second elapsed.
Use rows for `32bitFilterDRC` and take the median of `realtime` across
rounds.

| Original timings | Rows used in the write-up |
| --- | --- |
| [Historical scoring method](../benchmarks/2026-11-22-macos-stereo/legacy-style.csv) | `latency=8192`, `backend=fftw`. Three rounds gave 1,544× for 4.3 and 1,535× for 0.18.8. |
| [Warm playback](../benchmarks/2026-11-22-macos-stereo/warm.csv) | `latency=256`, 64-frame callbacks. Five rounds gave 154× and 694× with FFTW, and 523× for 0.18.8 with Accelerate. |
| [Longer playback delays](../benchmarks/2026-11-22-macos-stereo/warm-long.csv) | The same playback measurement at 4,096 and 8,192 frames. |
| [Original six-channel sweep](../benchmarks/2026-11-22-macos-stereo/archive-sweep.csv) | The separate 48 kHz `benchmark.txt` example, with settings 0–8, twice each. |

The filters are the 65,536-frame float WAVs in `historical/Media/` at
`9cbcb6b`, with these SHA-256 hashes (`fixtures.txt` prints them).
`32bitFilterDRC.wav` is byte-identical to the file at `convolver2-19`.

| Filter | SHA-256 |
| --- | --- |
| `32bitFilterDRC.wav` | `f599ccb59cd32a0e0fd6c9d5b78d517d0c4765e0da212edf8bca4e216c3e4beb` |
| `Filter.wav` | `5487c3b7bc83b899da470912c1cf109e67ef67d84f4d2a9b40d15b1fc9cf6e29` |
| `PerfectDiracDelta-48000-1-65535.wav` | `3c0e73ddfd687704afc54aece3572a767be1015eb3ff88847f769c1eb905d78a` |

To check the archived CSVs and print their ranges and medians without
building either engine, run these commands from the repository root.

```sh
cd docs/benchmarks/2026-11-22-macos-stereo
python3 kit/check.py
```

Elapsed times vary with machine load. Repeat runs should agree on the
filter hashes above, the `latency` column and the output checks
(`oracle_relative` below 5e-5).

### Overlap-add and overlap-save

Needs a C++20 compiler and single-precision FFTW (`brew install fftw` on macOS,
`apt-get install libfftw3-dev` on Ubuntu); no CMake build is required:

```sh
sh tests/native/benchmarks/run_overlap_schemes.sh > overlap.csv   # about 1 minute
sh tests/native/benchmarks/run_overlap_schemes.sh --quick         # about 10 s, no 1M-tap cases
```

The script finds FFTW with `pkg-config` or Homebrew, compiles with `-O3 -DNDEBUG`
(override with `CXX` and `CXXFLAGS`), prints the accuracy check and compiler to
stderr and CSV to stdout.

### Building FFTW for this Apple Silicon Mac

NEON is not new in FFTW 3.3.11: earlier releases already support it. Version
3.3.11 adds Apple ARM cycle counters and SVE support, among other changes; NEON
is the SIMD backend enabled in this Mac's verified build. See the
[official release notes](https://fftw.org/release-notes.html). Rendering defaults to
`FFTW_ESTIMATE`; [offline measured planning and persisted wisdom](../use/command-line-fft-tuning.md)
are now available explicitly.

The benchmark dependency was built from the official source archive with the
following options. To reproduce in an ignored local dependency directory, start
at the Convolver repository root (Xcode command-line tools must be available):

```sh
convolver_root="$PWD"
mkdir -p build-deps
curl -fL https://fftw.org/fftw-3.3.11.tar.gz -o build-deps/fftw-3.3.11.tar.gz
shasum -a 256 build-deps/fftw-3.3.11.tar.gz
# Expected: 5630c24cdeb33b131612f7eb4b1a9934234754f9f388ff8617458d0be6f239a1
tar -xzf build-deps/fftw-3.3.11.tar.gz -C build-deps
mkdir -p build-deps/fftw-neon-build
cd build-deps/fftw-neon-build
../fftw-3.3.11/configure --prefix="$convolver_root/build-deps/fftw-neon" \
  --enable-float --enable-neon --enable-shared --disable-fortran
make -j8
make check
make install
cd "$convolver_root"
cmake -S . -B build-local-neon -DCMAKE_BUILD_TYPE=Release \
  -DCONVOLVER_FFT_BACKEND=FFTW -DCMAKE_DISABLE_FIND_PACKAGE_FFTW3f=ON \
  -DCMAKE_PREFIX_PATH="$convolver_root/build-deps/fftw-neon"
cmake --build build-local-neon --parallel
ctest --test-dir build-local-neon --output-on-failure
./build-local-neon/convolver --version
```

The FFTW package-config lookup is disabled here so an unrelated system CMake
package cannot override the intended configure/make installation. Use a fresh
Convolver build directory; existing cached library paths can select an older
installation. libsndfile must also be installed, or its prefix supplied in the
semicolon-separated `CMAKE_PREFIX_PATH` list.

The tested configure defaults selected `-O3 -mtune=native` (plus the flags listed
above). No `-ffast-math`, SVE or x86 SIMD flags were added. `--enable-float` is
essential: Convolver uses `fftwf_*`, not the double-precision API. This installs
under the repository's ignored `build-deps/` directory without changing system
libraries. The benchmark's existing installation is temporary, under
`/private/tmp/convolver-native-deps-fftw-neon`; use the instructions above for a
durable installation. Convolver's tests passed against that temporary build;
`make check` above additionally runs FFTW's own tests when reproducing.

### Compiler flags

[`compiler_flags.py`](../../tests/native/benchmarks/compiler_flags.py) builds the core
and benchmark once per flag set and alternates them over the room-correction
cases. The first kernel table in the
[archived record](../archive/reviews/2026-10-18-uniform-engine-measurements.md#speed) came from this, once per compiler and FFT
library (`|baseline` builds without the AVX2 kernels):

```sh
python3 tests/native/benchmarks/compiler_flags.py --compiler clang++ --backend OOURA --cpu 2 \
    --variant 'O3=-O3 -DNDEBUG' --variant 'O3-baseline=-O3 -DNDEBUG|baseline' \
    --variant 'O3-v3-fma=-O3 -march=x86-64-v3 -DNDEBUG|baseline' \
    --work /tmp/convolver-flags --output kernels.csv
```

The [FMA table](../archive/reviews/2026-10-18-uniform-engine-measurements.md#speed) came from this, once per compiler, with the commit before FMA
exported to a folder (`|source=` builds another source tree):

```sh
git archive 356a707 | (mkdir -p /tmp/nofma && tar -x -C /tmp/nofma)
python3 tests/native/benchmarks/compiler_flags.py --compiler clang++ --backend OOURA --cpu 1 \
    --rounds 15 --seconds 0.5 \
    --variant 'O3-baseline=-O3 -DNDEBUG|baseline' \
    --variant 'O3-avx2-nofma=-O3 -DNDEBUG|source=/tmp/nofma' --variant 'O3=-O3 -DNDEBUG' \
    --work /tmp/convolver-fma --output fma-kernels.csv
```

The [divergence table](../archive/reviews/2026-10-18-uniform-engine-measurements.md#divergence) is the output of `native.kernel_divergence` in a Release
build (`ctest -R kernel_divergence -V`, or run `convolver_kernel_divergence_tests`).

Without `--variant` it builds `-O2`, `-O3`, LTO, v3 and v3 without FMA,
or on Windows the MSVC variants below; without
`--compiler` it uses the compiler CMake finds.

`--callback` compares the portable Release settings as the plug-ins run
(PERF-65): `convolver_callback_benchmark` over stereo room correction, the
2-to-6 crossover and the 30 s stereo reverb at 48 kHz, Latency 0 and
64-frame callbacks, with the median mean time and p99 callback of each
build, and each build's `convolver_engine_tests` with its worst oracle
error. Without `--variant` it builds `-O2`, `-O3` and `-O3` with LTO, or
with MSVC (the default on Windows) `/O2 /Ob2`, `/Ob3` and link-time code
generation; the run fails if a build's oracle tests fail:

```sh
python3 tests/native/benchmarks/compiler_flags.py --callback --backend PFFFT --rounds 6 --cpu 2 \
    --work /tmp/convolver-flags --output callback-flags.csv > callback-flags.md
```

On GitHub's runners, start the
[Workload measurements](../../.github/workflows/workloads.yml) workflow by
hand with "Instead, compare Release compiler flags on Linux and Windows"
ticked (`gh workflow run workloads.yml -f flags=true`). It runs this on
Ubuntu 22.04 with the newest GCC there and on Windows Server 2022 with
Visual Studio 2022, the candidates' images and compilers, with PFFFT as
those plug-ins ship it, in about 6 minutes; each job writes the summary to
its log and job summary and keeps both files as an artifact. Run it after a
new major compiler or a substantial engine change.

### Startup, reset and loading

Build `main` and the change to compare as Release builds with
`-DCONVOLVER_BUILD_BENCHMARKS=ON` (the script needs
`convolver_callback_benchmark` in both, so copy
`tests/native/callback_benchmark.cpp` and its CMake lines into an older
tree), then:

```sh
sh tests/native/benchmarks/callback_scenarios.sh before/convolver_callback_benchmark \
    after/convolver_callback_benchmark 3 > startup-reset-load.csv   # about 15 minutes
```

Each line is `round,build,` followed by the benchmark's CSV row. One
scenario on its own, for example jrp's baseline at B = 1024:

```sh
build/convolver_callback_benchmark --scenario warm --taps 65536 --inputs 6 --outputs 6 \
    --layout matrix --block 1024 --callback 64 --seconds 5
```

### Long reverbs and zero latency

Needs the default build's libraries, CMake, git and network access (the
script fetches FFTConvolver, MIT, at a pinned commit into the build
directory):

```sh
sh tests/native/benchmarks/run_long_reverb.sh > long-reverb.csv   # about 20 minutes
sh tests/native/benchmarks/run_long_reverb.sh --quick             # 1 s per workload
build-long-reverb/convolver_long_reverb_benchmark --mode check    # oracle check, all candidates
```

One workload on its own, for example the candidate layout at zero latency:

```sh
build-long-reverb/convolver_long_reverb_benchmark --candidate nonuniform --schedule spread \
    --first 64 --largest 8192 --ratio 4 --latency 0 --ir-seconds 30 --callback 64 --seconds 5
```

The automatic-gain analysis in the
[edges plan](../project/plans/2026-11-06-edges-over-other-convolvers.md#automatic-gain)
needs only Python and numpy:
`python3 tests/native/benchmarks/auto_gain.py` ([output](../benchmarks/2026-11-07-auto-gain.txt)).

### The non-uniform engine

Needs the default build's libraries, CMake and git; each revision is
checked out into its own worktree under `--work` and built in Release:

```sh
python3 tests/native/benchmarks/compare_engines.py --baseline 5cc95cd \
    --candidate HEAD --work ../engine-compare > engines.csv   # about 40 minutes
python3 tests/native/benchmarks/compare_engines.py --baseline 5cc95cd \
    --candidate HEAD --work ../engine-compare --rounds 1 --taps 4096,480000 \
    --cmake -DCONVOLVER_FFT_BACKEND=ACCELERATE > engines-quick.csv
```

### Idle after the tail

Build `convolver_benchmark` (`-DCONVOLVER_BUILD_BENCHMARKS=ON`, Release)
from each revision. Give a revision from before EDGE-11 the branch's
`tests/native/benchmark.cpp` first, because its own has no `--silent`.
Then alternate the two, music and silence, for each case:

```sh
for round in 1 2 3 4 5; do for case in 1 3 13 14 17 18; do
  for mode in "" --silent; do for build in build-main build-candidate; do
    $build/convolver_benchmark $case 1 $mode | tail -1
  done; done
done; done
```

### Offline blocks

Build `convolver_estimate_benchmark` (Release,
`-DCONVOLVER_BUILD_BENCHMARKS=ON`) from the candidate. It uses only the
public API, so for an older revision compile
[`estimate.cpp`](../../tests/native/benchmarks/estimate.cpp) against that
revision's `libconvolver_core.a` (add `-lfftw3f` for FFTW). Then alternate
the two:

```sh
for case in "65536 stereo" "480000 stereo" "1440000 stereo" "1440000 true-stereo"; do
  for round in 1 2 3; do for build in build-main build-candidate; do
    $build/convolver_estimate_benchmark $case 1 | tail -1
  done; done
done
```

### Many estimates at once

PLUG-87 removed this benchmark with the searches it timed; check out a
revision before it (such as `36c3eaa`) to run it again. Build
`convolver_estimates_at_once_benchmark` (Release,
`-DCONVOLVER_BUILD_BENCHMARKS=ON`; it uses the private host layer), then run
each count in its own process, so that each peak is its own:

```sh
for n in 1 4 8 16; do build/convolver_estimates_at_once_benchmark $n 30 2 | tail -n +2; done
for run in 2 3; do for n in 4 8 16; do
  build/convolver_estimates_at_once_benchmark $n 30 0 | tail -1
done; done
for n in 1 4 8 16; do build/convolver_estimates_at_once_benchmark $n 30 0 manual | tail -1; done
```

For the remedies, build the benchmark at `a518e6c` as `build-before`, with
its `load(state, …)` changed to `load(std::move(state), …)` as now, and
alternate it with the current build:

```sh
for run in 1 2 3; do for n in 4 8 12 16; do for b in build-before build; do
  $b/convolver_estimates_at_once_benchmark $n 30 1 | tail -n +2
done; done; done
for n in 1 4 8 16; do build/convolver_estimates_at_once_benchmark $n 30 0 manual | tail -1; done
```

### One filter shared by several paths

Build `convolver_callback_benchmark` (Release, `-DCONVOLVER_BUILD_BENCHMARKS=ON`)
from each revision, giving a revision from before PERF-35 the branch's
`tests/native/callback_benchmark.cpp` first. Then alternate the two:

```sh
for round in 1 2 3 4 5; do for ch in 1 2 8; do for layout in each diagonal; do
  for scenario in startup warm; do for build in build-main build-candidate; do
    $build/convolver_callback_benchmark --scenario $scenario --layout $layout \
      --taps 1440000 --inputs $ch --outputs $ch --block 0 --callback 64 --seconds 2 | tail -1
  done; done
done; done; done
```

### Staggered instances

Build `convolver_instances_benchmark` (Release,
`-DCONVOLVER_BUILD_BENCHMARKS=ON`) from each revision, giving a revision
from before PERF-55 the branch's `tests/native/benchmarks/instances.cpp`
and its `CMakeLists.txt` target first. Then alternate the two:

```sh
for round in 1 2 3; do
  for args in "--instances 32" "--instances 8 --taps 1440000 --filter decaying"; do
    for build in build-base build-candidate; do
      $build/convolver_instances_benchmark $args --seconds 4 | tail -1
    done
  done
done
```

### Mixing in the steady state

Build `convolver_instances_benchmark` (Release,
`-DCONVOLVER_BUILD_BENCHMARKS=ON`) from each revision. Session 2 alternated
three builds: the baseline, the candidate, and a third (`no_old_fill`) with
only the line that copied the outgoing filter's share removed from the
baseline. Session 3 alternated the baseline and candidate at Latency 256:

```sh
for round in 1 2 3 4 5 6; do
  for build in build-base build-no-old-fill build-candidate; do
    for args in "--taps 256 --channels 8 --callback 1024" \
        "--taps 64 --channels 16 --callback 1024" \
        "--taps 256 --channels 2 --callback 64" \
        "--taps 65536 --channels 2 --callback 512"; do
      $build/convolver_instances_benchmark $args --instances 8 --seconds 2 --flat-out |
        tail -1 | sed "s|^|$build,|"
    done
  done
done
for round in 1 2 3 4 5; do
  for build in build-base build-candidate; do
    $build/convolver_instances_benchmark --taps 256 --channels 8 --callback 1024 \
      --latency 256 --instances 8 --seconds 2 --flat-out | tail -1 | sed "s|^|$build,|"
  done
done
```

Session 1 ran the first three workloads five times each, for 3 s, with a
build that kept the baseline's copies out and read every share at
`t * step`, `step` being 0 in the steady state and 1 otherwise.

### Supported workloads

Build `convolver_callback_benchmark` (Release, `-DCONVOLVER_BUILD_BENCHMARKS=ON`,
with the FFT library to measure), then run every workload for three rounds,
about 15 minutes on a 4-core machine:

```sh
python3 tests/native/benchmarks/workloads.py build/convolver_callback_benchmark \
    --rounds 3 --csv workloads.csv > workloads.md
```

`--quick` runs one round of three workloads in about 30 seconds, and
`--budget` only [the everyday budget](#the-everyday-budget)'s two workloads in
about ten. On GitHub's
runners, start the [Workload measurements](../../.github/workflows/workloads.yml)
workflow by hand (Actions, then "Run workflow", ticking "Only the everyday
budget's workloads" for `--budget`); each job writes the
summary to its log and job summary, and keeps both files as an artifact. A
job fails when a workload is over the budget.

### Comparing backends

Install CMake, a C++20 compiler, optimized single-precision FFTW and libsndfile.
Use `CMAKE_PREFIX_PATH` for libraries installed outside standard locations.

```sh
cmake -S . -B build-fftw -DCMAKE_BUILD_TYPE=Release -DCONVOLVER_FFT_BACKEND=FFTW -DCONVOLVER_BUILD_BENCHMARKS=ON
cmake -S . -B build-accelerate -DCMAKE_BUILD_TYPE=Release -DCONVOLVER_FFT_BACKEND=ACCELERATE -DCONVOLVER_BUILD_BENCHMARKS=ON
cmake --build build-fftw --parallel
cmake --build build-accelerate --parallel
ctest --test-dir build-fftw --output-on-failure
ctest --test-dir build-accelerate --output-on-failure
python3 tests/native/backend_equivalence.py build-fftw/convolver build-accelerate/convolver
python3 tests/native/benchmark_backends.py build-fftw/convolver_benchmark build-accelerate/convolver_benchmark --rounds 7 --seconds 0.35 --output benchmark.csv
```

Repeat correctness tests in separate Debug build directories with
`-DCONVOLVER_SANITIZERS=ON`. Never benchmark sanitizer builds. Native baseline
sources and dependency archive hashes are recorded in [the portable guide](../use/command-line.md).

For Ooura, configure another directory with `-DCONVOLVER_FFT_BACKEND=OOURA`
and pass that CLI/benchmark as one side of the same pairwise comparison.
Compare each backend with an independent oracle as well as with its peers.
