<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-23

## For contributors

- Tests (ROBUST-23): `fuzz_ir_file` writes each input to a file in memory
  (`/dev/shm`) where the system has one, instead of the temporary folder on
  disk. The overnight campaign's one slow input (run 49683993494) was not
  slow to read: with ASan it opens and decodes in about 0.6 ms (20,000
  runs on a Linux cloud VM), and its report
  shows the time spent in `open()` as the harness rewrote its scratch file
  on the runner's disk. The input is kept as the regression case
  `tests/fuzz/regressions/ir_file/corrupt-riff-id.wav`
  ([the fuzz guide](../tests/fuzz/README.md)).

## Done

- [x] **ROBUST-23 — Find why one audio file took over 2 s to open.** 18
  December 2026, PR #705: the time was the fuzz harness's write to the
  runner's disk, not Convolver's reading or libsndfile
  ([overnight fuzzing](../docs/develop/testing.md#overnight-fuzzing)).
