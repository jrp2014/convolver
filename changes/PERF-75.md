<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-75

## Fixed

- On macOS, the VST3 and Audio Unit no longer ask AudioToolbox to open
  ordinary UTF-8 `.cfg` and `.txt` configuration text as audio. That search
  could hold up the first load for hundreds of milliseconds (PERF-75).

## For contributors

- Loading responsiveness (PERF-75) now records the plug-in's preparation
  stages in the macOS candidate's timing JSON as CTest does. The
  [measurements](../docs/develop/load-timing.md#macos-host-thread-holds)
  separate the first file open from slower replacements and restores.
