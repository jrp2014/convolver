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
