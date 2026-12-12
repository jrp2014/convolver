<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-16

## Changed

- Plug-ins (PERF-16): in VST3 and the Audio Unit, the Convolver log's line
  for an accepted filter ends with how long preparing it took and on what,
  for example `Preparing it took 41.3 ms (checks 0.3 ms, gain figures
  15.0 ms, building the playback 26.0 ms).`, so a slow load can be traced
  to its stage; so does LV2's line for a saved filter the session keeps but
  cannot play. Repeated failures that differ only in that time are still
  logged once. See [the Convolver log](../docs/use/plugin-status.md#the-convolver-log).

## For contributors

- Load timing (PERF-16): `HostFilter::load_times()` times each stage of a
  load on the calling thread, never on the audio path. The load-timing
  tests print the plug-in's stages under each load with the rest of the
  hold (reading, decoding, logging), name them when a hold is over its
  limit, and report when the new filter is heard in full (preparation and
  the crossfade); the JSON records keep both. On a 4-core Linux machine the
  30 s filter's `setState` held the thread 126.5 ms, half of it the gain
  figures. See [load timing](../docs/develop/load-timing.md).

## Done

- [x] **PERF-16 — Loading stages timed inside the plug-in.** 12 December
  2026 ([load timing](../docs/develop/load-timing.md)).
