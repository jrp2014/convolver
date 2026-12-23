<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-54

## Fixed

- Windows installer (REL-54): an upgrade no longer stops half-way with
  "Cannot remove the previous uninstaller. Close hosts and retry." after
  removing the previous version, which left no Convolver installed. In
  1.4.68's walkthrough on Windows 11 on Arm, the 1.4.53 uninstaller had
  run and exited, but Windows still held its file. The installer now tries
  for 10 seconds; if the file is still held it installs anyway, replacing
  that uninstaller in the same folder, or in another folder leaving Windows
  to delete it at the next restart. Every published Windows installer had
  the abort. See [upgrading on Windows](../docs/use/install.md#upgrading-on-windows).

## For contributors

- Release tests (REL-54): the Windows clean machines install each
  candidate's setup a second time over itself, which runs the installed
  uninstaller and deletes it as an upgrade does, and check that the same
  files are in place before uninstalling. Clean machines only ever
  installed fresh, so nothing tested that path
  ([clean machines](../docs/develop/releasing.md#publishing-a-preview)).

## Done

- [x] **REL-54 — Finish a Windows upgrade when the old uninstaller is held.**
  23 December 2026 ([upgrading on Windows](../docs/use/install.md#upgrading-on-windows)).
