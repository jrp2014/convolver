<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-44

## For contributors

- `TODO.md` records the verified parts of an external resource-usage audit
  of 29 November 2026: PERF-52 (saving and restoring a long filter's state
  with one copy of it), PERF-53 (estimates for many different filters at
  once, measured first) and PERF-54 (smoother callbacks at small buffers,
  a design sketch for jrp first). PERF-7 gains the host's silence flags, a
  fixed-size scratch and output silence noted while mixing; PERF-33 a timer
  tolerance; PERF-34 the finding that spread blocks do not call
  `accumulate()`; EDGE-12 a smaller sample encoding for saved state.

## Done

- [x] **DOC-44 — Record the resource-usage audit as TODO items.** 29
  November 2026, from an external audit of memory, callback peaks, saving,
  estimates and the window's timer, each claim checked against `main`.
