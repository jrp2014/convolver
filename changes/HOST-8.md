<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-8

## For contributors

- The headless LV2 and VST3 tests skip MIDI patch loading when creating
  Ardour sessions and fail on any session creation abort (HOST-8).

## Done

- [x] **HOST-8 — Stop accepting Ardour's abort after session creation.**
  19 December 2026, PR #719 ([Ardour tests](../docs/develop/plugin-testing.md#ardour-headless)).
