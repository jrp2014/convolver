<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-37

## Fixed

- macOS installer (REL-37): the notice of existing installations marks a
  `Convolver.vst3` or `Convolver.component` with another identifier as
  "not Convolver" (one whose identifier cannot be read, "identity
  unknown") and says to move it before installing in its Library,
  instead of listing it as a Convolver version. With **Only for me**, it
  now gives the command that removes the all-users copies, as the
  installation guide said it did. The step that moves older copies also
  finds an account whose home folder's path has a space in it; before, it
  tidied nothing for such an account. See
  [older copies on macOS](../docs/use/install.md#older-copies-on-macos).

## For contributors

- Tests (REL-37): the identities check holds the notice's bundle
  identifiers to `plugins/identities.json`.

## Done

- [x] **REL-37 — Name another product's bundle in the macOS installer's
  notice.** 4 December 2026, from an external review of 0.22.41 to 0.22.75
  ([older copies on macOS](../docs/use/install.md#older-copies-on-macos)).
