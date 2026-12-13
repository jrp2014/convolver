<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-68

## For contributors

- Measurements (PERF-68): a second design for a lone instance's costliest
  callback, doing each spread unit once half its cost is due, lowered long
  reverbs' by 12–18% but left a stereo room correction's unchanged or up to
  17% worse; it is not in the engine, and PERF-68 is parked. See
  [staggered instances](../docs/develop/fft-measurements.md#staggered-instances).

## Decisions: Direction

- **13 December 2026.** PERF-68 (a lone instance's costliest callbacks) is
  parked: neither measured design lowers the peak for every supported
  workload, both change output by float rounding, and a lone instance's
  p99 is set by transforms no placement splits. Output stays as it is. See
  [staggered instances](../docs/develop/fft-measurements.md#staggered-instances).
