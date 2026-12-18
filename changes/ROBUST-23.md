<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-23

## For contributors

- Tests (ROBUST-23): `fuzz_ir_file` writes each input to a file in memory
  (`/dev/shm`) where the system has one, instead of the temporary folder on
  disk. The overnight campaign's one slow input (run 49683993494) was not
  slow to read: with ASan, writing, opening and decoding it takes about
  0.6 ms (20,000 runs on a Linux cloud VM). Its report shows the harness
  still opening its scratch file to write the input after 3 seconds, before
  libsndfile read a byte, most likely a stall of the runner's disk. Memory
  makes another such stall less likely, though it cannot be shown to
  prevent one. The input is kept as the regression case
  `tests/fuzz/regressions/ir_file/corrupt-riff-id.wav`
  ([the fuzz guide](../tests/fuzz/README.md)).

## Done

- [x] **ROBUST-23 — Find why one audio file took over 2 s to open.** 18
  December 2026, PR #705: the time was spent in the fuzz harness's `open()`
  of its scratch file, before libsndfile read anything, most likely a disk
  stall; the input itself reads in under a millisecond
  ([overnight fuzzing](../docs/develop/testing.md#overnight-fuzzing)).
