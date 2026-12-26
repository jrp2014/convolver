<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-64

## Fixed

- The Windows installer (REL-64) took a file or folder that Windows would not
  let it examine for one that was not there, and went on to replace the
  installed version. It now stops before it changes anything, as it does for
  files in use. No report of this is known.

## Done

- [x] **REL-64 — Stop an upgrade that cannot examine an installed file.**
  26 December 2026, from the codebase audit of v1.4.82
  ([installing](../docs/use/install.md)).
