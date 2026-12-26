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
recordings are not kept here; what they hold, measured again when the
report arrived, is [`recordings.txt`](recordings.txt).

## What was observed

Both window programs, in Ardour 9:

| Step | Qt 6 | GTK 4 |
| --- | --- | --- |
| The window opens in Ardour's, sharp and whole | Yes; it first reached a little below the screen and showed whole once moved up | Yes, reopened from the saved session |
| **Choose Filter…** in front, `echo.txt` loads, three fading repeats heard | Yes: peaks 2048, 1024, 512 and 256 at 0, 300, 600 and 900 ms | Yes, the same |
| **Bypass** by a click: the word changes and the repeats stop | Yes: dry clicks at 4096 | Yes |
| Space on **Bypass** toggles it and leaves Ardour's transport alone | Yes, twice | Yes, twice |
| A refused file: the window says so, `echo.txt` keeps playing | Yes | Not run |
| The keyboard after the dialog closes: Space opens it again | 5 of 5 | 5 of 5 |
| Resizing: the controls follow, no strip left unpainted | Yes | Not run |
| Saved, quit and reopened: `echo.txt`, Active, the repeats, with no file chosen again | Yes | Yes (it opened the session the Qt run saved) |

Also observed:

- **Closing with the dialog open** could not be done: GNOME would not
  close Ardour's plug-in window, or open its title-bar menu, while the
  file dialog was open over it. After Escape both worked, and the window
  reopened with `echo.txt` and no old dialog.
- **Scaling.** At 200% the Qt window reopened with large, sharp controls
  while Ardour's own strip stayed small. At 125% the controls were
  legible and fitted. Back at 100% the controls were their normal size,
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
before it**. [The picture kept by the failed run](gtk4-100-failed.png)
shows it, enlarged [here](gtk4-100-failed-top-line.png): a speck to the
right of "room.wav", and more above the line under it.

Proved on the cloud machine's copy of Ubuntu 26.04 (x86-64, GTK 4.22.4):

- With Ubuntu's desktop font installed (`fonts-noto-core`: "sans" is Noto
  Sans) the test fails at 100% with the same two numbers, every time
  (three of three). With the font CI's machine has (DejaVu Sans) it
  passes. So the font decides it, not the processor.
- A plain GTK window, with no Convolver code, a bold label and the Cairo
  renderer, leaves two pixels of the old words at their far end when the
  label is given shorter words. The same window with
  `GSK_DEBUG=full-redraw`, or with another renderer than Cairo's, leaves
  none.
- GTK 4.14.5 with the Inter font (Ubuntu 24.04) left none either. Which
  of the two, the font or the version, was not separated.

So the fault is in how GTK's Cairo renderer redraws a changed line with
that font, and the GTK face showed it because it uses that renderer (it
needs no graphics driver). It was not noticed in Ardour by eye: the
tester called both windows sharp and readable.

### What came of it

- **The GTK face draws its window whole each time** (it adds
  `full-redraw` to `GSK_DEBUG`, keeping what the variable holds). With
  that the journey passes at 100% with Noto Sans.
- **The journey names the fault for what it is.** After a long name gives
  way to a short one, the host's window is resized, which draws it
  afresh, and the name must measure the same before and after. Without
  the fix this fails with `"room.wav" is drawn 123 wide after a longer
  name and 66 when drawn afresh`; with it, it passes.
- **CI's window job installs `fonts-noto-core`,** so that its tests draw
  with the font an Ubuntu desktop has, and the journey's notes say which
  font "sans" is.
- **The journey ends what its session bus started.** With gvfs's network
  services installed (`gvfs-backends`, `wsdd`), GTK's file dialog starts
  them through the test's own session bus, and `wsdd` outlived the bus:
  reproduced on the cloud machine, where one journey then held its output
  open for eight minutes. The bus now runs in a process group of its own,
  which the test ends when it finishes: the same journey takes 48 seconds
  and leaves no `wsdd`.
- **The script's step 8** now says that GNOME does not allow the close.

With those changes and both packages installed, on the copy of Ubuntu
26.04: both faces at 100%, 150% and 200% under Openbox and in GNOME's
Wayland session, the GTK face in KDE's, and the Qt face with GTK's file
dialog, ten journeys, all passed.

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
