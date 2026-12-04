<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-69

## Changed

- Guides (DOC-69): the diagrams in [concepts](../docs/use/concepts.md) and
  [configuration files](../docs/use/configuration.md#a-crossover-example)
  read at a normal size on GitHub. The concepts diagram groups the IR file,
  `.cfg` and configuration list as the three things you give Convolver,
  says that a list picks the entry for the audio's rate and channels in
  the command line as in a plug-in, and adds `convolver-preset` and
  reopening a saved project or preset. The crossover example draws its six
  outputs side by side and names routes `2.5` and `5.5`; the true-stereo
  diagram draws each IR channel as a box, so no labels cross.
- Guides (DOC-69): [how the plug-ins behave](../docs/use/plugins.md#settings)
  draws the order in which the filter, Gain, Mix and Bypass act on the
  sound, and says when there is no dry signal.

## For contributors

- Documentation (DOC-69): the
  [implementation map](../docs/develop/architecture.md#build-targets) draws
  which library each build target links.

## Done

- [x] **DOC-69 — Make the docs diagrams readable on GitHub, and add two.**
  4 December 2026, PR #516, from an external review of the diagrams
  ([concepts](../docs/use/concepts.md)).
