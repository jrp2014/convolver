<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-102

## Changed

- Plug-in window (PLUG-102), on macOS and Windows, in the agreed Option E
  layout with today's functions: Choose Filter, the filter's name, the
  status and Bypass on one line; a problems area that shows the problem
  whole (what was refused and what still plays, Cause and Fix labelled)
  with a button for its fix; the filter described in one line; and a
  **Show: Speakers · Details** bar. Speakers lists each output with its
  speaker and what feeds it before anything plays, and its level once audio
  does; Details holds Host and signal and Technical details. The levels
  updating never moves the window, a selection or "Copied", and samples
  over full scale show in Speakers and on its button. Warnings (Mismatch,
  Silent, Audio fault) are orange and failures red, in Light and Dark; the
  Fix comes before the Cause. Speakers is named Outputs while no output
  has a speaker's name. A host that keeps the window short gets the long
  parts scrolling. See
  [what the window shows](../docs/use/plugin-window.md#what-the-window-shows).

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
- **19 December 2026.** After jrp's review of the window at 689c47cc: the
  problems area gives the Fix before the Cause, so it shows before the
  text scrolls; the note under Speakers' levels is one line, with the
  whole explanation as its tooltip; the output names and levels are in
  the window's text size; and the bar says **Outputs** instead of
  Speakers while no output has a speaker's name.
