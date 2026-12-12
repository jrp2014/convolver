<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-19

## For contributors

- Host testing (HOST-19): the release smoke test (`scripts/mac_smoke.sh`)
  installs every package for the account only (`installer -target
  CurrentUserHomeDirectory`, and **Install for me only** in part C), so the
  installers no longer need a password. Before parts B and H it looks in
  `/Library` as well as `~/Library`. Copies for all users are listed, then
  removed with the uninstaller installed with them: the one step that runs
  `sudo`, asking once with a prompt that says what the password is for.
  The account's own plug-ins in `~/Library` are parked; at the end each
  one newer than the session's, or of unknown version, goes back in its
  place, and an older one (such as a candidate an earlier run left) stays
  parked. Asked for by jrp after the
  1.2.19 smoke test, 12 December 2026. See
  [smoke test for a release](../docs/develop/host-testing.md#smoke-test-for-a-release).

## Done

- [x] **HOST-19 — Install for the account in the smoke test, and say what
  the password is for.** 12 December 2026
  ([smoke test for a release](../docs/develop/host-testing.md#smoke-test-for-a-release)).
