<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-79

## For contributors

- Added a [Linux comparison with Zita](../docs/develop/fft-measurements.md#comparison-with-zita-convolver)
  for the FFTW and PFFFT builds, with impulse checks, paced callbacks and
  offline renders. Set `BEFORE_SOURCE` to compare two PFFFT revisions
  with Zita in the same run. Only the benchmark needs zita-convolver.

## Done

- [x] **PERF-79 — Compare the engine with Zita.** 15 December 2026,
  [PR #686](https://github.com/jrp2014/convolver/pull/686)
  ([method and results](../docs/develop/fft-measurements.md#comparison-with-zita-convolver)).
