<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-41

## Changed

- Presets (PERF-41): writing an Audio Unit or LV2 preset of the largest
  filter (64 MiB of state) needs much less memory: in `convolver-preset`
  converting a `.vstpreset` (a Release build on Linux), 211 MiB rather than
  477 MiB for an `.aupreset` and 209 MiB rather than 372 MiB for an LV2
  preset. The presets are byte-identical. A `.vstpreset` is read in a few
  large reads, never past its size limit, so a named pipe or other file
  whose size cannot be read is refused after 64 MiB rather than read to its
  end; a folder with a preset's name, or a read that fails part-way, is
  refused with advice rather than a library message.

## For contributors

- Tests (PERF-41): `plugins.presets` compares each `.aupreset` and LV2
  `preset.ttl` byte for byte with the form a plist writer and lilv lay out,
  refuses a folder named `.vstpreset`, and feeds a named pipe exactly the
  size limit (judged as a preset) and then more (refused, and not read to
  its end).

## Done

- [x] **PERF-41 — Read and write presets with less memory.** 1 December
  2026, PR #478 ([plug-in presets](../docs/use/presets.md)).
