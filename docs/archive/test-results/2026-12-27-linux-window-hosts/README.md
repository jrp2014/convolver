<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# The Linux window in Ardour, Carla and Qtractor, 27 December 2026

The small window of VST3-13 (pull request 892: the top line, **Gain**,
**Gain mode**, **Mix** and **Latency**, from the Qt 6 or the GTK 4 window
program) had been through its automated journey and no host. The
[plan](../../../project/plans/2026-12-22-linux-plugin-window.md#what-step-1-checks-in-real-hosts)
names REAPER and Ardour as the hosts that must work, and Qtractor and
Carla as recorded. This is what a cloud machine showed of Ardour, Carla
and Qtractor, [what it found](#the-keyboard-after-a-click-in-carla), and
[what it could not show](#not-checked): REAPER above all, which is a step
of jrp's trial on an Ubuntu desktop.

## What was run

| | |
| --- | --- |
| Machine | A cloud container, Ubuntu 24.04, x86-64, with no graphics device, sound device, screen, keyboard or pointer |
| Build | GCC, Release, FFTW, no sanitizers: the VST3 bundle with both window programs beside its library. Ardour with a named program: the branch at `a1c5849` with the changes that became `2a20b27`. Carla before the fix: `2a20b27`. Carla after it, Qtractor, and Ardour with no program named: the commit this record arrived with. |
| Toolkits | Qt 6.4.2, GTK 4.14.5 |
| Hosts | Ardour 8.4.0 and Carla 2.5.8 from Ubuntu 24.04 (Carla on its dummy driver, `carla-single`, the plug-in in Carla's bridge program); Qtractor 1.7.1 built from its tag, on JACK's dummy driver. All three on Xvfb under Openbox 3.6.1. |
| How | The pointer and the keys through `xdotool` (the X server's XTEST), the controls through the accessibility interface, windows through `xwininfo`, `xprop` and `xev`, what loaded and changed from the Convolver log, and what Ardour saved from its session file. **Nothing was listened to.** |

Which program the plug-in started was chosen with `CONVOLVER_WINDOW_FACE`,
except in the last Ardour run, which left it unset as a released package
is used.

## What was seen

"The same" is the same as in Ardour. Each cell was seen with both window
programs unless it names one.

| | Ardour 8.4 | Carla 2.5.8 | Qtractor 1.7.1 |
| --- | --- | --- | --- |
| The window | Opens in Ardour's plug-in window, 700 × 420 under Ardour's strip, with the top line and the four rows | Opens in "Convolver (GUI)", 560 × 420 | Opens in "Convolver - Track 1", 560 × 420 |
| **Choose Filter…** | The dialog belongs to the host's window and has the keyboard; the chosen file loads (the log's "Loaded a filter" line) and the window shows its name and description | The same | The same |
| **Bypass** by a click, then Space | Both switch it, and the status word follows | Before the fix the click switched it and [Space went to Carla](#the-keyboard-after-a-click-in-carla). After it: the same | The same |
| The keyboard after 20 clicks in the window | With Convolver's window after each (tried with the Qt program) | Before the fix: with Carla's own window after each of 36. After it: with Convolver's window after each of 20, with each program | With Convolver's window after each of 20, with each program |
| **Gain** | -6 typed and entered: shown, and played (the session file below). "loud" typed: refused, the box shows -6 again | The same in the window | The same in the window |
| **Mix** | 50 typed, the slider dragged (62.4 and 66.4), Ctrl-click: back to 100 | The same (67.4 and 73.7) | The same (67.4 and 73.7) |
| **Latency** | The next entry chosen from the keyboard: 64 frames, the note "Adds 1.3 ms", and the log's "Latency changed from 0 to 64 frames". With the GTK program in this run the keys chose [0 frames](#other-things-seen) | 64 frames, and the log's line | 64 frames, and the log's line |
| **Gain mode** | Auto (Estimated) chosen: Gain shows the mode's 6 dB and takes no changes (-20 typed is ignored). Manual again: -6 | The same | The same |
| The host killed | No window program left | No window program left | No window program left |

Seen in Ardour only:

- **Saved.** After Ctrl+S the session file held Gain -6.0000009536743164,
  Gain mode 0, Mix 100, Latency entry 1 and Bypass 1 for the instance
  that had been changed.
- **Reopened with two instances.** Ardour was killed and started again
  with the session, whose two Convolver windows had been saved open. Two
  window programs started, and each window showed its own instance:
  `hall.wav`, Bypassed, -6 and 64 frames in one, no filter and the
  settings a new instance starts with in the other. A click on **Bypass**
  in the second changed only the second.
- **The plug-in's own choice.** With no program named, the plug-in
  started the Qt 6 one, and the window showed the saved filter and
  settings.

[The pictures](pictures.png), on one sheet: each host with each program.
The word selected in the Qt program's description in Carla and Qtractor
is from this record's repeated clicks there.

## The keyboard after a click in Carla

**Seen.** With the build at `2a20b27`, a click in Convolver's window in
Carla left the keyboard with a 1 × 1 window of Carla's own, 20 ms later
and from then on: after each of 36 clicks, once the file dialog had been
used. Space after a click on **Bypass** did nothing in the window. In
between, a few clicks did leave the keyboard with Convolver's window
(three in a row at one point); what differed then was not found. `xev` on Convolver's window showed,
for each click, the keyboard arriving from a window it is in and then
leaving for a window elsewhere. The record of
[26 December](../2026-12-26-linux-window-desktops/README.md#three-hosts)
has Space switching Bypass in Carla; how many clicks that run tried is
not recorded.

**Shown.** With the window manager stopped, the keyboard stayed with
Convolver's window after each of 6 clicks. With Openbox running again
it stayed after the first click and left at the second and third. Carla's window asks the window manager
to offer it the keyboard (`WM_TAKE_FOCUS` in its `WM_PROTOCOLS`).
A test host that answers that offer by giving the keyboard to a window
of its own, at the offer's time and 15 ms after it came, took the
keyboard from both window programs in the same way.

**Read, not shown in Carla itself.** Carla 2.5.8 hosts VST3 plug-ins
through the JUCE library, whose source answers the offer so
(`XWindowSystem::handleClientMessageEvent`, to the window its
`XEmbedComponent` keeps for keys). Openbox makes the offer at every
click in a window, with the click's time; the window program took the
keyboard at the same click and the same time, and whichever request
reached the X server later won.

**Changed.** When its window loses the keyboard within a quarter of a
second of a click in it, to a window of the host's, the window program
takes it again, once for each click and at the click's own time. A host
that takes the keyboard at a later time keeps it. The journey has a step
with the test host above, which fails for each program with the rule
taken out.

## Other things seen

- **Ardour gives a new instance's Gain as 7.15e-07 dB**, and the window
  shows "0.000001" in the box, where a new instance elsewhere shows 0.
  The text is the one every Convolver window uses for a setting's value,
  so this is not the Linux window's own; it is open as PLUG-131.
- **GTK 4.14's menu, opened from the keyboard** on the entry in use,
  chooses the entry before it for Down and Return. A plain GTK window
  with the same menu does the same. In the Ardour run this made the
  GTK program's **Latency** go from 64 to 0 frames where the Qt
  program's went from 0 to 64; in Carla and Qtractor, starting from 0,
  both chose 64.
- **The GTK program's Latency list** opens below the row, past the
  bottom edge of the host's window, as a menu at a window's bottom edge
  does.
- **A double click in the description** selects a word of it in the Qt
  program, as in any text that can be copied.

## Not checked

- **REAPER**: it cannot be fetched from a cloud session. It is a step of
  the trial that `tests/window/desktop_try.sh` prints.
- **Sound.** Nothing was played or listened to.
- **Ardour 9**, and any host under GNOME's or KDE's window manager: the
  keyboard after a click in a host built with JUCE was tried under
  Openbox only.
- **A project reverted with the window open** in a real host. The
  automated tests restore a saved state with the window open
  (`vst3.editor`, and the journey's save and restore steps).
- **A real pointer and keyboard.** `xdotool`'s events are the X server's
  own test events.
