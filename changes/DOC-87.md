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
  configuration) is a new item. jrp's study of BruteFIR's users, the same
  day, adds a section of its evidence, re-ranks the edges with filter banks
  (EDGE-4, VST3-2) first, adds EDGE-20 to EDGE-24 (an Outputs panel,
  control from other applications, combining filters offline, a
  processing-load display, volume-dependent correction) and records the
  BruteFIR features he declined.

## Done

- [x] **DOC-87 — Reposition Convolver as the reference player for impulse
  responses.** 12 December 2026: the README's opening and four
  demonstrations, the edges plan by task and BruteFIR's evidence, and
  jrp's new order of the edges
  ([README](../README.md#four-demonstrations),
  [plan](../docs/project/plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build)).

## Decisions: Direction

- **12 December 2026.** Convolver is positioned as the open reference
  player for impulse responses ("Your impulse response. Exactly as
  intended."): its advantage is the combination of features others have
  singly, and the means to show that they work, not a reverb library or
  sound design. The README leads with the human benefit and four
  demonstrations. This answers the edges plan's decision 8 again, in
  favour of bridging mixing and room-correction users. See the
  [README](../README.md#four-demonstrations).
- **12 December 2026.** After studying BruteFIR's users, jrp aims to make
  Convolver "the modern, cross-platform equivalent of BruteFIR for the
  plug-in era", and re-ranked the edges: selectable filter banks with
  level-matched comparison (EDGE-4, VST3-2), kept separate from
  format-following configuration lists; each output's mute, solo, trim,
  delay and polarity (EDGE-20); EDGE-2; EDGE-13 and EDGE-9; EDGE-5, with
  BruteFIR among the comparisons; control from other applications
  (EDGE-21); combining filters offline (EDGE-22); a processing-load display
  (EDGE-23); EDGE-12 and EDGE-8; EDGE-6. Volume-dependent correction
  (EDGE-24) starts through filter banks, BruteFIR import stays in CFG-2,
  and EDGE-7 is deferred; EDGE-19, EDGE-14, HOST-17 and EDGE-11 wait for
  him to place them. He declined, without stronger evidence: user-set FFT
  partitioning (Convolver keeps optimising it itself), assigning filters
  to processors (too complex for ordinary users), a built-in graphic
  equaliser (good design tools exist), managing the sound card directly
  (suited to a standalone application), stopping processing below a
  threshold (it risks changing quiet audio) and double precision (single
  precision is enough in practice). Each item still passes the plan's gate.
  This replaces the order in force since 7 November 2026. See the
  [ranked edges](../docs/project/plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build).
