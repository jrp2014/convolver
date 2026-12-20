<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-2

## Added

- Command line (EDGE-2): `convolver --inspect FILTER --response` reports
  what a filter does from each input to each output it reaches: the
  impulse (first arrival and peak, each with its sign, and how soon it
  falls 60 dB), the
  frequency response in 1/48-octave cells, phase and group delay, the
  energy decay curves for the whole band and octave bands from 125 Hz to
  8 kHz, each saying whether a noise floor was found, there is none, or it
  is indeterminate (no decay times yet: EDGE-27), and the routing, with each
  pair's paths and their files, gains and delays. The text report adds
  four plain lines a pair; `--json` adds a `response` object within report
  schema 1. Plain `--inspect` is unchanged and as fast as before. See
  [what a filter does](../docs/use/command-line-checks.md#what-a-filter-does).
- Packages (EDGE-2): every package now carries `licenses/Ooura.txt`, since
  the command line's response analysis compiles in a double-precision copy
  of Ooura's FFT on every platform.

## For contributors

- Analysis (EDGE-2): `portable/response.hpp` (`analyse_response()`,
  `response_summaries()`, `routing_summary()`) in the private
  `convolver_analysis` library, with its own double-precision Ooura
  transform, for the plug-in windows' display to use next.
  `native.response` checks it against a direct-DFT oracle (worst magnitude
  error 1.9e-6 dB; a pure delay's group delay within 1.4e-17 s; the decay
  curve within 3.3e-6 dB of a direct sum), and `native.inspection_cli`
  checks the JSON against an independent calculation. Its cost on PERF-3's
  workloads is in the
  [measurement record](../docs/archive/test-results/2026-12-20-edge-2-response-cost/README.md).

## Decisions: Licences and dependencies

- **20 December 2026.** Every Convolver package, macOS included, carries
  `licenses/Ooura.txt`: the command line's response analysis compiles a
  double-precision copy of Ooura's FFT on every platform, so the analysis
  is the same everywhere (jrp: "A shared double-precision FFT keeps
  analysis consistent across platforms, simplifies testing and leaves
  real-time audio processing unchanged. The additional licence notice is
  a negligible packaging cost"). See
  [what a filter does](../docs/use/command-line-checks.md#what-a-filter-does).

## Decisions: Diagnostics

- **20 December 2026.** `--inspect --response` shows each band's energy
  decay curve but no decay times (EDT, T20, T30) until EDGE-27 settles when
  a curve supports one, amending EDGE-2's acceptance of 12 December 2026.
  Five review rounds of #735 each found a curve that the latest acceptance
  rule misjudged, and jrp's own study found that 2d6476e's rule accepted an
  isolated energy step at 17 of 19 positions. jrp chose to
  split the times out and research them against measured responses,
  keeping the frequency response, FFT, command line and curves. See
  [what a filter does](../docs/use/command-line-checks.md#what-a-filter-does).
- **20 December 2026.** Where the evidence does not support a claim, the
  decay summary says so instead of making one (jrp, reviewing #735 at
  45e53d9): a band's noise floor is `found`, `none` or `indeterminate`, an
  indeterminate end has no range (null in JSON), where the decay meets an
  established floor is kept apart from where the curve was integrated to,
  and the first arrival's sign is given apart from the peak's. Better ways
  to tell a cut-off decay from a noise floor belong to EDGE-27, not to
  further rules here. See
  [what a filter does](../docs/use/command-line-checks.md#what-a-filter-does).
