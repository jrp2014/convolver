<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-42

## Changed

- Command line and plug-ins (PERF-42): headerless (raw) IR files, and
  Wave64 and AudioToolbox files read the same way, decode a block at a time
  rather than one sample per call; native-order 32-bit float is copied as
  it is. For a 30 s stereo IR on a cloud Xeon, decoding took 1.0 to 5.2 ms
  rather than 7.2 to 23.5 ms, depending on the sample type. Samples are
  bit-identical.

## For contributors

- Tests (PERF-42): `native.io` checks that a block decodes as each sample
  did, bit for bit, for every sample type, both byte orders and the widths
  no reader keeps.

## Done

- [x] **PERF-42 — Decode raw samples in blocks.** 1 December 2026, PR #475
  ([filter files](../docs/use/configuration.md#filter-files)).
