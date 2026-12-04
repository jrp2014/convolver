<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-66

## Fixed

- Guides (DOC-66): the [concepts](../docs/use/concepts.md) diagram no
  longer draws two mono IR files (`left.wav`, `right.wav`) loading straight
  into the plug-in or the command line: a set of one file per channel is
  named together by a `.cfg`, and one IR file loads directly. The
  true-stereo diagram and text in
  [configuration files](../docs/use/configuration.md#mono-and-true-stereo-ir-files)
  number the IR channels 0 to 3, as the `.cfg` below them does, and say
  which lines change for a reverb in the other order.

## Done

- [x] **DOC-66 — Correct two of DOC-63's diagrams.** 4 December 2026,
  from an external review of 0.22.41 to 0.22.75
  ([concepts](../docs/use/concepts.md)).
