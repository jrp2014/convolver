<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-55

## Fixed

- Windows installers (REL-55): an upgrade no longer runs the previous
  version's uninstaller. It writes and checks the new files first, then
  moves the previous version's files aside and the new ones into place,
  and moves the previous version back if any step fails, so a file that a
  host or Windows holds stops the upgrade with the previous version still
  installed and working. See
  [upgrading on Windows](../docs/use/install.md#upgrading-on-windows).
