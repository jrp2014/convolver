<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Linux window on an Ubuntu desktop with Ardour 9 and Carla, 27 December 2026

The small [Linux window](../../../use/plugin-window.md#on-linux)
of VST3-13 (pull request 892), with both window programs, used on jrp's
Ubuntu desktop through the eighteen steps that
[`tests/window/desktop_try.sh`](../../../../tests/window/desktop_try.sh)
prints. It follows the [prototype's trial there](../2026-12-26-linux-window-ubuntu-vm/README.md)
and the [three hosts on a cloud machine](../2026-12-27-linux-window-hosts/README.md),
which had no sound and no screen reader to listen to.

## What was run

| | |
| --- | --- |
| Machine | jrp's Ubuntu 26.04.1 virtual machine, 64-bit Arm, in Parallels on a Mac; kernel 7.0.0-56 |
| Session | The visible, unlocked GNOME Shell 50.1 desktop on Wayland (Mutter 50.1, Xwayland 24.1.10), text scale 1.0 |
| Libraries | Qt 6.10.2, GTK 4.22.4, Orca 50.3 |
| Hosts | Ardour 9.0.0 from Ubuntu (PulseAudio, 48 kHz, 1,024 frames, stereo); Carla 2.5.10 through its Python engine interface on JACK's dummy driver |
| Build | The branch at `4ecf7c5`, GCC, Release, PFFFT 1.3.2 with NEON: built on the machine by the script and installed in `~/.vst3`, not a release package |
| How | The pointer and keys were driven by a program through a temporary virtual keyboard and pointer, the screen captured by Parallels, and the machine's stereo output monitor recorded. The tester listened to the captured speech. Loudspeakers were not part of it. |

The tester's answers by step are [`answers.txt`](answers.txt), word for
word, and the script's report with versions, hashes, the automated
tests' results and the Convolver log is [`report.txt`](report.txt). The
fifteen automated window tests in it passed; they are from an earlier
run of the same build and were not run again. The screenshots,
recordings and logs are not kept here; [the pictures](pictures.png) are
four of the screenshots.

## What was observed

| Check | Qt 6 | GTK 4 |
| --- | --- | --- |
| The window opens in Ardour's with its controls | Yes | Yes |
| **Choose Filter…** in front, the file loads, the repeats play | Yes: 1026, 513, 257 and 128 at 300 ms intervals with Gain at −6 dB | Yes: 2048, 1024, 512 and 256 at 0 dB |
| **Bypass** by a click and by Space, while playing | Yes: dry clicks at 4096 | Yes |
| A refused file: the window says so and names the filter still playing | Yes | Yes |
| The keyboard after the dialog closes: Escape, then Space opens it again | 5 of 5 | 5 of 5 |
| Orca names the eight controls | Yes | Yes |
| Orca says the result of a load ("Loaded small-room.txt", "Problem. Could not load not-a-filter.wav") | Yes, heard | Yes, heard |
| The controls fit at 100%, 125% and 200% | Yes | Yes, but for the Gain box below |
| Gain typed, refused text, Ctrl-click to reset | Yes; the box then read 0.000001 | Yes; the box then read 0.00000 with the last digit cut off |
| Mix to Dry and back by Ctrl-click, another Latency with its note | Yes ("Adds 5.3 ms" at 256 frames) | Not said for Mix; Latency was changed in an earlier run, which is not in this record |
| Carla: the keyboard after each of 20 clicks on Bypass, then Space | 20 of 20, and Space changed Active to Bypassed | 20 of 20, the same |

Not one program's:

- **Two instances** kept their own settings. Saved from the GTK window
  with the first window open and the second closed, then Ardour quit and
  started with no program chosen: the first reopened with `echo.txt`,
  −6 dB, 100% and 1,024 frames, and the second came back with −9 dB and
  0 frames.
- **A session reopened from Recent Sessions** with a window open and its
  filter changed ("Just close"): Ardour closed the window, and both
  instances came back as saved.
- **With no program chosen** the plug-in started the Qt program
  (`convolver-window-qt6`, by the path of the running program).

Also observed:

- **Undo in Ardour did not take back a Gain change**, with either
  program. After Ctrl-click reset Gain from −6, Ardour's Edit menu
  offered "Undo (set loop range from region)"; one Ctrl+Z left Gain as
  it was and undid the loop range. See [undo](#undo-in-ardour).
- **Gain read 0.000001 after the reset** in both programs, where it had
  been set to 0. The Qt box showed all of it. The GTK box at 100% showed
  `0.00000` with the last digit cut off at its right edge
  ([the pictures](pictures.png), top row); the accessibility interface
  gave the whole text. See [the Gain box](#the-gain-box).
- **Orca did not read the longer explanation** of a refused file by
  itself: after "Problem. Could not load not-a-filter.wav" it went on to
  the window and the button. The explanation is text in the window.
- **Closing with the dialog open** could not be done, as
  [on 26 December](../2026-12-26-linux-window-ubuntu-vm/README.md#what-was-observed):
  with the dialog moved clear of Ardour's plug-in window, a click on that
  window's close button left both on the screen.
- **Resized through Xwayland** to 1250 by 700 and to 700 by 454, with
  the Qt program, the window followed at 1250 by 667 and 700 by 421, with the rows and the
  top line fitting at both.
- **At 200%** the controls were large and sharp while Ardour's own strip
  stayed small ([the pictures](pictures.png), bottom row: Qt, then GTK).
  At 125% both were legible, with slightly softer edges.
- REAPER was not installed, so step 18 was not run.

## Undo in Ardour

Observed: one Ctrl+Z after a Gain change in Convolver's window undid
Ardour's last timeline edit and left Gain alone, with both programs.

Shown by reading Ardour's source (its `master` of 20 December 2026): a
plug-in's control adds one kind of entry to Ardour's undo history,
"record … automation", when a change was written as automation; a change
that is not being recorded adds none, from Ardour's own controls or from
a plug-in's window. Ardour's manual describes Undo as covering the
arrangement of regions and control points on the timeline. Convolver
tells the host of each change as VST3 asks, with a beginning and an end
(`vst3.editor` counts them, and the automated journey reads the count
after each change).

Confirmed by jrp on the same desktop later that day: Ardour's own
controls for Convolver and Ardour's own ACE Amplifier gave the same
result, a build that logged them showed Ardour receiving and accepting
all three of the VST3 notices of an edit, and an
[Ardour developer's answer](https://discourse.ardour.org/t/undo-in-plugins/105857/2)
says the same of changes made by hand in the mixer. In REAPER 7.86 there,
with the same plug-in, one Undo each took back the reset, a typed value
and a whole drag of the slider
([the keyboard record](../2026-12-27-linux-window-keys/README.md) has
REAPER's other checks).

So the step asked for something Ardour does not offer, and the step was
wrong, not the window. It now leaves Ardour's Undo alone and asks about
it in REAPER, which has an undo for plug-in settings; the
[guide](../../../use/plugin-hosts.md#ardour) says what Ardour's
Undo covers.

## The Gain box

Observed: after Ctrl-click, Gain's box read 0.000001, and the GTK box
was a character too narrow for it.

Shown: Ardour keeps a VST3 plug-in's settings in single precision (its
source holds them as `float`) and gives Gain's 0 dB back as a value just
off it (7.15e-07 dB for a new instance,
[seen the same day](../2026-12-27-linux-window-hosts/README.md#other-things-seen)),
and the window wrote such a value with two significant digits. The GTK
box had room for seven characters.

What came of it:

- **PLUG-131.** The VST3 processor already took a Gain within
  0.00001 dB of 0 as 0 dB, which is why Status, the log and the sound
  were right; the windows read the host's value without that rule. They
  now read Gain through the same rule, on macOS and Windows as well, so
  Ardour's 0 dB reads 0.
- **Both boxes have room for the longest value text**, a value just
  inside an end of its range (`-99.999999`). The automated journey now
  has the host set such values and measures what is drawn: it failed
  with the GTK box as it was, and it showed that the Qt box, wide enough
  for `0.000001`, cut a text one character longer.

## Not checked

- REAPER in this run (it was tried [later the same day](../2026-12-27-linux-window-keys/README.md)), and a release package: this was the source build.
- A hand on a real pointer and keyboard, and loudspeakers or headphones.
- The two fixes above on this machine, in this run: they were made
  afterwards and tested on a cloud machine. Later the same day Gain's
  box read 0 after a reset there in REAPER, with the Qt 6 program
  ([the keyboard record](../2026-12-27-linux-window-keys/README.md#a-menu-opened-with-the-pointer));
  Ardour, the host that gave the value back off 0, was not tried again,
  and the GTK 4 box's width was not looked at by hand again.
