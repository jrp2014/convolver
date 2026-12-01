<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-46

## Changed

- Command line and plug-ins (PERF-46): loading and rendering do a little
  less work. A short `.cfg` no longer costs 1 MiB set to zero, a sound file
  offered as a list is known for one after its first 64 KiB rather than
  1 MiB, an IR's channels are copied whole rather than one sample at a
  time, a path named more than once in a list is resolved once, and the
  command line no longer divides twice for each sample it writes. Output is
  bit-identical; none of this was timed.

## For contributors

- Tests (PERF-46): `native.limits` checks that a configuration file of each
  size around a 64 KiB piece and the 1 MiB limit reads as it is, and that a
  binary file read only to refuse it stops after its first piece.

## Done

- [x] **PERF-46 — Smaller loading and rendering costs.** 1 December 2026,
  PR #473 ([architecture](../docs/develop/architecture.md)). The IRs of
  configurations a list passes over are still resolved while it is read,
  so that one that cannot be resolved is reported at its line as before.
