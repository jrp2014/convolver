<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-75

## For contributors

- Load timing (PERF-75) records the caller's CPU time alongside the elapsed
  hold where available. A slow hold still fails on elapsed time. See the
  [warm 10 s trials](../docs/develop/load-timing.md#later-loads).
