<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-101

## For contributors

- Design (PLUG-101): Option E, the window that filter banks, the speakers
  and the display build on, was measured with each system's own controls
  on macOS and Windows and walked through in an interactive mock-up, and
  jrp agreed it on 19 December 2026. The final measurements, pictures and
  checks are [archived](../docs/archive/test-results/2026-12-19-option-e-design/README.md)
  for checking the production window against; the mock-ups and their CI
  steps were removed.

## Done

- [x] **PLUG-101 — Validate the Option E window's design.** 19 December
  2026, PR #663 ([filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#phased-delivery)).

## Decisions: Plug-in behaviour

- **13 December 2026.** After the first native measurements of Option E
  and two outside reviews of them, jrp set the rule that settles the
  window's layout: "Listening is the default activity. Analysis is
  available when wanted. Calibration is available when needed. Problems
  are impossible to overlook." The work comes in three stages: step 0
  validates the design only (native mock-ups with today's controls, every
  everyday state and legitimate extremes, accessibility, a usability
  walkthrough); a separate pull request then rebuilds today's window to
  the agreed layout with today's functionality; filter banks and the
  later features follow. Rebuilding the window together with banks would
  couple a large interface change to switching, saved state and the audio
  lifecycle. The selected speaker becomes one row with **▸ Adjust** (Trim,
  one Delay box with a unit menu, Polarity, the peak so far, Reset
  Alignment), showing when adjustments exist; the difference strip under
  a Frequency comparison stays on by default; today's Gain and Mix sliders
  and typed values stay; the wording is **Plot shows: Effective
  response ▾**, **Match levels**, **Polarity:**, **Reset Alignment…**,
  the version under the playing slot's name ("Version 3 · matched
  −1.6 dB"), "Mix 30% wet", **More about this difference** and legends
  with full names; every figure says what its decibels are
  relative to; "Which correction do you prefer?" stays once an
  uncorrected reference is marked; exceptions are never collapsed to make
  room. 560 × 640, 760 × 680 and 960 × 680 are working targets, simplified
  and measured again before any grows. See the
  [filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#the-window).
- **13 December 2026.** On the second native measurements of Option E,
  jrp kept the working sizes (560 × 640, 760 × 680, 960 × 680), which
  the everyday layouts meet with 8 points between sections instead of
  10, and kept grow first, then scroll, for Before and Now and the
  exceptions. The Play button keeps its full words, since shortening them
  hides which slot is the uncorrected reference and still fails with long
  names: the two sides are equal and **Change D…** is a menu of its own
  beside them. Keep means keep: a version that changed on disk during a
  Before and Now comparison never loads in place of the one kept; only
  Reload or the next save brings it, and the confirmation says so. See the
  [filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#the-window).
- **15 December 2026.** After an outside review of the measurements at
  4eb92c1, which found that the layout fitted its examples with almost
  no tolerance, that problems never shortened, fixed top and bottom
  regions and a host that will not resize cannot all be guaranteed, and
  that the probes missed words cut short, jrp chose bounded problems and
  three workspaces, a refinement of Option E rather than a redesign. No
  problem may be silently hidden or dismissed: a persistent summary with
  severity and count, the most serious problem with its remedy, the full
  list one click away and a fallback for one problem too long for its
  area (replacing the 13 December rule that none is ever shortened).
  **Analysis** (the default: plot, difference strip, findings, the
  selected-speaker row, Plot options contextual to the plot),
  **Speakers** (complete monitoring and calibration, beside Analysis where
  space permits) and **Details** (technical information and diagnostics);
  switching keeps selections, adjustments, the cursor and scroll
  positions. A shared, content-driven layout policy sets minimum
  dimensions, overflow priorities and responsive behaviour, permanent
  tests keep its checks, and the design is measured again at the three
  working sizes before any grows. See the
  [filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#layout-policy).
- **19 December 2026.** Decision 19 added a workspace bar, about 30
  points, so the comparison no longer fitted 560 × 640 and 760 × 680.
  jrp moved **Bypass** from playback to the top line, beside the Status
  that says whether the filter is processing, and trimmed the top and
  bottom margins from 14 to 12 points; measured, the comparison then fits
  all three working sizes on macOS and Windows with "Which correction do
  you prefer?" kept, so no size grows. He preferred this to dropping the
  question (an outside review's suggestion), letting Analysis scroll, or
  growing the sizes. See the
  [filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#layout-and-sizes).
- **19 December 2026.** An outside review found that Speakers shown
  automatically beside Analysis from 1,152 points narrowed the plot from
  1,151 to 760 points wide, against the rule that a wider window never
  narrows it. jrp chose to show Speakers beside Analysis only on the
  user's request, remembered with the display preferences, where both
  columns' measured least widths fit, with Analysis taking all the width
  left; where the window becomes too narrow, Speakers is a workspace again
  and the user stays in their workspace. A draggable divider was not
  chosen. See the
  [filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#layout-policy).
- **19 December 2026.** After his walkthrough of the mock-up, in which
  someone who only wants to apply a reverb could not tell whether to pick
  Analysis or another workspace, jrp chose to label the workspace bar
  **Show:** and call the default workspace **Response**: "Show: Response ·
  Speakers · Details". Before and Now keep their names, with the newer
  version on disk on a line of its own and the note saying what Reload
  replaces before it is pressed. See the
  [filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#layout-and-sizes).
- **19 December 2026.** After the second walkthrough of the mock-up, jrp
  let the Speakers workspace scroll at 560 × 640 where it must (Windows at
  125% to 200% needs up to 22 points more), keeping "These settings apply to
  every filter in the bank." immediately below the Adjusting heading on
  every system and display scale, provided the fade cue shows, every
  control and explanatory line stays reachable and no text is cut at the
  bottom without the cue. Subject to the checks of the walkthroughs'
  findings, he agreed Option E as the design direction. See the
  [filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#layout-policy).
