<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-49

## Changed

- Engine (PERF-49): long reverbs use less processor. The largest block the
  engine sums a filter in is 16,384 frames rather than 8,192, which cost 16
  to 47% less CPU on reverbs of 10 to 60 s on GitHub's Linux and Windows
  runners at 96 kHz in 64-frame callbacks, and 33% less on a 30 s reverb on
  an Apple M5 Max; filters of up to about 135,000 taps (1.4 s at 96 kHz,
  2.8 s at 48 kHz), such as room corrections, are summed as before. One
  callback in each 16,384 frames does a larger transform, so a 10 s stereo
  reverb's slowest callbacks take a little longer (99th percentile 31 → 48
  µs on Linux), still far within the period; a 60 s reverb's take less. The output changes by float rounding
  only (the oracle tests' worst error, 5.2 × 10⁻⁷ of the output peak, is
  the same at both sizes). See
  [on the x86-64 runners](../docs/develop/fft-measurements.md#largest-block-on-the-x86-64-runners).
- Command line (PERF-49): a wisdom file from `--tune-fft` by an earlier
  version lacks the 32,768-point plans that longer filters now use, so a
  run with it refuses such a filter; run `--tune-fft` again. Latencies up
  to 32,768 frames, not 16,384, now lower the processor time before adding
  only delay.

## For contributors

- Engine (PERF-49): `PartitionLayout::largest` is 16,384. The offline
  engine's blocks stay at their measured 65,536 frames: `OfflineEngine`
  grows to four times the largest real-time block rather than eight.

## Done

- [x] **PERF-49 — Test a largest real-time block of 16,384 frames.**
  2 December 2026, PR #489. Measured on the x86-64 runners, then made the
  default ([measurements](../docs/develop/fft-measurements.md#largest-block-on-the-x86-64-runners)).

## Decisions: Configuration and sound

- **2 December 2026 (PERF-49).** The engine's largest block is 16,384
  frames rather than 8,192, after measurements on jrp's M5 Max and on the
  Linux and Windows runners (jrp, choosing "Change to 16,384" in the
  project thread; PR #489). It changes processor load
  and the output by float rounding only; there is still no user setting
  for it (29 November 2026).
