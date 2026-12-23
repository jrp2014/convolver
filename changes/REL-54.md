<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-54

## Fixed

- Windows installer (REL-54): an upgrade no longer stops half-way with
  "Cannot remove the previous uninstaller. Close hosts and retry." after
  removing the previous version, which left no Convolver installed. In
  1.4.68's walkthrough on Windows 11 on Arm, the 1.4.53 uninstaller had
  run and exited, but Windows still held its file. The installer now tries
  to delete it for 10 seconds, then moves it aside as
  `Uninstall-previous.exe`, which Windows deletes at the next restart (and
  an uninstall removes), and writes the new uninstaller before any other
  file. Should even that fail, it stops before installing anything and
  says to restart Windows and run it again. Every published Windows
  installer had the abort. See
  [upgrading on Windows](../docs/use/install.md#upgrading-on-windows).

## For contributors

- Release tests (REL-54): the Windows clean machines install each
  candidate's setup a second time over itself, as an upgrade does, while
  the installed uninstaller is held (mapped as a program image, which
  refuses a delete but allows a rename), and check that it was moved aside, that the same files
  are in place, and that the uninstall removes the moved copy too. A pull
  request's publishing dry run, which runs its scripts on the last tag's
  candidate, passes over a candidate from 1.4.68 or older
  (`--older-candidate`); release runs always run the check. Clean
  machines only ever installed fresh, so nothing tested that path
  ([clean machines](../docs/develop/releasing.md#publishing-a-preview)).

## Done

- [x] **REL-54 — Finish a Windows upgrade when the old uninstaller is held.**
  23 December 2026 ([upgrading on Windows](../docs/use/install.md#upgrading-on-windows)).
