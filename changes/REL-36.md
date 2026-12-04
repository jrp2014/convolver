<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-36

## Fixed

- Windows installer (REL-36): an older copy in your account's VST3 folder
  is no longer moved when that folder, its `Convolver.vst3` or a folder
  above them is a junction or symbolic link. If the folder led to the
  all-users VST3 folder, the installer would have moved the copy it had
  just installed out of the hosts' way. Unless the linked copy is then the
  version just installed, the installer says at the end that hosts may keep
  using it. The macOS tidy step already made this check. See [Windows](../docs/use/install.md#windows).

## For contributors

- Tests (REL-36): the Windows installer check makes the account's VST3
  folder, and then its `Convolver.vst3`, a junction to the all-users copy
  of the same version, and checks that an upgrade leaves the installed copy
  in place.

## Done

- [x] **REL-36 — Leave a per-user copy reached through a link.** 4 December
  2026, from an external review of 0.22.41 to 0.22.75
  ([Windows](../docs/use/install.md#windows)).
