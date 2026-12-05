<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-32

## Changed

- Packages (REL-32): the 18 example filters and their presets are in
  `examples/`, beside `examples/first-use/`, rather than in `presets/`, since
  each example is an IR file and a `.cfg` as well as a preset. An upgrade
  with the Mac installer removes from `presets/` the example files an
  earlier version installed there and that are still unchanged. An
  example's folder that holds a file of your own, or a changed example,
  stays whole, so a filter of yours there keeps the IR file beside it, and
  nothing is followed through a link. The Windows installer already
  removes the earlier version first. With no filter loaded,
  Convolver's window now says that the examples folder has filters to try.
  See [where the examples are](../docs/use/first-sound-in-a-host.md#where-the-examples-are).

## Done

- [x] **REL-32 — Name the package's example folder for what it holds.**
  5 December 2026, PR #525 ([where the examples are](../docs/use/first-sound-in-a-host.md#where-the-examples-are)).
