<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-20, the Linux window

## Added

- Plug-in window on Linux (EDGE-20): the window says what the project or a
  preset does with each speaker ("Out 5, Left treble: muted; Out 6: −3.0 dB")
  and has **Reset All Alignment…** and **Never play unfiltered sound**. A
  notice says when a preset lifts a mute. It opens 560 by 500. See
  [the window on Linux](../docs/use/plugin-window.md#on-linux).

## For contributors

- EDGE-20: the messages between the Linux plug-in and its window programs are
  version 6. The summary carries the speakers' words, the box and the buttons
  beside the message, and `Kind::press` says which was pressed, under the
  number of the question it answers. `window::Asking` keeps the question in
  the plug-in, so a late or second answer changes nothing, and a question whose
  answer would now do something else is asked again.
- EDGE-20: `window.face.*` works the box, both questions and a load's notice in
  each window program, and `vst3.editor` on Linux the same against the real
  plug-in, with late answers, a load, a restored project and a host that
  removes the view as the project changes
  ([the plan](../docs/project/plans/2026-12-22-linux-plugin-window.md#the-speakers-in-the-small-window)).
