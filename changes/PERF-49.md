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
  Every filter that loaded before still loads: one so large that 16,384-frame
  blocks would take it past the 1 GiB storage limit, such as an 8×8 matrix of
  1,035,000-tap paths, uses blocks of up to 8,192 frames as before (found by
  jrp's review).
- Command line (PERF-49): a wisdom file from `--tune-fft` by an earlier
  version lacks the 32,768-point plans that longer filters now use, so a
  run with it refuses such a filter; run `--tune-fft` again. Latencies up
  to 32,768 frames, not 16,384, now lower the processor time before adding
  only delay.

## For contributors

- Engine (PERF-49): `PartitionLayout::largest` is 16,384. The offline
  engine's blocks stay at their measured 65,536 frames: `OfflineEngine`
  grows to four times the largest real-time block rather than eight.
  `fit()` in `engine.cpp` falls back to `detail::fitting_largest` (8,192)
  when the default stages pass the storage limit; `analyze_configuration`,
  `validate_configuration`, `configuration_tail_frames` and `Engine` all
  use it, `tune_fft` plans the 16,384-point transform it needs, and
  `native.engine`'s `fitting_layout` checks it at a lowered limit against
  the oracle.
- Tests (PERF-49): the larger blocks made `native.engine` time out at 120 s
  on the macOS and Linux Ooura runners after the merge (its default-layout
  `idle_after_tail` cases went from about 5 s each to 12 to 15 s); those two
  cases now run as `native.engine.idle_selected` and
  `native.engine.idle_baseline`, and `native.engine` takes its arguments
  through `select_cases()`.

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
