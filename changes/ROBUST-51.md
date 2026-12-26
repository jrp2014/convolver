<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-51

## For contributors

- The VST3 and LV2 adapters lose repeated steps, wrappers and a refusal that
  could not happen (ROBUST-51): LV2's worker handles its three requests that
  need no answer (a fault report, Gain mode, Latency) in one function, and the
  VST3 processor no longer asks whether it has a sound-file reader, which every
  build has. Comments that had gone out of date are corrected. Nothing a host
  sees changes.

## Done

- [x] **ROBUST-51 — Remove dead and repeated code in the VST3 and LV2
  adapters.** 26 December 2026, from the codebase audit of v1.4.82
  ([adapter contract](../docs/develop/plugin-contract.md)).
