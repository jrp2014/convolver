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

## For contributors

- `native.null_test` checks the null test's reference script and its files
  (EDGE-5). A documented command marked as run by the release checks may now
  set `--block-size` or `--gain-db`, and a comparison may be marked as one
  that must find a difference.
- Workload measurements (EDGE-5): `convolver_callback_benchmark --scenario
  state` gives the size of the plug-in state that saves a filter, and
  `workloads.py` records it for each workload instead of working it out from
  the number of samples.
