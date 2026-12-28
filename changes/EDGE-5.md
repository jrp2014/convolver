<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-5

## For contributors

- Workload measurements (EDGE-5): `convolver_callback_benchmark --scenario
  state` gives the size of the plug-in state that saves a filter, and
  `workloads.py` records it for each workload instead of working it out from
  the number of samples.
