<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-27

## Added

- Command line (EDGE-27): `convolver --inspect FILTER --response` now
  gives the decay times of each energy decay curve, for the whole band
  and each octave band: the early decay time (EDT), T20 and T30. A time
  is given only when the curve supports it: the curve covers the time's
  range without a jump, falls steadily across it (ISO 3382-2's
  non-linearity at most 10 per mille), and the response's end, whether
  noise, a cut-off or a fade-out, is far enough below. A time that is
  not given names the check it failed and says why, in the Decay line
  and under `edt`, `t20` and `t30` in the JSON, which also hold the line
  that was fitted. The curves are unchanged. See
  [decay times](../docs/use/command-line-checks.md#decay-times).

## For contributors

- Analysis (EDGE-27): the rule was chosen on 188 labelled synthetic
  responses (jrp's 66 and every review counterexample among them) and 472
  measured ones, frozen, and then run once on 644 held-out responses from
  four published datasets. On cut, faded and noisy copies of held-out
  responses no time it gave was more than 10% from the original's, where
  range gates alone gave 280. The method, data, tables and limits are in
  the
  [research record](../docs/archive/test-results/2026-12-20-edge-27-decay-times/README.md).
- Tests (EDGE-27): `native.decay_times` is the fixed acceptance suite, 151
  responses with each time required, forbidden or allowed only near the
  true time, checked against an independent long-double fit (worst
  fitted-time error 5.7e-9, relative). `native.inspection_cli` checks the
  JSON and the Decay line. The analysis takes 5 to 30% longer than before
  on PERF-3's workloads, with the same memory.

## Done

- [x] **EDGE-27 — Decide when a decay curve supports a decay time.** 21
  December 2026, PR #752 ([decay times](../docs/use/command-line-checks.md#decay-times)).
