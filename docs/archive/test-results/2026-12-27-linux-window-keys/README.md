<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Linux VST3 keyboard on Ubuntu, 27 December 2026

Both the Qt 6 and GTK 4 windows passed the keyboard checks below in
REAPER 7.86, Ardour 9.0.0 and Carla 2.5.10. A program drove the pointer and
keyboard on the logged-in desktop. The checks used a local Release build
of `73c7e2e` with the keyboard changes in this commit, before committing.
The release package still needs its desktop check.

Ubuntu 26.04.1 LTS, Arm64 Parallels VM, GNOME 50.1 on Wayland, Xwayland
24.1.10, Qt 6.10.2, GTK 4.22.4. The Convolver log identified
`1.4.125+g73c7e2e43d73.dirty`, PFFFT 1.3.2 with NEON.
The installed VST3 library's SHA-256 was
`71142c5c8c6d72e12edce3202f7db28697b0cef956825a8fb84aaa47723a0dba`.

## REAPER

With **Send all keyboard input to plug-in** off, bring REAPER's main
window forward before clicking a control in the FX window. Previously
REAPER took the keyboard back after the click. Space started playback.
X showed focus moving to the FX window and then to a 1 by 1 child of it.
The test host now makes both moves with later times than the click.
Before the fix both programs failed that test under Openbox. After it
both passed. This tests X focus independently of VST3 key callbacks.

In each window on the desktop, four seconds after the click,
`xprop -id "$(xdotool getwindowfocus -f)" _NET_WM_PID WM_CLASS WM_NAME`
identified the Convolver window process. The Qt class was
`convolver-window-qt6` and GTK's was `Convolver`. The process IDs
matched the respective programs. A script read REAPER's transport,
parameters and undo history. The accessibility tree showed the pending
text before Escape.

The focus trace for the Gain click follows. Times are milliseconds from
the first observation of focus arriving at the FX window. The last
column is the return to Convolver after REAPER took focus again.

| Program | FX window | Convolver | FX window | REAPER child | Convolver |
| --- | --- | --- | --- | --- | --- |
| Qt 6 | 0 | 2 | 9 | 14 | 62 |
| GTK 4 | 0 | 3 | 5 | 8 | 63 |

This checks keys after focus settled. A key pressed during that interval
could still go to the host.

| Action | Result with each program |
| --- | --- |
| Click Bypass, then press Space twice | Bypass went on, off, on. Transport stayed stopped. |
| Replace −6 with −3 in Gain and press Escape | The box showed −3 before Escape and −6 afterwards. The FX window stayed open. |
| Set Gain with Return, reset with Ctrl-click, then Ctrl+Z in REAPER | Return applied −6 dB. Undo took the reset from 0 back to −6 dB. |
| Close Choose Filter with Escape and press Space | The chooser reopened five times out of five. Return also reopened it. |
| Resize the first window | 560 × 420 to 662 × 493 and back. The second stayed at 560 × 420. |
| Save, close and reopen the project | The first instance restored echo, −6 dB and 1024 frames. The second restored small room, −9 dB and 0 frames. |

The log reported `echo-48000-stereo.cfg` and
`small-room-48000-stereo.wav` at 48 kHz, two channels in and out.
The 48 kHz stereo output recording showed the echo train with peaks
1026, 513, 257 and 128 in 16-bit samples in both runs.

## Ardour and Carla

Ardour used a copy of the saved stereo session. Carla's Python host
library opened the VST3 window with JACK's dummy driver. With both
programs in each host, two presses of Space after clicking Bypass
changed it twice. Escape discarded a visible −3, returning to −6 in
Ardour and 0 in Carla. Return accepted −7 and then −6. Space reopened
Choose Filter after closing it with Escape. These were keyboard checks.
The [earlier Ubuntu run](../2026-12-27-linux-window-ubuntu-desktop/README.md)
covers Ardour's undo history, sound, scaling and Orca.

## A menu opened with the pointer

Found afterwards by the review, with the test host on a cloud machine and
not tried on this desktop: after a click that opened **Latency** or
**Gain mode** in the Qt 6 program, the keyboard stayed with a host that
takes it back after a click, at the click's time (as Carla does) or
later (as REAPER does), while the list was open and after it had gone,
and Space then went to the host. The GTK 4 program had the keyboard
back. The look 60 ms after a click left the keyboard alone while a list
was open; it no longer does, and the journey opens Latency with the
pointer in both kinds of host, which failed for the Qt 6 program before
the change.
