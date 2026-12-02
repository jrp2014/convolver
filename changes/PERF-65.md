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
  request CI. Its first run, on 1 December 2026, found GCC's `-O2` 1.2 to
  1.6 times slower than `-O3`, and link-time optimisation and MSVC's
  `/Ob3` and link-time code generation within the runners' noise, with the
  same oracle error for every build
  ([Linux and Windows runners](../docs/develop/fft-measurements.md#compiler-flags-on-the-linux-and-windows-runners)).

## Done

- [x] **PERF-65 — Compare the Linux and Windows release compiler flags
  with the callback workloads.** 1 December 2026, from jrp's compiler-flag
  review ([compiler flags](../docs/develop/fft-measurements.md#compiler-flags)).
