<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Where the macOS tests spend their time, 28 December 2026

CI-82 asked for shorter macOS CTest runs with the same cases, backends and
sanitizers. Two causes stood out, and one could be removed: writing the
Convolver log took most of the time of the two costliest tests.
`native.kernel_divergence`, where the item was to start, now takes 2 to 3
seconds in each build and is no longer worth changing.

## The log in the lifecycle tests

`vst3.lifecycle` and `au.lifecycle` open tens of thousands of instances and
write three or four log lines for each, and every line opens, writes and closes the
file. They were the longest tests of both macOS candidates (the medians of
the last four passing runs on `main`): 203 and 218 seconds on the Intel Mac,
60 and 69 on Apple silicon. The [test itself](../../develop/plugin-testing.md#lifecycle-sequences-plug-7)
never reads the log. On one Apple silicon runner (`macos-26`), Release, three
operations a sequence, with the same sequences and the same worst errors:

| Test | Log written to its file | Log file off |
| --- | ---: | ---: |
| `vst3.lifecycle` | 6.8 s | 1.3 s |
| `au.lifecycle` | 6.5 s | 2.0 s |

CTest now runs both with the file off, except on Windows. The lines are still
composed and sent to macOS's own log, so an audio callback that logged would
still be caught allocating. Writing the file is tested by `vst3.adapter`,
`au.adapter`, `vst3.sync` and `au.log_evidence`. The file was little help
after a failure: it keeps the last one to two megabytes, a few thousand of the
lines, and a failure prints its sequence, which can be run again.

## Starting a sanitized program

The largest remaining cost is the command-line tests of the native job's two
sanitizer builds, FFTW and Accelerate, which start a program for each case:
`native.cli` starts 392. In one run on `main`, `native.cli` took 48 seconds
with FFTW and sanitizers and `compatibility.corpus` 43, against about 5 and 3
in the Release builds. On the same runner as above:

| Program | Median start |
| --- | ---: |
| An empty program | 3 ms |
| An empty program with AddressSanitizer | 89 ms |
| `convolver --version`, Release | 12 ms |
| `convolver --version`, Debug with sanitizers | 101 ms |

`native.cli` took 51 seconds, 40 of them in the system, against 5 in Release
(on Linux with sanitizers it takes 6). The cost is AddressSanitizer's own start
on macOS: no `ASAN_OPTIONS` setting tried (`symbolize`,
`detect_odr_violation`, `check_initialization_order`, `quarantine_size_mb`,
`handle_segv`, `poison_heap`), nor `MallocNanoZone=0`, changed it. Only fewer
starts would, which means fewer cases or fewer sanitizer builds, so these
tests stay as they are.
