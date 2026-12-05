<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-22

## Changed

- Messages (DIAG-22): an Audio Unit preset (`.aupreset`) given as a filter,
  to `convolver --inspect`, `convolver-preset` or a plug-in window, is now
  named as one, with the advice to choose the IR file, `.cfg` or
  configuration list it was made from, and that `convolver-preset` converts
  only a `.vstpreset`. It used to be read as a list whose first entry was its
  XML declaration. A `.vstpreset` named where a filter is read, such as by
  `convolver --inspect`, is named as one too. See
  [checking files with the command line](../docs/use/check-files-with-the-command-line.md).

## Done

- [x] **DIAG-22 — Recognise an `.aupreset` given as a filter.** 5 December
  2026, PR #538 ([checking files with the command line](../docs/use/check-files-with-the-command-line.md)).
