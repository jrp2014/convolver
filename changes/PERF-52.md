<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-52

## Changed

- Core & plug-ins (PERF-52): trailing exact zeros (`+0` / `-0`) in an impulse
  response are trimmed when sizing internal convolution partitions, filter
  spectra, and input history rings. Zero-padded IR files (for example, filters
  padded to a power of two or a fixed duration, or silent paths) now use
  proportionally less memory and CPU while keeping `tail_frames()` and rendered
  output bit-identical.

## For contributors

- Added `active_taps()` in `portable/engine.cpp` to find each path's last
  non-zero float tap and size `Engine::Impl`'s partition layout, `path.head`,
  `PathStage::filters`, and `MixStage::history` to the active length.
  `validate()` still checks and accounts the full declared `impulse.size()`, so
  `tail_frames()` and storage-limit checks are unchanged.
- Added `trailing_zero_trimming` in `tests/native/engine_tests.cpp` verifying
  bit-identical output against unpadded filters, preserved `tail_frames()`, and
  zero FFT stage work on all-zero filters.

## Done

- [x] **PERF-52 — Trim trailing exact-zero partitions in `Engine`.**
  29 November 2026, from the memory-usage audit; eliminates wasted spectrum,
  history, and multiply-add work on zero-padded IRs with bit-identical output.
