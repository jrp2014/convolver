<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-55

## Changed

- Fewer dropouts with many plug-in instances at small buffers (PERF-55):
  instances playing at the same time now spread their costliest callbacks
  apart instead of all having them on the same callback. With eight to 32
  instances on one host thread at 64-frame buffers, the slowest 1% of
  callbacks took 35–53% less time on a Linux machine, and 37% less at 128
  frames. A lone instance plays exactly as before, and exactly as the
  command line does, until its Latency is changed; an instance playing
  beside others, or after a Latency change, differs from it only by float
  rounding, far below anything audible (a few times 1e-7 of the peak).

## For contributors

- PERF-55: `detail::stagger_schedule` starts an engine's schedule of
  spread blocks part of the way through its largest block, which matches
  having played that much silence first (bit for bit with one path, to
  rounding with several); each `HostProcessor` staggers its engines by its
  place among the processors living when it is built, kept across filter
  replacements, so the first living processor is unshifted. `native.engine`'s
  `staggered_schedule` and `native.host`'s `staggered_instances` check
  both. Checks that compare two instances living at once (`lv2.adapter`,
  `native.journeys`) allow 1e-5. New benchmark: `convolver_instances_benchmark`.
  Measurements:
  [staggered instances](../docs/develop/fft-measurements.md#staggered-instances).
  A lone instance's peaks are PERF-68.

## Done

- [x] **PERF-55 — Smoother callbacks at small buffers.** 7 December 2026,
  [PR #579](https://github.com/jrp2014/convolver/pull/579):
  the p99 callback of instances playing together fell by 35–53% at
  64-frame callbacks; a lone instance's peaks, set by its largest
  transforms, are unchanged and moved to PERF-68, which needs jrp's
  decision on rounding
  ([measurements](../docs/develop/fft-measurements.md#staggered-instances)).

## Decisions: Configuration and sound

- **7 December 2026.** Instances playing at the same time are staggered by
  their order, accepting that an instance beside others differs from the
  command line by float rounding (about 1e-7, inside the 1e-5 of the PLUG-2
  and COMPAT-1 comparisons). Staggering by filter was rejected because
  tracks often share a filter, and moving only the forward transforms and
  multiply-adds (bit-identical) because the inverse transforms that make
  most of each peak would stay aligned. The order is each instance's place
  among those living at that moment, not a running count, so a lone
  instance, and every fresh instance a test compares with the command
  line, is not shifted. jrp also offered, as optional, keeping offline
  renders unshifted so that a bounce of several instances nulls against
  the command line, and said plain staggering by order was completely
  fine; plain staggering was kept, so such a bounce matches within
  rounding.
