<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-68

## Changed

- The largest FFT stage can use spare time in the preceding 64 frames
  when several calculations would fall together. This keeps the filter's
  latency and order of additions. The AVX2 direct filter also processes
  full 64-frame chunks with a fixed loop length.
  Four-wide PFFFT builds skip a spectrum reorder pass on each transform
  while retaining the engine's multiply-add and existing buffers.
  See the [callback comparison](../docs/develop/fft-measurements.md#avoiding-simultaneous-transforms).
