<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# IO-2

## Added

- Documentation (IO-2): how to play a filter at a sample rate it was not
  made for: export it again from the design program, or for a reverb
  convert a copy with a resampler and multiply it by the old rate over the
  new one, which keeps its level, then keep the copies together in a
  configuration list. Convolver still never resamples. See
  [a filter for another sample rate](../docs/use/configuration.md#a-filter-for-another-sample-rate).
