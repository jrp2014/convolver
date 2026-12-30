<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-42

## For contributors

- Tests (TEST-42): `lv2.adapter` fails when a new LV2 port would make Jalv
  crash as a filter is chosen. Jalv mistakes a port's index for its place in
  a list, so it can store a control's value as the Filter path. Filter Slot
  moved that known fault from 1 in, 2 out to stereo, which stopped the
  overnight run of 30 December 2026. The ports added after it moved it off
  every plug-in, so the headless Jalv test no longer accepts a crash. No
  published release crashes Jalv in stereo at the controls' defaults, and the
  plug-ins are unchanged.
  See [Jalv, headless](../docs/develop/plugin-testing.md#jalv-headless).

## Done

- [x] **TEST-42 — Catch a port that would crash Jalv.** 30 December 2026
  ([Jalv, headless](../docs/develop/plugin-testing.md#jalv-headless)).
