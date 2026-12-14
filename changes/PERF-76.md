<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-76

## Changed

- Command line (PERF-76): a file render without `--block-size` is 1.5 to
  2.4 times faster. It uses a latency of 16384 frames, which it trims as
  before, so the output has the same length and alignment and differs from
  the plug-ins' Latency 0 only by float rounding, over 120 dB below the
  output's peak in the measured renders. `--block-size 0` still gives the
  plug-ins' output sample for sample. A render stays at 0, as before, for a
  filter of at most 64 taps (a gain, delay or routing alone, which is exact
  there), a filter set that fits in memory only at 0, measured planning or
  `--fft-wisdom`, and pipes. `--keep-latency` keeps only the latency
  `--block-size` asks for. See
  [file rendering](../docs/use/command-line.md#file-rendering).

## For contributors

- Tests (PERF-76): `examples.first_use` renders each fixture again with
  `--block-size 0`, and the plug-in harness compares every format with that
  render, so a fresh plug-in must still reproduce the CLI sample for sample
  ([plug-in comparisons](../docs/develop/plugin-testing.md#plug-in-comparisons)).

## Done

- [x] **PERF-76 — Faster command-line renders.** From jrp's codebase
  review of 13 December 2026. 13 December 2026
  ([measurements](../docs/develop/fft-measurements.md#command-line-renders)).

## Decisions: Configuration and sound

- **13 December 2026.** A command-line render without `--block-size` may
  differ from the plug-ins' output by float rounding, for speed: jrp chose
  "Yes, faster renders" over keeping default renders sample-identical to
  the plug-ins. `--block-size 0` keeps that identity. See
  [file rendering](../docs/use/command-line.md#file-rendering).
