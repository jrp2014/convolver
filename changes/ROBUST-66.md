<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-66

## Fixed

- Core and CLI (ROBUST-66): guard `convolver --combine` against unvalidated
  inputs and short `output_delays`, fix `convolver-preset` validation and LV2
  layout resolution when the playing slot of a comparison bank is empty, guard
  `HostFilter::compare()` at very low sample rates and `HostFilter::level_db()`
  on zero-input filters, fix alignment refusal and aligned-copy saving for
  delay-only edits and bare filenames, clamp negative POSIX file timestamps,
  fix `convolver-stream` POSIX pipe cleanup and Windows `WSAEVENT` leak on
  error, and guard `convolver-doctor` when `GetSystemWindowsDirectoryW` returns
  empty.
- Plug-ins and windows (ROBUST-66): refresh Audio Unit Status after stepping
  through a folder, prevent Qt 6 native event filter use-after-free and
  zero-width note geometry on Linux, clear dismissed question actions in the
  Linux window face and reset pointers on GTK 4 exit, guard zero-area GTK 4
  mark scaling, prevent COM and `CoTaskMemFree` leaks and dialog-proc exception
  escape in the Windows VST3 shell helpers, and guard post-`SetFocus` window
  destruction and DC cleanup in the Windows response plot.
- Tooling and scripts (ROBUST-66): avoid socket/shutdown deadlocks and
  oversized-line leaks in `scripts/stream_player.py`, harden CommonMark fence
  handling across all documentation and release scripts, use atomic writes and
  sidecar cleanup in `scripts/release/`, handle HTTP 409 cancel races in
  `scripts/nightly.py`, and compare glibc/libstdc++ symbol version tuples
  numerically with zero-padding.
- Documentation (ROBUST-66): align user guides, developer contracts, build
  recipes and release references with the current Linux VST3 window, host state
  v6/v7 (packed samples and filter banks), LV2 Mismatch restore, Audio Unit
  window badge wording and custom properties, recorded Audacity checks,
  `convolver-preset --bank`/`--slot`, `convolver-doctor` and the 17-case Jalv
  suite.

## For contributors

- Codebase cleanup (ROBUST-66): share little-endian 64-bit string codecs in
  `portable/bytes.hpp`, locale-independent ASCII case/trim helpers in
  `portable/utf8.hpp`, `join_words()` in `portable/advice.hpp`, `play_at()` in
  `portable/alignment.hpp`, and CommonMark fence and step-summary helpers in
  `scripts/helpers.py`; remove dead LV2 worker outcome state, unreachable Linux
  editor checks, and unused includes; fix `Summary` wire-size assertion in
  `plugins/window/messages.hpp`, CMake sanitizer helper deduplication,
  `ConvolverBuildVersion.cmake` path comparison, and workflow job timeouts.
- Tests (ROBUST-66): add native C++ regression tests for `combine`,
  `outputs_view` and `presets`, and Python regression tests for CommonMark
  fences, `fold_changes.py`, `package_docs.py`, `verify_artifact.py` and
  `nightly.py`.

## Done

- [x] **ROBUST-66 — Codebase audit: cut dead code and duplication, harden core, plug-ins, tooling and docs.** 28 December 2026, PR #948.
