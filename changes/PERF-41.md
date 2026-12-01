<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-41

## Changed

- Presets (PERF-41): writing an Audio Unit or LV2 preset of the largest
  filter (64 MiB of state) needs less than half the memory: 211 MiB rather
  than 477 MiB for an `.aupreset`, 209 MiB rather than 372 MiB for an LV2
  preset, in `convolver-preset` converting a `.vstpreset` on Linux. The
  presets are byte-identical. A `.vstpreset` is read in a few large reads,
  never past its size limit, so a named pipe or other file whose size
  cannot be read is refused after 64 MiB rather than read to its end, and a
  read that fails part-way, or a folder with a preset's name, is refused
  with advice rather than a library message.

## For contributors

- Tests (PERF-41): `plugins.presets` refuses a folder named `.vstpreset`
  and checks that a named pipe is read only one byte past the limit.

## Done

- [x] **PERF-41 — Read and write presets with less memory.** 1 December
  2026, PR #478 ([plug-in presets](../docs/use/presets.md)).
