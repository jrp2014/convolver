<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-2

## Added

- Command line (EDGE-2): `convolver --inspect FILTER --response` reports
  what a filter does from each input to each output it reaches: the
  impulse (first arrival, polarity, peak, how soon it falls 60 dB), the
  frequency response in 1/48-octave cells, phase and group delay, the
  decay curves and ISO 3382-1 decay times (EDT, T20, T30) for the whole
  band and octave bands from 125 Hz to 8 kHz, and the routing, with each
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
  error 1.9e-6 dB; a pure delay's group delay within 1.4e-17 s; T30 of a
  2.0 s exponential decay within 0.3%), and `native.inspection_cli`
  checks the JSON against an independent calculation. Its cost on PERF-3's
  workloads is in the
  [measurement record](../docs/archive/test-results/2026-12-20-edge-2-response-cost/README.md).
