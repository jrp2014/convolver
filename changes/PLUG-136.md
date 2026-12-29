<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-136

## Fixed

- Plug-ins (PLUG-136): under a long problem in a low window the Response
  plot is no longer a strip with its words over its labels. Where there is
  no room for the whole of it, the window says "Scroll down for the plot,
  or make the window taller." in its place, on macOS and Windows. Scrolled
  to, the plot stands clear of the fades at both edges, except close to the
  window's least height, where it can be taller than the room. See
  [the window](../docs/use/plugin-window.md).

## Done

- [x] **PLUG-136 — The plot under a long problem.** 29 December 2026,
  PR #957 ([the window](../docs/use/plugin-window.md)).

## Host look

- PLUG-136: In REAPER, with the echo playing, drop a filter for another
  sample rate on Convolver's window, then make the window lower until it
  says to scroll down for the plot. Can you scroll to the whole plot, with
  its title and all its labels clear of the fades at the edges?
