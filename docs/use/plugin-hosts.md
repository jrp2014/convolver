<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Notes for particular hosts

[Using Convolver](README.md) · [How the plug-ins behave](plugins.md)

These notes explain how individual hosts handle Convolver's controls,
audio channels and files. Adding the plug-in to a track in each host is
in [add Convolver to a track](add-to-a-track.md). See [host compatibility](../project/host-compatibility.md)
for the versions tested, failures and successful retests.

**In short:**

- Audacity sets up the plug-in at 44.1 kHz until it first plays, and plays
  real-time effects at its default sample rate, which can differ from the
  rate it exports at.
- GarageBand runs an effect on a mono track with one channel, its plug-in
  button opens Convolver's window, and it never lets Convolver read files
  in Downloads or on the Desktop: keep filters in Music.
- REAPER gives the VST® 3 plug-in as many inputs as the track has channels;
  a crossover reads the first inputs and ignores the rest.
- In Ardour, the channels Convolver gets depend on the track's Pin Mode. On
  Linux, use the LV2 plug-in for a crossover.
- In [Carla 2.5.10](#carla), keep the VST3 rack slot on while editing and
  saving. Use LV2 for a crossover. Carla tells JACK no latency.
- In [32-bit VSTHost 1.57](#vsthost), Convolver's own **Bypass** and **Mix**
  don't change the sound: use the host's **PlugIn › Bypass**, or switch
  to 1.58.
- ZestBay 1.5.2, a PipeWire patchbay for Linux, can host the plug-in but
  cannot give it a filter. Use it to link programs to the Room correction
  device instead.
- foobar2000 changes the sample rate while the plug-in runs. Convolver
  1.4.14 then kept the first rate's filter, with every delay
  too short. Convolver 1.4.31 follows the new rate. Load a configuration list
  with a filter for each rate your music uses.
- Qtractor 1.5.11 crashed when Convolver 1.4.14's VST3 plug-in was
  inserted. Use LV2, Convolver 1.4.31 or Qtractor 1.7.1.
- In [hosts built on JUCE](#hosts-built-on-juce), VST3's **Gain** can stay at
  an earlier value if Status changes just as automation ends.

Contents: [Audacity](#audacity) · [GarageBand](#garageband) ·
[REAPER](#reaper) · [Ardour](#ardour) · [Carla](#carla) ·
[VSTHost](#vsthost) · [ZestBay](#zestbay) · [foobar2000](#foobar2000) ·
[Qtractor](#qtractor) · [Pedalboard](#pedalboard) ·
[hosts built on JUCE](#hosts-built-on-juce)

## Audacity

- Audacity sets up the plug-in at 44.1 kHz until it first plays, and
  starts it briefly at 44.1 kHz after a parameter edit, whatever the
  project's rate. A filter or configuration list chosen before playback
  waits until the host plays, then plays (a list, its entry for the
  project's rate)
  ([loading a filter](plugin-filters.md#loading-a-filter)).
- Audacity 4 plays real-time effects at its *Audio setup › Audio settings ›
  Default sample rate* (44100 Hz unless changed), which can differ from the
  rate it exports at: set it to the filter's rate
  ([status and the Convolver log](plugin-status.md)).
- Its real-time effects window shows a separate copy of the plug-in, which
  can read Waiting for host or Mismatch while the copy that plays is fine. Trust the
  log: the copy that plays logs `Started at` with its rate
  ([status and the Convolver log](plugin-status.md)).
- Audacity 4.0.2 cannot be told that the project has changed, so Convolver
  shows it a change of Latency that keeps its value, and Audacity stores
  the new filter ([Convolver's window](plugin-window.md#what-the-window-shows)).

- Step by step: [use Convolver in Audacity](audacity.md).

## GarageBand

- To discard a number you are typing in Gain or Mix, press Escape
  before leaving the box. GarageBand's **Undo** does not take back a change
  to a plug-in's settings: straight after you insert Convolver, it removes
  Convolver from the track, whatever you have set since, and **Redo** brings
  it back with those settings; later, it may offer only *Can't Undo*. It
  does the same with Apple's own AUPeakLimiter (GarageBand 10.4.15,
  24 December 2026). To go back, set the old value again in the window.
- GarageBand runs an effect on a mono track with one channel: put a stereo
  filter on a stereo track; the window's refusal note says so
  ([Convolver's window](plugin-window.md)).
- It runs plug-ins in Apple's separate plug-in process and in a sandbox,
  so the log file may be inside its own container (GarageBand 10.4.15 on
  macOS 27.2 writes the usual file); the system log has the same lines ([status and the Convolver log](plugin-status.md)).
- That sandbox never lets a plug-in read the Downloads or Desktop folder,
  even a file chosen in Convolver's window. A filter, a sound file or a
  preset there is refused: the window's red box asks for a copy in Music,
  and its Technical details say that macOS never lets the host's plug-in
  process read that folder. Dragging such a file onto the window does
  nothing. Copy the filter's folder, with
  every sound file its `.cfg` names, into your Music folder (for example
  `Music/Convolver`), keeping the folders inside it as they are, and choose
  the copy. Music and the installed examples load.
- It starts the plug-in before restoring the project, so the log lists the
  settings when the plug-in starts and again when they are restored
  ([settings](plugin-settings.md#settings)).
- Its plug-in button opens Convolver's window, which replaces the generic
  controls. You cannot resize that window: it keeps the size it opens at,
  560 by 640 points (shorter on a screen with no room for that and the
  window's frame), whatever size you gave the window in another host
  (GarageBand 10.4.15). Up to 1.4.71 it opened at that other size, so a
  window made large in REAPER could run off a laptop's screen in
  GarageBand.
- A Latency changed while playing reaches GarageBand's delay compensation
  only at the next playback: until you stop and start, the track plays
  out of time with the others by the change (512 frames, 11.6 ms at
  44.1 kHz, from 512 to 1024). Change Latency while stopped, or stop and
  start after changing it (GarageBand 10.4.15, 13 December 2026).

## REAPER

- REAPER gives the VST3 plug-in as many inputs as the track has channels:
  a 2→6 crossover on a six-channel track reads inputs 1 and 2 and ignores
  the rest ([channels](plugins.md#channels)).
- It starts the plug-in on stereo buses before giving it the track's
  channels, and offers every instance 64 channels each way first; the log
  lists that offer as declined, not as a problem
  ([status and the Convolver log](plugin-status.md)).
- On Mac and Windows, REAPER offers each key to the VST3 plug-in's
  window before using it as a shortcut. Convolver keeps a key that the control with the focus uses:
  Space presses a focused button. Return sets and Escape
  cancels what you typed in the Gain or Mix box. Other keys still reach
  REAPER: Space on a slider starts playback, and Escape in a box with
  nothing typed in it closes the window. The Audio Unit's window is not offered keys this way, so there
  Space can still start playback with a button focused.
- On Windows, REAPER lets you make its FX window smaller than Convolver's
  least size: 560 units of 1/96 inch wide, and as tall as its controls need.
  It then puts scroll bars of its own around Convolver's window, and
  **Bypass**, the number boxes and Latency can lie outside what you see. Drag
  the FX window wider or taller until the scroll bars go; they are also gone
  the next time you open the window (REAPER 7.86).
- On Linux, click the control in Convolver's window first. Space toggles
  **Bypass** or opens **Choose Filter…** when that button has the focus.
  In the Gain box, Return applies what you typed and Escape discards it.
  Both [Linux windows](../project/host-compatibility.md#linux-hosts)
  worked with **Send all keyboard input to plug-in** off.
- On Linux, to render a project on a machine with no screen
  (`reaper -renderproject`), leave `DISPLAY` unset. REAPER 7.86 ends with
  a segmentation fault there when `DISPLAY` names a display that is not
  running and the project was saved with Convolver's window open.
- With Convolver 1.4.53 and earlier, in
  [REAPER 7.86 on Windows](../project/host-compatibility.md#windows-hosts),
  Return can leave a typed Gain value pending, and Escape can close the
  window and **apply** the value you meant to cancel. Right-click the
  floating FX window's title bar and turn on **Send all keyboard input to
  plug-in**. Return then applies the edit and Escape cancels it without
  closing the window. On [macOS](../project/host-compatibility.md#mac-hosts),
  click **Technical details** or **Copy Diagnostics** there: pressing
  Space with either control in focus can start playback.

## Ardour

Tried with Ardour 8.4, 9.0 and 9.11. What Convolver gets in Ardour depends on the
track's **Pin Mode**. A track added in Ardour's window is **Strict-I/O**
by default (the preference **Use 'Strict-I/O' for new tracks or busses**)
unless you choose **Flexible-I/O** as its Pin Mode in the Add Track
dialog, or untick **Strict I/O** in the menu of the track's name button in
the mixer before adding Convolver. The Convolver log's `Started at` line
names the channels Ardour gave it
([Status and the Convolver log](plugin-status.md)).

- **Strict-I/O track (Ardour's default).** Ardour keeps the track's channel
  count through its plug-ins, so Convolver gets as many outputs as the
  track has inputs. A mono filter on a mono track and a stereo filter on a
  stereo track play, in the VST3 and the LV2 plug-in, and so does a mono
  filter on a stereo track, on each channel. On a mono track, Ardour 9.0
  to 9.10's first request reaches the VST3 plug-in as an empty layout.
  Convolver logs `The host offered 0 input and 0 output channels;
  Convolver takes 1 to 16 of each, so it declined.` The next `Started at`
  line ends with `1 out`, the layout that plays. Ardour 9.11 and later ask
  for the mono layout at once. For a filter with more outputs than
  inputs, such as a 2→6 crossover, use a Flexible-I/O track and LV2.
- **Flexible-I/O track, LV2 plug-in.** Add the
  [layout](plugin-lv2.md#lv2-channel-layouts) that matches the filter, such as 1→1 for
  mono or 2→6 for a crossover, and choose the filter with its
  [Filter parameter](plugin-lv2.md#lv2-filter-files). The mono, stereo and 2→6 layouts
  play as they do elsewhere.
- **Flexible-I/O track, VST3 plug-in.** Ardour gives the VST3 plug-in at
  most 2 inputs and 2 outputs, even when you set more outputs in its Pin
  Connections window, so a 2→6 crossover plays silence. Use the LV2
  plug-in for it. On a mono track, Ardour 9.11 and later give Convolver
  1 input and 1 output, and a mono filter plays. Ardour 9.0 to 9.10 give it
  2 inputs and 2 outputs, feeding the track's channel to both, after the
  same declined offer as on a Strict-I/O track; a mono filter then plays
  on each of the two channels, so it filters the track's audio too. The
  `Started at` line names the channels that play.
- **Settings.** Ardour leaves Gain mode and Latency out of its own controls
  for the VST3 plug-in, because they cannot be automated; Gain and Mix are
  there. Convolver's window has all four, [on Linux](plugin-window.md#on-linux) too. Where no window opens, Ardour's
  controls cannot change those two: they keep what the saved project
  or preset gives them, or their defaults. Ardour shows all four of
  the LV2 plug-in's settings by name. Ardour's **Undo** is for edits on
  its timeline: it does not take back a change to Gain or to another of
  Convolver's settings.
- **Which to use.** On Linux, use the LV2 plug-in for a crossover, or to
  reach every setting where the VST3 plug-in's window does not open. Convolver's macOS and Windows packages have no LV2
  plug-in, and its VST3 plug-in cannot play a crossover in Ardour.

## Carla

**In Carla 2.5.10 on Linux, keep the VST3 rack slot switched on while
editing and saving.** If you change **Latency** or **Gain mode** while
the slot is off, Carla can show the new settings but save the old ones.
Waiting with the slot off does not help.

If you have already made changes, switch the slot back on and let Carla
process audio before saving again. To hear the unfiltered sound while you
edit, leave the slot on and use **Bypass** in **Parameters** if available.

- **VST3 plug-in.** Carla shows 16 inputs and 16 outputs for Convolver's
  VST3 plug-in but runs it with 2 of each, so a stereo filter plays, a
  mono filter plays on each of the two channels, and a crossover plays
  silence, with the reason in the plug-in's Status. Use the LV2 plug-in
  ("Convolver (2 in, 6 out)") for a crossover.
- **LV2 plug-in.** The mono, stereo and crossover examples play, Carla
  shows Status, and a saved project reopens with its filter. Carla keeps the filter
  file's path as a link in its own project folder; a `.cfg` reached that way
  still finds its IR files beside the real file.
- **Latency.** Carla tells JACK no latency for the plug-in, so programs
  connected after it are not delayed to match: keep Latency at 0 when
  Carla's outputs meet other JACK programs.
- **VST3 controls.** Where Convolver's window does not open
  ([on Linux](plugin-window.md#on-linux)), look for
  **Gain** and **Mix** in Carla's plug-in parameters. Carla 2.5.10 shows
  **Bypass** when it hosts VST3 through JUCE. Its native VST3 host leaves
  **Bypass** out of that list. On Linux the window opened in Carla
  2.5.8, chose a filter and changed every setting. We have not tested
  Convolver's window in Carla on Windows or macOS.

## VSTHost

**In 32-bit VSTHost 1.57 on Windows, the filter can stay audible even
when Convolver shows Bypassed or Mix at 0%.** To hear the dry signal,
use VSTHost's **PlugIn › Bypass**. To use Convolver's own **Bypass**
and **Mix**, switch to 32-bit VSTHost 1.58.
Play a new note at 0% wet and release it. You should hear no reverb tail.

In VSTHost 1.58 (32-bit), **PlugIn › Bypass** also ticks Convolver's
checkbox. Ticking the checkbox in Convolver can leave the host's menu
clear. Both controls passed dry audio in the stereo test. To return to
the filtered sound, clear the control you used and check **Mix** is
**100% wet**.

With **Engine › Run** off, VSTHost can queue changes until the engine
starts again. If the queue fills, Convolver puts a refused Bypass, Mix
or Gain change back to its previous setting. Start the engine and try
the change again. **Copy Diagnostics** shows a refused Bypass, Mix or Gain
edit as **failed**.

For a test with the built-in Wave Player, tick **Engine › Wave Recorder ›
Add to Input**. Otherwise the player can feed the output directly. With
a matching stereo filter active, play a new note after each change.
Press **Clear Peaks** after each change, then compare the levels and
[Copy Diagnostics](report-a-problem.md#2-collect-convolvers-messages)
from the same Convolver instance.

## ZestBay

[ZestBay](https://github.com/lemonxah/zestbay) is a PipeWire patchbay for
Linux: a window that shows every sound device and program as a box, linked
with the mouse. It can also host LV2 and VST3 plug-ins, each as a box of its
own in the same graph. The project has not tried it; these notes are from
ZestBay 1.5.2 (December 2026).

- **Its own controls cannot give Convolver a filter.** Its plug-in controls show the LV2
  plug-in's Gain, Mix, Latency and Gain mode, but not file parameters such
  as **Filter** ([LV2 filter files](plugin-lv2.md#lv2-filter-files)). Its
  preset menu holds only presets saved in ZestBay, not the LV2 presets
  `convolver-preset` makes. Whether it opens the VST3 plug-in's
  [window](plugin-window.md#on-linux), where a filter can be chosen, has
  not been tried. Without a filter, audio passes unfiltered, or is silent
  for a layout with more outputs than inputs.
- **Use it as a patchbay instead.** Set up the Room correction device
  ([system-wide filtering with PipeWire](pipewire.md)), which plays your
  filter. Then [connect one program in ZestBay](pipewire.md#filter-one-program-with-zestbay)
  and leave the rest on your usual output.

## foobar2000

Tried by jrp with foobar2000 2.26.4 (64-bit) and its VST adapter 0.15 on
Windows, with Convolver 1.4.14, on 19 December 2026.

- **The rate changes while the plug-in runs.** The adapter starts Convolver
  at 44.1 kHz for each track, then switches it to the track's rate without
  stopping it first. Convolver 1.4.14 refused the switch and
  kept playing the 44.1 kHz filter: at 48 and 96 kHz every delay was too
  short (an echo meant for 300 ms came at 276 and 138 ms). Status stayed
  Active, though the log recorded the refused rate.
  Releases after 1.4.14 follow the new rate. A [configuration list](plugin-filters.md#configuration-lists) plays its
  filter for that rate, and a single filter made for another rate plays
  silence and shows **Mismatch**. In jrp's retest, Converter exports
  placed the echo at 300 ms at 44.1, 48 and 96 kHz.
- **Use a configuration list** with a filter for each rate in your music
  library, such as 44.1, 48 and 96 kHz, so that every track is filtered.

## Qtractor

Tried by jrp with Qtractor 1.5.11 on Ubuntu 26.04 (ARM64), with a source
build of Convolver 1.4.14, on 19 December 2026.

- **The LV2 plug-in works.** A stereo filter chosen in its properties played
  as expected, and the saved session reopened and played the same after the
  filter files were moved away.
- **The VST3 plug-in of 1.4.14 crashes Qtractor 1.5.11 when
  inserted**, with or without a filter. Qtractor starts the plug-in before
  it has finished setting up its own record of it, and the plug-in's
  "parameters changed" notice then reaches that unfinished record
  ([trace reading](../archive/reviews/2026-12-19-qtractor-vst3-crash.md)).
  Releases after 1.4.14 avoid that notice during setup. In jrp's
  retest of a source build with the fix the plug-in loaded, both sessions reopened and the filter played
  as expected.
- **The crash is a Qtractor bug, fixed in later Qtractor.** Qtractor 1.7.1
  loaded 1.4.14 and two later source builds in a
  [headless startup check](../project/host-compatibility.md#ardour-and-qtractor).
  Ubuntu 26.04 still packages Qtractor 1.5.11. For VST3 in that version,
  use Convolver 1.4.31 or later.
- **The VST3 plug-in's window** opened in Qtractor 1.7.1 on Linux, chose
  a filter and changed every setting
  ([27 December 2026](../project/host-compatibility.md#ardour-and-qtractor)).

## Pedalboard

[Pedalboard](https://github.com/spotify/pedalboard) is a Python library that
runs plug-ins on audio arrays. jrp ran the VST3 plug-in in Pedalboard 0.9.26
on Windows and Ubuntu on 19 December 2026: with 1.4.14, 35 of 36 checks passed, including
every stereo example, Gain, Mix and Bypass, saved state in a new process and
on the other system, and the whole Reservoir tail. A build of the fix below
passed all 36 on both.

- **Growing calls.** Pedalboard starts the plug-in for the first call's
  length. When a later call was longer, Convolver 1.4.14 played
  only the first call's frames through the filter and the rest dry, and
  lost the tail. Releases after 1.4.14 keep the tail. With 1.4.14,
  make the first call the longest, for example a call of silence as long
  as the longest call that follows.
- **`reset=False`** keeps the filter's tail from one `process()` call to the
  next, as it should.

## Hosts built on JUCE

JUCE is a framework that many plug-in hosts are built on.

**In such a host, the VST3 plug-in's Gain can stay at an earlier value after
automation.** It happens when Convolver's Status changes, for example because
a filter has loaded or **Bypass** was switched, within a few hundredths of a
second of the automation's last change to **Gain**. The host then goes on
showing the earlier value, usually while the sound has the right one. Rarely,
the sound keeps the earlier Gain too.

The next change to **Gain** puts both right: play the automation again, or set
**Gain** yourself. **Mix** and **Bypass** can do the same when they are
automated. To avoid it, load filters before you play.

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
