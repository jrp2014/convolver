<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Plug-in settings, latency and bypass

[Using Convolver](README.md) · [How the plug-ins behave](plugins.md)

For anyone setting Convolver's level, wet/dry mix or latency in a plug-in
host, or relying on its bypass: what each setting does, which Gain mode
suits a filter, and what plays when Convolver is bypassed.

**In short:**

- Every format (VST® 3, Audio Unit and LV2) has the same settings: **Gain** (−100 to +24 dB), **Gain mode**
  (Manual, Auto (Estimated) or Clip-safe (Static)), **Mix** (0 to 100%),
  **Latency** (0 to 4096 frames), **Match loudness**, **Width** (0 to 200%) and
  **Report filter delay**. At their defaults Convolver plays the filter as it
  is, with no added delay.
- Choose Clip-safe for room correction or a crossover, Auto (Estimated) for
  a reverb, and Manual for a filter you have already levelled.
- To try several reverbs at one level, tick **Match loudness**: each then plays
  about as loud as the sound going in.
- In Convolver's window, a file that would play far too loud starts in Auto
  (Estimated), and choosing Manual keeps the level you were hearing.
- At Latency 0, the default, Convolver adds no processing delay. A larger
  Latency uses less processor time, and the host's delay compensation lines
  the tracks up.
- Bypass fades to the input, delayed by the latency. Where the filter sends
  some output none of its own input, as most crossovers do, or no filter
  suits the track, bypass plays silence instead.
- **Convolver cannot recognise every filter that protects a speaker driver.**
  Tick **Never play unfiltered sound**. If you can't, leave **Bypass off**
  and **Mix and Width at 100%**
  ([crossovers, Bypass and Mix](crossovers-and-bypass.md)).
- Each output's mute, trim, delay and polarity are set in the window
  ([line up speakers while listening](line-up-speakers.md)).

Contents: [settings](#settings) · [Match loudness](#match-loudness) ·
[Width](#width) · [Report filter delay](#report-filter-delay) ·
[latency and tail](#latency-and-tail) ·
[bypass](#bypass)

## Settings

Every format has the same settings, which hosts show with their other
parameters (in LV2, as [control ports](plugin-lv2.md#lv2-ports)), and
Convolver's window shows as sliders, menus and tick boxes (in
GarageBand, the window replaces the generic controls). At their
defaults Convolver plays the filter as it is, with no added delay.

| Setting and default | What it does |
| --- | --- |
| **Gain** (0 dB) | Scales the filtered signal from −100 to +24 dB, like `--gain-db`. Negative values make room for a boost. |
| **Gain mode** (Manual) | [Choose](#which-gain-mode-to-choose) between your Gain, Auto (Estimated) and Clip-safe (Static). |
| **Mix** (100% wet) | Blends filtered sound with the delayed input, from 0% to 100% filtered. Without a [dry signal](#bypass), Mix stays fully wet. |
| **Latency** (0 frames) | Trades [processing delay for lower processor use](#latency-and-tail). A change during playback leaves a short gap. |
| **[Match loudness](#match-loudness)** (Off) | In Manual, plays a reverb file about as loud as the input. |
| **[Width](#width)** (100%) | Narrows or widens the filtered stereo sound from 0% to 200%. |
| **[Report filter delay](#report-filter-delay)** (Off) | Tells the host about a delay in the filter itself so it can line up the tracks. |
| **[Filter Slot](compare-two-filters.md#switch-from-the-host-or-among-more-than-two)** | Switches between filters A to H. Reopening a comparison recalls the last selection. |

### Gain mode

- **Manual** plays Gain.
- **Auto (Estimated)** plays the filter's own estimate of how much to turn
  it down, worked out from how loud noise would come out of it, as the
  command line's `--gain-db auto` does. Music rarely clips at it, but it
  can.
- **Clip-safe (Static)** plays the gain at which no input within full
  scale can clip (up to the float rounding of the convolution), found from
  the filter's taps as [`--gain-db no-clip`](command-line.md#gain-and-attenuation)
  does. It is usually quieter than Auto (Estimated). When several paths
  nearly cancel, Convolver combines them before playback where they fit.
  If they have to play separately, Clip-safe reserves room for each path.
  Auto makes the same adjustment in dB. This can make a shared
  multichannel filter quieter.

If you expect two filters to cancel to silence, start with **Manual**
and a low gain. A tiny difference between them, including
[rounding of decimal route gains](command-line.md#gain-and-attenuation),
can play at full level in either automatic mode.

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
dropping it, **Previous** and **Next**, **Recent Filters** or
**Try an Example**. A preset that holds
only a filter, as `convolver-preset` makes, counts as a file. It never
happens for:

- a reopened project, or a preset loaded in the host or holding its own
  settings, which play as they were saved;
- **Reload** and **Auto-Reload While Window Is Open**, so once you have
  chosen Manual at 0 dB for a file, reading it again keeps your choice;
- a Gain other than 0 dB, or another Gain mode, which are your own choice;
- LV2, whose files are chosen in the host;
- a file that [Match loudness](#match-loudness) already sets the level of.

### Match loudness

Reverb files are saved at very different levels, so comparing two of them
usually means comparing how loud they are. With **Match loudness** on, each
file is turned up or down by its own amount, so that it plays about as loud
as the sound going in. Gain is then added to that and keeps its value from
one file to the next.

Convolver works the amount out from the filter, for steady noise with as much
bass as treble (pink noise), weighted as loudness meters weight it. Your music
is not that noise, so expect a file to land near your track's level, not
exactly at it. The match turns a file up by at most 24 dB.

- It works in Gain mode **Manual** only. Auto (Estimated) and Clip-safe
  (Static) already work out a gain for each filter, for another purpose:
  avoiding clipping.
- It matches a sound file loaded directly. A `.cfg` also qualifies if it
  routes the sound as a direct load would, with no gain changes or delays.
  This includes a list that keeps just that entry. In a list with several
  entries, Convolver leaves `.cfg` entries at their designed level. Check
  the level before switching between the file and a list.
- It does not stop clipping. Use Clip-safe (Static) for that.

In Convolver's window:

- Ticking it sets Gain mode to Manual and Gain to 0 dB, so the file plays as
  loud as the sound going in. A note says what they were. A filter it does not
  match keeps its Gain and Gain mode. Only a Manual Gain
  above 0 dB becomes 0 dB while a file it does match is held beside that one,
  or during a blind test, so that neither becomes that much louder.
- Clearing it in Manual moves the adjustment into Gain to keep the same level.
  If that would take Gain below −100 dB, **Match loudness stays on** to
  avoid a jump in volume. If it would take Gain above +24 dB, Gain stops
  there and the note under Gain reports the drop in level.
  During a [blind test](compare-two-filters.md#3-choose-without-knowing-which-is-which)
  with Match levels off, Gain moves so that neither filter gets louder.
- Choosing Manual while it is on keeps the level you were hearing too.

The host's own control, including in LV2, switches matching on or off
without adjusting Gain. Turn down the volume before using it.

<img src="images/window-reverb.png" alt="Windows VST3 Reverb view with Match loudness on, Manual Gain at 0 dB and Width at 100%." width="560">

Here the filter is turned down 30.2 dB before Gain. On Linux VST3, look
beside Gain mode for Match loudness and below Mix for Width.

**Which match?** Use **Match loudness** to bring a reverb close to the
input level. Use [Match levels](compare-two-filters.md#2-switch-between-them)
to bring the filters you are comparing down to the quietest for pink noise.

### Width

**Width** narrows or widens the filtered sound. At 0% both outputs play the
same sound (mono), at 100% the filter plays as recorded, and at 200% only the
difference between left and right keeps its level. The dry sound is not
changed, so a narrowed reverb can sit behind a wide track.

At 200% the part common to both channels is 6 dB quieter. Width cannot
raise the peak of the filtered pair. With Mix below 100%, the filtered
and dry signals can cancel less, so the final output can clip. Check
the output peaks again after changing Width.

Width works with two inputs and two outputs when each input feeds its
own output. Some crossovers also meet that test. **If the filter protects
a driver**, tick [Never play unfiltered sound](crossovers-and-bypass.md#stay-safe)
to disable Width. If you can't, keep Width and Mix at 100% and Bypass off.

### Report filter delay

The checkbox beside Latency is **Report filter's delay**. The host calls it
**Report filter delay**.

Some correction filters delay the sound themselves. A linear-phase filter
delays every frequency by the same time, usually half its length: 85 ms for
8192 taps at 48 kHz. Convolver cannot remove that delay, but with **Report
filter delay** on it tells the host, which then plays your other tracks later
to match. Mix and Bypass line up with the filtered sound too.

Convolver looks for a delay of up to 2 seconds that fits every significant
route from an input to an output. It ignores very quiet feeds such as dither
in an unused channel of a crossover, using the same [40 dB rule as Bypass](#bypass).
The host receives whole samples. For example, a symmetric filter with 8192
taps delays the sound by 4095½ samples and reports 4095.

Room corrections that mix delays, minimum-phase filters and
reverbs have no single delay to report. The window, the log and Copy
Diagnostics then say why, and nothing changes. With
[several filters](compare-two-filters.md) held, all that suit the track must
have the same delay, those that do not play too; **Match timing** can give them
one. The delays you set for [each speaker](line-up-speakers.md) are never
reported.

Leave it off when you play or monitor live through your host: hosts line
tracks up by delaying everything else, so all you hear comes later.

Turning it on or off during playback, or loading a filter with another delay
while it is on, leaves a short gap, as a new [Latency](#latency-and-tail) does.

### Order of the settings

The settings act on the sound in this order. Gain and Width change only the
filtered sound; the dry signal is the input, delayed by the Latency, and by the
filter's own delay while that is reported, so the two line up:

```mermaid
flowchart LR
    in["Input"]
    filter["Filter"]
    gain["Match loudness and Gain<br/>(as Gain mode sets it)"]
    width["Width"]
    dry["Input delayed by the latency<br/>(the dry signal)"]
    mix["Mix<br/>(the filtered share)"]
    bypass["Bypass<br/>(fades to the dry signal)"]
    speakers["Each speaker's delay, trim,<br/>polarity, mute and solo"]
    out["Output"]
    in --> filter --> gain --> width --> mix
    in --> dry
    dry --> mix
    dry --> bypass
    mix --> bypass --> speakers --> out
```

Where there is no dry signal, as with most crossovers, Mix stays at 100% and
Bypass fades to silence; the Mix row above and [bypass](#bypass) say when
that is. Each speaker's own settings come last, so they apply under Bypass
too. Auto (Estimated) and Clip-safe (Static) do not count them: trimming one
speaker never raises another.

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
| **Width** | Yes, in every format | Fades over 1.3 ms. Heard only with the filters [Width](#width) is for |
| **Bypass** | VST3's Bypass and LV2's `enabled` control, yes; in an Audio Unit, the host's own bypass button | Fades over 1.3 ms; in VST3 at the exact point in the block where the host puts it |
| **Gain mode** | No: choose it from the menu | Fades like Gain |
| **Match loudness** | No | Fades like Gain |
| **Latency** and **Report filter delay** | No, except in LV2 hosts built on JUCE, which automate them anyway | Leaves a short gap ([latency and tail](#latency-and-tail)) |
| **Filter Slot** | Yes, in every format: which of [several filters](compare-two-filters.md#switch-from-the-host-or-among-more-than-two) plays | Crossfades over 5.3 ms: at once to the filter heard before, otherwise after a short wait, the same in every export |
| **Status** | No: it only reports | None |

Gain, Mix and Width fade over about 1.3 ms (64 frames at 48 kHz,
128 at 96 kHz). Switching filters takes about 5.3 ms once the next filter
is ready. An idle filter may first need to
[catch up](compare-two-filters.md#switch-from-the-host-or-among-more-than-two).

The host hands Convolver audio in blocks, and Gain, Mix and Width change at
block boundaries:

- **VST3:** when a block carries several points of one of them, Convolver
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
  the short names Gain, GainMode, Mix, Latency, Bypass and Status.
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
  A preset made directly from filter files with `convolver-preset`
  holds no gain, mix or delay settings. Loading it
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
  sound different in another format until you set its settings to match.
- **LV2 hosts** save the settings in the session themselves, as they
  save `enabled`. A new Latency or Report filter delay plays a moment after you choose it, once the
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
time ([processor load](supported-workloads.md)).

## Latency and tail

Convolver adds no processing delay by default, whatever the host's
buffer size: the engine sums a filter's first taps directly, so its output
starts with the input. Delay that the filter itself contains (a delay in
its impulse response, the phase delay of a crossover or a room
correction) still plays, as it would in any convolver. Like `--block-size`
on the command line, [Latency](#settings) sets the processing delay in frames.
In the plug-in, choose 0, 64, 128, 256, 512, 1024, 2048
or 4096 frames (samples per channel). At 48 kHz, 256 frames adds 5.3 ms.
The plug-in reports this delay so the host can line the audio up. It reports the filter's own delay only when you ask for
it ([Report filter delay](#report-filter-delay)).

Zero added delay costs some processor time. Latency 256 used about a fifth
to a third less than Latency 0 for room correction and crossovers, and up to
18% less for reverbs of 30 seconds and more, whose cost is mostly in their
tail ([measurements](supported-workloads.md#latency-and-processor-time)).
These filters cost little either way, so the difference matters only when the
processor is busy.
Keep 0 when you play, sing or monitor through the plug-in, where
any delay is heard. When you only play back recorded tracks and need the
processor time, a larger Latency can save some. The host's delay
compensation then keeps the tracks lined up, but it cannot remove the delay
you hear when you monitor live input through the plug-in.
The window's [Processing time](plugin-window.md#what-the-window-shows)
line, under Technical details, shows how much of each block's time
Convolver takes at the Latency you chose. If Convolver runs late, the window
[says so](plugin-window.md#when-convolver-runs-late) and suggests a larger
Latency.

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

Even if the [Gain mode](#gain-mode) cannot find a gain and the filtered
sound is silent, Mix still lets the dry share through when available.

Some filters have no dry signal. Bypass then fades every output to silence
instead, and Mix has no effect, so the sound stays fully filtered at any Mix.
A filter has a dry signal only when both of these hold:

- It has as many inputs as outputs.
- It feeds every output from the input of the same number: output 1 from
  input 1, output 2 from input 2 and so on, whatever else it adds. An input at
  least 40 dB weaker than everything that output plays does not count.

Stereo correction and true-stereo reverb have one. Most crossovers have none,
because full-range sound can damage a tweeter; nor has a filter that swaps
channels, copies one input to several outputs or leaves an output unfed. What
counts is the filter, not the track.

**Convolver cannot recognise every filter that protects a driver.** With one,
tick [Never play unfiltered sound](crossovers-and-bypass.md#never-play-unfiltered-sound)
in the window. This also disables Width. Otherwise keep Bypass off and
both Mix and Width at 100%. [Crossovers, Bypass and
Mix](crossovers-and-bypass.md) explains the danger, the filters Convolver
misses, how to check yours, and what changed for projects saved with releases
up to 1.4.99.

### When no filter plays

Bypass and Mix then pass the input only in the first of these cases:

| Situation | Bypass and Mix |
| --- | --- |
| No filter loaded yet, on a track with as many inputs as outputs | Pass the input |
| A filter is kept but does not suit the track (Mismatch: for example another sample rate) | Silent, as after a failed load: you cannot miss the mismatch behind Mix, and a crossover never sends full-range audio. To hear the track meanwhile, switch the effect off in the host, which takes Convolver out of the signal path (see below) |
| A load failed and no earlier filter is kept: a missing or unreadable file or preset, a filter too large to save, an Ambisonic B-format file on a stereo track, a first filter or configuration list chosen through LV2's Filter parameter whose rate or channel counts do not suit the track (a restored LV2 session or preset, and VST3 and Audio Unit, keep that one as in the row above), or a project saved after such a failure | Silent: Convolver cannot tell that the failed filter was not a crossover |
| The track's inputs and outputs differ | Silent |
| The filter could not be started when the host started the plug-in (out of memory) | Silent: nothing runs to pass the input |
| **Never play unfiltered sound** is ticked | Silent |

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

### Two kinds of bypass

Only the first of these follows the rules above:

- **Convolver's own Bypass**: its Bypass parameter, the Bypass checkbox
  in the VST3 plug-in's window, and the host's bypass button in hosts that pass it on to the
  plug-in. Convolver stays in the signal path and decides what plays, as
  above.
- **Switching the effect off in the host**, or taking it offline: some
  hosts then route the track's audio around Convolver, unfiltered, to its
  outputs. Convolver cannot prevent that.

With a crossover, check in the host which kind of bypass its button uses
before relying on it.

VST3 saves bypass with the filter. Audio Unit and LV2 hosts save and restore
the bypass switch themselves (in LV2 it is the `enabled` control), so loading
a preset leaves the switch as it is.

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
