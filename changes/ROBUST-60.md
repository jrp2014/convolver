<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-60

## For contributors

- The Carla host checks require all seven documented cases (ROBUST-60).
  When Carla runs the VST3 crossover in stereo, the silence check now
  rejects missing outputs, short recordings and non-finite samples.

## Done

- [x] **ROBUST-60 — Catch false passes in the Carla host checks.**
  27 December 2026, from the codebase audit of v1.4.82
  ([Carla, headless](../docs/develop/plugin-testing.md#carla-headless)).
