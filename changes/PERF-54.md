<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-54

## Changed

- Plug-ins (PERF-54): opening a project with many instances in Gain mode
  Estimated, each with a different long filter, uses less memory and leaves
  the host more of the processor while it loads. Across the instances of one
  plug-in format in a host, no more estimates are found at once than there
  are processors; the rest wait their turn, and an instance that starts
  playing finds its own without waiting its turn. With sixteen 30 s stereo filters on a 4-processor Linux
  machine, peak memory fell from 1,263 to 722 MiB and the host's own loading
  took 521 ms rather than 882, with the last estimate no later. The
  plug-ins also remember the figures of 64 filters rather than eight, so
  Audacity, which starts fresh plug-ins at every Play, no longer finds the
  estimates again for a project of more than eight different filters
  (sixteen took 7 s of every processor at each Play; now 0.2 s). The figures
  themselves are unchanged. See
  [many estimates at once](../docs/develop/fft-measurements.md#with-a-larger-cache-and-a-limit-on-searches).

## For contributors

- Host layer (PERF-54): `HostEstimator`'s threads take a slot, shared by
  the plug-in binary's instances, before each search (`host_estimator.cpp`,
  one per processor), with
  the search still queued meanwhile so that `wait()` runs it in place; a
  search gives its slot back while it waits for another instance's search
  for the same filter (`detail::SlotWhileWaiting`), and takes one again
  before it claims the filter, unless its activation is waiting for it;
  `detail::force_search_limit()`, `hold_search_slot()` and
  `searches_at_once_peak()` are for tests, and `native.host`'s
  `estimates_limited` checks the limit, the in-place run, a freed slot and
  `stop()` during the wait, and that a search waiting for another's claim
  holds no slot, that an activation never waits for a slot behind one
  (another instance's or its own), and `stop()` during that wait. The benchmark now moves each filter's state into
  `load()`, as the adapters do. `figure_cache_size` is 64. The new
  `convolver_estimates_at_once_benchmark` measures it.

## Done

- [x] **PERF-54 — Estimates for many different filters at once.**
  2 December 2026, PR #490. Measured, then a larger figure cache and a
  limit on searches at once, as jrp chose; scaling the taps as the offline
  engine copies them was left out (it saves an 11 MiB copy only while each
  engine is built)
  ([measurements](../docs/develop/fft-measurements.md#many-estimates-at-once)).
