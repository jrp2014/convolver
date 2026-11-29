<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-52

## Changed

- Core and plug-ins (PERF-52): trailing zero taps of either sign in a filter
  can now use fewer FFT partitions, filter spectra and input-history buffers.
  Silent paths need no filter spectra. Tail length and storage-limit checks
  still cover the full declared filter. Shortening the FFT layout can change
  sample rounding within the existing numerical tolerances.
- `--inspect` reports the active FFT size and partition counts.
  `--compare` warns when a nonzero sample difference passes its tolerance.
  At least 120 dB below both full scale and the expected peak, the difference
  is expected to be inaudible at normal playback levels.

## For contributors

- Planning uses each tap's magnitude bits, so even a trailing subnormal keeps
  its partition while arithmetic runs with subnormals flushed. Tests cover
  both signs, all-zero filters, and padded paths sharing an output against
  direct double convolution and a full-length FFT plan.

## Done

- [x] **PERF-52 — Trim trailing exact-zero partitions in `Engine`.**
  29 November 2026, from the memory-usage audit.

## Decisions: Configuration and sound

- **29 November 2026.** For trailing exact-zero padding (PERF-52), jrp accepts
  FFT rounding within the existing numerical bounds. Keep comparison failures
  outside those bounds and warn about small differences within them.
