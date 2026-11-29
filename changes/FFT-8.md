<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# FFT-8

## For contributors

- FFT (FFT-8): Accelerate, Ooura and PFFFT now share the checks for
  planning options and wisdom. They accept the same options as before.

## Done

- [x] **FFT-8 — Share the planning checks for Accelerate, Ooura and PFFFT.**
  29 November 2026. The three backends use one implementation for their
  estimate-only planning options and wisdom diagnostics.
