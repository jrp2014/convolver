<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4, Before and Now

## Added

- Plug-in window on macOS and Windows (EDGE-4): when **Auto-Reload While Window
  Is Open** reads a filter you saved again, the version before stays beside it.
  Switch between **Before** and **Now**, equally loud, and click **Keep Before**
  or **Keep Now** when you have decided. Each later save replaces Now. See
  [compare a file before and after an edit](../docs/use/compare-two-filters.md#compare-a-file-before-and-after-an-edit).

## For contributors

- EDGE-4: `HostRequest::followed` marks a file that Auto-Reload read, and
  `HostBankHead::before` a comparison of two versions, which no state holds: a
  project saves the version that plays, as loud as it is heard. The Audio Unit
  has `follow_property` for it, and the report's encoding is 12. See
  [comparing from the window](../docs/develop/plugin-contract.md#comparing-from-the-window).
- Tests (EDGE-4): `native.file_versions`, and `file_versions` in the VST3 and
  Audio Unit adapter tests and both windows' tests.
