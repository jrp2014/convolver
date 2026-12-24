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
  the VSTHost of its own architecture, then the first uninstalled and the
  other opened again. The session must name the installed file, version
  and architecture. Each installer must leave the other package unchanged
  (`tests/release/windows_side_by_side.py`). The second package's previous
  release is also removed by its own uninstaller once the first is the
  candidate, and what both share in the user's account (a per-user
  `Convolver.vst3` holding both binaries, the log and Older copies) must
  not change at any step. On 23 December 2026, from
  1.4.53 to 1.4.71, neither installer touched the other's files or
  registry values. Once, on 24 December 2026, the job also opened the
  installed 32-bit 1.4.71 in the 64-bit VSTHost 1.58 with both packages
  installed: VSTHost ran it through its own VSTHostBridge32.exe without
  any message, and it started in stereo with no exception (run
  51467460234); only the log's session line ("32-bit x86", host program
  vsthostBridge32) shows which copy ran. See [candidates](../docs/develop/releasing.md#candidates).
- Release CI (REL-56): `windows_installer.py` also seeds a per-user copy
  holding only the other architecture's binary and checks that it stays.

## Done

- [x] **REL-56 — Both Windows packages on one computer.** 23 December
  2026, PR #789 ([candidates](../docs/develop/releasing.md#candidates)).
