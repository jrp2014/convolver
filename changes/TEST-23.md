<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-23

## For contributors

- Test and benchmark code that nothing used is gone (TEST-23):
  - the benchmark programs `fft_breakdown.cpp` and `spectrum_layout.cpp`,
    whose October results are in the archived measurements; the last copies
    are at [v1.4.98](https://github.com/jrp2014/convolver/tree/v1.4.98/tests/native/benchmarks);
  - the options of the `tests/regression/` scripts that served only the
    October 2026 review (`--revision` stays on `core_regressions.py`);
  - `compiler_flags.py`'s `--msvc` and `--no-avx2-kernels`;
  - the copies of the regression scripts' compile step, and of the noise
    filters and input that the comparison and Zita benchmarks share. A few
    of the Zita benchmark's filter taps change in their last bit.

## Done

- [x] **TEST-23 — Remove unused benchmark programs and test options.**
  26 December 2026, from the codebase audit of v1.4.82
  ([historical regressions](../docs/develop/testing.md#historical-tests-run-with-cmakectest)).
