<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-77

## For contributors

- TODO (DOC-77): the order of work after 1.0, with the configuration list
  that follows the host's sample rate and channels (EDGE-1) as its main
  feature. See [order after 1.0](../TODO.md#order-after-10).

## Done

- [x] **DOC-77 — Set the order of work after 1.0.** 6 December 2026
  ([order after 1.0](../TODO.md#order-after-10)).

## Decisions: Direction

- **6 December 2026.** The main feature after 1.0 is a configuration list
  that follows the host's audio format: a plug-in keeps the whole list and
  switches to the matching entry when the host changes sample rate or
  channel counts, without the user choosing the list again (EDGE-1). The
  order of work: the silent render after reopening and the Windows log
  flake (ROBUST-16, CI-87); Codex's four audit pull requests (ROBUST-15,
  PLUG-81, PERF-67, CI-80); behaviour-preserving groundwork (PLUG-72,
  PLUG-71, LV2-10); EDGE-1 in two pull requests, the saved layout reviewed
  by jrp first; the measured engine savings; meters, built-in presets and
  the ranked edges; then CI tidying in free slots. See
  [order after 1.0](../TODO.md#order-after-10).
