<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-98

## Fixed

- Plug-in state (PLUG-98). Saving now rejects an invalid gain, mix, latency
  or gain mode before writing a state that could not be opened again.

## For contributors

- The adapters share the log queue directly. Activation failures take one
  path, and the save tests use the same filter snapshot as the plug-ins.
  State sizing counts the filter or list separately from the space reserved
  for the name and settings. Existing state versions read and write as before.

## Done

- [x] **PLUG-98 — Simplify the shared host state and adapter paths.**
  13 December 2026, PR #649
  ([plug-in state](../docs/develop/plugin-state-format.md)).
