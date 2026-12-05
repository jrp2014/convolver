<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-24

## Fixed

- Plug-ins (DIAG-24): when the filter's estimate cannot be found, the log
  and the window no longer say "choose Estimated again to retry". Choosing
  Estimated while it is already chosen changes nothing in any format, so
  the advice did nothing. They now say "to try again, choose another Gain
  mode and then Auto (Estimated), or load the filter again." See
  [settings](../docs/use/plugins.md#settings).

## Done

- [x] **DIAG-24 — A retry for a missing estimate that works.** 4 December
  2026, PR #517 ([settings](../docs/use/plugins.md#settings)).
