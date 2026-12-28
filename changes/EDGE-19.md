<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-19

## Added

- Plug-ins (EDGE-19): on macOS and Windows, a folder dropped on the window
  loads as one filter when it holds that filter at several sample rates, as
  a configuration list of its files would. Before, a folder was refused.

## For contributors

- Plug-ins (EDGE-19): the shared part of three ways to bring filters in
  without a `.cfg` or a list: a left and a right file as one filter, a
  folder of sample rates as one list, and the previous and next filter of a
  folder. The macOS and Windows windows gain their controls for it in the
  pull request that follows. The saved state is the one the same channels in
  one file, or a list of the same files, gives. See
  [pairs and folders](../docs/develop/plugin-contract.md#pairs-and-folders).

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
