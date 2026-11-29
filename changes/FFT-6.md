<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# FFT-6

## Changed

- Documentation (FFT-6): the limits guide's processor-load table was measured again
  at 0.22.17 on GitHub's Linux and Windows runners (PFFFT) and Apple M1
  runner (Accelerate), with jrp's Apple M5 Max beside them: one table of each
  workload's share of a core, slowest buffers, preparation and memory.
  Room correction now costs about half what it did on 21 November on the
  Linux and Windows runners (which also drew other CPUs), and a full 8 × 8
  matrix at 96 kHz fits there. Memory figures now come from the Windows
  runner: on Linux the peak a run reports includes the starting script's
  own memory, which understated what a large filter adds.
  The README gains a table of measured load and states the design aims
  with current figures (accuracy about −130 dB, Latency's trade-off, idle
  after the tail, subnormals, the background gain estimate), and the
  plug-in guide's Latency figures agree with the limits guide. See
  [processor load](../docs/use/limits.md#filter-length-channels-and-processor-load).

## For contributors

- Measurements (FFT-6): jrp's paired run of PFFFT, Accelerate and Ooura on
  an Apple M5 Max at 0.22.17. PFFFT cost 10 to 28% less CPU than
  Accelerate on every real-time workload measured and prepared every filter
  faster, with the same oracle accuracy (3.1e-7 and 3.6e-7 of the peak);
  Accelerate was about 9% faster only in the noise estimate for 10 to 30 s
  reverbs. The record also gives each workload's p99 callback and memory on
  that Mac, Latency 0 against 256, idle after the tail and subnormal
  immunity there. Mac builds keep Accelerate. The Workload measurements
  ran again at 0.22.17, the first full run with PFFFT on the Linux and
  Windows runners
  ([again at 0.22.17](../docs/develop/fft-measurements.md#again-at-02217-with-pffft)).
  See
  [PFFFT, Accelerate and Ooura on Apple silicon](../docs/develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon).

## Done

- [x] **FFT-6 — Compare PFFFT with Accelerate on Apple silicon.** 29
  November 2026: one paired run on jrp's M5 Max; PFFFT 10 to 28% cheaper in
  real time, Accelerate kept as the Mac default; PR #418
  ([measurements](../docs/develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)).

## Decisions: Licences and dependencies

- **29 November 2026.** The Mac plug-ins and tools keep Accelerate as their
  FFT, although PFFFT with NEON cost 10 to 28% less CPU in FFT-6's paired
  run (john: "Don't change Accelerate as the default FFT library for the
  Mac"). This settles the paired comparison the PFFFT decision of 28
  November 2026 left open. PFFFT stays a Mac build option (FFT-7). See
  [Accelerate by default on macOS](../docs/develop/fft-backends.md#accelerate-by-default-on-macos).
