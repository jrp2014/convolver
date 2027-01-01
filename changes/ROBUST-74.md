<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-74

## Fixed

- Plug-ins (ROBUST-74). Starting a [blind test](../docs/use/compare-two-filters.md#3-choose-without-knowing-which-is-which)
  while a filter was still catching up could give away the draw. One side
  could start sooner, or a speaker delay could briefly play the previous
  filter after the pause.
- Plug-ins (ROBUST-74). A filter loaded during a crossfade or just after
  silence could take longer to start in hosts that process larger blocks.
- Plug-ins (ROBUST-74). Small changes to Gain, Mix or Width could overshoot
  and reverse on the last frame of the ramp.

## For contributors

- Tests (ROBUST-74). Replay the same playback changes across fixed and
  varying callback sizes. The transition fuzzer now reaches 4096 frames
  per call and can play through a blind pause. Check FFT partition coverage,
  deadlines and buffer sizes separately from the rendered audio.

## Done

- [x] **ROBUST-74 — Replay playback changes across callback sizes and keep blind switches hidden.**
  1 January 2027, PR #987 ([plug-in contract](../docs/develop/plugin-contract.md)).
