<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-2

## For contributors

- Tests (TEST-2): the sanitizer CTest run takes about 75 s rather than
  92 s on a 4-core Linux machine. `native.engine_stress` takes 18 s rather
  than 36 s: its direct reference skips the taps that meet no input and
  reads through pointers, giving the same sums in the same order.
  `native.engine` still plans FFTW's measured, patient and exhaustive modes
  under every partition layout, but exhaustive plans run unlimited only
  under the smallest layout (up to 32 points) and with a 0.02 s limit under
  the others, where the wisdom-only exhaustive case cannot run (a
  time-limited plan is no exhaustive wisdom); `native.fft` limits all its
  exhaustive plans. Unlimited exhaustive planning above 32 points, which
  took 11 s and 12 s of those programs, no longer runs in any test.
  `packaging.consumer.source-core` counts as one CPU, builds with one job
  and starts first, rather than waiting for two free CPUs at the end of
  the run.

## Done

- [x] **TEST-2 — A faster sanitizer test run.** From jrp's request of 13
  December 2026 for a codebase review that removes redundancy and
  verbosity and sets speed targets. 13 December 2026.
