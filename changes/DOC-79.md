<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-79

## For contributors

- FFT guide (DOC-79): the summary now opens with which FFT each kind of
  build uses and the measured findings behind each choice: PFFFT against
  FFTW and Ooura on Linux, PFFFT against Accelerate on Apple silicon, and
  why the Mac keeps Accelerate. It also names the split and interleaved
  copies around each Accelerate transform as a probable, unmeasured part
  of Accelerate's gap (PERF-8). See
  [FFT backends](../docs/develop/fft-backends.md).
- FFT measurements (DOC-79): the page's summary opens with the FFT library
  headlines, and each FFT library comparison opens with its result before
  its method. See
  [FFT and engine measurements](../docs/develop/fft-measurements.md).

## Done

- [x] **DOC-79 — Summarise the FFT library findings.** 6 December 2026,
  PR #NNN ([FFT backends](../docs/develop/fft-backends.md)).
