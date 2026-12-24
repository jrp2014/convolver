<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-116

## Changed

- Plug-ins (PLUG-116): the status on the window's top line keeps one
  place and width for each of its usual words, so a change between
  Waiting for host, Active and Bypassed no longer moves the filter's name
  or the status itself, on macOS and Windows. See
  [Convolver's window](../docs/use/plugin-window.md#what-the-window-shows).

## For contributors

- Plug-in window (PLUG-116): `status_slot_words()` lists the words the
  status's slot is measured for; the macOS view no longer keeps a fit of
  the top line made for an earlier word; `vst3.editor` checks that
  Waiting for host, Active, Bypassed and Active again move none of Choose
  Filter, the name, the status and Bypass, at the opening width and
  narrower, on both systems, and `au.editor` that Loaded, Bypassed and
  Loaded again move none of them.

## Done

- [x] **PLUG-116 — A top line that does not move.** 24 December 2026, PR #793
  ([plug-in contract](../docs/develop/plugin-contract.md#format-notes)).
