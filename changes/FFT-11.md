<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# FFT-11

## Fixed

- Windows ARM64 (FFT-11). Native MSVC builds now compute the 16- and
  32-point Ooura inverse transforms correctly and flush subnormal audio
  samples while processing. This also fixes the short-transform fallback
  in PFFFT. The caller's floating-point mode is restored on return.
  See the [Windows ARM64 tests](../docs/develop/fft-backends.md#windows-arm64-and-msvc-1952).
- Host (FFT-11). Closing the last processor after a filter change could
  terminate a native MSVC ARM64 host. The processor now swaps the cleanup
  thread into an empty thread before joining it.

## Done

- [x] **FFT-11 — Investigate Windows ARM64 MSVC output mismatches.**
  16 December 2026, PR #691
  ([results and reproduction](../docs/develop/fft-backends.md#windows-arm64-and-msvc-1952)).
