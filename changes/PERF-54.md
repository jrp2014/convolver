<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-54

## Changed

- Plug-ins (PERF-54): opening a project with many instances in Gain mode
  Estimated, each with a different long filter, uses less memory and leaves
  the host more of the processor while it loads. Across all instances in
  one host, no more estimates are found at once than there are processors;
  the rest wait their turn, and an instance that starts playing still finds
  its own at once. With sixteen 30 s stereo filters on a 4-processor Linux
  machine, peak memory fell from 1,312 to 777 MiB and the host's own loading
  took 334 ms rather than 863, with the last estimate no later. The
  plug-ins also remember the figures of 64 filters rather than eight, so
  Audacity, which starts fresh plug-ins at every Play, no longer finds the
  estimates again for a project of more than eight different filters
  (sixteen took 6 s of every processor at each Play; now 0.2 s). The figures
  themselves are unchanged. See
  [many estimates at once](../docs/develop/fft-measurements.md#with-a-larger-cache-and-a-limit-on-searches).

## For contributors

- Host layer (PERF-54): `HostEstimator`'s threads take a process-wide slot
  before each search (`host_estimator.cpp`, about one per processor), with
  the search still queued meanwhile so that `wait()` runs it in place;
  `detail::force_search_limit()`, `hold_search_slot()` and
  `searches_at_once_peak()` are for tests, and `native.host`'s
  `estimates_limited` checks the limit, the in-place run, a freed slot and
  `stop()` during the wait. `figure_cache_size` is 64. The new
  `convolver_estimates_at_once_benchmark` measures it.

## Done

- [x] **PERF-54 — Estimates for many different filters at once.**
  2 December 2026, PR #490. Measured, then a larger figure cache and a
  limit on searches at once, as jrp chose; scaling the taps as the offline
  engine copies them was left out (it saves an 11 MiB copy only while each
  engine is built)
  ([measurements](../docs/develop/fft-measurements.md#many-estimates-at-once)).
