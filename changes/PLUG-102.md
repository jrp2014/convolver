<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-102

## Decisions: Plug-in behaviour

- **19 December 2026.** Until the plot arrives (step 7 of the
  [filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#phased-delivery)),
  the workspace bar offers **Show: Speakers · Details** and opens on
  Speakers, with today's output levels, so the bar never offers an empty
  workspace. Response joins in step 7 and becomes the default then. The bar
  and the workspace are laid out for all three now, so adding Response
  needs no further structural change to the layout (decision 24).
- **19 December 2026.** Step 1 kept lean after an outside review of
  #675 (decision 25 of the
  [filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions)):
  no abstraction without a production caller; the meters change only
  Speakers' words, never the problems area, a selection or the window's
  size; one problem shown whole with Cause and Fix apart and a typed fix;
  Speakers lists each output's speaker and route before playback;
  clipping stays in Speakers with a sign on the bar. More than one
  problem, Review All…, the quiet line and the layout policy's sizes are
  deferred to steps 2 and 7.
- **19 December 2026.** Colours (jrp): orange for Mismatch, Silent and
  Audio fault, in the problems area as in the Status beside it; red only
  for Load failed and refused files. The words and the symbols' shapes
  say the same without the colour, and each status colour has at least
  4.5:1 contrast against the window's background in Light and in Dark.
