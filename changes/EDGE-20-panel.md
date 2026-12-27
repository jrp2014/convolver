<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-20, the Outputs panel

## Added

- Plug-in windows (EDGE-20): line up speakers while you listen. On macOS and
  Windows, **Show: Speakers** (or **Outputs**) has **Mute** and **Solo** for each
  output, a level bar, and one box to set the selected output's trim (−24 to
  0 dB), delay (up to 50 ms), polarity and name. You hear a change at once,
  with no gap or click. It applies under Bypass too, never makes a speaker
  louder than the filter does, stays when you load another filter and is saved
  with the project. A project saved with any of these cannot be opened in
  Convolver 1.4.99 or earlier. See
  [line up speakers while listening](../docs/use/line-up-speakers.md).
- Plug-in windows (EDGE-20): **Never play unfiltered sound**, a tick box in the
  same view, protects a driver connected directly whatever the filter: Bypass
  is then silent and Mix adds nothing unfiltered. See
  [crossovers, Bypass and Mix](../docs/use/crossovers-and-bypass.md#never-play-unfiltered-sound).

## Changed

- Plug-in windows (EDGE-20): Response draws each speaker with its trim, delay
  and polarity, and a muted one faintly.
- Plug-in windows (EDGE-20): Speakers has a row for every output, where it
  listed 16 and counted the rest. The rows' text can no longer be selected;
  **Copy Diagnostics** has the settings.

## Fixed

- Plug-in window on Windows: **Copy Diagnostics** and **Copy Data** wait up to
  a quarter of a second for another program that holds the clipboard, instead
  of saying at once that the copy failed.

## For contributors

- What the windows show of each output's settings, and what an action there
  does, are in `portable/outputs_view.*`; the controls are in
  `plugins/editor/mac/outputs_workspace.*` and
  `plugins/vst3/editor_win_outputs.*`. The VST3 plug-in and the Audio Unit
  take a window's edits (EDGE-20,
  [rules](../docs/develop/plugin-contract.md#output-settings)).
