<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-31

## For contributors

- Host testing (HOST-31, step 4): a change that alters what a plug-in
  host shows now says in its change fragment, under **Host look**, what a
  person should see once in a real host: one journey that starts with its
  TODO ID and ends with the question the tester answers.
  `scripts/fold_changes.py` checks each entry and gathers them on
  [what to look at in a host](../docs/project/host-look.md), and the
  release smoke test's new part L fetches that page from the commit under
  test and asks each entry after part N, in the window and extended runs.
  Every other question is asked as before. See
  [the form](README.md#the-form),
  [the look list](../docs/develop/releasing.md#the-look-list) and the
  [plan](../docs/project/plans/2026-12-28-unattended-smoke-test.md).
