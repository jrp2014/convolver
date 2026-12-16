<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# FFT-10

## Changed

- Performance (FFT-10): the Linux and Windows plug-ins' FFT (PFFFT) no
  longer puts each spectrum into frequency order before the engine's
  products, which only need every spectrum in the same order. A forward
  and inverse transform pair took 2–9% less time on Linux x86-64 (GCC
  and Clang; Windows and ARM not measured, and the whole engine's
  difference was within the test machine's noise); the output is the
  same bit for bit. See
  [PFFFT bin order](../docs/develop/fft-measurements.md#pffft-bin-order).

## For contributors

- Benchmarks (FFT-10): `convolver_fft_order_benchmark` times a transform
  pair in frequency order and in the backend's own order, taking turns in
  one process. `native.fft` checks that both orders give the same product
  bit for bit.

## Done

- [x] **FFT-10 — Keep PFFFT's own bin order for the engine's products.**
  15 December 2026, split from PR #686
  ([PFFFT adapter](../docs/develop/fft-backends.md#pffft-on-linux-and-windows),
  [measurement](../docs/develop/fft-measurements.md#pffft-bin-order)).

## Decisions: Direction

- **15 December 2026.** jrp split the combined PR #686: the PFFFT bin
  order becomes its own pull request, as an independent, bit-identical
  optimisation. PFFFT's unordered transform is used only for the
  engine's pointwise products, behind `RealFft`; every other caller keeps
  the ordered transform chosen on 28 November 2026. See the
  [PFFFT adapter](../docs/develop/fft-backends.md#pffft-on-linux-and-windows).
