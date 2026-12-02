<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-29

## For contributors

- Release checks (REL-29): `verify_artifact.py` refuses a candidate whose
  global C or C++ flags ask for a particular processor: any `-march` or
  `-mcpu`, AVX in any width, FMA and the other extensions beyond the
  x86-64 baseline, or MSVC's `/arch:AVX*`. It used to catch only
  `-march=native`, `-mcpu=native` and `/arch:AVX*`. The build now also
  records the compile options of every target the packaged binaries are
  built from (OBJECT libraries included), of their sources and of their
  directories' flags, as CMake resolves them for Release: options a linked
  library gives, even one linked only in Release, count, and options
  given only for Debug do not (`cmake/ConvolverCompileOptions.cmake`). The
  same check applies to them, except that `portable/kernels_avx2.cpp`,
  whose kernels are chosen at run time, may add AVX2 and FMA and nothing
  else
  ([candidates](../docs/develop/releasing.md#candidates)). A test configures
  a small CMake project with the recording and checks what it records,
  one case for each way an option reaches the compiler
  (`tests/release/compile_options_tests.py`).
- Release checks (REL-29): the Linux candidate's `convolver` runs on an
  emulated x86-64 processor without AVX, AVX2 or FMA (QEMU user mode, which
  stops a program at any such instruction), names the baseline kernels and
  renders the three first-use examples to their expected output
  (`tests/release/without_avx2.py`). A build with `-march=x86-64-v3` added
  stops there at once. It runs in a job of its own on Ubuntu 24.04: the
  QEMU of Ubuntu 22.04, where the candidate is built, ran an AVX2
  instruction without stopping, and Ubuntu 26.04's amd64v3 libraries need
  AVX2 themselves. Two probes refuse either kind of system, and the
  complete candidate waits for this job.

## Done

- [x] **REL-29 — Check that releases ask for no particular processor.**
  1 December 2026, from jrp's compiler-flag review
  ([candidates](../docs/develop/releasing.md#candidates)).

## Decisions: Releases

- **1 December 2026.** Keep the release compiler flags (`-O3`, no link-time
  optimisation) and the x86-64 baseline, with AVX2 and FMA only in the
  kernels chosen at run time: on jrp's M5 Max neither `-O2` nor link-time
  optimisation was consistently faster than `-O3`, and nothing measured
  justifies asking more of the processor. Two checks guard the choice: the
  release flag check (REL-29) and a Linux and Windows flag comparison to
  run after major compiler or engine changes (PERF-65). See
  [compiler flags on Apple silicon](../docs/develop/fft-measurements.md#compiler-flags-on-apple-silicon).
