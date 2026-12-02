<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-54

## For contributors

- Measurements (PERF-54): `convolver_estimates_at_once_benchmark` opens
  a project of instances in Estimated, each with a different filter, and
  times the last estimate, the host's loads and peak memory, then plays it
  again with fresh instances as Audacity does. On a 4-vCPU Linux VM with
  sixteen 30 s stereo filters, the searches together peaked 940 MiB above
  Manual (about 59 MiB per instance), the last estimate came no sooner than
  four at a time would give, and every Play searched every filter again. See
  [many estimates at once](../docs/develop/fft-measurements.md#many-estimates-at-once).
  The changes this warrants stay open in PERF-54.
