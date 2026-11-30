<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-18

## Changed

- Command line (DIAG-18): when `--compare` explains a difference as another
  level or reversed polarity and the output also ends while the expected
  file's sound goes on, it now says both. A 6.02 dB quieter render that was
  also cut short had been told only to change its level, which would still
  have failed. A short render whose missing samples are all within the
  limit still names only the level. See
  [comparing two files](../docs/use/command-line.md#comparing-two-files).

## Done

- [x] **DIAG-18 — `--compare` names a short render beside a level or
  polarity difference.** 30 November 2026, PR #461
  ([comparing two files](../docs/use/command-line.md#comparing-two-files)).
