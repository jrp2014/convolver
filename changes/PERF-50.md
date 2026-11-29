<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-50

## Changed

- Plug-ins (PERF-50): after a live filter replacement or watched-file reload,
  the replaced convolution engine is freed as soon as its 5.3 ms crossfade ends
  and a control call or LV2 worker runs, instead of staying allocated until the
  host saves project state or another filter is loaded. For a 30-second stereo
  reverb, this avoids leaving 45 MiB (68 MiB for true stereo) held after a swap.

## For contributors

- Added lock-free `HostProcessor::has_retired()` (`include/convolver/host.hpp`,
  `portable/host_processor.cpp`).
- VST3 (`plugins/vst3/processor.hpp`) and Audio Unit (`plugins/au/effect.hpp`,
  `plugins/au/effect_properties.cpp`) now call `host()->collect()` whenever the
  control lock is acquired (alongside `PlayingProcessor::reclaim()`).
- LV2 (`plugins/lv2/plugin.cpp`) now calls `host->collect()` in
  `Instance::retire()` and schedules a lightweight `RequestKind::collect` worker
  request from `run()` when `has_retired()` is true, freeing retired engines
  even when no editor or save runs.

## Done

- [x] **PERF-50 — Reclaim retired `HostProcessor` engines promptly after replacement.**
  29 November 2026, from the memory-usage audit; frees outgoing engines after
  the 5.3 ms crossfade instead of holding them until state save or the next
  load.
