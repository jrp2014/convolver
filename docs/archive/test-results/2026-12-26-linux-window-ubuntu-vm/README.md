<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Linux window prototype on an Ubuntu desktop with Ardour 9, 26 December 2026

The two window programs of PLUG-112 (pull request 777, Qt 6 and GTK 4)
had been tried on [a cloud machine](../2026-12-26-linux-window-desktops/README.md),
which has no screen, sound or input devices. This is the trial that
record still owed: a whole GNOME session on an Ubuntu desktop, with
Ardour playing through the plug-in, prepared and reported by
[`tests/window/desktop_try.sh`](../../../../tests/window/desktop_try.sh).
It ships nothing: this is evidence for the
[plan](../../../project/plans/2026-12-22-linux-plugin-window.md#what-step-1-checks-in-real-hosts),
not a host report, so [host compatibility](../../../project/host-compatibility.md)
is unchanged.

## What was run

| | |
| --- | --- |
| Machine | jrp's Ubuntu 26.04.1 virtual machine, 64-bit Arm, in Parallels on a Mac; kernel 7.0.0-56 |
| Session | GNOME Shell 50.1 on Wayland (Mutter 50.1, Xwayland 24.1.10), text scale 1.0 |
| Libraries | Qt 6.10.2, GTK 4.22.4, Orca 50.3 |
| Host | Ardour 9.0.0 from Ubuntu, PulseAudio, 48 kHz, 1,024 frames, stereo in and out |
| Build | The branch at `19b245f`, unmodified, GCC, Release, PFFFT 1.3.2 with NEON, VST3 SDK 3.8.1: built on the machine by the script, the bundle with both window programs installed in `~/.vst3` |
| How | The thirteen steps the script prints, in the guest's visible desktop, with the pointer and keys driven by a program and not by a hand. The guest's stereo output was recorded and measured: the digital output, not loudspeakers or headphones. |

The tester's answers by step are [`answers.txt`](answers.txt), word for
word, and the script's report with versions, hashes, the automated tests'
results and the Convolver log is [`report.txt`](report.txt). The
recordings are not kept here; [what they hold](#the-recordings) was
measured again when the report arrived.

## What was observed

Both window programs, in Ardour 9:

| Step | Qt 6 | GTK 4 |
| --- | --- | --- |
| The window opens in Ardour's, sharp and whole | Yes; it first reached a little below the screen and showed whole once moved up | It opened with the saved session; nothing was said of how sharp it was |
| **Choose Filter…** in front, `echo.txt` loads, three fading repeats heard | Yes: peaks 2048, 1024, 512 and 256 at 0, 300, 600 and 900 ms | Yes, the same |
| **Bypass** by a click: the word changes and the repeats stop | Yes: dry clicks at 4096 | Yes |
| Space on **Bypass** toggles it and leaves Ardour's transport alone | Yes, twice | Yes, twice |
| A refused file: the window says so, `echo.txt` keeps playing | Yes | Not run |
| The keyboard after the dialog closes: Space opens it again | 5 of 5 | 5 of 5 |
| Resizing: the controls follow, no strip left unpainted | Yes | Not run |
| Saved, quit and reopened: `echo.txt`, Active, the repeats, with no file chosen again | Yes | It opened the session the Qt run saved; `echo.txt` was chosen again before the repeats were recorded, so this was not shown |

Also observed:

- **Closing with the dialog open** could not be done: the close button
  of Ardour's plug-in window did nothing, and its title-bar menu would
  not open, while the file dialog was open over it (GNOME 50.1, with the
  input driven by a program). After Escape both worked, and the window
  reopened with `echo.txt` and no old dialog.
- **Scaling.** At 200% the Qt window reopened with large, sharp controls
  while Ardour's own strip stayed small. At 125% the controls were
  legible and fitted, slightly softer through the scaled view. Back at 100% the controls were their normal size,
  and Ardour's window kept a larger area with white space beneath the
  details. The modes were set with `gdctl`, since the machine's first
  mode offered 100% only.
- **Orca 50.3** spoke Bypass, the details and **Choose Filter…** with its
  help text, and the file's name as it was chosen. It said nothing when
  the load finished, as [on the cloud machine](../2026-12-26-linux-window-desktops/README.md#orca).
- **The status word** ("Active") looked to the tester like something to
  click. It is a label; the check box beside it is the control.
- **The refused file's longer text** names the file's one line of text,
  "This is not a sound file.", as a file that is missing. That is how
  Convolver reads any file that is not audio: as a list of filters, one
  name to a line. The script's example is such a file.
- **Ardour** stopped at its own locked-memory warning when first started
  with the session's path, before any Convolver instance was logged; it
  was started again from Recent Sessions. The guest's input stopped
  answering outside Ardour for a time and came back when Parallels went
  to full screen. Neither was traced.
- REAPER was not installed, so step 13 was not run.

## The automated tests there

Ten of the twelve window tests passed. `window.face.gtk4.100` and
`window.face.gtk4.wayland` failed, each twice, with the same words:
`"&#8203;room.wav" is drawn 124 wide and "room.wav" 123: it is not drawn
letter for letter`. Two tests (`window.face.gtk4.100` and `.150`) took
two and a half minutes where the others took under one: five `wsdd`
programs outlived their tests and kept CTest's pipes open until the
tester stopped them.

### The failed name check: what it was

The message was wrong about the cause. Both names were drawn letter for
letter. What the test measured as the width of "room.wav" was the name
and, 123 pixels from its start, **a pixel left over from the longer name
before it**. [The pictures](pictures.png) show it: the first is the
window's top line from the failed run's own picture, enlarged, with a
speck to the right of "room.wav" and more above the line under it; the
second is that picture whole.

Proved on the cloud machine's copy of Ubuntu 26.04 (x86-64, GTK 4.22.4):

- The journey's windows have no desktop settings, so they draw with what
  fontconfig gives for "sans" at GTK's own 10 points. On an Ubuntu
  desktop that is Noto Sans (`fonts-noto-core`); on CI's machine it was
  DejaVu Sans. With `fonts-noto-core` installed the test fails at 100%
  with the same two numbers, three times of three, and without it it
  passes. So the font decides it, not the processor.
- A plain GTK window, with no Convolver code, a bold label and the Cairo
  renderer, leaves two pixels of the old words at their far end when the
  label is given shorter words in Noto Sans 10. The same window with
  `GSK_DEBUG=full-redraw`, or with another renderer than Cairo's, leaves
  none. Neither does it with Noto Sans 11 or DejaVu Sans 10.
- The [independent review](https://github.com/jrp2014/convolver/pull/777#issuecomment-8104880634)
  added: none with Ubuntu Sans 11, which is the Ubuntu desktop's
  interface font, or Adwaita Sans 10; and none on GTK 4.14.5 (Ubuntu
  24.04) with Noto Sans, where the journey passes without the fix. So
  GTK 4.22.4 shows it and 4.14.5 does not, with Pango and Cairo
  differing between the two as well.

So the fault is in how GTK 4.22's Cairo renderer redraws a changed line,
for some fonts and sizes, and the GTK face showed it because it uses that
renderer (it needs no graphics driver). **Not shown:** that a user saw it.
Nobody looked for it in Ardour, the tester said nothing of how the GTK
window was drawn, and the font the GTK window drew with inside Ardour was
not recorded: a desktop gives a program its interface font, with which
the plain window left nothing.

### What came of it

- **The GTK face draws its windows whole each time** (it adds
  `full-redraw` to `GSK_DEBUG`, unless the variable already holds it or
  `all`). With that the journey passes at 100% with Noto Sans. GTK takes
  that word in its ordinary builds from 4.14, so the face adds it from
  4.14 only; the leftover was not seen on GTK older than 4.22. The
  setting covers GTK's file dialog too, which is in the same process:
  the review measured about half a second more processor time in ten
  with the dialog open at 100%, and a second and a half more at 200%.
- **The journey names the fault for what it is.** After a long name gives
  way to a short one, the host's window is resized, which draws it
  afresh, and the name must measure the same before and after. Without
  the fix this fails with `"room.wav" is drawn 123 wide after a longer
  name and 66 when drawn afresh`; with it, it passes. It looks at the
  name only, not at the line under it.
- **The journey asks for Noto Sans** on every machine that has it, CI's
  window job and the cloud session's set-up install `fonts-noto-core`,
  and the journey's notes say which font "sans" was.
- **The journey ends what its session bus started.** With gvfs's network
  services installed (`gvfs-backends`, `wsdd`), GTK's file dialog starts
  them through the test's own session bus, and `wsdd` outlived the bus:
  reproduced on the cloud machine, where one journey then held its output
  open for eight minutes. The bus now runs in a process group of its own,
  which the test ends when it finishes: the same journey takes 48 seconds
  and leaves no `wsdd`.
- **The script's step 8** now says what to do where the desktop does not
  allow the close.

With those changes, on the cloud machine: the fourteen window tests in
the sanitizer build on Ubuntu 24.04 (GTK 4.14.5), drawing with Noto Sans,
all passed; and on the copy of Ubuntu 26.04, with `fonts-noto-core`,
`gvfs-backends` and `wsdd` installed, both faces at 100%, 150% and 200%
under Openbox and in GNOME's Wayland session, the GTK face in KDE's, and
the Qt face with GTK's file dialog, ten journeys, all passed.

## The recordings

Extracts of the virtual machine's stereo output monitor (48 kHz, 16-bit)
came with the report. Measured on 26 December 2026: left channel, 10 ms
bins, peaks above 20, as the start in seconds and the peak in 16-bit
units. The two Orca clips hold speech and are not listed.

| Recording | Starts and peaks |
| --- | --- |
| `02-echo.wav` | 0.14 2048, 0.44 1024, 0.74 512, 1.04 256, 2.14 2048, 2.44 1024, 2.74 512, 3.04 256 |
| `03-active.wav` | 1.07 2048, 1.37 1024, 1.67 512, 1.97 256, 2.07 2048, 2.37 1024, 2.67 512, 2.97 256 |
| `03-bypassed.wav` | 0.29 4096, 1.29 4096, 2.29 4096 |
| `05-after-refusal.wav` | 0.14 2048, 0.44 1024, 0.74 512, 1.04 256, 2.14 2048, 2.44 1024, 2.74 512, 3.04 256 |
| `10-before-save.wav` | 0.11 2048, 0.41 1024, 0.71 512, 1.01 256, then the same group at 1.11 and 2.11 |
| `11-restored.wav` | 0.08 2048, 0.38 1024, 0.68 512, 0.98 256, then the same group at 1.08 and 2.08 |
| `12-gtk-bypassed.wav` | 0.18 4096, 2.18 4096, 3.18 4096 |
| `12-gtk-echo.wav` | 0.09 2048, 0.39 1024, 0.69 512, 0.99 256, then the same group at 1.09 and 2.09 |

A dry click peaks at 4096. Through `echo.txt` it comes at half that and
again at 300, 600 and 900 ms, halved each time, which is what that filter
is made to do.

## Not checked

- REAPER, a second instance, and a project reverted with the window open.
- A hand on a real pointer and keyboard: the input was driven by a
  program, through the guest's desktop.
- Loudspeakers or headphones: the recordings are of the digital output.
- The GTK face's refused file and resizing in Ardour, and the Qt face
  with KDE's own file dialog.
- Whether the leftover pixels show in Ardour with the build as it was:
  nobody looked for them there.
- The fixed build on this machine: it was built and tested on the cloud
  machine only.
