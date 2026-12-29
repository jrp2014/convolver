<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-19

## Added

- Plug-ins (EDGE-19): on macOS and Windows, two arrows beside **Choose
  Filter** load the previous and the next filter in the folder of the one
  that plays, skipping those that do not suit the track. See
  [stepping through a folder](../docs/use/plugin-filters.md#stepping-through-a-folder).
- Plug-ins (EDGE-19): on macOS and Windows, a left and a right IR file dropped
  or chosen together load as one filter, two stereo files as true stereo, with
  no `.cfg` to write. Convolver asks when the names do not say which is which,
  and when only one side was chosen. See
  [a left and a right file](../docs/use/plugin-filters.md#a-left-and-a-right-file).
- Plug-ins (EDGE-19): on macOS and Windows, a folder that holds one filter at
  several sample rates loads as one configuration list, dropped on the window
  or with **Choose Folder of Rates…**. Before, a folder was refused. **Details**
  has a table of a list's files, with a tick at the one that plays. See
  [a folder of sample rates](../docs/use/plugin-filters.md#a-folder-of-sample-rates).

## Changed

- Plug-ins (EDGE-19): two or more files dropped together on the window are one
  pair or are refused with the reason. Before, the first was loaded and the
  others ignored.

## Done

- [x] **EDGE-19 — Effortless IR browsing and collection import.** 28 December
  2026, PR #937, in the macOS and Windows windows: a folder's filters one by
  one, a left and a right file as one filter, and a folder of sample rates as
  one list ([loading a filter](../docs/use/plugin-filters.md#a-folder-of-sample-rates)).

## Decisions: Plug-in behaviour

- **28 December 2026.** jrp agreed the design of EDGE-19's three imports:
  Previous and Next buttons that step through the folder of the filter
  playing, a left and a right file as one filter, and a folder of sample
  rates as one list, with no new setting, host parameter or saved-state
  version, and nothing written beside the files. The Linux window, LV2, the
  command-line tools, conversion and export are left out for now. A mono file
  on a stereo track is asked about only when its name says that it is one side
  of a pair and the other side is missing ("Agree, warn only for one side"),
  not for every mono file. See
  [pairs and folders](../docs/develop/plugin-contract.md#pairs-and-folders).
