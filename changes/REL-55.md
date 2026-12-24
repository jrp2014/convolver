<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-55

## Fixed

- Windows installers (REL-55): an upgrade no longer starts removing the
  previous version while a plug-in host still has one of its files open,
  which could leave no working Convolver. Before it changes anything, the
  installer checks that Windows will let it remove each of the previous
  version's files and the plug-in bundle; if a program holds one, it stops
  with a message naming the file, and the previous version stays installed
  and works. It also stops, with nothing changed, when a drive has no room
  for the new files. See
  [upgrading on Windows](../docs/use/install.md#upgrading-on-windows).

## For contributors

- Windows installers (REL-55): a small helper,
  `convolver-install-probe` (`plugins/vst3/install_probe.cpp`, tested by
  `vst3.install_probe`), opens every installed file, and each folder of the
  bundle, which is removed whole, the way removal needs and names the first
  one another program holds; the uninstaller, which
  REL-54 may rename while it runs, needs only to be movable. The installer
  carries it as `install-probe.exe` and runs it before the old uninstaller,
  then checks each drive's free space against `space.nsh`, which
  `installers.py` writes from the new files' sizes.
- Release tests (REL-55): `windows_installer.py` holds the uninstaller, the
  plug-in and a tool open in turn and checks that each upgrade stops and
  leaves every file as it was, a file of the user's own included; the clean machines
  install the candidate again over itself with its uninstaller or plug-in
  held open (it must stop and change nothing). See
  [candidates](../docs/develop/releasing.md#candidates).

## Done

- [x] **REL-55 — Keep the working version when a Windows upgrade fails.**
  24 December 2026, PR #792
  ([upgrading on Windows](../docs/use/install.md#upgrading-on-windows)).

## Decisions: Releases

- **24 December 2026.** For REL-55 jrp chose two checks before a Windows
  upgrade removes anything: that no program holds a file or bundle folder
  it has to remove, and that each drive has room for the new files. "It
  covers the most likely upgrade failures with relatively little additional
  complexity." He deferred a tested C++ helper that would put the previous
  version back on any failure ("Full rollback remains desirable, but the
  additional implementation and testing burden isn't justified at
  present"); it is REL-59, and the residual risk is documented. See
  [upgrading on Windows](../docs/use/install.md#upgrading-on-windows).
