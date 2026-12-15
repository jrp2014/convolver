<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-79

## For contributors

- Added a [Linux comparison with Zita](../docs/develop/fft-measurements.md#comparison-with-zita-convolver)
  for the FFTW and PFFFT builds, with impulse checks, paced callbacks and
  offline renders. Only the optional benchmark needs zita-convolver,
  which is GPL-3.0-or-later, so that benchmark binary is too; it is never
  installed or packaged.

## Done

- [x] **PERF-79 — Compare the engine with Zita.** 15 December 2026
  ([method and results](../docs/develop/fft-measurements.md#comparison-with-zita-convolver)).
