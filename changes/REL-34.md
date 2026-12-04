<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-34

## Fixed

- Windows installer (REL-34): a `Convolver.vst3` already in the all-users
  VST3 folder is replaced only when its `moduleinfo.json` names Convolver
  and it holds no plug-in for the other kind of Windows host (32-bit or
  64-bit). Before, the installer deleted any bundle of that name there,
  including another product's or a hand-assembled one holding both
  architectures. Such a bundle now stays as it is, and the installer stops
  before changing anything and names it. What an upgrade interrupted by an
  open host leaves, with the previous installation still recorded, is
  still replaced. See
  [Windows](../docs/use/install.md#windows).

## For contributors

- Tests (REL-34): the Windows installer check gives its staged bundle a
  `moduleinfo.json`, as every published package's has, seeds the
  hand-copied bundle in Common Files as Convolver's, and checks that a
  foreign, mixed-architecture, version-less or unreadable bundle there
  stops the installer with the bundle and the installed version untouched,
  and that a retry after an interrupted upgrade, which left the bundle
  without its `moduleinfo.json`, goes ahead.

## Done

- [x] **REL-34 — Replace only Convolver's own bundle in Common Files.**
  4 December 2026, from an external review of 0.22.68 to 0.22.75
  ([Windows](../docs/use/install.md#windows)).
