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

## Decisions: Licences and dependencies

- **15 December 2026.** The optional Linux benchmark may link
  zita-convolver (GPL-3.0-or-later), with the licence documented, as
  jrp asked when he split PR #686 ("PERF-79 — Zita benchmark, with the
  GPL-3.0-or-later dependency documented"). It is off by default, builds
  only on Linux, and is never installed, packaged or built by CI, so no
  shipped file is GPL-3.0-or-later on its account. See
  [comparison with Zita](../docs/develop/fft-measurements.md#comparison-with-zita-convolver).
