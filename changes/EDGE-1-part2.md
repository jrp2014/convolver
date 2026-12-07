<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-1 part 2

## Added

- Examples (EDGE-1): `examples/first-use/formats/` holds one configuration
  list, `formats.txt`, with a filter for each of three formats: the stereo
  example at 48 kHz, the same echoes at 96 kHz, and the crossover example
  for two inputs and six outputs. Its 96 kHz input and expected output, and
  the stereo and crossover examples' own, show which entry plays; packages
  ship it with `first-use-formats.vstpreset`, the whole list as a preset.
  See [configuration lists](../docs/use/plugins.md#configuration-lists).

## Changed

- Plug-ins (EDGE-1): the window's Auto-Reload tooltip names lists as well
  as `.cfg` files, and the guides say that a reloaded list is kept whole:
  an edit to an entry that is not playing is saved with the project, and
  the entry that plays, unchanged, plays on without a break. See
  [the window](../docs/use/plugin-window.md#what-the-window-shows).

## For contributors

- Tests (EDGE-1): `native.journeys` `list_reload` checks what Auto-Reload
  watches for a list, that an edit to an entry that does not play is kept
  and saved while the playing entry keeps its history, and that a list
  with a kept entry's IR missing is refused when read. `examples.first_use` runs the list's
  documented renders, each against the `expected.wav` beside its input
  (`--output-channels` is now allowed there), and the package smoke test
  renders the list and compares its shipped preset.
