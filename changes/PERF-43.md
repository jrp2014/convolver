<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-43

## Changed

- Core & plug-ins (PERF-43): read-only FFT setup tables (Accelerate's
  `FFTSetup`, PFFFT's `PFFFT_Setup`, and Ooura's twiddle and bit-reversal
  tables) are now cached once per power-of-two size (up to 2^20) across all
  engines in the process. On macOS (Apple M5 Max, Accelerate), preparing a
  65,536-tap stereo filter dropped from 0.85 ms to 0.36 ms (2.4× faster), and
  8 stereo room-correction instances dropped from 32.73 MiB to 25.40 MiB
  (−22%) when combined with PERF-51. Output is bit-identical and
  `Engine::process` still allocates nothing.

## For contributors

- Added thread-safe function-local table caches (for powers of two up to 2^20,
  backed by `std::shared_ptr`) in `portable/fft_accelerate.cpp`,
  `portable/fft_pffft.cpp`, and `portable/fft_ooura_transform.hpp`.
- Added concurrent multi-threaded table-cache coverage in
  `tests/native/fft_tests.cpp`.

## Done

- [x] **PERF-43 — Share FFT tables between engines.**
  29 November 2026; caches Accelerate, PFFFT and Ooura read-only setups up to
  2^20 across engines, cutting macOS Accelerate 65k prep time 2.4× and
  removing ~1.8 MiB/instance of duplicate vDSP setup tables.
