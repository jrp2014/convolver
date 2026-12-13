<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-1

## For contributors

- Tests (TEST-1). Check the problem, playback, cause and remedy in the
  corresponding fields of the plug-in report. Check the CLI verdict,
  exit status and output stream together. Exercise the comparison limit
  and combined gain, polarity and tail errors. Reject non-finite samples
  on either side of audio comparisons and detect unwritten plug-in output.
  The latency, FFT and fault tests share their repeated setup.

## Done

- [x] **TEST-1 — Test behaviour instead of incidental wording.**
  13 December 2026, PR #650 ([testing](../docs/develop/testing.md)).
