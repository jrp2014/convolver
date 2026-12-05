<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-30

## Changed

- Messages (DIAG-30): a file that cannot be opened or read reads "cannot
  open sound file" and "unsupported sound file" rather than "audio input",
  in the plug-ins and on the command line, and a channel a `.cfg` names
  past the end of its IR file reads "IR channel N out of range". A Latency
  change logs that "the filter engine restarted", the VST3 block-size
  refusal counts frames, and a refusal after the host's settings changed
  says "The host audio settings have changed." The Audio Unit's unreadable
  saved state asks to save "the project or preset".
- Plug-ins (DIAG-30): LV2's lines in the host's log name the instance
  (`Convolver LV2 #2:`), so two instances can be told apart; the VST3
  plug-in's Technical details give libsndfile's version, as the Audio
  Unit's give the reader's. On Windows the file dialog is titled Choose
  Filter, and its file name box is labelled "IR file, .cfg, list or
  .vstpreset:". See [status and the Convolver log](../docs/use/plugins.md#status-and-the-convolver-log).
- Plug-in window (DIAG-30): screen readers call the filter's facts "Filter
  sample rate" and so on, apart from the host's; the typed Gain and Mix
  values carry their unit ("Gain (dB)"); the status box is "Filter status
  details"; Bypass reads what bypass plays now. On macOS the Host and signal rows'
  labels, the note's label and the watch note are read once, and VoiceOver says
  "Diagnostics copied" when Copy Diagnostics is pressed.

## For contributors

- Plug-ins (DIAG-30): `lv2.adapter` checks that a log line names the
  instance; `au.editor` expects the unit in the value field's label and no
  label on the watch note. The Windows window's names and descriptions use
  `IAccPropServices` (`describe_for_screen_readers()` adds the description
  property); they are not compiled on Linux.

## Done

- [x] **DIAG-30 — Glossary wording, LV2 instance names and accessibility
  names from the diagnostics audit of 0.22.79.** 5 December 2026
  ([status and the Convolver log](../docs/use/plugins.md#status-and-the-convolver-log)).
