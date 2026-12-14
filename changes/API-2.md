<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# API-2

## For contributors

- FFT backends (API-2): the four backends share one way to borrow or own
  their scratch (`scratch_for()`), and `RealFft::time()` and `frequency()`
  are inline. `RealFft::sum()`, which every backend made the same buffer as
  `frequency()` since PERF-51, is gone. Output is bit-identical.

## Done

- [x] **API-2 — One scratch and accessor path for the FFT backends.** From jrp's codebase review of
  13 December 2026: the backends' four copies of the scratch check became
  one, with output, saved state and messages unchanged. 13 December 2026.
