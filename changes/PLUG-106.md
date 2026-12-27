<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-106

## For contributors

- Plug-in windows (PLUG-106): Auto-Reload checks the files of each filter you
  choose with the background thread it already has, instead of starting one
  for every filter. A thread still waiting for the system, as on a network
  drive that has stopped answering, is left to end and a new one takes over,
  as before. What reloads, and when, does not change.

## Done

- [x] **PLUG-106 — Reuse a healthy file-check worker.** 27 December 2026
  ([adapter contract](../docs/develop/plugin-contract.md)). Unloading still
  waits for the worker outside Windows' Microsoft runtime.
