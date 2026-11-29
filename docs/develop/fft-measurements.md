<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# FFT and engine measurements

[Documentation index](../README.md) · [FFT guide](fft-backends.md)

**In short:**

- These are dated records, each with its machine, build, workload and raw
  data; they explain the choices in the [FFT guide](fft-backends.md), which
  states the conclusions.
- In the uniform-engine measurements, long filters spent most of their time
  in the per-partition multiply-accumulate. That finding does not establish
  the FFT share of the nonuniform engine (PERF-2).
- The supported workloads (PERF-3, 21 November 2026): every filter that
  fits the plug-ins' saved state, except a full 7.1 matrix at 96 kHz,
  played in real time with room to spare on four shared machines
  ([supported workloads](#supported-workloads)). Stereo room correction
  and the 2-to-6 crossover stay within the everyday budget of 3% of one
  core, checked before each preview
  ([the everyday budget](#the-everyday-budget)). Measured again at 0.22.17
  (29 November 2026), with PFFFT the full 7.1 matrix at 96 kHz is also
  within the ceiling on the Linux and Windows runners, and room correction
  costs about half as much as on 21 November, on runners with other CPUs
  ([again at 0.22.17](#again-at-02217-with-pffft)).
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
- PFFFT against Accelerate (FFT-6, 29 November 2026, jrp's M5 Max): in one
  paired run PFFFT cost 10 to 28% less CPU than Accelerate on every
  real-time workload and prepared every filter faster, with the same oracle
  accuracy; jrp kept Accelerate as the Mac default
  ([on Apple silicon](#pffft-accelerate-and-ooura-on-apple-silicon)).
- Partition layout (29 November 2026, jrp's M5 Max): on a 30 s reverb a
  largest block of 16,384 frames cost 33% less CPU than the shipped 8,192
  with peaks still small there, larger ones little more for much larger
  peaks, and 1.4 s filters never reach the cap; no user setting
  ([largest block and Latency](#largest-block-and-latency-on-apple-silicon)).
- Measure again on the target machine before a speed claim
  ([reproduce](#reproduce)).

Dated measurements behind the choices in the [FFT guide](fft-backends.md):
FFT libraries, FFTW builds and planning, spectrum layout, shared transforms,
overlap-add against overlap-save, compiler flags and the AVX2 kernels, and the
cost of starting, resetting and replacing a filter. Each section names its
machine, build and workload, and links its raw data in
[`docs/benchmarks/`](../benchmarks/). They are records, not a ranking that
holds on every machine: later engine changes and other machines need new
measurements ([reproduce](#reproduce)). The conclusions that guide current
choices are in the FFT guide; read this page when you need the evidence or
are about to measure again.

Contents: [comparing Accelerate and FFTW](#comparing-accelerate-and-fftw) ·
[PERF-2 backend and wisdom comparison](#perf-2-backend-and-wisdom-comparison) ·
[Ooura with the new engine](#ooura-with-the-nonuniform-engine) ·
[PFFFT experiment](#pffft-ordered-transform-experiment) ·
[PFFFT, Ooura and FFTW on Linux](#pffft-ooura-and-fftw-on-linux) ·
[PFFFT, Accelerate and Ooura on Apple silicon](#pffft-accelerate-and-ooura-on-apple-silicon) ·
[processing benchmark](#processing-benchmark) ·
[x86-64 FFTW tuning and split spectra](#fftw-tuning-on-x86-64-and-split-spectra) ·
[overlap-add and overlap-save](#overlap-add-and-overlap-save) ·
[compiler flags and AVX2 kernels](#compiler-flags-and-avx2-kernels) ·
[startup, reset and filter loading](#startup-reset-and-filter-loading) ·
[long reverbs and zero latency](#long-reverbs-and-zero-latency) ·
[the non-uniform engine](#the-non-uniform-engine) ·
[idle after the tail](#idle-after-the-tail) ·
[offline blocks](#offline-blocks) ·
[supported workloads](#supported-workloads) ·
[performance then and now](#performance-then-and-now) ·
[extreme levels and the FFTW plan](#extreme-levels-and-the-fftw-plan) ·
[reproduce](#reproduce)

## Comparing Accelerate and FFTW

Separate a change of FFT library from a change of convolution engine:

| Record | What changed | What it establishes |
| --- | --- | --- |
| [18 October backend comparison](#processing-benchmark) | Accelerate versus FFTW 3.3.11 with NEON, using the same uniform engine | Processing and preparation costs for those builds and workloads; not a prediction for the nonuniform engine |
| [8 November PERF-2 Mac results](https://github.com/jrp2014/convolver/pull/139#issuecomment-6727945108) | v0.12.12 (`7451d76`) versus candidate `6cf7260`, both using Accelerate | The engine improvement at latency 256, and the candidate's extra CPU cost at latency 0; not an Accelerate-versus-FFTW comparison |
| [8 November backend and wisdom comparison](#perf-2-backend-and-wisdom-comparison) | Accelerate, FFTW estimation and FFTW with saved patient wisdom, all at PERF-2 candidate `c607fe9` | Backend and planning differences within the new engine, with corrected timing after warm-up |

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
plug-in tuning ([tuning instructions](../use/command-line.md#fftw-plan-tuning)).

For Mac distribution, Accelerate remains the default: it is part of macOS
and avoids shipping FFTW and coordinating its shared planner with other
plug-ins. The new measurements demonstrate an FFTW speed benefit, not that
those integration costs disappear. FFTW remains an optional build for
measured gains or CLI tuning
([backend selection](fft-backends.md#accelerate-by-default-on-macos)).

## PERF-2 backend and wisdom comparison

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
[explicit FFTW CLI workflow](../use/command-line.md#fftw-plan-tuning), or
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

Measured on 8 November 2026 on the same M5 Max at Convolver `c607fe9`, with
PFFFT pinned to `237ffa283b17e5ef88ef8198b465f41b0268011d`. This is an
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
contains the scratch adapter, build recipe, pinned dependency and oracle
output; the [driver](../benchmarks/2026-11-08-perf2-fft-run.py) accepts
`--pffft-build PATH`. No installed plug-in or production engine was changed.

## PFFFT, Ooura and FFTW on Linux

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

## PFFFT, Accelerate and Ooura on Apple silicon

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

## Processing benchmark

The following is the 18 October Apple FFTW/Accelerate measurement record,
measured on an M5 Max, 128 GiB RAM, macOS 27.0.1 (26A434). Later engine
changes and other machines require new measurements.

This measures the full in-memory Engine processing loop, including routing,
partition accumulation and FFT layout conversion. It excludes file I/O, CLI
startup and filter preparation. It is not an isolated FFT microbenchmark.

Those two Convolver builds used AppleClang 21.0.0, `-O3 -DNDEBUG`, no fast-math or
sanitizers. FFTW is official 3.3.11, built with `--enable-float --enable-neon
--enable-shared --disable-fortran`; configure chose `-O3 -fomit-frame-pointer
-mtune=native -fstrict-aliasing`. It reports `fftw-3.3.11-neon`. Plans use
`FFTW_ESTIMATE`, without persisted wisdom. Accelerate is the macOS system
framework (reported framework version 4.0.0). Both CLI tests use libsndfile 1.2.2.

Each workload warms the complete partition history before timing. Seven separate
process repetitions per backend/case run for at least 0.35 seconds each, in
64-block batches. Backend order alternates by repetition and case. No builds,
tests or other benchmarks ran concurrently. The figures below are medians; lower
ns/frame is better. A frame includes all configured channels. The final column
is FFTW time divided by Accelerate time; above 1 favours Accelerate.

| Case | FFTW ns/frame | Accelerate ns/frame | FFTW/Accelerate |
| --- | ---: | ---: | ---: |
| mono_short | 5.6 | 6.0 | 0.94× |
| mono_room | 9.4 | 8.8 | 1.07× |
| stereo_low_latency | 78.2 | 76.2 | 1.03× |
| stereo_long | 145.4 | 167.2 | 0.87× |
| matrix_short | 51.5 | 48.1 | 1.07× |
| matrix_long | 293.5 | 360.4 | 0.81× |
| stereo_large_block | 44.1 | 44.1 | 1.00× |
| stereo_odd_size | 31.9 | 56.3 | 0.57× |

For example, matrix_long takes about 1.41% of one core's time at 48 kHz with FFTW
and 1.73% with Accelerate in this benchmark. This is average throughput, not a
real-time deadline guarantee. Threads are not pinned and this was an interactive
Mac, so OS scheduling and background work can affect results.

Accelerate's long-filter measurements varied: stereo_long ranged 144.3–182.6
ns/frame (FFTW 145.4–150.4); matrix_long ranged 291.8–365.9 (FFTW 290.9–294.4).
Do not read these medians as a universal library ranking. The awkward B=192 case
uses N=384 for FFTW versus N=512 for Accelerate, increasing both FFT and partition
accumulation work. Power-of-two blocks avoid that padding penalty.

The conclusion drawn on 18 October was to keep FFTW as the default and offer
Accelerate as an option: it removes the separate FFT dependency, prepares
filters faster in these cases, and is competitive in several processing
workloads. Since FFT-3 (30 October 2026) Accelerate is the macOS default and
FFTW the option ([Accelerate by default](fft-backends.md#accelerate-by-default-on-macos)).
Benchmark the intended routing, IR lengths and latency on the target machine
before choosing either for speed.

Setup medians include plan construction and all filter spectra, separately timed:

| Case | B | IR frames | Paths | FFTW setup ms | Accelerate setup ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| mono_short | 64 | 256 | 1 | 0.260 | 0.026 |
| mono_room | 256 | 4096 | 1 | 0.486 | 0.054 |
| stereo_low_latency | 128 | 16384 | 2 | 0.495 | 0.093 |
| stereo_long | 256 | 65536 | 2 | 0.788 | 0.477 |
| matrix_short | 128 | 4096 | 4 | 0.471 | 0.069 |
| matrix_long | 256 | 65536 | 4 | 1.056 | 0.917 |
| stereo_large_block | 1024 | 65536 | 2 | 1.088 | 0.396 |
| stereo_odd_size | 192 | 8192 | 2 | 0.879 | 0.116 |

[Raw measurements](../benchmarks/2026-10-18-m5-max.csv) preserve every repetition,
setup time, processed-frame count, checksum and separately sampled p99 block time.
The p99 measurements are descriptive samples of 512 calls, not deadline guarantees.

### FFTW implementation and planning comparisons

On the same M5 Max, seven alternating rounds of at least 0.2 seconds per case
compared scalar and NEON builds of FFTW 3.3.11 with the same configure-selected
compiler flags. NEON improved full-engine throughput by approximately 2–24%
across these eight workloads. [Scalar/NEON measurements](../benchmarks/2026-10-18-fftw-scalar-neon.csv).
This supports keeping the native NEON build as the Mac baseline; it does not
establish an optimal FFT implementation for every machine or workload.

A separate five-round, 0.2-second comparison changed only FFTW planning from
ESTIMATE to MEASURE in a temporary backend source copy, using the same optimized
engine and benchmark. Several workloads gained about 2–6%, while the others
changed little; measured setup medians ranged approximately 4–26 ms.
[ESTIMATE/MEASURE measurements](../benchmarks/2026-10-18-fftw-estimate-measure.csv).
These numbers precede the new public planning API; the temporary measured build
also passed the native engine oracle. They are a planning experiment, not a
benchmark of wisdom loading or patient planning. Saved wisdom support is now
tested independently through fresh CLI processes, and FFT/engine oracles run
estimate, measure and patient plans. See [the tuning workflow](../use/command-line.md#fftw-plan-tuning).

## FFTW tuning on x86-64 and split spectra

Measured 18 October 2026 on a 4-vCPU Intel Xeon cloud VM at 2.1 GHz (AVX-512),
Ubuntu 24.04, Clang 18, `-O3 -DNDEBUG`. It is a shared virtual machine, so
differences under about 5% are noise. FFTW 3.3.11 was built from the
[FFTW/fftw3](https://github.com/FFTW/fftw3) `fftw-3.3.11` tag in three variants:
scalar, `--enable-sse2 --enable-avx --enable-avx2`, and the same plus
`--enable-avx512`. Ubuntu's packaged library (`fftw-3.3.10-sse2-avx`) was also
measured. The M5 Max figures above predate the split-spectrum change below.

### Where the time goes

[`fft_breakdown.cpp`](../../tests/native/benchmarks/fft_breakdown.cpp) times one path's
forward FFT, partition multiply-accumulate and inverse FFT separately
([raw data](../benchmarks/2026-10-18-x86-fftw-builds.csv)). With the AVX2 build and
MEASURE plans, the two FFTs are about 50% of per-block work for a 256-frame IR
at B=64, 20% for 4096 frames at B=256, and under 4% for 16384 frames or more at
B=128–256. Long
filters spend almost all their time in the multiply-accumulate, so FFTW tuning
alone cannot speed them up much.

### FFTW build and planner findings

| FFT pair time (forward + inverse), N=512 | ESTIMATE | MEASURE |
| --- | ---: | ---: |
| FFTW 3.3.11 scalar | 2.39 µs | 2.22 µs |
| Ubuntu 3.3.10 SSE2/AVX | 1.26 µs | 0.94 µs |
| FFTW 3.3.11 SSE2/AVX/AVX2 | 1.03 µs | 0.59 µs |
| FFTW 3.3.11 + AVX-512 | 0.86 µs | 0.52 µs |

- **SIMD codelets matter most**: AVX2 is 2–4× faster than scalar FFTW. FFTW
  detects CPU features at run time, so enabling SSE2/AVX/AVX2 is safe on older
  x86-64 CPUs.
- **MEASURE plans** are another 1.2–1.8× on the FFT, at 0.1–0.5 s planning per
  block size. Use `--tune-fft` once per machine and load the wisdom.
- **PATIENT** matched MEASURE within noise while taking 2–5× longer to plan.
- **AVX-512** added about 10% over AVX2 on the FFT. Not worth a custom build.
- **`FFTW_DESTROY_INPUT`** on the out-of-place forward plan made no difference.
- **FFTW's split-format guru plans** (`fftwf_plan_guru_split_dft_r2c`) were
  about 2× slower than interleaved plans, so the engine keeps interleaved FFTs
  and converts layout itself.

Packaging, from the FFTW 3.3.11 sources, the
[Homebrew formula](https://github.com/Homebrew/homebrew-core/blob/master/Formula/f/fftw.rb)
and the [vcpkg port](https://github.com/microsoft/vcpkg/tree/master/ports/fftw3):

- Homebrew on Apple Silicon does **not** pass `--enable-neon`, so `brew install
  fftw` there is scalar (`--version` reports plain `fftw-3.3.11`). Homebrew on
  Intel enables SSE2/AVX/AVX2. Build FFTW yourself with `--enable-neon` on an ARM
  Mac, as in the reproduction steps below.
- vcpkg's `fftw3` has no SIMD unless features are requested. Windows CI now
  installs `fftw3[core,sse2,avx,avx2]`. vcpkg's `neon` feature is limited to
  Linux/Android ARM, so an arm64 macOS vcpkg build is scalar.
- FFTW's own CMake build (used by vcpkg) only knows SSE/SSE2/AVX/AVX2 and NEON
  (by vcpkg patch). AVX-512, SVE and generic SIMD need the autotools build.
- FFTW 3.3.11 has cycle counters for Apple ARM and Linux AArch64 by default, so
  MEASURE planning works there without extra configure flags.

### Split spectrum storage

The engine previously stored filter and history spectra as interleaved complex
pairs. Each partition's multiply-accumulate then needed shuffles on x86. Spectra
are now stored per partition as all real parts followed by all imaginary parts;
the forward spectrum is split once per block and the sum is re-interleaved once
before the inverse FFT. Arithmetic per bin is unchanged.
[`spectrum_layout.cpp`](../../tests/native/benchmarks/spectrum_layout.cpp) measured the
multiply-accumulate alone at 1.4–1.8× faster with identical results
([raw data](../benchmarks/2026-10-18-x86-mac-layout.csv)).

Full engine benchmark, seven alternating rounds of 0.3 s, median ns/frame, FFTW
ESTIMATE plans ([raw data](../benchmarks/2026-10-18-x86-split-spectra.csv)):

| Case | Scalar FFTW, before | Scalar FFTW, after | AVX2 FFTW, before | AVX2 FFTW, after | Layout gain (AVX2) |
| --- | ---: | ---: | ---: | ---: | ---: |
| mono_short | 18.7 | 18.2 | 12.8 | 12.4 | 1.04× |
| mono_room | 26.9 | 24.4 | 20.6 | 21.2 | 0.97× |
| stereo_low_latency | 195.1 | 147.9 | 183.6 | 138.6 | 1.32× |
| stereo_long | 456.3 | 381.0 | 411.2 | 335.2 | 1.23× |
| matrix_short | 137.3 | 118.0 | 124.0 | 96.9 | 1.28× |
| matrix_long | 901.6 | 838.6 | 952.9 | 814.1 | 1.17× |
| stereo_large_block | 121.3 | 105.8 | 106.4 | 92.2 | 1.15× |
| stereo_odd_size | 93.2 | 80.0 | 71.4 | 57.4 | 1.24× |

On ARM, NEON's `ld2` de-interleaving loads make the old layout cheaper than on
x86, so the gain there may be smaller; rerun `benchmark_backends.py` on the Mac
to confirm. Larger gains for long filters need fewer multiply-accumulates rather
than faster FFTs. Sharing forward FFTs between paths with the same input mix is
now implemented ([below](#shared-forward-transforms)); inverse-transform sharing
and non-uniform partitioning remain open as **PERF-2** in
[TODO](../../TODO.md#fft-libraries-and-performance).

The [24 October M5 Max vDSP experiment](../archive/reviews/2026-10-24-apple-vdsp.md)
compared these kernels with Accelerate complex multiply-add without changing
layout. It found no substantial whole-engine gain and exceeded existing
numerical-divergence limits, so the current kernels stayed. After 0.8.10 the
vDSP kernels and their scripts were removed (FFT-4); the timing program stays
as `convolver_kernel_benchmark`
([`kernels.cpp`](../../tests/native/benchmarks/kernels.cpp)).

### Shared forward transforms

Paths whose ordered input routes are identical (same channels, same order,
bit-identical gains) mix the same block, so the engine now runs one forward FFT
per distinct mix and keeps one spectrum history ring for it, sized for the
longest member path. Paths still multiply, inverse-transform and accumulate in
their configured order, so output is bit-identical to the previous engine; this
was checked on 20 randomized 3×3 configurations with delays and mixed inputs,
comparing the old and new libraries byte for byte. Memory falls by one history
ring per shared path.

Release builds, FFTW 3.3.10 (Ubuntu, AVX2), GCC 13.3, Intel Xeon @ 2.10 GHz on a
shared cloud VM, so differences under about 7% are noise (`stereo_long` shares
nothing yet reads 0.93×). Five alternating rounds of 0.4 s per case, medians;
p99 is over 4096 single-block calls after the throughput run; RSS is the whole
process peak. `matrix6_short` and `matrix6_long` are new 6×6 matrix cases (36
paths, 6 distinct mixes):

| Case | Paths | Before ns/frame | After ns/frame | Speed-up | Before p99 µs | After p99 µs | Before RSS KiB | After RSS KiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| mono_short | 1 | 15.5 | 15.1 | 1.03× | 1.8 | 1.4 | 12448 | 12448 |
| mono_room | 1 | 21.1 | 21.3 | 0.99× | 9.3 | 10.1 | 12448 | 12448 |
| stereo_low_latency | 2 | 159.2 | 154.1 | 1.03× | 42.8 | 33.6 | 12448 | 12448 |
| stereo_long | 2 | 362.1 | 388.2 | 0.93× | 159.7 | 169.5 | 12448 | 12448 |
| matrix_short | 4 | 100.7 | 100.7 | 1.00× | 26.5 | 25.2 | 12448 | 12448 |
| matrix_long | 4 | 940.2 | 789.3 | 1.19× | 329.6 | 315.5 | 12448 | 12448 |
| stereo_large_block | 2 | 115.8 | 106.6 | 1.09× | 181.7 | 173.6 | 12448 | 12448 |
| stereo_odd_size | 2 | 70.5 | 68.9 | 1.02× | 26.8 | 24.5 | 12448 | 12448 |
| matrix6_short | 36 | 451.6 | 329.2 | 1.37× | 98.9 | 72.9 | 12448 | 12448 |
| matrix6_long | 36 | 2345.6 | 1767.3 | 1.33× | 866.6 | 673.9 | 18196 | 14232 |

Gains appear only where several paths read one mix: dense matrices (1.2–1.4×,
with p99 callback time falling by about the same factor). Diagonal stereo and
mono have one path per mix and are unchanged.

Inverse-transform sharing was evaluated but not implemented. Paths with identical
ordered output routes could sum their spectra and run one inverse FFT and one
overlap buffer, which would save the inverse FFT for every extra path into the
same outputs (30 of 36 inverses in the 6×6 cases). Unlike forward sharing it
changes summation order (frequency domain instead of time domain after the
inverse), so output would no longer be bit-identical, only within the oracle
tolerance. It also needs care with output delays and the per-path output gains.
It is a reasonable next step for dense matrices, as a separate, separately
measured change.

## Overlap-add and overlap-save

The historical engine uses uniformly partitioned overlap-save: each block's input
spectrum is multiplied by every filter partition and accumulated into a ring of
future output spectra (`historical/convolution/convolution.cpp`,
`doPartitionedConvolution`). The portable engine uses overlap-add with a ring of
past input spectra (`portable/engine.cpp`). The portable engine was written this
way from its first commit (`fa8ca77`); no reason for the change is recorded. It
was not made for speed.

Per block and path both schemes do one forward FFT of size 2B, P
multiply-accumulates and one inverse FFT. The only differences are memory traffic
and bookkeeping. Overlap-save reads and writes back P output spectra. Overlap-add
reads P history spectra into a single accumulator, and pads its input with zeros
and adds the overlap afterwards.

[`overlap_schemes.cpp`](../../tests/native/benchmarks/overlap_schemes.cpp) times both on one
path with the same FFTW MEASURE plans and the same split-spectrum MAC loop, so
only the scheme differs. Both agree with a direct double-precision convolution
to within 1e-5. Measured 19 October 2026 on a 4-vCPU Intel Xeon cloud VM at
2.8 GHz, Ubuntu 24.04, GCC 13.3 `-O3`, Ubuntu's FFTW 3.3.10. Each case ran seven
alternating rounds of 0.2 s, and the whole benchmark ran three times. The table
shows medians across the three runs and each run's ratio
([raw data](../benchmarks/2026-10-19-x86-overlap-schemes.csv)). A ratio below 1
means overlap-save was faster.

| IR frames | B | Partitions | Overlap-add µs/block | Overlap-save µs/block | Save/add (each run) |
| ---: | ---: | ---: | ---: | ---: | --- |
| 4096 | 64 | 64 | 3.2 | 3.0 | 0.92, 0.93, 1.00 |
| 4096 | 256 | 16 | 3.9 | 3.8 | 1.00, 0.96, 0.95 |
| 4096 | 1024 | 4 | 9.4 | 10.6 | 1.28, 1.20, 1.01 |
| 4096 | 4096 | 1 | 35.2 | 35.5 | 1.02, 0.97, 1.01 |
| 65536 | 64 | 1024 | 46.9 | 42.7 | 0.94, 0.89, 0.90 |
| 65536 | 256 | 256 | 45.2 | 46.7 | 1.03, 1.05, 0.92 |
| 65536 | 1024 | 64 | 48.5 | 52.2 | 1.04, 1.16, 1.08 |
| 65536 | 4096 | 16 | 89.5 | 94.8 | 1.10, 1.01, 1.06 |
| 262144 | 64 | 4096 | 215.0 | 184.7 | 0.85, 0.86, 0.88 |
| 262144 | 256 | 1024 | 246.2 | 234.1 | 0.95, 0.91, 0.88 |
| 262144 | 1024 | 256 | 217.1 | 206.3 | 1.03, 0.93, 1.05 |
| 262144 | 4096 | 64 | 234.8 | 242.3 | 1.02, 1.03, 1.05 |
| 1048576 | 64 | 16384 | 1213.1 | 833.2 | 0.86, 0.69, 0.86 |
| 1048576 | 256 | 4096 | 1872.8 | 1045.2 | 0.66, 0.56, 0.70 |
| 1048576 | 1024 | 1024 | 1407.9 | 1337.8 | 0.95, 1.07, 0.89 |
| 1048576 | 4096 | 256 | 1250.3 | 1169.3 | 0.85, 1.00, 0.91 |

Overlap-save was consistently faster at B = 64, by 7–15% up to 256k taps. With
1M taps at B = 64–256 it was 1.2–1.8× faster, where the spectra no longer fit in
cache. At B = 1024–4096 the two were within shared-VM noise up to 256k taps, with
overlap-add sometimes ahead. The cause has not been profiled; ARM is unmeasured.

The layout also decides which transform sharing is natural. Input-spectrum
history lets paths with the same input mix share one forward FFT and history
ring (implemented above). Output-spectrum accumulation would instead let paths
with the same output routes share one inverse FFT. Any switch to overlap-save
must keep the engine's latency, tail, oracle and allocation tests.

## Compiler flags and AVX2 kernels

Measured 23–24 October 2026 (PERF-4) on a 4-vCPU Intel Xeon cloud VM at
2.80 GHz (AVX2 and AVX-512), Ubuntu 24.04, Clang 18.1.3 and GCC 13.3.0, Ubuntu
FFTW 3.3.10 (SSE2/AVX, estimate plans) and the built-in Ooura FFT. It is a
shared virtual machine: treat differences under about 5% as noise. Each variant
was a separate Release build of the core with `CMAKE_CXX_FLAGS_RELEASE`
replaced; the benchmark was pinned to one core, variants ran in a shuffled order
within each case, and the tables give medians of 5 rounds of 0.3 s each. All
workloads use B = 256 at 48 kHz, the plug-in and CLI default. Raw data:
[flags](../benchmarks/2026-10-24-x86-compiler-flags.csv),
[kernels without FMA](../benchmarks/2026-10-24-x86-avx2-kernels.csv),
[kernels with FMA](../benchmarks/2026-10-24-x86-avx2-fma-kernels.csv) (a later,
different VM; see [AVX2 kernels](fft-backends.md#avx2-kernels-chosen-at-run-time)).

Both kernel tables were made with
[`compiler_flags.py`](../../tests/native/benchmarks/compiler_flags.py) and
`convolver_benchmark` as committed, and their CSVs are the script's output (the
commands are under [Reproduce](#compiler-flags-1)). The flag table, the FFT shares
and the PGO and per-file builds came first, from a one-off harness that ran the
same nine workload sizes and layouts and also timed the FFTs on their own; it was
not kept. Its CSV has the columns `variant` (compiler, backend and flags),
`round` (from 0), `case`, `taps`, `paths`, `ns_per_frame`, the block-time
percentiles, `fft_pair_ns` (one forward plus one inverse transform) and
`fft_share` (the FFTs' share of the block time). `compiler_flags.py` can rerun
the flag rows other than PGO and the per-file builds with `--variant`, but does
not time the FFTs.

The primary workloads are room-correction filters. REW exports filters of
[131,072 samples](https://www.roomeqwizard.com/help/help/html/file.html), a
[Roon community guide](https://community.roonlabs.com/t/a-guide-to-advanced-room-correction-with-rew-and-rephase-using-convolution-filters/90990)
recommends 65,536 taps at 44.1 and 48 kHz, and Audiolense users report 32k–65k
filters, 130k for long ones. So: stereo at 32k, 64k and 128k taps, true stereo
(a 2×2 matrix) at 64k, and a stereo 3-way crossover (2 inputs, 6 outputs, one
path each) at 32k and 64k. A 16k crossover, 4k stereo and a 512k-tap stereo
reverb are secondary checks. They are cases 10 to 18 of `convolver_benchmark`.

### Where the time goes

At these lengths almost all of the time is the per-partition multiply-accumulate.
The FFTs (one forward per input, one inverse per path, timed separately at
N = 512) are this share of the -O3 block time:

| | 32k stereo | 64k stereo | 128k stereo | 64k true stereo | 64k crossover | 4k stereo |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| FFTW | 5–7% | 2–3% | 1% | 2% | 2% | 25–27% |
| Ooura | 14–15% | 6% | 3% | 4–5% | 4% | 41–48% |

That is why the flags used to build the FFT library matter little here: building
Ooura's code alone for AVX2 changed nothing measurable (0.96–1.03×), while
building only `engine.cpp` for AVX2 gave the whole AVX2 gain. For FFTW, a SIMD
build is still worth having for short filters ([above](#fftw-build-and-planner-findings)).
The preview recipe builds FFTW without SIMD, but no preview package uses
FFTW; enable FFTW's SSE2/AVX/AVX2 (chosen at run time by FFTW) if one ever does.

### Compiler flags

Speedup over `-O3 -DNDEBUG` (CMake's Release default), geometric mean of the six
primary workloads; above 1 is faster. "v2", "v3" and "v4" are
`-march=x86-64-v2` (SSE4.2), `-march=x86-64-v3` (AVX2, FMA) and
`-march=x86-64-v4` (AVX-512).

| Flags | Clang, FFTW | Clang, Ooura | GCC, FFTW | GCC, Ooura |
| --- | ---: | ---: | ---: | ---: |
| `-O2` | 0.97 | 0.99 | **0.54** | **0.55** |
| `-O3` (current) | 1.00 | 1.00 | 1.00 | 1.00 |
| LTO (`CMAKE_INTERPROCEDURAL_OPTIMIZATION`) | 1.00 | 1.03 | 0.99 | 0.97 |
| PGO, trained on the benchmark | 0.99 | 0.98 | 1.03 | 1.02 |
| `-funroll-loops` | 0.98 | 1.02 | 0.95 | 0.96 |
| `-fno-math-errno` | 0.97 | 1.01 | 0.98 | 1.00 |
| `-ffast-math` | 0.97 | 1.01 | 0.97 | 0.96 |
| v2 | 0.98 | 1.03 | 0.96 | 0.99 |
| v3 | **1.39** | **1.34** | **1.39** | **1.34** |
| v3, `-ffp-contract=off` (no FMA) | 1.35 | 1.29 | 1.37 | 1.27 |
| v3, `-ffp-contract=fast` | 1.39 | 1.33 | 1.44 | 1.33 |
| v3 + LTO | 1.40 | 1.36 | 1.32 | 1.34 |
| v3 + `-ffast-math` | 1.44 | 1.38 | 1.35 | 1.32 |
| v4 | 1.36 | 1.35 | 1.05 | 0.97 |
| v3 for `engine.cpp` only | 1.40 | 1.32 | 1.41 | 1.32 |
| v3 for Ooura's files only | | 0.98 | | 0.99 |

- **Keep `-O3`.** With GCC, `-O2` (the `RelWithDebInfo` default) is 1.8 times
  slower: GCC 13 at `-O2` emitted no packed multiplies in `engine.cpp`, so the
  loops run one value at a time. Clang vectorizes them at both levels. Release builds and packages must stay `Release`.
- **Only the vector width matters.** AVX2 makes the multiply-accumulate about
  1.3–1.4 times faster for every primary workload. AVX-512 adds nothing with
  Clang and loses the gain with GCC. FMA adds about 2–7% and changes the output
  in the last bits (up to 1.5e-5 absolute on a 51-peak render, 3e-7 relative).
- **The rest is noise.** LTO, PGO, unrolling, `-fno-math-errno`,
  `-ffast-math` and v2 stay within ±5%. The hot loops call no library
  functions and cross no file boundaries that LTO could remove.
- **`-ffast-math` is unsafe here.** Its `-ffinite-math-only` lets the compiler
  remove `std::isfinite`, so the Clang build failed six test suites (engine,
  host, state, I/O, CLI and inspection): non-finite input, filters and state
  were accepted. With `-fno-finite-math-only` added (GCC) the tests pass, but it
  gives no speedup.
- **Clang was up to 20% faster than GCC** on these workloads (median 1.1× at
  `-O3` and with the AVX2 kernels below, for both FFT libraries).
- `-march=native` and plain v3 cannot be used for distributed binaries: they
  would fail on older or budget x86-64 CPUs and, for the x86-64 macOS package,
  under Rosetta 2 before macOS 15, which has
  [no AVX2](https://www.macg.co/macos/2024/06/rosetta-2-va-etre-plus-efficace-avec-macos-sequoia-et-cest-important-pour-les-jeux-144245).
  The release check rejects `-march=native` and `/arch:AVX`.

### AVX2 kernel measurements

How the kernels are built and chosen is in the
[FFT guide](fft-backends.md#avx2-kernels-chosen-at-run-time).

#### Divergence

`native.kernel_divergence` renders each workload with both sets at B = 256 and
compares them sample by sample, and both with a direct double-precision
convolution at 256 frames per output where the whole filter is engaged. The
filters are synthetic room corrections (a central peak in decaying noise) or,
for the crossover, Blackman-windowed bands at 10–250–2500–24k Hz. The input is
scaled so that the full-level signal's output peaks at -0.1 dBFS; the quiet
inputs are that level less 120 dB, or 1e-35 of it (output peaking near 1e-35).
Before PERF-15 about a quarter of that case's output samples were subnormal,
below `FLT_MIN`, and the test required subnormal output and some differing
samples there, so the case could not pass vacuously. Since PERF-15 the engine
flushes subnormals to zero on x86-64 and AArch64
([numerical policy](architecture.md#subnormal-numbers)), so there the case has
no subnormal output and loses the products below `FLT_MIN`: the sets differ by
about 0.3 of its peak and each is about 0.66 of the peak from the oracle
(1.9e-36 and 4.7e-36 on x86-64 with FFTW, 5 November 2026). That loss is a
few hundred `FLT_MIN` at any level, so at 1e-35 the case cannot check the
kernels' rounding (the -120 dB case does). It checks the flushing instead: no
subnormal output from either set, each set's output keeping at least a quarter
of the oracle's peak (so neither vanished), and both sets within 1000
`FLT_MIN` (1.2e-35, about -699 dBFS) of each other and of the oracle, which an
inverted output would break. Where nothing flushes, the earlier checks still apply.
The table below predates PERF-15.
Measured 24 October 2026 with the Ooura FFT, Release builds, GCC 13.3 and
Clang 18.1.3 giving identical figures; "relative" is to the output's peak, dBFS
to full scale (1.0):

| Workload | FMA vs baseline, max abs | relative | dBFS | baseline vs oracle | FMA vs oracle |
| --- | ---: | ---: | ---: | ---: | ---: |
| 64k stereo, white noise | 1.8e-7 | 1.8e-7 | -135.0 | 2.8e-7 | 2.6e-7 |
| 64k stereo, full-scale 997 Hz sine | 4.8e-7 | 4.8e-7 | -126.4 | 8.1e-7 | 8.7e-7 |
| 64k stereo, noise at -120 dB | 1.5e-13 | 1.5e-7 | -256.5 | 2.2e-13 | 2.2e-13 |
| 64k stereo, noise at subnormal level | 1.4e-42 | 1.5e-7 | | 2.7e-42 | 2.7e-42 |
| 64k 2→6 crossover, white noise | 2.4e-7 | 2.4e-7 | -132.5 | 3.6e-7 | 3.6e-7 |
| 128k stereo, white noise | 1.8e-7 | 1.8e-7 | -135.0 | 3.0e-7 | 3.5e-7 |
| 256k stereo, white noise | 1.8e-7 | 1.8e-7 | -135.0 | 3.6e-7 | 3.9e-7 |
| 512k stereo, white noise | 2.1e-7 | 2.1e-7 | -133.6 | 4.4e-7 | 4.6e-7 |
| 512k stereo, full-scale sine | 7.5e-7 | 7.5e-7 | -122.6 | 2.4e-6 | 2.4e-6 |

The two sets differ by 1.8e-7 to 7.5e-7 of the output's peak (3 to 12 float
rounding steps of the largest samples), the same size as each set's own error
against the oracle, and at most -122.6 dBFS. That is 1.5 to 6 steps of 24-bit output
(a 24-bit step is 2^-23 ≈ 1.2e-7 of full scale, -138.5 dBFS), so 24-bit
renders can differ in their lowest bits between CPUs with and without
AVX2+FMA; 16-bit output (step 3.1e-5) differs only where a sample lies that
close to a rounding boundary. It is below the noise of any converter, so not
audible. For scale, changing the block size from 256 to 512 with the baseline
set changes a 64k sine render by as much (up to 1.5e-6 at some frequencies,
-116.5 dBFS). The test fails if the sets differ by more than 1e-6 of the peak
or -120 dBFS, if either leaves the oracle tolerance, or if the FMA set's
oracle error exceeds 1.5 times the baseline's (except the flushed 1e-35 case
above); those limits are not to be widened without investigating the cause. In Debug builds it runs the 64k
workloads only. `native.engine` also checks every kernel against the standard
floating-point error bound of a double-precision sum, on random values of
every magnitude.

#### Speed

Speedup of the AVX2 kernels **without FMA** (the set before 24 October) over
the same `-O3` build without them (`-DCONVOLVER_AVX2_KERNELS=OFF`), median of
5 rounds, on the 4-vCPU VM described above
([CSV](../benchmarks/2026-10-24-x86-avx2-kernels.csv)); above 1 is faster:

| | 32k stereo | 64k stereo | 128k stereo | 64k true stereo | 64k crossover | 32k crossover | 16k crossover | 4k stereo | 512k reverb |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Clang, FFTW | 1.35 | 1.25 | 1.33 | 1.44 | 1.55 | 1.37 | 1.30 | 1.11 | 1.37 |
| Clang, Ooura | 1.31 | 1.11 | 1.20 | 1.15 | 1.18 | 1.26 | 1.16 | 1.08 | 1.33 |
| GCC, FFTW | 1.43 | 1.38 | 1.43 | 1.41 | 1.44 | 1.47 | 1.36 | 1.14 | 1.39 |
| GCC, Ooura | 1.20 | 1.25 | 1.32 | 1.30 | 1.23 | 1.18 | 1.19 | 0.98 | 1.32 |

Over the six primary workloads (the first six columns) that is 1.38 (Clang,
FFTW), 1.20 (Clang, Ooura), 1.43 (GCC, FFTW) and 1.25 (GCC, Ooura) as a
geometric mean. Without the kernels a 64k stereo filter took 410–475 ns per
frame (about 2.0–2.3% of one core at 48 kHz) and a 64k 2→6 crossover
1090–1380 ns (about 5–7%). The 99th percentile block time fell by similar
amounts (Clang, Ooura: 184 to 150 µs for 64k stereo, 419 to 360 µs for the 64k
crossover). The same runs built the whole engine for v3 with FMA and without
the kernels: 1.42, 1.32, 1.42 and 1.34 times the baseline (same order), no
faster than these kernels without FMA with FFTW and 7–10% faster with Ooura.

Speedup **with FMA** (the kernels as now), measured on 24 October 2026 on a
different, smaller VM: 2 vCPUs of an Intel Xeon at 2.70 GHz (AVX2, FMA and
AVX-512), 7 GiB, Ubuntu 24.04, the same compilers, the Ooura FFT only (FFTW was
not installed there), another session sharing the machine. Three builds ran in
a shuffled order per case, pinned to one core, 15 rounds of 0.5 s
([CSV](../benchmarks/2026-10-24-x86-avx2-fma-kernels.csv), Ooura rows only): without the
kernels, with the earlier AVX2 kernels without FMA (commit 356a707) and with
the AVX2+FMA kernels. Speedup over the build without the kernels, median of
the 15 rounds:

| | 32k stereo | 64k stereo | 128k stereo | 64k true stereo | 64k crossover | 32k crossover | 16k crossover | 4k stereo | 512k reverb |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Clang, Ooura, AVX2 | 1.08 | 1.36 | 1.33 | 1.35 | 1.28 | 1.31 | 1.08 | 1.02 | 1.19 |
| Clang, Ooura, AVX2+FMA | 1.10 | 1.47 | 1.27 | 1.44 | 1.34 | 1.32 | 1.09 | 1.03 | 1.39 |
| GCC, Ooura, AVX2 | 1.10 | 1.33 | 1.47 | 1.44 | 1.44 | 1.26 | 1.08 | 1.01 | 1.36 |
| GCC, Ooura, AVX2+FMA | 1.16 | 1.43 | 1.62 | 1.52 | 1.51 | 1.33 | 1.13 | 1.04 | 1.43 |

Over the six primary workloads that is 1.32 (Clang) and 1.42 (GCC) for
AVX2+FMA, against 1.28 and 1.33 without FMA on the same machine: FMA itself is
worth 1.03 (Clang) and 1.06 (GCC), consistent with the 2–7% the whole-engine v3
builds showed on the first VM. The 99th percentile block time with Clang went
from 139 µs (no kernels) through 107 (AVX2) to 103 µs (AVX2+FMA) for 64k
stereo, and from 396 through 317 to 302 µs for the 64k crossover. FMA with FFTW
was not re-measured; on the first VM the whole-engine v3 build with FMA was no
faster than the kernels without it there. The two VMs' absolute times and
per-case speedups differ (the second machine's baseline was faster for 32k,
slower for 64k), so compare ratios within one table only.

Not measured here: Apple Silicon (AppleClang, Accelerate), where Clang's
default target is already the M1 and NEON is always used, and MSVC on Windows.
Rerun cases 10 to 18 there before choosing other flags for those builds (PERF-3).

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
| 8,192 (shipped) | 0.76 | 0.69 | 0.61 | 0.63 | 0.60 | 20.5 / 26.2 / 43.0 | 7.5 | 45.0 | 195 |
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
  transform, so PERF-49 measures there before any change.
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
The non-uniform engine (PERF-2) caps its stages at 8,192 frames and turns any
further latency into a plain delay, so a 30-second filter was summed as 176
partitions of 8,192 frames, and its whole spectrum was read again for every
block. The estimate now uses an offline engine whose stages grow to eight
times the largest real-time block, 65,536 frames
([`offline_engine.hpp`](../../portable/offline_engine.hpp)). Real-time
processing is unchanged. The figure changes by float rounding only: by at
most 0.0000016 dB below.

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
  engine's largest block is 8,192 frames, so beyond that every further
  8,192 taps add the same work.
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
- **PERF-2's tuning:** a largest block above 8,192 frames is the evident
  experiment for filters longer than about 30 s, as long as the spreading
  keeps its larger work out of any one callback. Latency 0's extra cost on
  room-correction filters (20 to 40% on the quieter runners) is the other. Both need jrp's Apple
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
5.8 milliseconds is 256 frames, a [Latency](../use/plugins.md#latency-and-tail)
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
`FFTW_ESTIMATE`; [offline measured planning and persisted wisdom](../use/command-line.md#fftw-plan-tuning)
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
cases. The first kernel table came from this, once per compiler and FFT
library (`|baseline` builds without the AVX2 kernels):

```sh
python3 tests/native/benchmarks/compiler_flags.py --compiler clang++ --backend OOURA --cpu 2 \
    --variant 'O3=-O3 -DNDEBUG' --variant 'O3-baseline=-O3 -DNDEBUG|baseline' \
    --variant 'O3-v3-fma=-O3 -march=x86-64-v3 -DNDEBUG|baseline' \
    --work /tmp/convolver-flags --output kernels.csv
```

The FMA table came from this, once per compiler, with the commit before FMA
exported to a folder (`|source=` builds another source tree):

```sh
git archive 356a707 | (mkdir -p /tmp/nofma && tar -x -C /tmp/nofma)
python3 tests/native/benchmarks/compiler_flags.py --compiler clang++ --backend OOURA --cpu 1 \
    --rounds 15 --seconds 0.5 \
    --variant 'O3-baseline=-O3 -DNDEBUG|baseline' \
    --variant 'O3-avx2-nofma=-O3 -DNDEBUG|source=/tmp/nofma' --variant 'O3=-O3 -DNDEBUG' \
    --work /tmp/convolver-fma --output fma-kernels.csv
```

The divergence table is the output of `native.kernel_divergence` in a Release
build (`ctest -R kernel_divergence -V`, or run `convolver_kernel_divergence_tests`).

Without `--variant` it builds `-O2`, `-O3`, LTO, v3 and v3 without FMA.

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
