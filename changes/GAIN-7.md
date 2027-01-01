<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# GAIN-7

## Fixed

- Plug-ins and command line (GAIN-7). Clip-safe and `--gain-db no-clip` no
  longer go over full scale with a filter whose paths almost cancel each
  other. They raised the little that was left and the rounding errors with
  it: one test filter clipped by 6 dB and another by 83 dB. They now leave
  [room for rounding](../docs/use/command-line.md#paths-that-cancel-each-other)
  once paths cancel by more than 36 dB, and so do Auto and `--gain-db auto`.
  Other filters play exactly as before.
- Command line (GAIN-7). The clipping report blames the input only when it
  did go beyond full scale, and the gain report shows a small peak as, for
  example, `3.0553e-05` instead of `0.0000`.
