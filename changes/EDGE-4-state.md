<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4, a pair of filters in projects and presets

## Added

- Presets (EDGE-4): `convolver-preset --bank` makes one preset of two filters
  to compare, such as `--slot A=reference.cfg --slot B=corrected.cfg`. The
  plug-ins open it, play the first and keep the second ready beside it,
  matched in loudness, and save both with the project. Choosing between them
  in the plug-in comes with the window's comparison. Convolver 1.4.99 and
  earlier refuse such a preset or project as newer. See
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
