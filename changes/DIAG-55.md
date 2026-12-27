<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-55

## Fixed

- `convolver --fft-wisdom FILE` says what is wrong with a wisdom file it
  cannot use, and what to do (DIAG-55): an empty file, a file that is not
  FFTW wisdom or that another version or build of FFTW saved, one over
  1 MiB and one the system cannot read each name the file, the cause and a
  fix. They said only "invalid FFTW wisdom" or "FFTW wisdom file exceeds
  1 MiB". See [FFT tuning](../docs/use/command-line-fft-tuning.md).

## Done

- [x] **DIAG-55 — Give a wisdom file that cannot be used its cause and a
  fix.** 27 December 2026, from the audit of v1.4.116
  ([FFT tuning](../docs/use/command-line-fft-tuning.md)).
