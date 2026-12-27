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

Found afterwards by the review, with the test host on a cloud machine:
after a click that opened **Latency** or **Gain mode** in the Qt 6
program, the keyboard stayed with a host that takes it back after a
click, at the click's time (as Carla does) or later (as REAPER does),
while the list was open and after it had gone, and Space then went to
the host. The GTK 4 program had the keyboard back. The look 60 ms after
a click left the keyboard alone while a list was open; it no longer
does (`d540a26`). The journey opens Latency with the pointer in both
kinds of host, checks that the list is still open when the keyboard is
back, and opens it again with Space once it has closed; it failed for
the Qt 6 program before the change.

Tried on this desktop at `d540a26` (the Convolver log gave
`1.4.125+gd540a26f52a6`), in REAPER 7.86 with **Send all keyboard input
to plug-in** off and the Qt 6 program, starting from REAPER's main
window: a click on Latency, a click on 256 in its list, then Down
twice. REAPER's own reading of the setting went to 256, 512 and 1,024
frames, and the X server named the Qt window as the keyboard's with the
list open and after it. Then, as before: Space changed Bypass twice
with the transport stopped, Escape took a pending −3 back to −6,
Ctrl-click put 0 in Gain's box and REAPER's Undo brought −6 back, and
the second instance stayed at −9. The GTK 4 program was not gone
through by hand in that run. The journeys for GTK 4 at 100%, 150% and
200% and for Qt 6 at 100% passed there.

## After the file dialog, and with no display

Found the same day on another machine, by the release's check of the
Linux build: a cloud machine (x86-64, Ubuntu 24.04, Openbox under
Xvfb, Qt 6.4 and GTK 4.14), REAPER 7.86 with a dummy audio device, a
GCC Release build of `e1c2cf1`, pointer and keys sent with `xdotool`.
All its other steps passed with both programs.

**Space after Choose Filter closed.** With the dialog closed by Escape,
Space did not open it again, with either program (0 of 5), and REAPER
did nothing with it either. On the Ubuntu desktop above the same step
passed 5 of 5. The X server's keyboard focus, read each millisecond
from the dialog's closing, in a build with the change (Qt program; `0x800006` is the plug-in's
window, `0x400016` REAPER's main window and `0x400017` its 1 by 1
child, `0x400081` REAPER's window for the plug-in and `0x400082` its
1 by 1 child):

```text
    0.1 0x80001e   the dialog
  183.3 0x20011f   a window of the window manager's
  184.5 0x400016
  185.9 0x400017
  303.9 0x800006   the plug-in's window takes it, as after every dialog
  305.2 0x400081
  313.9 0x400082   where Space found it before the change
  362.5 0x800006   the change: the look 60 ms after the take
```

Shown: the keyboard was with REAPER's main window when the plug-in's
window took it, and REAPER then moved it twice, as it does after a
click. REAPER's window for the plug-in is kept out of the taskbar and
belongs to its main window (`_NET_WM_STATE_SKIP_TASKBAR`,
`WM_TRANSIENT_FOR`), read with `xprop`. Not shown: that this is why
Openbox gave the keyboard to the main window; the journey's test host,
whose window is made so, is passed over by Openbox in the same way.
In two later closings of the same run REAPER's window for the plug-in
had the keyboard in its 1 by 1 child when the plug-in's window took
it, and REAPER moved nothing: it answers the keyboard coming in from
outside that window. Seen and not looked into: in the 180 ms before
the dialog went in those two, the keyboard went to REAPER's window for
the plug-in and back to the dialog about ten times, a millisecond or
so each.
With the look added after that take (this pull request's change put
on `e1c2cf1` and built there), Space opened the dialog again 5 of 5
with each program and REAPER's transport stayed stopped, and all 19 of
that check's steps passed with each program. In its GTK trace the
window took the keyboard at about 316 ms, REAPER had moved it to its
keyboard window by 337 ms and the window had it back at about 378 ms.

**A render with no display.** `env -u DISPLAY reaper -renderproject`
on a project saved with Convolver's window open ended with a
segmentation fault. The stack was in `XCreateWindow`, called from
REAPER's own library for windows, with no frame of Convolver's in it.
The same project with the plug-in's window closed, with no plug-in, or
with a window of one of REAPER's own effects saved open rendered and
ended with 0. Shown: REAPER makes an X11 window for a plug-in's view
with no display to make it on. With no view offered where `DISPLAY` is
not set (the same build), six such renders ended with 0, three of a
project saved from each program with two Convolver windows open; each
differed from `convolver`'s own render of the same filter by at most
6.9e-8 of full scale, and the Convolver log said once in each process
that the window cannot be shown as no display is named. Ardour 8.4.0's
plug-in scanner ended with 0 with no `DISPLAY`, and Ardour passed that
check's 17 steps with each program. With `DISPLAY` naming a display that is not
running (`:99`) REAPER still ends so; nothing was changed for that.

## Other things seen on that machine

- **The journey's step that measures Gain's box** failed once there,
  at 200% with the GTK 4 program, before `d540a26`: "start [132, 51,
  35]", the numbers CI gave for the same step, and it passed run alone.
  The step read the picture of the value before
  ([the review](https://github.com/jrp2014/convolver/pull/892#issuecomment-8124287955));
  `d540a26` changed it.
- **A Debug build with the sanitizers and FFTW** (Clang 23) did not
  finish two tests in their time: `native.engine` stopped at 300 s, and
  `native.fft_planning` at 60 s in `convolver --tune-fft … --fft-plan
  measure`, which had not finished after 420 s either. Run by itself
  the engine test passed after 47 minutes (worst error 4.98e-7 of the
  peak). Shown by jrp on that machine: Ubuntu builds its
  single-precision FFTW for 64-bit Arm with `--with-slow-timer`
  (`debian/rules` of fftw3 3.3.10-2 and 3.3.11-1), which
  [FFTW's manual](https://fftw.org/fftw3_doc/Cycle-Counters.html) says
  makes planning very slow. With only FFTW's timer built for the Arm
  counter (`--enable-armv8-cntvct-el0`) and nothing else changed,
  FFTW's own planning of 128 points took 0.08 s where it had taken
  9.56 s, `convolver --tune-fft` finished in 3.92 s, and
  `native.fft_planning` passed in 41.86 s, in the sanitizer build too
  (40.61 s). So it is Ubuntu's FFTW for 64-bit Arm, not Convolver or
  the tests' limits; jrp is giving his development tests on that
  machine such a build of FFTW, beside Ubuntu's and not in its place.
  The Release build there uses PFFFT, which plans nothing. Nothing in
  this pull request changes either test.
