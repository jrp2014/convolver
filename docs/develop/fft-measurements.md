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
    plug-ins' FFT ([on Linux](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#pffft-ooura-and-fftw-on-linux)).
  - Keeping PFFFT's own bin order (FFT-10, 15 December 2026) made a
    transform pair 2–9% faster on Linux x86-64 with the same output bits;
    the whole engine's difference was within the cloud machine's noise
    ([PFFFT bin order](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#pffft-bin-order)).
  - On jrp's M5 Max (FFT-6, 29 November 2026), PFFFT cost 10–28% less CPU
    than Accelerate on every real-time workload and prepared every filter
    faster, with the same oracle accuracy; Accelerate was about 9% faster
    only for the noise estimate of 10 to 30 s reverbs. jrp kept Accelerate
    as the Mac default
    ([on Apple silicon](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)).
  - On the same Mac with the 0.13.0 engine's candidate (8 November 2026), FFTW built with NEON took
    10–28% less processing time than Accelerate, and saved wisdom a further
    3.7% (median); for one stereo 30 s instance that is 0.75% against 0.90%
    of a core ([backend and wisdom](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#backend-and-wisdom-comparison)).
- The direct sum of a filter's first taps (PERF-81 for the AVX2 kernels,
  PERF-82 for the others, 17 December 2026) takes less time for a full
  64-frame chunk, with the same output bits: 29–47% less with the AVX2
  kernels on Linux x86-64 (GCC and Clang), 67–68% less on hosted Apple
  silicon, 17–52% less on other ARM64 machines with GCC and Clang, and
  30–50% less with the SSE2 kernels with GCC and Clang. With MSVC it
  changed by −12% to +8%. At Latency 0 the median 64-frame callback fell
  3.6–7.7% on Linux x86-64
  ([the direct sum](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#the-direct-sum-of-full-chunks)).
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
  ([supported workloads](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#supported-workloads)). Stereo room correction
  and the 2-to-6 crossover stay within the everyday budget of 3% of one
  core, checked before each preview
  ([the everyday budget](#the-everyday-budget)). Measured again at 0.22.17
  (29 November 2026), with PFFFT the full 7.1 matrix at 96 kHz is also
  within the ceiling on the Linux and Windows runners (though not on the
  AMD EPYC 7763 Windows runner of 1 December, at 28.6% of a core at
  Latency 0 in 64-frame callbacks:
  [on the x86-64 runners](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#largest-block-on-the-x86-64-runners)), and room correction
  costs about half as much as on 21 November, on runners with other CPUs
  ([again at 0.22.17](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#again-at-02217-with-pffft)).
  At 1.5.12 (28 December 2026) that matrix is over the ceiling on all three
  runners (EPYC 7763 and the virtual M1) and within it on jrp's M5 Max, where
  room correction costs 19 to 23% less than in November and reverbs 31 to 45%
  less
  ([with the saved state](../archive/reviews/2026-12-28-edge-5-workloads.md)).
- A mono filter on each channel (PERF-35, 7 December 2026): prepared
  once instead of once per channel, a 30 s filter on eight channels
  prepared in about half the time and held 43% less memory, with output
  the same bit for bit
  ([one filter shared](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#one-filter-shared-by-several-paths)).
- A lone instance's busiest recurring callback (PERF-68, 17 December 2026):
  moving a transform one boundary early when the model predicts a lower
  peak reduced the median peak by 7.29% with Accelerate and 10.95% with
  PFFFT on the [M5 Max](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#m5-max-scheduler-results). The Accelerate
  crossover peak rose by 167 ns. See the [Linux comparison](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#avoiding-simultaneous-transforms)
  and the [hosted results](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#native-windows-arm64-msvc-after-fft-11) for other machines.
- Mixing when nothing ramps (PERF-85, 21 December 2026): reading the
  shares as constants took 4–8% less time per frame with short filters,
  where the mix is much of the work, with the same output bits
  ([mixing in the steady state](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#mixing-in-the-steady-state)).
- Many instances on one host thread (PERF-55, 7 December 2026): with each
  living instance's schedule started at its own point, the 99th-percentile
  callback of eight to 32 instances fell by 35–53% in 64-frame callbacks,
  and by 37% in 128-frame callbacks; a lone instance is unchanged, and
  instances playing together differ from the command line only by float
  rounding ([staggered instances](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#staggered-instances)).
- Then and now (22 November 2026, jrp's M5 Max): with a 65,536-tap stereo
  filter in large blocks, the historical 4.3 and current engines both ran
  at about 1,540 times real time, against 40 times for 2.19 on a 2006
  Pentium 4; at a Latency of 256 frames the current engine was 4.5 times as
  fast with the same FFTW 3.3.11 build
  ([performance then and now](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#performance-then-and-now); commands and raw
  timings in [reproduce](#reproducing-the-historical-stereo-comparison)).
- Extreme levels (FFT-5, 25 November 2026): the FFTW plan changed output
  only by float rounding, at every level; one tap above 2^127 (1.7e38)
  overflowed inside the convolution with every plan tried. The noise
  estimate no longer depends on either
  ([extreme levels and the FFTW plan](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#extreme-levels-and-the-fftw-plan)).
- Partition layout (29 November 2026, jrp's M5 Max): on a 30 s reverb a
  largest block of 16,384 frames cost 33% less CPU than the 8,192 shipped
  then, with peaks still small there, larger ones little more for much larger
  peaks, and 1.4 s filters never reach the cap; no user setting
  ([largest block and Latency](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#largest-block-and-latency-on-apple-silicon)).
- Largest block on x86-64 (PERF-49, 1 December 2026, GitHub's Linux and
  Windows runners, 96 kHz in 64-frame callbacks): 16,384 frames cost 16 to
  47% less CPU than 8,192 on reverbs of 10 to 60 s, with every reverb's p99
  callback under 40% of the 50% ceiling (the 7.1 matrix, which does not
  reach the cap, is unchanged); the engine uses 16,384 since
  ([on the x86-64 runners](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#largest-block-on-the-x86-64-runners)).
- Compiler flags (1 December 2026, jrp's M5 Max): neither `-O2` nor
  link-time optimisation was consistently faster than the shipped `-O3`,
  with the same oracle accuracy; jrp kept the release flags and the x86-64
  baseline ([compiler flags on Apple silicon](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#compiler-flags-on-apple-silicon)).
  On the Linux and Windows runners GCC's `-O2` was 1.2 to 1.6 times slower
  than `-O3`, and LTO and MSVC's other options were within the runners' noise
  ([Linux and Windows runners](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#compiler-flags-on-the-linux-and-windows-runners)).
- Two filters running side by side (EDGE-4, 27 December 2026, a Linux cloud
  machine) cost about twice one: 13 µs instead of 6.5 for each 64-frame
  callback with 65,536-tap stereo corrections, of 1,333 µs available
  ([two filters](../archive/reviews/2026-12-27-two-filters-side-by-side.md)).
- Banks of filters (EDGE-4, 28 December 2026, a Linux cloud machine): eight
  65,536-tap stereo corrections saved in a project opened in about 30 ms, and
  a switch to one that did not run cost 90 µs of a 64-frame callback's 1,333
  while it caught up
  ([banks](../archive/reviews/2026-12-28-banks-of-filters.md)). Since PERF-87
  (1 January 2027) the work of catching up has a budget, so a switch to an
  single 8 × 8 matrix of 64 paths cost about as much as steady playback here
  ([catching up](../archive/reviews/2027-01-01-catching-up.md)).
- Measure again on the target machine before a speed claim
  ([reproduce](#reproduce)).

The headlines of the dated measurements behind the choices in the
[FFT guide](fft-backends.md), an index of the records and the commands to
measure again. The records themselves are archived as they were measured:
[24 October to 21 December 2026](../archive/reviews/2026-10-24-fft-and-engine-measurements.md)
(FFT libraries and their planning with the current engine, the cost of
starting, resetting and replacing a filter, long reverbs, callback peaks and
the supported workloads) and
[October 2026](../archive/reviews/2026-10-18-uniform-engine-measurements.md)
(the uniform engine). Each record names its machine, build and workload, and
links its raw data in [`docs/benchmarks/`](../benchmarks/). They are records,
not a ranking that holds on every machine: later engine changes and other
machines need new measurements ([reproduce](#reproduce)). The conclusions
that guide current choices are in the FFT guide; read this page when you
need the evidence or are about to measure again.

A new measurement gets a dated record of its own in
[`docs/archive/reviews/`](../archive/reviews/README.md), with its raw data in
`docs/benchmarks/`, a headline above and its conclusion in the FFT guide.

## The everyday budget

Beside the supported ceiling
([supported workloads](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#supported-workloads)),
the two most common uses have a budget of their own (PERF-21,
[decisions](../project/decisions.md#releases)): stereo
room correction and the 2-to-6 crossover, with 65,536-tap filters, stay at
or under **3% of one core** at 48 kHz, Latency 0 and 64-frame callbacks,
the median over rounds of the mean processing time. That keeps everyday
listening cheap enough to leave the host room for everything else, and
catches an engine change that makes it dearer long before the ceiling
would.

[`workloads.py`](../../tests/native/benchmarks/workloads.py) opens every
summary with both verdicts: each budgeted workload against the budget, and
each workload measured at all four warm settings against the ceiling. It
exits with status 1 when a budgeted workload is over the budget, after
writing the summary; a workload over the ceiling is reported only. With
`--budget` it measures only the two workloads at the budget's setting, five
rounds, in about ten seconds on a 4-core cloud machine
([the commands](#supported-workloads-1)). Before each preview the
[release steps](releasing.md#candidates) run it on the tag, on the Linux,
macOS and Windows runners.

The readings so far are in the record:
[21 and 25 November 2026](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#the-everyday-budget)
and, with PFFFT, [29 November 2026](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#again-at-02217-with-pffft).

## Records

Each section of the [archived record](../archive/reviews/2026-10-24-fft-and-engine-measurements.md),
in its order. Links that other pages make to this page's former sections
arrive here.

- <a id="continuous-ab-comparison"></a>[Continuous A/B comparison](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#continuous-ab-comparison):
  <a id="preparing-matched-reverbs"></a>[Preparing matched reverbs](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#preparing-matched-reverbs)
- <a id="comparison-with-zita-convolver"></a>[Comparison with Zita Convolver](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#comparison-with-zita-convolver):
  <a id="reproduce-the-comparison"></a>[Reproduce the comparison](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#reproduce-the-comparison),
  <a id="linux-results-on-15-december-2026"></a>[Linux results on 15 December 2026](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#linux-results-on-15-december-2026)
- <a id="perf-2-backend-and-wisdom-comparison"></a><a id="comparing-accelerate-and-fftw"></a>[Comparing Accelerate and FFTW](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#comparing-accelerate-and-fftw)
- <a id="backend-and-wisdom-comparison"></a>[Backend and wisdom comparison](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#backend-and-wisdom-comparison):
  <a id="processing-savings"></a>[Processing savings](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#processing-savings),
  <a id="tuning-and-preparation-costs"></a>[Tuning and preparation costs](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#tuning-and-preparation-costs),
  <a id="simd-is-different-from-threading"></a>[SIMD is different from threading](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#simd-is-different-from-threading)
- <a id="ooura-with-the-nonuniform-engine"></a>[Ooura with the nonuniform engine](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#ooura-with-the-nonuniform-engine)
- <a id="pffft-ordered-transform-experiment"></a>[PFFFT ordered-transform experiment](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#pffft-ordered-transform-experiment)
- <a id="pffft-ooura-and-fftw-on-linux"></a>[PFFFT, Ooura and FFTW on Linux](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#pffft-ooura-and-fftw-on-linux)
- <a id="pffft-bin-order"></a>[PFFFT bin order](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#pffft-bin-order)
- <a id="the-direct-sum-of-full-chunks"></a>[The direct sum of full chunks](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#the-direct-sum-of-full-chunks):
  <a id="every-kernel-set"></a>[Every kernel set](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#every-kernel-set)
- <a id="plain-arithmetic-in-the-avx2-kernels"></a>[Plain arithmetic in the AVX2 kernels](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#plain-arithmetic-in-the-avx2-kernels)
- <a id="pffft-accelerate-and-ooura-on-apple-silicon"></a>[PFFFT, Accelerate and Ooura on Apple silicon](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)
- <a id="startup-reset-and-filter-loading"></a>[Startup, reset and filter loading](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#startup-reset-and-filter-loading)
- <a id="long-reverbs-and-zero-latency"></a>[Long reverbs and zero latency](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#long-reverbs-and-zero-latency)
- <a id="the-non-uniform-engine"></a>[The non-uniform engine](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#the-non-uniform-engine):
  <a id="the-short-filter-fix"></a>[The short-filter fix](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#the-short-filter-fix),
  <a id="on-apple-silicon"></a>[On Apple silicon](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#on-apple-silicon),
  <a id="largest-block-and-latency-on-apple-silicon"></a>[Largest block and Latency on Apple silicon](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#largest-block-and-latency-on-apple-silicon),
  <a id="largest-block-on-the-x86-64-runners"></a>[Largest block on the x86-64 runners](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#largest-block-on-the-x86-64-runners)
- <a id="compiler-flags-on-apple-silicon"></a>[Compiler flags on Apple silicon](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#compiler-flags-on-apple-silicon)
- <a id="compiler-flags-on-the-linux-and-windows-runners"></a>[Compiler flags on the Linux and Windows runners](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#compiler-flags-on-the-linux-and-windows-runners)
- <a id="idle-after-the-tail"></a>[Idle after the tail](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#idle-after-the-tail)
- <a id="offline-blocks"></a>[Offline blocks](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#offline-blocks)
- <a id="command-line-renders"></a>[Command-line renders](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#command-line-renders)
- <a id="many-estimates-at-once"></a>[Many estimates at once](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#many-estimates-at-once):
  <a id="with-a-larger-cache-and-a-limit-on-searches"></a>[With a larger cache and a limit on searches](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#with-a-larger-cache-and-a-limit-on-searches)
- <a id="one-filter-shared-by-several-paths"></a>[One filter shared by several paths](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#one-filter-shared-by-several-paths)
- <a id="finding-shared-filters"></a>[Finding shared filters](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#finding-shared-filters)
- <a id="staggered-instances"></a>[Staggered instances](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#staggered-instances)
- <a id="avoiding-simultaneous-transforms"></a>[Avoiding simultaneous transforms](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#avoiding-simultaneous-transforms):
  <a id="hosted-callback-comparisons"></a>[Hosted callback comparisons](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#hosted-callback-comparisons),
  <a id="visual-studio-2022-and-2026-on-windows"></a>[Visual Studio 2022 and 2026 on Windows](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#visual-studio-2022-and-2026-on-windows),
  <a id="tracing-the-mac-regressions"></a>[Tracing the Mac regressions](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#tracing-the-mac-regressions),
  <a id="writing-early-inverses-directly"></a>[Writing early inverses directly](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#writing-early-inverses-directly),
  <a id="callback-comparison-after-fft-10"></a>[Callback comparison after FFT-10](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#callback-comparison-after-fft-10),
  <a id="last-boundary-and-ooura"></a>[Last boundary and Ooura](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#last-boundary-and-ooura),
  <a id="native-windows-arm64-msvc-after-fft-11"></a>[Native Windows ARM64 MSVC after FFT-11](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#native-windows-arm64-msvc-after-fft-11),
  <a id="m5-max-scheduler-results"></a>[M5 Max scheduler results](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#m5-max-scheduler-results),
  <a id="repeat-on-the-m5-max"></a>[Repeat on the M5 Max](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#repeat-on-the-m5-max)
- <a id="mixing-in-the-steady-state"></a>[Mixing in the steady state](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#mixing-in-the-steady-state)
- <a id="supported-workloads"></a>[Supported workloads](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#supported-workloads):
  [The everyday budget](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#the-everyday-budget),
  <a id="again-at-02217-with-pffft"></a>[Again at 0.22.17, with PFFFT](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#again-at-02217-with-pffft),
  [again at 1.5.12, with the saved state](../archive/reviews/2026-12-28-edge-5-workloads.md),
  <a id="32-bit-x86-against-x86-64"></a>[32-bit x86 against x86-64](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#32-bit-x86-against-x86-64)
- <a id="performance-then-and-now"></a>[Performance then and now](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#performance-then-and-now):
  <a id="old-computer-versus-new-computer"></a>[Old computer versus new computer](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#old-computer-versus-new-computer),
  <a id="old-algorithm-versus-new-algorithm"></a>[Old algorithm versus new algorithm](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#old-algorithm-versus-new-algorithm)
- <a id="extreme-levels-and-the-fftw-plan"></a>[Extreme levels and the FFTW plan](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#extreme-levels-and-the-fftw-plan)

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

### <a id="long-reverbs-and-zero-latency-1"></a>Long reverbs and zero latency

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

### <a id="the-non-uniform-engine-1"></a>The non-uniform engine

Needs the default build's libraries, CMake and git; each revision is
checked out into its own worktree under `--work` and built in Release:

```sh
python3 tests/native/benchmarks/compare_engines.py --baseline 5cc95cd \
    --candidate HEAD --work ../engine-compare > engines.csv   # about 40 minutes
python3 tests/native/benchmarks/compare_engines.py --baseline 5cc95cd \
    --candidate HEAD --work ../engine-compare --rounds 1 --taps 4096,480000 \
    --cmake -DCONVOLVER_FFT_BACKEND=ACCELERATE > engines-quick.csv
```

### <a id="idle-after-the-tail-1"></a>Idle after the tail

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

### <a id="offline-blocks-1"></a>Offline blocks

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

### <a id="many-estimates-at-once-1"></a>Many estimates at once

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

### <a id="one-filter-shared-by-several-paths-1"></a>One filter shared by several paths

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

### <a id="staggered-instances-1"></a>Staggered instances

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

### <a id="mixing-in-the-steady-state-1"></a>Mixing in the steady state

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

### <a id="supported-workloads-1"></a>Supported workloads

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

### Comparing with Zita Convolver

The [runner](../../tests/native/benchmarks/run_zita.sh) compares the
[public engine with zita-convolver 4](../../tests/native/benchmarks/zita.cpp)
on Linux. Both process identical interleaved float streams at 48 kHz
with no added delay. Zita's planar input and output copies count towards
its time. On Debian 13 install `build-essential`, `cmake`, `git`, `python3`,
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
What each row checks and times is in the
[record of 15 December 2026](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#reproduce-the-comparison).

### Callback peaks

To compare the two callback schedules (PERF-68) locally, configure a
Release build with `-DCONVOLVER_BUILD_BENCHMARKS=ON` and the FFT backend
to test, then:

```sh
cmake --build build --target convolver_callback_peaks_benchmark
build/convolver_callback_peaks_benchmark --model
build/convolver_callback_peaks_benchmark --cycles 384
```

On GitHub's runners, use the
[Workload measurements](../../.github/workflows/workloads.yml) workflow
with `peaks` selected:

```sh
gh workflow run workloads.yml -f peaks=true -f rounds=4
```

Each job builds the core in Release mode, checks the engine and stress
tests and runs `--model` for sample equality. The model checks the two
schedules on identical inputs. Its cost weights stay out of the timing
data. Each timed trial uses the same 384-cycle method as above. The
[driver](../../tests/native/benchmarks/callback_peaks.py) writes the
per-workload medians to the job summary. Each `peaks-*` artifact holds
`configure.txt`, `tests.txt`, `model.csv`, `trials.csv` and `summary.md`
for a successful job. The times are in nanoseconds. A failed check stops
that job before timing. The results describe a single engine at 48 kHz
with 64-frame callbacks. A shared runner cannot tell us whether a live
host meets each deadline. The runs so far are in the
[record](../archive/reviews/2026-10-24-fft-and-engine-measurements.md#avoiding-simultaneous-transforms).
