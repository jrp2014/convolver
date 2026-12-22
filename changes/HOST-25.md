<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-25

## For contributors

- Tests (HOST-25): the headless Ardour jobs test Ardour's newest release,
  9.11, instead of Ubuntu 26.04's 9.0. `tests/plugins/ardour_build.py`
  builds the release that ardour.org's release page announces, not the
  newest tag (Ardour tagged 9.12 on 20 December 2026 and withdrew it; on
  22 December the tag was still listed), from its tag in Ardour's
  repository, and the jobs cache it (`.github/actions/ardour`). The test
  drops what only older Ardour needed: Ardour 8's tools, the export retry
  for Ardour 8.4's heap corruption (none of 100 exports failed on 9.11) and
  the VST3 mono cases that set the plug-in's channels by hand, as Ardour
  9.11 gives a mono track 1 in, 1 out by itself. Every Ardour process skips
  Ardour's MIDI patch files: on 9.11, 24 to 27 of 30 session creations and
  4 to 12 of 20 reopenings failed with them. Cloud sessions no longer install
  Ubuntu's Ardour. See [Ardour, headless](../docs/develop/plugin-testing.md#ardour-headless).

## Done

- [x] **HOST-25 — Test the newest Ardour, without old releases' workarounds.**
  22 December 2026, PR #778 ([Ardour, headless](../docs/develop/plugin-testing.md#ardour-headless)).
