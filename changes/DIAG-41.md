<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-41

## Fixed

- Plug-in window (DIAG-41): after a refused filter, the box no longer
  describes host settings that have gone. A four-channel filter refused on
  a stereo track that then became mono showed the stereo track's reason
  ("the host gives the plug-in 2 inputs and 2 outputs") and cause above a
  fix for the mono track, and a filter refused at 44100 Hz still named
  44100 Hz after the host moved to 96000 Hz. Once the rate or the channels
  the refusal named have changed, the reason says what the host had then
  (`The filter has 4 inputs and 4 outputs, and the host gave the plug-in 2
  inputs and 2 outputs at the time; the host's settings have changed
  since.`), the cause is left to Technical details, and the fix answers the
  settings the host has now. Found by an outside review of 13 December
  2026. See the [plug-in window](../docs/use/plugin-window.md).

## For contributors

- Plug-ins (DIAG-41): `HostFailure::host` records the host's settings a
  refusal was checked against: `HostFilter::load()` passes its `host`
  through `refuse()`, `record()` and `record_unexplained()`, and
  `HostFilter::reject()` takes them from the adapters, which pass
  `FilterFileFailure::host`, the settings `read_filter_file()` refused the
  file for (VST3, LV2 and the Audio Unit). Refusals that hold whatever the
  host (the plug-in's channel limit, damaged state, size, preparation)
  record none, so they read as before. `host_report()` compares only
  the settings the refusal named (the rate, the channels, or both for a
  list). Test: `cases` in `native.host_report` (a channel
  refusal after the track became mono, a rate refusal after a rate change,
  a rate refusal after only a channel change, a refused list, and an
  adapter's refusal, and a refusal for the plug-in's channel limit, which
  keeps its reason) and `native.filter_file` (`FilterFileFailure::host`
  set only for the host's settings); the first two failed on `main`, the
  last two on the first version of this change.

## Done

- [x] **DIAG-41 — Leave out a refusal's reason once the host's settings
  have changed.** Found by an outside review of 13 December 2026, deferred
  from DIAG-39. 13 December 2026, PR #662
  ([plug-in window](../docs/use/plugin-window.md)).
