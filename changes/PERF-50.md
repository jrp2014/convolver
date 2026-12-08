<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-50

## Changed

- Plug-ins (PERF-50): a filter replaced while audio plays (a new choice or
  a reload) is freed within about 25 ms of its crossfade's end, in every
  format and with the window closed. Before, it stayed allocated
  until the host saved the project or another filter loaded: about 45 MiB
  for a 30-second stereo reverb. Closing the plug-in waits for it only
  when it is the last instance and a filter is being freed at that moment.

## For contributors

- PERF-50: `HostProcessor::Reclaimer` (`portable/host_processor.cpp`) is one
  thread for the loaded library that frees the filters the processors'
  audio threads retire. A publication that leaves a filter to retire wakes
  it, only if audio plays (a filter published while none does is retired
  at the first callback and freed by the next publication or `collect()`,
  as before); it looks every 25 ms until that processor has nothing more
  to retire (publications, less those replaced while pending, equal
  retirements) or its host stops it (`reset()`), and returns when it
  watches none. It takes retired filters under its lock and frees them
  outside it, so a publication, or the destruction of any processor but
  the last, never waits for the freeing (FFTW's planner lock included). The last living processor
  joins it, so no thread outlives the library; at exit or unload it ends
  for good even with processors alive (it lives in static storage and is
  never destroyed, so a processor destroyed later still finds it). No
  worker request is involved, so LV2's close cannot wait for one, which
  reverted #424. If the thread cannot start, `collect()` frees them as
  before. New: `HostProcessor::has_retired()`; `native.host`'s
  `retired_filters_freed` checks that a replaced filter is freed without
  `collect()`, also after a reset mid-crossfade, and that closing straight
  after a replacement, with audio stopped, does not wait; `native.host.exit`
  quits with a processor alive and a filter still to free. Cost:
  `lv2.lifecycle`, which loads the plug-in library about 24,000 times and
  starts the thread in about 6,000 of them, took 12.8–13.2 s in a Release
  build on the Linux cloud VM against 11.0–11.6 s without the thread (start
  and join about 40 and 65 µs each). The test's old "about as long as
  before" goal is not met, and needs jrp's acceptance.

## Done

- [x] **PERF-50 — Free a replaced filter's engine soon after its crossfade.**
  8 December 2026, #589: one shared thread frees retired filters within
  about 25 ms of each crossfade's end, in every format, without making a
  close wait ([architecture](../docs/develop/architecture.md#invariants-to-preserve)).
