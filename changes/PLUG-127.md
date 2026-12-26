<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-127

## Fixed

- The Windows window (PLUG-127, VST3):
  - a click on Response's words left the typing in the Gain or Mix box
    unapplied, where a click on any other words applied it;
  - when the window moved to a monitor with another scale, or the host
    changed its scale, Response's Routing table kept its old column widths
    and could cut its cells short;
  - when high contrast was turned on or off with the window open, a host
    that did not pass the change on left the old colours, and a refusal's
    text could be close to unreadable until the window was reopened. The
    window now notices by itself;
  - at 150% scaling and more, a mark's words in the Response plot covered
    part of its ring.

## Done

- [x] **PLUG-127 — Correct four faults in the Windows window.** 26 December
  2026, from the codebase audit of v1.4.82
  ([the window](../docs/use/plugin-window.md)).
