<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-75 (review follow-up)

## For contributors

- Tests (PERF-75): the AudioToolbox reader's test also checks that a `.txt`
  over the 1 MiB text bound and a `.cfg` that is not UTF-8 still reach the
  audio reader, as [load timing](../docs/develop/load-timing.md) says.
