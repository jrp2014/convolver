<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-17

## For contributors

- Tests (HOST-17): `native.journeys` plays a boosting room-correction
  filter (12 dB at 60 Hz on the left, 9 dB at 3 kHz on the right, 16,384
  taps, read from a WAV as a window reads it) with its worst full-scale
  input, the signs of its taps time-reversed. At the Manual gain the window
  recommends (−13.7 dB), with Mix at half and in Clip-safe the output stays
  within full scale up to float rounding (1e-5), and 0.1 dB above the
  recommendation it clips, so the advice is safe and no lower than it needs
  to be; a full-scale 60 Hz sine peaks at −1.7 dB at that gain. No defect
  was found. See
  [native production tests](../docs/develop/testing.md#native-production-tests).
- CI (HOST-17): a VST3 workflow run started by hand with `small_blocks`
  also times a full-history 30 s filter at 64 and 128 frames on macOS
  (`--small-blocks --warm`), as evidence rather than a gate; its records
  join the job's load-timing artifact. See
  [load timing](../docs/develop/load-timing.md).
