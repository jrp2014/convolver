<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-87

## Changed

- README (DOC-87): the opening now says what Convolver is for, "Play the
  filter you intended", and four demonstrations follow it, each with the
  guide to repeat it and its evidence: lose the original files, change the
  design and hear it, play a 30-second reverb, and build a six-output
  crossover. "Accurate" becomes "accurate, and checkable", naming the
  faults the tests catch. See the [README](../README.md#four-demonstrations).

## For contributors

- Edges plan (DOC-87): a [by task](../docs/project/plans/2026-11-06-edges-over-other-convolvers.md#by-task-what-convolver-offers-and-what-comes-next)
  section says what each kind of user gets now and next, with jrp's
  summary of the 0.22.87 comparisons with ReaVerb and mcfx; the
  [ranked edges](../docs/project/plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build)
  follow jrp's order of 12 December 2026, in the plan and in TODO's order
  after 1.0, and EDGE-19 (import IR collections without writing a
  configuration) is a new item.

## Done

- [x] **DOC-87 — Reposition Convolver as the reference player for impulse
  responses.** 12 December 2026: the README's opening and four
  demonstrations, the edges plan by task, and jrp's new order of the edges
  ([README](../README.md#four-demonstrations),
  [plan](../docs/project/plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build)).

## Decisions: Direction

- **12 December 2026.** Convolver is positioned as the open reference
  player for impulse responses ("Your impulse response. Exactly as
  intended."): its advantage is the combination of features others have
  singly, and the means to show that they work, not a reverb library or
  sound design. The README leads with the human benefit and four
  demonstrations, and the edges are re-ranked: EDGE-2; EDGE-4 and EDGE-14;
  EDGE-5 and HOST-17; importing IR collections (EDGE-19); EDGE-11 and
  EDGE-12; EDGE-13 and EDGE-9; EDGE-6; with EDGE-7 and EDGE-8 deferred.
  Each item still passes the plan's gate. This answers the plan's decision
  8 again, in favour of bridging mixing and room-correction users, and
  replaces the order in force since 7 November 2026. See the
  [ranked edges](../docs/project/plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build).
