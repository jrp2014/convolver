<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-39

## Changed

- Command line (PERF-39): `--compare` reads both files a block at a time to
  find the largest difference, so it no longer refuses a file over
  67,108,864 samples; a three-minute 8-channel file compares with itself in
  about 13 MiB (20 MiB in a sanitizer build), where it had been refused. A
  rate or channel mismatch between files on disk is found from the headers
  before any samples are read, showing the lengths the files declare. Only when the files
  differ does it read them whole to look for a cause, within the old limit;
  past it, it says at once that it cannot look for one. Verdicts and
  explanations are otherwise unchanged. When either file comes from a pipe,
  each is still read whole in turn, within the old limit. See
  [comparing two files](../docs/use/command-line.md#comparing-two-files).

## For contributors

- `native.compare_cli` (PERF-39) compares a three-minute 8-channel 16-bit
  file with itself and, outside Windows, checks the child's peak memory
  stays under 100 MiB; it also checks the header-only rate refusal (a
  file whose samples cannot be decoded), a difference past the limit, a
  short render and a tie beyond the first block, a file through a pipe,
  and two pipes one program writes in turn (which hung when both were
  opened before either was read).

## Done

- [x] **PERF-39 — Compare long files in blocks.** 1 December 2026, PR #463
  ([comparing two files](../docs/use/command-line.md#comparing-two-files)).
