<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-65

## For contributors

- Benchmarks (PERF-65): `compiler_flags.py --callback` compares Release
  compiler settings as the plug-ins run: `convolver_callback_benchmark`
  over stereo room correction, the 2-to-6 crossover and the 30 s stereo
  reverb at 48 kHz, Latency 0 and 64-frame callbacks, with the median mean
  time and 99th-percentile callback of each build, and each build's
  double-precision oracle tests with their worst error. Its defaults are
  the portable settings: `-O2`, `-O3` and `-O3` with link-time
  optimisation, or with MSVC `/O2 /Ob2`, `/Ob3` and link-time code
  generation. The Workload measurements workflow runs it by hand on the
  candidates' Linux and Windows images with PFFFT ("flags"), not in pull
  request CI. On the Linux cloud VM (GCC 13, Ooura, three rounds) `-O3`
  was 1.25 to 1.7 times as fast as `-O2` and up to 1.2 times as fast as
  with link-time optimisation, with the same oracle error of 3.19 × 10⁻⁷
  ([compiler flags](../docs/develop/fft-measurements.md#compiler-flags)).

## Done

- [x] **PERF-65 — Compare the Linux and Windows release compiler flags
  with the callback workloads.** 1 December 2026, from jrp's compiler-flag
  review ([compiler flags](../docs/develop/fft-measurements.md#compiler-flags)).
