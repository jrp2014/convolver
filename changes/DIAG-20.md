<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-20

## Changed

- Command line (DIAG-20): `--compare` no longer prints "Warning:" before a
  nonzero difference that is within the limit, right before saying the
  files match. The line gives the difference and says "within the limit",
  then `Match:` follows. See
  [comparing two files](../docs/use/command-line.md#comparing-two-files).

## Done

- [x] **DIAG-20 — Say plainly that a matching difference is within the
  limit.** 30 November 2026, PR #461, from the status audit of 30 November 2026
  ([comparing two files](../docs/use/command-line.md#comparing-two-files)).

## Decisions: Diagnostics

- **30 November 2026.** john: `--compare` reports the largest difference,
  says that it is within the limit, then prints `Match`, rather than a
  warning before the match. That keeps the measured difference visible and
  the verdict clear.
