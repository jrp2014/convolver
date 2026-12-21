<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# API-4

## For contributors

- `detail::load_configuration()` (the reader-taking overload in
  `portable/sound_files.hpp`) and `filter_file_state()` take their
  optional outputs and choices as a named `detail::LoadOptions` struct
  (`source_paths`, `raw_filters`, `chosen_paths`, `chosen_layout`,
  `plugin`, `from_options`, `default_layouts`, `fewer_inputs`) instead of
  up to eight positional arguments, so each caller names what it asks for,
  as in `{.chosen_paths = &sources, .plugin = true}`. The public
  `load_configuration()` overloads in `convolver/io.hpp` are unchanged.
  `.cfg` behaviour and messages are unchanged.

## Done

- [x] **API-4 — Named options for loading a configuration.** 21 December
  2026, PR #PRNUM: `detail::LoadOptions` replaces the positional pointers
  and flags of `detail::load_configuration()` and `filter_file_state()` at
  the 14 calls that passed them; the other calls the item
  counted use the public overloads, which take a selection and at most two
  outputs, and are left as they are
  ([sound files](../portable/sound_files.hpp)).
