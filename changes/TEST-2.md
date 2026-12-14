<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-2

## For contributors

- Tests (TEST-2): the sanitizer CTest run takes 75 s rather than 92 s on a
  4-core Linux machine, with the same cases. `native.engine_stress` takes
  18 s rather than 36 s: its direct reference skips the taps that meet no
  input and reads through pointers, giving the same sums in the same order. `native.engine` plans FFTW's
  measured, patient and exhaustive modes under the smallest partition
  layout only, and `native.fft` limits its exhaustive plans in time:
  unlimited exhaustive planning took 11 s and 12 s of them. Unlimited
  exhaustive plans now run only up to 32 points (`native.engine`'s smallest
  layout); larger ones run time-limited, and `native.fft_planning` measures
  and patiently plans every size the default layout uses. `packaging.consumer.source-core`
  counts as one CPU and starts first, rather than waiting for two free
  CPUs at the end of the run.

## Done

- [x] **TEST-2 — A faster sanitizer test run.** From jrp's request of 13
  December 2026 for a codebase review that removes redundancy and
  verbosity and sets speed targets. 13 December 2026.
