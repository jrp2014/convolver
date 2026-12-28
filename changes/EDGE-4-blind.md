<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4, blind comparison

## Added

- Plug-in window on macOS and Windows (EDGE-4): **Start Blind Test**, while you
  compare two filters, calls them 1 and 2 at random and hides which is which.
  Say which you prefer, or **No Preference**, in as many rounds as you like;
  **Reveal** then names them and counts your answers. See
  [choose without knowing which is which](../docs/use/compare-two-filters.md#3-choose-without-knowing-which-is-which).

## For contributors

- EDGE-4: a blind comparison is kept with the filters held and in no saved state,
  and `host_report()` itself hides what would tell the two apart. The encoding of
  a comparison's edits is 3, the report's is 14 and the levels' is 4. See
  [comparing from the window](../docs/develop/plugin-contract.md#comparing-from-the-window).
- Tests (EDGE-4): `native.blind_comparison`, and `blind_comparison` in both
  windows' tests.
