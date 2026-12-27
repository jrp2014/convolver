<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-54

## Fixed

- Diagnostics (DIAG-54): a kept configuration list that does not suit the
  host's sample rate or channels now reports every kept entry's sample rates,
  channel layouts and longest filter in the **Filter** facts, matching an
  unchosen list instead of describing only the first entry. See
  [troubleshooting](../docs/use/troubleshooting.md).

## Done

- [x] **DIAG-54 — Describe all entries of a mismatched configuration list.**
  26 December 2026 ([troubleshooting](../docs/use/troubleshooting.md)).
