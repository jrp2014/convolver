<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# FFT-6

## For contributors

- Measurements (FFT-6): jrp's paired run of PFFFT, Accelerate and Ooura on
  an Apple M5 Max at 0.22.17. PFFFT cost 10 to 28% less CPU than
  Accelerate on every real-time workload measured and prepared every filter
  faster, with the same oracle accuracy (3.1e-7 and 3.6e-7 of the peak);
  Accelerate was about 9% faster only in the noise estimate for 10 to 30 s
  reverbs. The record also gives each workload's p99 callback and memory on
  that Mac, Latency 0 against 256, idle after the tail and subnormal
  immunity there. Mac builds keep Accelerate. See
  [PFFFT, Accelerate and Ooura on Apple silicon](../docs/develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon).

## Done

- [x] **FFT-6 — Compare PFFFT with Accelerate on Apple silicon.** 29
  November 2026: one paired run on jrp's M5 Max; PFFFT 10 to 28% cheaper in
  real time, Accelerate kept as the Mac default
  ([measurements](../docs/develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)).

## Decisions: Licences and dependencies

- **29 November 2026.** The Mac plug-ins and tools keep Accelerate as their
  FFT, although PFFFT with NEON cost 10 to 28% less CPU in FFT-6's paired
  run (john: "Don't change Accelerate as the default FFT library for the
  Mac"). PFFFT stays a Mac build option (FFT-7). See
  [Accelerate by default on macOS](../docs/develop/fft-backends.md#accelerate-by-default-on-macos).
