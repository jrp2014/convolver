<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Convolver 1.6.6 review, 28 December 2026

This review of `46d7068` found three reproducible faults in the tools.
The review covered the active source, with closer inspection of file
handling, the stream player and its controller. The separate work in
[PR #948](https://github.com/jrp2014/convolver/pull/948) was checked for
overlap. This record covers [PR #949](https://github.com/jrp2014/convolver/pull/949).

## Findings in order of impact

1. **An old filter choice could change the sound.** In two copies of the
   stream page, select the second file in one without applying it. Change
   the gain to −6 dB in the other. On refresh the first page updated the
   gain and revision but kept the choice. Apply then loaded that file.
   With the one-tap fixtures the last sample changed from +0.125297 to
   −0.062648. Clearing the choice when adopting another client's settings
   kept it at +0.125297. The test also checks the control itself.
2. **A bad comparison could wait indefinitely.** With no writer on the
   first FIFO, `--compare FIFO -` timed out after ten seconds. The command
   was opening and draining the FIFO before checking the second argument.
   It now checks both arguments and opens any ordinary file first.
   [Comparison tests](../../../tests/native/compare_cli_tests.py) cover both
   orders with a missing file, a lone dash and an unknown option. Two FIFOs
   still drain in order, so one writer can feed both.
3. **An invalid revision could authorise a change.** At revision 1,
   sending `1.00000000000000001` queued revision 2 because reading the
   number as a double rounded it to 1. The player now compares the received
   token with the integer it sent. The [stream tests](../../../tests/native/stream_tests.py)
   check both sides of 1 and verify that the gain stays put.

## Complexity and duplication

A jscpd 4.3.1 scan of `portable`, `include`, `plugins`, `scripts` and
`tests/native` at the base revision found 18 matching blocks in the 186
files it recognised (65-token threshold, 5 MB per file, C, C++, Objective-C
and Python, excluding third-party code). Eleven were in tests. The rest
were in command handling, FFT backends and Windows controls. The scan
finds exact copies only. A separate Vulture 2.16 scan of `scripts` and
`tests` found no unused Python definitions at 80% confidence or higher.

- The comparison and combination commands repeated the same error handling
  as rendering. One boundary now translates exceptions to exit codes.
  Three private headers, two one-use mode checks and three help scans gave
  way to [one set of declarations and one help check](../../../portable/cli_modes.hpp).
  The renderer no longer heap-allocates a wrapper around its reader.
- The comparison used callbacks to read already buffered sound back into
  a second pair of buffers. A single comparison of sample spans serves
  both buffered audio and file blocks. The first largest difference still
  wins a tie and absent samples count as silence. A comparison with the
  base binary gave identical exit codes, output and diagnostics in 378
  cases. These covered one, two and six channels, files and pipes, and
  lengths on either side of the 65,536-frame block boundary.
- Status copied all output settings on every poll, even when nothing
  changed. The stream controller now keeps the previous and queued states
  until the next accepted change. The pump reads them while the update is
  pending. Only the control thread writes them.
- Repeated FFT constructors need the backend's complete private type.
  Moving those few lines into a shared include would obscure which
  implementation a build uses. Similar test setups exercise distinct
  boundaries, including replacement, saved state and response analysis.
  No test was retired on similarity alone.

## Coverage and limits

| Area | Evidence and limits |
| --- | --- |
| Engine and host | Linux x86-64, Clang 19, Debug with ASan and UBSan, FFTW. The native engine exercises the baseline and AVX2+FMA kernels against the double oracle. Replacement, output delay, metering and fault tests exercise the shared processor. No processing algorithm or default changed. |
| Loading, inspection and compatibility | Checked render and inspection dispatch, descriptor paths, the comparison read limit and output protection. The suite exercises parser and loader cases, the compatibility corpus, released presets, fuzz replay and the historical regression harnesses. The preserved originals were left alone. |
| Plug-ins | Traced processor publication in the three adapters and the output edits from the windows. Host and saved-state tests cover their shared code. This review did not run a plug-in in a host or verify native windows, device timing or listening quality. |
| Build and delivery | Matched the target table and diagram to CMake. The old map omitted the analysis library and stream player and said no window set speaker controls. Checked package consumers separately from the in-tree tools. No release, installer, signing or CI policy changed. |

The [pull request](https://github.com/jrp2014/convolver/pull/949) records
the commands, results and independent review. The [implementation map](../../develop/architecture.md)
and [stream protocol](../../develop/build.md#live-pcm-and-local-control)
describe the current code.
