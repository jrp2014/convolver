<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# VST3-13, after the desktop trial of 1.5.0

## Fixed

- Plug-in window on Linux (VST3-13): when a filter is refused, the Orca
  screen reader now says the problem as the window shows it: what was
  refused, what still plays, why, the fix and the cause. It said only
  "Problem: Could not load …", and the rest had to be looked for in
  **Details**. See
  [the window on Linux](../docs/use/plugin-window.md#on-linux).
- Plug-in window on Linux (VST3-13): in a host window with less room than
  its controls need, the GTK 4 window program keeps the controls' size and
  shows what fits of them. It laid them out in the room it had, and GTK 4.22
  wrote a warning each time ("Trying to measure GtkGrid … for width of 258,
  but it needs at least 286"), as it did in the first second of REAPER 7.86
  opening the window on a desktop at 125% and at 200%.
- Building from source (VST3-13): the Qt 6 window program compiles with
  GCC 16. `plugins/window/qt6/main.cpp` called `_exit` without including
  `<unistd.h>`, which GCC 15's library happened to bring in and GCC 16's
  does not.

## For contributors

- VST3-13: the three faults are from jrp's trial of 1.5.0's source on his
  Ubuntu 26.04 desktop on 27 December 2026 (GNOME on Wayland, Orca 50,
  GTK 4.22, GCC 16.2, Ardour 9.0 and REAPER 7.86). `window::Said` adds the
  lines under a problem's headline, each as a sentence, as far as they fit
  the 1024 bytes the summary gives what is said. What a load did to the
  speakers closes the text as before, keeps its room there and is said
  once, also where the window shows it under the problem's own note.
  `says` in `vst3.editor` has the whole refusal, a text of several lines,
  a cause that fits to the byte and one a byte too long, and a problem
  with a note of its own; the Orca journeys require the whole refusal in
  one go.
- VST3-13: the GTK warning came here, with GTK 4.22, whenever the window
  was given less width than its controls need (560 by 420 pixels at a scale
  of 2, 300 by 420 at a scale of 1), and with the change at none of the
  sizes tried. That REAPER gives such a window until it has granted the
  size the view asks for is suspected from the widths in jrp's log (258 and
  256 are 560 pixels at a scale of 2, less the margins) and was not shown
  in REAPER. The window journey gives the GTK 4 program a third of its
  least width and reads what GTK wrote of sizes from the errors of the host
  and its window programs (`Host.complaints()`). GTK 4.14 writes nothing in
  that case, so the step tells with GTK 4.22 (the `Linux window prototype` job,
  whose machine has it today). The check
  it replaces, for a box given a negative size, read the host's lines,
  where the programs' errors have not gone since they were given a file of
  their own: it could not fail.
- VST3-13: the overnight newest-GCC job builds the native targets and not
  the Linux window programs, which is why GCC 16 was first met on a
  desktop. Here both programs, the plug-in and their tests were built with
  GCC 16 in an Ubuntu 26.04 copy, with warnings as errors.
- VST3-13: the Qt journeys of one run with Qt 6.2.4 (`candidates
  (ubuntu-22.04, linux-x86_64)`, on `main` at v1.5.5 and on this change,
  28 December 2026) each stopped at "the host got the file dialog's keys",
  with one Tab at the host; the same job passed ten minutes earlier. The
  window takes the keyboard back a tenth of a second after its file dialog
  closes, as designed, and a key before that is the host's. The step for
  the speakers' notice pressed Tab once the toolkit said a control had the
  keyboard, which Qt 6.2 says while the host still has it. It now waits for
  the X server to say so, as the step for the keyboard after a dialog does,
  and requires at once that the host got no key. With the wait taken out
  and Qt 6.4, a Tab pressed at once went to the host in one run of two.
  Not shown with Qt 6.2 itself, which no machine here has. The guide and
  TODO's limitations table now state that a key pressed in that moment
  goes to the host.
