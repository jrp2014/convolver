<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-56

## For contributors

- Release CI (REL-56): a `windows-side-by-side` job installs both Windows
  packages on one runner, in both orders: the previous published release of
  each, an upgrade of each to the candidate, each installed plug-in opened in
  the VSTHost of its own architecture, then each uninstalled and installed
  again while the other stays, which must be unchanged after every step
  (`tests/release/windows_side_by_side.py`). On 23 December 2026, from
  1.4.53 to 1.4.71, neither installer touched the other's files or
  registry values. See [candidates](../docs/develop/releasing.md#candidates).
