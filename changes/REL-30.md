<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-30

## Changed

- Installers (REL-30): installing for all users no longer leaves an older
  Convolver in your own account's plug-in folder, where hosts look first
  and would keep loading it. On macOS, the new choice **Move older copies in
  your account to the Trash** (selected) moves each of your own plug-ins that
  is no newer than the all-users one to your Trash, named with its version,
  and then removes your own tools with their uninstaller, leaving files you
  added and no empty folder or receipt behind. Before you choose a
  destination, the installer lists every copy it found and the rule each
  choice follows; its log then says what moved and what stayed. On Windows, an older copy in your account's VST3 folder moves,
  whole, to `%LOCALAPPDATA%\Convolver\Older copies` from a page that
  appears only when there is one; a newer copy, one of unknown version, and
  one that also serves the other kind of Windows host stay, with a warning
  at the end; and a bundle copied by hand into Common Files is replaced
  whole. See [installers](../docs/use/install.md#installers).

## For contributors

- Tests (REL-30): `installer_tests.py` runs the macOS tidy script on Linux
  with stand-ins for its macOS commands; the macOS candidate's installer
  check installs for one account and then for all users and checks the
  Trash, the tools folder and the receipts; the Windows installer check
  seeds a hand-copied bundle and older (its `moduleinfo.json` on one line,
  classes first), newer, foreign, mixed-architecture, unknown-version and
  malformed-version per-user copies, each with a class version that would
  change the decision if read as the module's, and a second older copy of
  the same version in commented JSON5, and checks that each moved copy is
  whole under a name of its own.

## Done

- [x] **REL-30 — Stop old versions lingering after an installation.**
  2 December 2026, from jrp's 0.22.68 smoke test, where an older per-user
  VST3 hid the new all-users one in REAPER
  ([installers](../docs/use/install.md#installers)).

## Decisions: Releases

- **2 December 2026.** An installation for all users moves the installing
  account's own Convolver plug-ins that are no newer than the all-users ones
  out of the hosts' way by default, with an opt-out, rather than only
  warning; a newer copy, and one whose version cannot be read, is never
  moved. On macOS they go to the Trash; on Windows to
  `%LOCALAPPDATA%\Convolver\Older copies`, because the Recycle Bin may
  delete instead of keeping them (jrp's review of pull request #497 asked
  for a destination that keeps the copy). jrp chose "Move them to the Trash",
  and asked that it also hold for release builds, that users can see what
  happens with mixed per-user and all-users installations, that no
  uninstall.sh or empty folder is left behind, and that a casual user can
  simply click through. See [installers](../docs/use/install.md#installers).
