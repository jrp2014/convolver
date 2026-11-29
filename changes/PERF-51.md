<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-51

## Changed

- Core & plug-ins (PERF-51): each convolution engine now shares one
  64-byte-aligned FFT scratch workspace across all of its partition stages and
  reuses a single spectrum buffer for forward output and inverse input (which
  never overlap). This reduces per-instance scratch memory (~150–470 KiB per
  instance depending on filter length and backend) with bit-identical output
  and better L1/L2 cache locality.

## For contributors

- Added `detail::AlignedFloats` and `detail::FftScratch` in `portable/fft.hpp`,
  implemented across all four backends (`portable/fft_accelerate.cpp`,
  `portable/fft_pffft.cpp`, `portable/fft_ooura.cpp`, `portable/fft_fftw.cpp`).
- `RealFft::frequency()` and `RealFft::sum()` now alias one spectrum buffer,
  and `Engine::Impl` owns a single `FftScratch` (declared before `stages` so it
  outlives all FFTW plans) passed to every stage's `RealFft`.
- Updated `validate()`'s `accounted_buffer_bytes` in `portable/engine.cpp` and
  added shared-scratch round-trip tests in `tests/native/fft_tests.cpp`.

## Done

- [x] **PERF-51 — Share transient FFT scratch across stages and merge `frequency`/`sum`.**
  29 November 2026, from the memory-usage audit; removes duplicate per-stage
  FFT buffers across all four FFT backends.
