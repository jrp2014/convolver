<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-33

## Changed

- Plug-in window (DIAG-33): when a refused file's fix is its own, the red
  box now gives the cause that fix answers, not only Technical details: in
  GarageBand, a `filter.cfg` chosen from Downloads now says that Apple's
  Audio Unit hosting process never lets a plug-in read the Downloads
  folder, above the advice to copy it into `Music/Convolver`. A refusal
  for the host's rate or channels, whose problem already says why, is
  unchanged. When the refused file and the filter that keeps playing have
  the same name, the note and the message name each with its folder
  ("Could not load “filter.cfg” from Downloads." and "The filter
  “filter.cfg” from Convolver keeps playing."), its whole path when the
  folders' names match too, or, for the same file, say that it plays "as
  it was last loaded". See
  [Convolver's window](../docs/use/plugin-window.md#what-the-window-shows).

## For contributors

- Tests (DIAG-33): `native.host_report` checks the cause in the box and
  the ways the names are told apart. jrp checked it in GarageBand 10.4.15
  on 12 December 2026
  ([record](../docs/archive/reviews/2026-12-12-pr624-mac-checks.md)).

## Done

- [x] **DIAG-33 — Say in the red box why GarageBand refused a file in
  Downloads.** 12 December 2026, PR #624
  ([Convolver's window](../docs/use/plugin-window.md#what-the-window-shows)).
