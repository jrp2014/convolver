<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-65

## Fixed

- The Windows installer (REL-65) stops before it changes anything when
  Windows will not list the folder that holds the installed version. It took
  the folder for an empty one, installed over it without running the old
  uninstaller, and left behind any file that only the old version had. No
  report of this is known.

## Done

- [x] **REL-65 — Stop an upgrade over a folder that cannot be listed.**
  26 December 2026, from an outside audit of v1.4.98
  ([installing](../docs/use/install.md)).
