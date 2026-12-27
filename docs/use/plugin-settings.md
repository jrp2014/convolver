<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Plug-in settings, latency and bypass

[Using Convolver](README.md) · [How the plug-ins behave](plugins.md)

For anyone setting Convolver's level, wet/dry mix or latency in a plug-in
host, or relying on its bypass: what each setting does, which Gain mode
suits a filter, and what plays when Convolver is bypassed.

**In short:**

- Every format (VST® 3, Audio Unit and LV2) has four settings: **Gain** (−100 to +24 dB), **Gain mode**
  (Manual, Auto (Estimated) or Clip-safe (Static)), **Mix** (0 to 100%) and
  **Latency** (0 to 4096 frames). At their defaults (0 dB, Manual, 100%
  and 0 frames) Convolver plays the filter as it is, with no added delay.
- Choose Clip-safe for room correction or a crossover, Auto (Estimated) for
  a reverb, and Manual for a filter you have already levelled.
- In Convolver's window, a file that would play far too loud starts in Auto
  (Estimated), and choosing Manual keeps the level you were hearing.
- At Latency 0, the default, Convolver adds no processing delay. A larger
  Latency uses less processor time, and the host's delay compensation lines
  the tracks up.
- Bypass fades to the input, delayed by the latency. Where the filter sends
  some output none of its own input, as most crossovers do, or no filter
  suits the track, bypass plays silence instead.
- **Convolver cannot recognise every filter that protects a speaker driver.**
  Don't use Bypass, or Mix below 100%, with one
  ([what Convolver cannot recognise](#what-convolver-cannot-recognise)).

Contents: [settings](#settings) · [latency and tail](#latency-and-tail) ·
[bypass](#bypass)

## Settings

Every format has four settings, which hosts show with their other
parameters (in LV2, as the controls `gain`, `gain_mode`, `mix` and
`latency_frames`), and Convolver's window shows as sliders and menus (in
GarageBand, the window replaces the generic controls). At their
defaults Convolver plays the filter as it is, with no added delay.

| Setting | Values | Default | What it does |
| --- | --- | --- | --- |
| **Gain** | −100 to +24 dB | 0 dB | Scales the filtered signal, as the command line's `--gain-db` does. Negative values make room for a filter that boosts some frequencies; positive values make up level. |
| **Gain mode** | Manual, Auto (Estimated) or Clip-safe (Static) | Manual | Which gain plays: your Gain, or one Convolver works out for each filter ([Gain mode](#gain-mode), below). |
| **Mix** | 0 to 100% | 100% | The share of filtered sound; the rest is the input, delayed by the latency so the two line up. Where bypass plays silence there is no dry signal, so the mix stays at 100%: when the filter's input and output counts differ or not every output is fed by its own input, and in the cases [bypass](#bypass) lists when no filter plays, a kept filter that does not fit (Mismatch) among them. A filter that is silent only because its Gain mode has no gain for it (see below) still lets Mix's input share through. |
| **Latency** | 0, 64, 128, 256, 512, 1024, 2048 or 4096 frames | 0 frames | How long Convolver delays the audio, in frames (samples per channel): at 48 kHz, 256 frames is 5.3 ms. At 0 Convolver adds no processing delay; any delay in the filter itself still plays. A larger value uses less processor time, most of all for short filters. It is the command line's `--block-size`. A change during playback leaves a short gap; see [latency and tail](#latency-and-tail). |

### Gain mode

- **Manual** plays Gain.
- **Auto (Estimated)** plays the filter's own estimate of how much to turn
  it down, worked out from how loud noise would come out of it, as the
  command line's `--gain-db auto` does. Music rarely clips at it, but it
  can.
- **Clip-safe (Static)** plays the gain at which no input within full
  scale can clip (up to the float rounding of the convolution), found from
  the filter's taps as `--gain-db no-clip` does. It is usually quieter
  than Auto (Estimated), and louder than 0 dB for a filter that can only
  make input quieter.

In Auto (Estimated) and Clip-safe (Static), each filter gets its own gain
when it loads, so loading another filter changes the level to suit it. Gain
keeps its value for Manual, and the host's own Gain mode control returns to
it. A filter that plays
as silence (every tap zero, or below the smallest normal float) has 0 dB
in both modes. Neither mode is a limiter: input above full scale, such
as floating-point audio another plug-in makes louder than 0 dBFS, can
still clip.

In the window the menu starts the Gain row, whose box then shows the gain
the mode plays. When Clip-safe (Static) plays a filter far quieter than
music needs, as it does a long reverb, the note under the Gain row says so
and suggests Auto (Estimated), as does the log when Clip-safe is chosen.

#### Choosing Manual in the window

Choosing **Manual** in Convolver's window keeps the level you were hearing:
Gain takes the gain that Auto (Estimated) or Clip-safe (Static) was playing,
ready to change by ear. The note under the Gain row says so and gives the
Gain it replaced, in case you want it back: `Taken from Clip-safe. Your
earlier Manual gain was −6.0 dB.` The note goes when you change Gain or
Gain mode, load another filter or close the window.

Gain goes from −100 to +24 dB. Where the gain that was playing is above
+24 dB, Gain stops there and the note says so. Where it is below −100 dB,
Manual would play the filter louder, so nothing changes and the note says
why: `Still Clip-safe: Manual cannot go as low as −106.0 dB.`

Only the window does this. A Gain mode changed in the host's own controls,
by a preset or by a project leaves Gain as it is, as does every change in
LV2, which has no window.

#### A file that would play far too loud

Many reverbs are saved at full scale and play 30 dB or more too loud at the
default Gain of 0 dB. When you choose a filter file in Convolver's window
that Auto (Estimated) would turn down by more than 12 dB, while Gain mode is
Manual and Gain is 0 dB, Convolver changes Gain mode to Auto (Estimated)
before the filter is heard. The note under the Gain row says so: `Set to
Auto: this filter would play about 36 dB too loud at 0 dB.` Choose Manual
to set the level yourself from there.

It happens however you choose the file in the window: **Choose File…**,
dropping it, **Recent Filters** or **Try an Example**. A preset that holds
only a filter, as `convolver-preset` makes, counts as a file. It never
happens for:

- a reopened project, or a preset loaded in the host or holding its own
  settings, which play as they were saved;
- **Reload** and **Auto-Reload While Window Is Open**, so once you have
  chosen Manual at 0 dB for a file, reading it again keeps your choice;
- a Gain other than 0 dB, or another Gain mode, which are your own choice;
- LV2, whose files are chosen in the host.

### Order of the settings

The settings act on the sound in this order. Gain scales only the filtered
sound; the dry signal is the input, delayed by the Latency so the two line
up:

```mermaid
flowchart LR
    in["Input"]
    filter["Filter"]
    gain["Gain<br/>(as Gain mode sets it)"]
    dry["Input delayed by the Latency<br/>(the dry signal)"]
    mix["Mix<br/>(the filtered share)"]
    bypass["Bypass<br/>(fades to the dry signal)"]
    out["Output"]
    in --> filter --> gain --> mix
    in --> dry
    dry --> mix
    dry --> bypass
    mix --> bypass --> out
```

Where there is no dry signal, as with most crossovers, Mix stays at 100% and
Bypass fades to silence; the Mix row above and [bypass](#bypass) say when
that is.

### Which Gain mode to choose

| Your filter | Gain mode | Why |
| --- | --- | --- |
| Room correction or a crossover that boosts some frequencies | **Clip-safe (Static)** | No input within full scale can clip, whatever the music |
| A reverb or another long filter | **Auto (Estimated)** | Clip-safe assumes every tap adds up at once, which music almost never does through a long reverb, so it plays the reverb far too quietly. Estimated suits typical music, though a loud transient can still clip |
| A filter you have already levelled, or one you compare with others at the same Gain | **Manual** | Plays the Gain you set, whatever the filter. At a Gain of exactly 0 dB, a file chosen in the window that is [far too loud](#a-file-that-would-play-far-too-loud) starts in Auto (Estimated) instead |

### Automation

Which settings a host can automate, and how a change sounds:

| Setting | Automation | A change |
| --- | --- | --- |
| **Gain** | Yes, in every format | Fades over 1.3 ms. Heard only when Gain mode is **Manual**: Auto (Estimated) and Clip-safe (Static) play a gain worked out from the filter, so automating Gain moves the control but not the level until Gain mode is Manual. Choosing Manual in Convolver's window also sets Gain ([choosing Manual](#choosing-manual-in-the-window)), so choose it before you record automation |
| **Mix** | Yes, in every format | Fades over 1.3 ms. Heard only where there is a dry signal: with none, such as for most crossovers, Mix stays at 100% ([bypass](#bypass)) |
| **Bypass** | VST3's Bypass and LV2's `enabled` control, yes; in an Audio Unit, the host's own bypass button | Fades over 1.3 ms; in VST3 at the exact point in the block where the host puts it |
| **Gain mode** | No: choose it from the menu | Fades like Gain |
| **Latency** | No, except in LV2 hosts built on JUCE, which automate it anyway | Leaves a short gap ([latency and tail](#latency-and-tail)) |
| **Status** | No: it only reports | None |

The fades last 1.3 ms at every sample rate (64 frames at 48 kHz, 128 at
96 kHz), so automation does not click, in playback or in an export.

The host hands Convolver audio in blocks, and Gain and Mix change at
block boundaries:

- **VST3:** when a block carries several Gain or Mix points, Convolver
  fades to the last one from the start of that block, so a dip and return
  within one block is not heard.
- **Audio Unit and LV2:** Convolver reads each control once, at the start
  of each block. Some hosts split a block to make a change land partway
  through; others apply it from the next block.
- When the timing matters, use a smaller host buffer, for offline
  rendering too where the host sets that separately, and check the export.

### Other notes

- In a host's own controls (its generic window or parameter list), a
  Latency value reads as its frames, with `0 frames` for 0, and in
  VST3 and the Audio Unit, once the host has started the plug-in, the time
  it adds at the host's rate: `256 frames (5.3 ms)`. Where a VST3 host lets you type a value, type one of
  the menu's frame counts (`256`); another number is refused. VST3 hosts with narrow controls show
  the short names Gain, Mode, Mix, Lat, Bypass and Status.
- Hosts may leave settings that cannot be automated out of their own
  controls: Ardour does so for the VST3 plug-in's Gain mode and Latency
  ([Ardour](plugin-hosts.md#ardour)).
- **Gain mode** plays a change at once: the plug-in works out both gains when it loads a
  filter, in under a second even for a two-minute true-stereo one,
  so an export plays the chosen gain from its first sample, and the log
  names it. A filter whose taps add up to more than a floating-point
  number can hold has no Clip-safe (Static) gain, and often no Auto
  (Estimated) one either: it plays no filtered sound in a mode without
  one, and the window and log say why (the window names Auto (Estimated)
  and its gain when only Clip-safe has none). An LV2 preset
  saved before Gain mode existed has none, so loading it leaves the mode
  as it is.
- The host saves the settings in the project and in presets it saves itself.
  A preset made by `convolver-preset` holds the filter only, so loading it
  leaves the settings as they are, unless you choose it in Convolver's window
  and it would play [far too loud](#a-file-that-would-play-far-too-loud). In VST3 and the Audio Unit, the
  [Convolver log](plugin-status.md#the-convolver-log) lists the settings each
  time the plug-in starts, and again when it restores saved settings (some
  hosts, GarageBand among them, start the plug-in before restoring the
  project).
- **Projects from earlier versions** can open at another Latency than
  they were saved with ([projects from earlier versions](plugins.md#projects-from-earlier-versions)).
- **Settings and other formats.** Each format saves its settings its own
  way. A `.vstpreset` opened in the Audio Unit's window applies its
  settings, as in the VST3 plug-in ([a preset in the window](plugin-filters.md#a-preset-in-the-window)).
  An `.aupreset` or LV2 preset that `convolver-preset` made from a
  `.vstpreset` a host saved carries them too, but the Audio Unit and LV2 plug-ins ignore
  them there and keep their own settings
  ([convert a VST3 preset](presets.md#convert-a-vst3-preset)). So the same filter can
  sound different in another format until you set its Gain, Gain mode, Mix
  and Latency to match.
- **LV2 hosts** save the four controls in the session themselves, as they
  save `enabled`. A new Latency plays a moment after you choose it, once the
  host's worker thread has prepared it, and the latency output reports it
  from then on. Without that thread, it plays only from the next time the
  host starts the plug-in.
- **VST3 hosts** mark Mix as the plug-in's dry/wet control where they have
  one. Convolver also tells hosts that read PreSonus's gain reduction
  interface, such as Studio One, how far the Gain that plays (yours in
  Manual, or the Gain mode's) turns the filtered sound down, for their gain
  reduction meter; a boost, bypass and Mix at 0% report none. A new Latency plays at once, and Convolver tells
  the host the new delay. A
  project saves its settings even at the defaults, so it reopens with them
  whatever later versions choose as their defaults.

**One reverb for several tracks.** When several tracks should sound in
exactly the same room and you need only their summed reverb, send them to
one Convolver on an auxiliary (effects) bus with Mix at 100%, and keep each
track's dry sound on the track itself. Convolution is linear, so the one
instance gives the same reverb as an instance on each track, summed, for
the processor time of one. Keep an instance on each track when you need a
separate reverb for each track (to print stems, say), automation of the
reverb for each track, a different filter for each track, or further
processing of each track's reverb: each instance costs its own processor
time ([limits](limits.md#filter-length-channels-and-processor-load)).

## Latency and tail

Convolver adds no processing delay by default, whatever the host's
buffer size: the engine sums a filter's first taps directly, so its output
starts with the input. Delay that the filter itself contains (a delay in
its impulse response, the phase delay of a crossover or a room
correction) still plays, as it would in any convolver. The [Latency setting](#settings)
can add one, from 64 to 4096 samples, and the plug-in reports it so the host
can line the audio up.

Zero added delay costs some processor time. On the maintainer's Apple M5 Max
(0.22.17 built with PFFFT, November 2026), Latency 256 used about 30 to
40% less processor time than Latency 0 for room correction and crossovers,
and up to about 20% less for 30- and 60-second reverbs, whose cost is
mostly in their tail. These filters cost little either way (under 3% of
one core at Latency 0), so
the difference matters only when the processor is busy. Other machines
and filters give other figures
([processor load](limits.md#latency-and-processor-time)). Keep 0 when you play, sing or monitor through the plug-in, where
any delay is heard. When you only play back recorded tracks and need the
processor time, a larger Latency can save some. The host's delay
compensation then keeps the tracks lined up, but it cannot remove the delay
you hear when you monitor live input through the plug-in.
The window's [Processing time](plugin-window.md#what-the-window-shows)
line, under Technical details, shows how much of each block's time
Convolver takes at the Latency you chose.

A new Latency plays at once (in LV2, a moment later, once the host's worker
thread has prepared it), and the host is told the new delay. Changing it during playback leaves a gap in the
sound, because Convolver starts again with the new size: the gap lasts the
new latency plus the filter's own delay, which is short for most room
correction filters but can be most of a second for a long linear-phase
one, and a filter's tail that was still sounding is cut. The
[Convolver log](plugin-status.md#the-convolver-log) records each change. Hosts
differ in when they line the audio up again after a latency change: REAPER
does it at once, GarageBand at the next playback
([GarageBand](plugin-hosts.md#garageband)).

The tail is the time the filter keeps sounding after the input stops: its
longest response plus any delays. VST3 and the Audio Unit report it (the Audio
Unit in seconds, as Audio Units do). VST3 counts it at the plug-in's output,
as Steinberg's own tests measure it, so it adds the latency: an instance
with no filter reports 256 samples at a Latency of 256, because its output
still carries the last 256 samples of input after the input stops. After a filter is replaced during
playback, both keep reporting the longest tail used until the host stops the
plug-in, and then report the filter's own, as the window's Tail row
does (shown when it says more than the filter's Length). LV2 cannot report a tail, so hosts that stop processing at the end
of a region may cut it off: render with a little silence after the audio.

## Bypass

The host's bypass switch fades over 1.3 ms to the input, delayed by the
latency so nothing jumps in time, and back. The filter keeps running
underneath, so switching back loses nothing.

Bypass fades every output to silence instead, and Mix has no effect, so the
sound stays fully filtered at any Mix, unless both of these hold:

- The filter has as many inputs as outputs.
- The filter feeds every output from the input of the same number: output 1
  from input 1, output 2 from input 2 and so on, whatever else it adds.

Bypassing a crossover must not send full-range audio to a tweeter. A stereo
two-way crossover laid out as 4 in, 4 out feeds outputs 3 and 4 from inputs 1
and 2, so it is bypassed to silence, and so is a 2→6 crossover. Stereo
correction and true-stereo reverb feed every output from its own input, so
they bypass to the input. A filter that swaps channels, copies one input to
several outputs or leaves an output unfed is bypassed to silence too, although
it may protect nothing. An input that reaches an output at least 40 dB
weaker than everything that output plays does not count as feeding it, so
noise in an unused channel of a 24-bit or float IR file changes nothing. In a
long 16-bit file (65,536 samples or more) the noise can add up to more than
that, and Bypass then plays the input: export a crossover at 24 bits or in
float, or leave the unused routes out of its `.cfg`.

What counts is the filter, not the track: a 2→6 crossover on a six-channel
REAPER track is bypassed to silence, and a 2-in, 2-out stereo correction given
six inputs and two outputs bypasses to inputs 1 and 2.

### What Convolver cannot recognise

Convolver reads the filter, not your wiring. These filters feed every output
from its own input, as room correction does, so **Bypass and Mix below 100%
send their outputs unfiltered, full-range sound**:

- A crossover that sums several inputs into every output, such as a mono
  two-way with 2 inputs and 2 outputs.
- One driver's filter by itself: a tweeter's filter with one input and one
  output, or a pair's with 2 inputs and 2 outputs in its own Convolver.
- A filter for several drivers that feeds each output from its own input, on a
  track whose channels already carry a copy of the music for each driver, such
  as 4 inputs and 4 outputs with left and right copied to channels 3 and 4.
  An IR file with several channels, chosen without a `.cfg`, plays this way.

With any filter that protects a driver, leave Bypass off and Mix at 100%. If a
control surface or automation could change them, use a `.cfg` that
Convolver bypasses to silence, such as one crossover for all the drivers with
more outputs than inputs. An instance also passes its input, unfiltered,
before you first choose a filter, so choose the filter before you connect or
turn up the amplifiers.

### When no filter plays

Bypass and Mix then pass the input only in the first of these cases:

| Situation | Bypass and Mix |
| --- | --- |
| No filter loaded yet, on a track with as many inputs as outputs | Pass the input |
| A filter is kept but does not suit the track (Mismatch: for example another sample rate) | Silent, as after a failed load: you cannot miss the mismatch behind Mix, and a crossover never sends full-range audio. To hear the track meanwhile, switch the effect off in the host, which takes Convolver out of the signal path (see below) |
| A load failed and no earlier filter is kept: a missing or unreadable file or preset, a filter too large to save, an Ambisonic B-format file on a stereo track, a first filter or configuration list whose rate or channel counts do not suit the track in LV2 (VST3 and Audio Unit keep that one, as in the row above), or a project saved after such a failure | Silent: Convolver cannot tell that the failed filter was not a crossover |
| The track's inputs and outputs differ | Silent |
| The filter could not be started when the host started the plug-in (out of memory) | Silent: nothing runs to pass the input |

The same applies to a mono instance (one input, one output). An instance
with no filter passes its input until a load fails; then it stays silent
until a filter loads, or until the host resets the plug-in to its
defaults. If a replacement fails, the previous filter keeps
playing with its own bypass and Mix. Status says which applies at Mix
below 100%: after a failure, `Silent: ...` means Mix passes nothing either.
At Mix 100%, and for bypass, the Convolver log's `Settings:` line and the
window's copied diagnostics say whether there is a dry signal, and why not,
such as `mix 100% wet (a load failed and no filter is kept, so there is no dry
signal)`. In the window, the tooltips of the status word and (VST3) the
Bypass checkbox say the same as Status: they say the input passes only where
bypass passes it, and otherwise that the outputs are silent, and why.

There are two kinds of bypass, and only the first follows these rules:

- **Convolver's own Bypass**: its Bypass parameter, the Bypass checkbox
  in the VST3 plug-in's window, and the host's bypass button in hosts that pass it on to the
  plug-in. Convolver stays in the signal path and decides what plays, as
  above.
- **Switching the effect off in the host**, or taking it offline: some
  hosts then route the track's audio around Convolver, unfiltered, to its
  outputs. Convolver cannot prevent that.

With a crossover, check in the host which kind of bypass its button uses
before relying on it.

In releases up to 1.4.99, only the counts decided, so Bypass and Mix sent
unfiltered sound through a crossover with as many inputs as outputs. A
project saved with one keeps its settings when it reopens in a later version,
but plays silence where Bypass is on, and only the filtered sound where Mix is
below 100%.

VST3 saves bypass with the filter. Audio Unit and LV2 hosts save and restore
the bypass switch themselves (in LV2 it is the `enabled` control), so loading
a preset leaves the switch as it is.

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
