<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-10

## For contributors

- Plug-ins (PLUG-10, Codex reviews of 12 December 2026, before any release
  had the meters): only the audio thread writes the meters, inside a
  sequence lock, and `reset_meters()` asks it to start them afresh, so a
  Reset Peaks during playback can no longer leave readings that contradict
  themselves; `native.host` `meters_reset_while_playing` resets and reads
  against a playing thread (17,047 of 3.9 million readings contradicted
  themselves before the change, none after). The LV2 meter ports
  `output_peak` and `overs` are `lv2:connectionOptional`, as LV2 requires
  of ports added under existing URIs. The Audio Unit's window asks again
  for a Reset Peaks refused while a load holds the unit; on Windows the
  meter rows' screen-reader name no longer hides their text.
  `HostMeters::loudest()`, `total_overs()`, `overs_words()` and
  `loudest_words()` give the window and Copy Diagnostics one calculation.

## Decisions: Releases

- **12 December 2026.** jrp chose to make the next release 1.3.0 rather
  than another 1.2.x: the LV2 meter ports added in PLUG-10 are new ports
  under the existing URIs, which LV2 allows only with a higher
  `lv2:minorVersion`, and Convolver's LV2 version moves its minor version
  only with VERSION's minor version (LV2-5). The pull request carries
  `version:minor`. See
  [plug-in identities](../docs/develop/plugin-identities.md).
