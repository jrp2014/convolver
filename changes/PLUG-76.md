<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-76

## Changed

- Plug-ins (PLUG-76): tightened the macOS (VST3 and Audio Unit) and Windows
  (VST3) plug-in window layout. **Choose Filter** now sits directly below the
  filter facts, aligned with the filter name, with the single-line watch note
  (`Reloads when … changes.`, full filename in its tooltip and for screen
  readers) beside it. Refusal notes and diagnostic messages appear immediately
  below **Choose Filter** only when there is something to say, collapse again
  on recovery instead of keeping the tallest previous height, and still scroll
  past 200 points. Ordinary dry-path bypass no longer opens a message box
  (Status and Copy Diagnostics still say the input plays unfiltered), while
  crossover bypass and unknown-host bypass keep their visible explanation. See
  [Convolver's window](../docs/use/plugins.md#convolvers-window).

## For contributors

- Window model and editors (PLUG-76): replaced `message_slot()`,
  `layout::least_message`, `tallest_` and `filter_note_line()` with
  `message_height()` and separate watch (`watchNoteField` / `win::watch_note`)
  and refusal (`filterNoteField` / `win::filter_note`) controls; `host_report`
  omits `plays` for ordinary dry-path bypass while keeping it for silent
  (mismatched I/O) and unknown-host bypass. Updated `native.host_report`,
  `native.window_model`, `au.editor`, `vst3.editor` and the Windows editor
  tests for the watch + refusal + recovery and bypass cases.

## Done

- [x] **PLUG-76 — A tighter window layout.** 29 November 2026
  ([Convolver's window](../docs/use/plugins.md#convolvers-window)).

## Decisions: Plug-in behaviour

- **29 November 2026.** Reverse PLUG-52's reserved and sticky message slot in
  Convolver's window: put Choose Filter directly below the labelled filter
  facts aligned with the filter name, put the single-line watch note beside
  Choose Filter (full filename on hover and to assistive technology), show
  refusal notes and diagnostic messages immediately below Choose Filter only
  when `host_report` has something to say (collapsing on recovery and capping
  scrolling at 200 points), and omit the message box for ordinary dry-path
  bypass while keeping visible explanations for silent crossover bypass and
  unknown-host bypass. Keep full width for the filter name and status, the
  four labelled filter-fact columns, and the Audio section's host values. See
  [Convolver's window](../docs/use/plugins.md#convolvers-window).
