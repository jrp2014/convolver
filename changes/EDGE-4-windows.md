<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4, comparing up to eight filters in the window

## Added

- Plug-in window on macOS, Windows and Linux (EDGE-4): compare up to eight
  filters. **Add Filter to Compare…** adds one beside the filter that plays, and
  **Compare with…** (on Linux, the Choose Filter menu) chooses which of the
  others to hear next. **Match levels** makes them all equally loud. See
  [compare more than two](../docs/use/compare-two-filters.md#compare-more-than-two).
- Plug-in window on macOS and Windows (EDGE-4): **Before** and **Now** work while
  you compare several filters, under the letter of the file you saved. See
  [compare a file before and after an edit](../docs/use/compare-two-filters.md#compare-a-file-before-and-after-an-edit).

## Changed

- Plug-in window (EDGE-4): with two filters held, a file to compare with is added
  as a third. Before, it took the place of the one that did not play.

## For contributors

- EDGE-4: `ComparisonEdit::Kind::compare` puts another held filter beside the one
  that plays, and `HostFilter::plays_second()` keeps each filter on its side. In
  a bank two versions of a file have one letter for the window and the host
  (`shown_number()`). The report's encoding is 17. See
  [comparing from the window](../docs/develop/plugin-contract.md#comparing-from-the-window).
- Tests (EDGE-4): cases of three to eight filters in `native.comparison_edit`,
  `native.comparison_view` and `native.file_versions`,
  `comparison_among_eight` in both windows' tests, `compared-among` in the Linux
  window's, and every edit in `fuzz_host_transitions`.
- Tests (EDGE-4): `native.comparison_model` does what a user, the host and
  Auto-Reload may do to the filters compared, in random orders that are the same
  every time ([tests](../docs/develop/testing.md#native-production-tests)).
- Tests (VST3-13): the Linux window's tests wait until the window manager shows a
  window. On a machine that had just started, `window.face.qt6.100` and `.150`
  could fail with "timed out waiting for "Active" to be drawn", because Openbox
  was still reading its fonts and left the test's window hidden.
- Tests (EDGE-21): each test of `native.stream` has 45 s before it counts as
  stuck. All of them had 45 s together, which a busy Mac sometimes needs: two
  runs on GitHub failed with nothing stuck.

## Host look

- EDGE-4: In REAPER, with the echo playing, choose Compare With Another Filter
  in Convolver's Choose Filter menu and pick a filter, then Add Filter to
  Compare and pick a third. Below the filter that does not play, press Compare
  with and choose the one picked first, then press Play. Did the echo play on in
  its place until you pressed Play, and did the sound then change without a gap?
