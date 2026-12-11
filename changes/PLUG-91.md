<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-91

## Changed

- Plug-ins (PLUG-91): when two entries of a configuration list have files
  of the same name, such as each folder's `filter.cfg`, the window's List
  entry and the log name the entry with the folders that tell them apart,
  such as `stereo/filter.cfg` and `crossover/filter.cfg`, not `filter.cfg`
  for both. See [Convolver's window](../docs/use/plugin-window.md#what-the-window-shows).

## Done

- [x] **PLUG-91 — Name the folder of a generic filter file in the window.**
  10 December 2026, PR #601 ([Convolver's window](../docs/use/plugin-window.md#what-the-window-shows)).

## Decisions: Identities and file formats

- **10 December 2026.** A saved list entry's label keeps a file name that
  no other entry shares as it is; when file names repeat, it saves just
  enough of the parent folders to tell them apart, within the 255-byte
  limit, so that `stereo/filter.cfg` and `crossover/filter.cfg` still tell
  which filter plays after a project is reopened without its files. This
  replaces the label part of the 7 December 2026 decision ("without
  folders"). See the [state format](../docs/develop/plugin-state-format.md#host-state).
