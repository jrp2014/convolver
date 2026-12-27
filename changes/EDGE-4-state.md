<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4, compare two filters in the plug-in's window

## Added

- Plug-ins on macOS and Windows (EDGE-4): compare two filters by ear.
  **Compare With Another Filter…** in the Choose Filter menu puts a second
  filter beside the one that plays, and a click switches between them with no
  gap. **Match levels** turns the louder one down so that neither seems better
  only because it is louder, and **Match timing** lines up filters that arrive
  apart. **Compare With No Filter** does the same against the unfiltered
  sound. When you remove one, the other plays on exactly as loud, and **Put
  Back** undoes it. The project saves both. See
  [compare two filters by ear](../docs/use/compare-two-filters.md).
- Presets (EDGE-4): `convolver-preset --bank` makes one preset of two filters
  to compare, such as `--slot A=reference.cfg --slot B=corrected.cfg`, for
  every format. On Linux and in LV2 the plug-ins play it, but have no control
  to switch. Convolver 1.4.99 and earlier refuse such a preset or project as
  newer. See
  [two filters in one preset](../docs/use/presets.md#two-filters-in-one-preset).

## Changed

- Plug-ins (EDGE-12): a filter too large to save with the project before is
  accepted where its impulse responses hold 16-bit or 24-bit samples and fit
  in 64 MiB at that size. Such a project needs this version or later. See
  [when a filter does not fit](../docs/use/plugin-filters.md#when-a-filter-does-not-fit).

## For contributors

- `HostFilter` (EDGE-4): holds a second filter, restores and saves both, and
  gives `HostProcessor` the pair in one step
  ([restoring a pair](../docs/develop/plugin-contract.md#restoring-and-saving-a-pair)).
- The window's comparison (EDGE-4): shared in `comparison_view` and
  `comparison_edit`, drawn by each window
  ([comparing from the window](../docs/develop/plugin-contract.md#comparing-from-the-window)).
