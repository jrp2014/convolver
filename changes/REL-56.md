<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-56

## Changed

- Windows installers (REL-56): a `Convolver.vst3` in your account's VST3
  folder (`%LOCALAPPDATA%\Programs\Common\VST3`) with no plug-in for the
  installer's kind of host, such as the other package's copied there by
  hand, stays where it is, and the installer now says at the end that those
  hosts may not find the version it installed, since they look in that
  folder first. See
  [upgrading on Windows](../docs/use/install.md#upgrading-on-windows).

## For contributors

- Release CI (REL-56): a `windows-side-by-side` job installs both Windows
  packages on one runner, in both orders: the previous published release of
  each, an upgrade of each to the candidate, each installed plug-in opened in
  the VSTHost of its own architecture, then each uninstalled and installed
  again while the other stays, which must be unchanged after every step
  (`tests/release/windows_side_by_side.py`). On 23 December 2026, from
  1.4.53 to 1.4.71, neither installer touched the other's files or
  registry values. The job also opens the installed 32-bit plug-in in the
  64-bit VSTHost's bridge and keeps what it shows, unchecked, as evidence.
  See [candidates](../docs/develop/releasing.md#candidates).
- Release CI (REL-56): `windows_installer.py` also seeds a per-user copy
  holding only the other architecture's binary and checks that it stays.

## Done

- [x] **REL-56 — Both Windows packages on one computer.** 23 December
  2026, PR #789 ([candidates](../docs/develop/releasing.md#candidates)).
