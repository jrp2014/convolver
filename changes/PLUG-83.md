<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-83

## For contributors

- Plans (PLUG-83): a [plan](../docs/project/plans/2026-12-06-plug-83-host-state-review.md)
  that lists every state and transition between the hosts and the plug-in
  adapters, why each exists and which test pins it, a first verdict on
  each, a comparison with open-source convolvers on when they decide that
  an impulse response suits the host, and the follow-up items PLUG-84 to
  PLUG-89 in order beside EDGE-1. No code changes.

## Decisions: Direction

- **6 December 2026.** The host and plug-in state review fits inside the
  work on filter lists that follow the host's format: PLUG-84 is decided
  with EDGE-1's saved layout review and is the EDGE-1 branch's own first
  commit, so a regression from the simplification can be told apart from
  one in list selection, and split off if it rewrites many adapter tests;
  PLUG-85 and PLUG-86 follow EDGE-1 part 1 (jrp chose this over
  simplifying first or reviewing after EDGE-1). See the
  [plan](../docs/project/plans/2026-12-06-plug-83-host-state-review.md#order-and-how-it-fits-edge-1).
- **6 December 2026.** The review's aim (jrp): "to increase robustness,
  maintainability and performance, while also keeping the user informed of
  any issues, rather than just giving empty or generic diagnostics". A
  simplification keeps or improves what the Status, the window and the log
  say.
