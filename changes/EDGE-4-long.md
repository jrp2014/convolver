<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4

## For contributors

- Comparison (EDGE-4): the private comparison processor can level-match
  30-second reverbs. It analyses all taps in groups of frequency bins
  within the previous FFT and weight storage bound. The preparation
  benchmark measures stereo and true-stereo pairs with and without
  matching. Host load qualification remains open. See
  [preparing matched reverbs](../docs/develop/fft-measurements.md#preparing-matched-reverbs).
