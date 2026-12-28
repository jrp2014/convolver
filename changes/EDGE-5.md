<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-5

## Added

- A null test anyone can run (EDGE-5): every package now holds, in
  `examples/null-test/`, a recording, a three-second true-stereo reverb and
  the exact output the one should give through the other. The new guide
  [test that the output is correct](../docs/use/null-test.md) renders the
  recording and compares it with `convolver --compare`: the difference is
  about −130 dB. It then shows the comparison find a render 0.01 dB too
  quiet, and has the steps for the plug-ins in a host. The exact output does
  not come from Convolver: a short Python script beside it does the sums in
  whole numbers, and anyone can run it again.
- What one plug-in can handle (EDGE-5): a new guide,
  [what one plug-in can handle](../docs/use/supported-workloads.md), gives
  twelve common filters at 48 and 96 kHz, from stereo room correction to a
  60-second true-stereo reverb, with the processor time each takes, its
  slowest buffers, its memory and what it adds to a saved project, on four
  named machines. Only a full 8 × 8 matrix at 96 kHz is over the project's
  limit for a supported filter, on three of them. The guide keeps the slowest
  1 in 100 buffers apart from the single longest one, and says that the
  figures are budgets, not a promise of uninterrupted playback. The
  figures replace those of November in [limits](../docs/use/limits.md) and
  [features](../docs/use/features.md): on the same Apple M5 Max a
  30-second stereo reverb now takes 0.54% of a core, against 0.89% then.

## For contributors

- `native.null_test` checks the null test's reference script and its files
  (EDGE-5). A documented command marked as run by the release checks may now
  set `--block-size` or `--gain-db`, and a comparison may be marked as one
  that must find a difference.
- Workload measurements (EDGE-5): `convolver_callback_benchmark --scenario
  state` gives the size of the plug-in state that saves a filter, and
  `workloads.py` records it for each workload instead of working it out from
  the number of samples. The figures of 28 December 2026 are in
  [their record](../docs/archive/reviews/2026-12-28-edge-5-workloads.md).
