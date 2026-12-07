<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-35

## Changed

- Less memory and quicker loading for a mono filter played on each channel
  (PERF-35): the filter is prepared once and shared by every channel
  instead of once per channel, with the same output bit for bit. A 30 s
  mono reverb on a 7.1 track prepared in about half the time, held 43% less
  memory and cost 16% less CPU on a Linux machine; on a stereo track it
  prepared a third quicker in a quarter less memory. Any configuration
  whose paths use the same filter shares it the same way.

## For contributors

- PERF-35: `Engine` keeps each distinct filter's spectra and direct taps
  once, and skips delay lines of zero frames; `detail::disable_filter_sharing`
  builds the unshared engine `native.engine`'s new `shared_filters` and
  `shared_filter_memory` cases compare with. `convolver_callback_benchmark`
  gained `--layout each` and a `prepared_mib` column. The test oracle now
  skips zero-gain routes, which could write past its output. Measurements:
  [one filter shared by several paths](../docs/develop/fft-measurements.md#one-filter-shared-by-several-paths).

## Done

- [x] **PERF-35 — One spectrum for a mono filter on each channel.**
  7 December 2026 ([measurements](../docs/develop/fft-measurements.md#one-filter-shared-by-several-paths)).

## Decisions: Direction

- **6 December 2026.** PERF-35, then PERF-55, run beside EDGE-1 part 1
  instead of after EDGE-1, because they are the engine savings users notice
  and touch only the engine: PERF-35 first, as it is bit-identical, then
  PERF-55's measurements and design for jrp, since smoothing callback peaks
  across instances is not bit-identical. PERF-7, PERF-8 and PERF-34 save
  fractions of a percent of a core on workloads already at 0.3 to 2% and
  follow later. See [order after 1.0](../TODO.md#order-after-10).
