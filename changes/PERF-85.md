<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-85

## Changed

- Plug-ins and the experimental PCM stream (PERF-85): mixing the output
  takes less time while no setting or filter change is ramping. With short
  filters, where the mix is much of the work, a Linux cloud machine spent
  4–8% less time per frame; with long filters the difference was within
  its noise. The output is the same bit for bit
  ([measurements](../docs/develop/fft-measurements.md#mixing-in-the-steady-state)).

## Done

- [x] **PERF-85 — Steady-state mixing without per-chunk fills.** 21
  December 2026, PR #753: when nothing ramps, `HostProcessor` mixes with
  the first frame's wet and dry shares as constants instead of copying
  them, and the outgoing filter's unread share, through the chunk; 4.2–8.4%
  less time per frame with short filters, the output the same bit for bit
  ([host processor](../portable/host_processor.cpp)).
