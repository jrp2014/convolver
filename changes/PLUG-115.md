<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-115

## Fixed

- Mac plug-ins (PLUG-115): Escape cancels an unfinished Gain or Mix
  edit. With no edit to cancel, the VST3 leaves Escape to the host.

## For contributors

- The Mac smoke test and its report separate Q4's Gain checks. Only
  REAPER gets the second Escape and Undo questions. Test Undo on a
  fresh Gain edit before closing the FX chain. GarageBand's Undo can
  remove the plug-in.

## Done

- [x] **PLUG-115 — Escape puts a Mac setting back.** 24 December 2026,
  PR #804 ([window tests](../docs/develop/plugin-testing.md)).
