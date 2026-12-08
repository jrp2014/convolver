<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-50

## Changed

- Plug-ins (PERF-50): a filter replaced while audio plays (a new choice or
  a reload) is freed about 25 ms after its crossfade ends, in every format
  and with the window closed. Before, it stayed allocated
  until the host saved the project or another filter loaded: about 45 MiB
  for a 30-second stereo reverb. Closing the plug-in never waits for it.

## For contributors

- PERF-50: `HostProcessor::Reclaimer` (`portable/host_processor.cpp`) is one
  thread for the loaded library that frees the filters the processors'
  audio threads retire. A publication that leaves a filter to retire wakes
  it, only if audio plays (a filter published while none does is retired
  at the first callback and freed by the next publication or `collect()`,
  as before); it looks every 25 ms until that processor has nothing more
  to retire (publications, less those replaced while pending, equal
  retirements) and then returns. The last living processor joins it, so no thread
  outlives the library, and a processor destroyed meanwhile waits at most
  for one pass of freeing. No worker request is involved, so LV2's close
  cannot wait for one, which reverted #424. If the thread cannot start,
  `collect()` frees them as before. New: `HostProcessor::has_retired()`;
  `native.host`'s `retired_filters_freed` checks that a replaced filter is
  freed without `collect()` and that closing straight after a replacement,
  with audio stopped, does not wait. Cost: `lv2.lifecycle`, which loads
  the plug-in library about 24,000 times and starts the thread in about
  6,000 of them, took 12.8–13.2 s in a Release build on the Linux cloud VM
  against 11.0–11.6 s without the thread (start and join about 40 and 65
  µs each).

## Done

- [x] **PERF-50 — Free a replaced filter's engine soon after its crossfade.**
  8 December 2026: one shared thread frees retired filters about 25 ms
  after each crossfade, in every format, without making a close wait.
