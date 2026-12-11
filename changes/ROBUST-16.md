<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-16

## For contributors

- Host tests (ROBUST-16): four more `reaper_check.py` runs with the
  published 1.2.7 VST3, under the load of 1.0.0's one silent render
  (`auval` in other processes), passed 8 of 8 with no silent render. That
  makes seven runs since 1.2.7, five of them under that load, so the item
  is closed
  ([record](../docs/archive/reviews/2026-12-11-mac-todo-session.md#robust-16-reaper-from-one-command-under-load)).

## Done

- [x] **ROBUST-16 — A silent render after reopening, once.** 11 December
  2026: no cause found, and seven `reaper_check.py` runs since 1.2.7, five
  of them under the same load, passed with both renders within
  −135.52 dB, so jrp closed it
  ([record](../docs/archive/reviews/2026-12-11-mac-todo-session.md#robust-16-reaper-from-one-command-under-load)).
