<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-137

## Fixed

- Plug-ins (PLUG-137): the line "Reloads when … changes." keeps its own
  words, and only a long file name is shortened, in its middle, so that its
  ending stays. macOS cut the whole line in its middle and Windows cut its
  end. With no room for a readable part of the name it says "Reloads when
  changed." The tooltip and screen readers have the whole name, and the
  line keeps up to half the width beside a long description, on macOS as on
  Windows. The place in a folder after **Next** and **Previous** shortens
  its folder's name the same way. See
  [the window](../docs/use/plugin-window.md).

## Done

- [x] **PLUG-137 — Only the file name shortened in the reload line.**
  29 December 2026, PR #957 ([the window](../docs/use/plugin-window.md)).
