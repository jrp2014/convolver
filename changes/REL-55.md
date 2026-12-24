<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-55

## Fixed

- Windows installers (REL-55): an upgrade no longer runs the previous
  version's uninstaller, which stopped at the first file a host held and
  could leave no working Convolver. The installer now writes and checks
  the new version first, then moves the previous version's files aside
  and the new ones into place, and puts everything back if Windows
  refuses to move a file: the upgrade stops with a message naming the
  file, and the previous version is still installed and works. Files of
  your own in the installation folder stay, and the next run puts back
  what an interrupted one moved. See
  [upgrading on Windows](../docs/use/install.md#upgrading-on-windows).

## For contributors

- Release tests (REL-55): `windows_installer.py` holds the uninstaller,
  the plug-in and a tool open in turn during an upgrade, and checks that
  each stop leaves the installation byte for byte as it was, and that the
  next run puts back an interrupted upgrade; the clean machines install
  the candidate again over itself with its uninstaller or plug-in held
  open (it must stop and change nothing) and with its uninstaller mapped
  as a running program (it may finish). See
  [candidates](../docs/develop/releasing.md#candidates).

## Done

- [x] **REL-55 — Keep the working version when a Windows upgrade fails.**
  24 December 2026, PR #792
  ([upgrading on Windows](../docs/use/install.md#upgrading-on-windows)).
