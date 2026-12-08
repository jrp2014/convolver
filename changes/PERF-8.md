<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-8

## Changed

- Plug-ins and command line (PERF-8): Apple's FFT and the built-in Ooura
  FFT hand their spectra straight to the convolution engine in the layout
  it uses, instead of rearranging them twice on every transform. Output is
  bit-identical. On a GitHub macOS runner the Mac plug-ins' engine took
  about 4.5% less time per frame (7.4% with the other audio path change in
  this release, PERF-7); Linux and Windows plug-ins, which use PFFFT, are
  unchanged.

## For contributors

- PERF-8: `RealFft::forward_split(to, scale)` and `inverse_split(re, im)`
  (`portable/fft.hpp`) read and write the engine's split spectra (all real
  parts, then all imaginary parts), bit-identical to `forward()` then the
  kernels' deinterleave and to interleaving into `sum()` then `inverse()`.
  Accelerate serves them from `vDSP_fft_zrip`'s split halves, Ooura
  transforms `time()` in place (the engine refills it before every
  transform); PFFFT and FFTW split their interleaved output
  (`split_spectrum`, `join_spectrum`), and FFTW keeps its plans so saved
  wisdom still matches. `native.fft` checks every backend's split entry
  points bit for bit. The evidence is in
  [Accelerate by default](../docs/develop/fft-backends.md#accelerate-by-default-on-macos):
  compare Mac builds with `tests/native/benchmarks/compare_engines.py` in
  one job, as two workload runs on different macOS runners differed by
  far more than the change.

## Done

- [x] **PERF-8 — Split spectra straight from the FFT.** 8 December 2026,
  #589: split forward and inverse entry points on `RealFft`, used by the
  engine; bit-identical; 4.5% less time per frame with Accelerate on a
  GitHub macOS runner, 2–7% with Ooura on Linux
  ([FFT contract](../docs/develop/fft-backends.md#selection-and-contract)).
