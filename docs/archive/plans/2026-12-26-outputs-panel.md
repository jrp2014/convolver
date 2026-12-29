<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# The Outputs panel: design

> **Archived 29 December 2026 as done.** PRs #901, #913, #918 and #943 built
> it (EDGE-20). The [window guide](../../use/plugin-window.md),
> [line up speakers](../../use/line-up-speakers.md) and the
> [adapter contract](../../develop/plugin-contract.md#output-settings)
> describe it now. The full panel in the Linux window is parked as EDGE-28
> in [TODO](../../../TODO.md).

For whoever builds the panel, and for jrp, who settled its choices
(TODO EDGE-20). It completes the Outputs section of the
[filter banks, Outputs and display design](../../project/plans/2026-12-12-filter-banks-outputs-and-display.md),
whose window layout, saved state and earlier decisions it builds on. It
changes no code.

**In short:**

- **What it is for.** Someone aligning a crossover or a set of speakers
  mutes or solos one output, trims it, delays it or inverts it while music or
  a measurement plays, without editing the `.cfg` and loading it again.
- **What it is.** The window's Speakers view gains **Mute** and **Solo** on
  each row and one **Adjust** box for the selected speaker: Trim, Delay and
  Polarity. The layout is the one jrp agreed on 19 December 2026.
- **What keeps a tweeter safe.** The panel only makes an output quieter,
  later or inverted. It never routes audio, never makes a speaker louder than
  the filter does, and never drops a setting because the filter changed.
- **What jrp settled on 26 December 2026** is listed under
  [jrp's choices](#jrps-choices).

Contents: [what a user does with it](#what-a-user-does-with-it) ·
[the window](#the-window) · [each control](#each-control) ·
[speaker safety](#speaker-safety) · [the signal path](#the-signal-path) ·
[when the filter changes](#when-the-filter-changes) ·
[gain and clipping](#gain-and-clipping) ·
[saving, presets and undo](#saving-presets-and-undo) ·
[delays finer than a sample](#delays-finer-than-a-sample) ·
[keeping an alignment in a `.cfg`](#keeping-an-alignment-in-a-cfg) ·
[every place it reaches](#every-place-it-reaches) ·
[Linux](#linux) · [tests](#tests) · [steps](#steps) ·
[jrp's choices](#jrps-choices)

## What a user does with it

1. **Finds a driver.** Solos "Out 5", hears which speaker plays, and names it
   "Left treble". If nothing plays, its level bar says whether Convolver is
   sending anything.
2. **Aligns it.** Measures each driver alone with Solo, then types the delay
   and trim that the measurement gives. Inverts the polarity, looks for the
   deepest null at the crossover, and inverts it back.
3. **Listens.** Plays music, changes one value and hears it at once, with no
   gap and no click.
4. **Protects a speaker.** Mutes the tweeters before trying a new crossover.
   They stay muted through every reload until the user unmutes them.
5. **Reopens the project** next week and hears the same thing.

Someone who plays a reverb or a finished correction never needs the panel.
With nothing adjusted the output is the same, bit for bit, as without it.

## The window

The layout is the Speakers workspace agreed on 19 December 2026
([Windows](https://github.com/jrp2014/convolver/blob/v1.4.99/docs/archive/test-results/2026-12-19-option-e-design/windows/E-560-speakers-windows.png),
[macOS](https://github.com/jrp2014/convolver/blob/v1.4.99/docs/archive/test-results/2026-12-19-option-e-design/macos/E-560-speakers-light.png),
[eight speakers](https://github.com/jrp2014/convolver/blob/v1.4.99/docs/archive/test-results/2026-12-19-option-e-design/windows/E-960-eight-speakers-windows.png)),
in [the window's frame](../../project/plans/2026-12-12-filter-banks-outputs-and-display.md#layout-and-sizes):

- **A row for each output:** its name and output number, a level bar with the
  level now, the peak so far, its adjustments in words, **Mute** and
  **Solo**. The row keeps what feeds the output, as today's window shows it.
- **One Adjust box** for the selected row: Trim, one Delay box with a unit
  menu (ms or samples) and the other unit beside it, Polarity, and
  **Reset Alignment…**.
- **Above the rows:** the input's own peak, so that a recording which already
  clips is not blamed on the filter; **Reset All Peaks**, **Reset All
  Alignment…**, and **Clear Solo** while any output is soloed.
- **Not in Response.** jrp moved the selected speaker's row out of Response on
  26 December 2026 to give the graph its room (PLUG-119), so Mute and Solo are
  two clicks away there: **Speakers**, then the box. The speaker selected in
  the plot's legend is the row already selected when Speakers opens.

The view is called **Speakers**, or **Outputs** while no output has a name,
as in today's window (decision 14 of the earlier design). A name comes from
the user (**Rename Speaker…**), then from the filter's channel labels.

What cannot be missed, whichever view is open:

- While an output is soloed, the problems area says so in every view and
  offers **Clear Solo**: "Left treble is soloed: the other speakers are silent,
  in exports too." It cannot be dismissed any other way.
- While an output is muted, the Speakers button of the view bar carries a
  mark, and Details lists the muted outputs, so silence from one speaker has
  an answer in the window.
- While Bypass is on and anything is adjusted, the heading says "alignment
  still applies while bypassed".

Every control has an accessible name with its speaker ("Mute, Left treble"),
is reached by Tab, and announces its new value once.

## Each control

| Control | Range | Takes effect |
| --- | --- | --- |
| **Mute** | On or off; saved | Ramps to silence over 1.33 ms. Applies under Bypass too |
| **Solo** | On or off for any number of outputs; not saved | Every output not soloed ramps to silence. A muted output stays silent when soloed |
| **Trim** | −24.0 to 0.0 dB, in steps of 0.1 | Ramps over 1.33 ms, when the value is entered, not at each key |
| **Delay** | 0 to 50 ms, in whole samples; saved in milliseconds | Crossfades from the old delay to the new over 5.33 ms |
| **Polarity** | Normal or Inverted | Ramps through zero over 1.33 ms |
| **Reset Alignment…** | One output, or all | Asks first, naming what will change, unmuting included |
| **Never play unfiltered sound** | On or off for the instance; saved; off at first | Bypass and Mix's unfiltered share ramp to silence over 1.33 ms, after that output's own delay. Turning it off asks first |

A value outside the range is refused with the range and what to do instead.
For a positive trim: "Trim only lowers a speaker. To raise this one by 2 dB,
lower the others by 2 dB and raise Gain."

## Speaker safety

A crossover's filter is what protects its tweeters. The panel must never
weaken that, and its own changes must never be louder than what the user
last heard and accepted, unless the user asked for exactly that.

| What happens | What reaches a tweeter |
| --- | --- |
| Another speaker is soloed, or solo is cleared | Silence, or its own filtered signal at its own level. Solo mutes the others; it never bypasses the filter |
| Its polarity is inverted | The same signal at the same level. The ramp passes through silence, never above either end |
| Its delay changes | The same signal, moved. The two readings crossfade with shares that add up to 1, so the peak cannot grow |
| A wrong trim is typed | At most the level the filter gives it |
| Another speaker is trimmed or muted | No change: a setting on one output never moves another ([gain and clipping](#gain-and-clipping)) |
| The filter is revised, switched or reloaded | Its mute, trim, delay and polarity still apply ([when the filter changes](#when-the-filter-changes)) |
| A load fails | Silence with no filter kept, or the filter before with its settings, as today |
| **Convolver's Bypass** or Mix below 100% | Silence for a crossover that Convolver recognises (step 0), and for anything while **Never play unfiltered sound** is ticked; the settings apply to whatever plays |
| **The host's own bypass**, or the plug-in switched off | Whatever the host sends. It goes round Convolver, mutes included, and no plug-in can stop it. Mute's help text and the guide say so |
| The project reopens | What the project held: mutes on, no solo |

**Bypass and crossovers with equal counts.** Today Convolver decides that a
filter has no unfiltered signal only when its input and output counts differ
([bypass](../../develop/plugin-contract.md#bypass)). A stereo two-way
crossover written as 4 in, 4 out has equal counts. Measured on
26 December 2026 at `9661a1f`, with `HostProcessor`, 2.5 kHz crossover
filters and the tweeters on outputs 1 and 2: with Bypass on, a 100 Hz tone
at −6 dBFS came out of the tweeter outputs at −6 dBFS; with the filter
playing it was at −128 dBFS. With the woofers on outputs 1 and 2 the tweeter
outputs were silent, because the host sent nothing on inputs 3 and 4.

jrp decided on 26 December 2026 that a crossover plays silence under Bypass and
gets nothing unfiltered from Mix. The fix
([pull request 883](https://github.com/jrp2014/convolver/pull/883)) goes in
before this panel: a filter has an unfiltered signal only when its input and output counts
match and every output is fed by the input of its own number.

**What no rule can recognise.** A crossover that sums its inputs into every
output, or one driver's own filter (1 in 1 out, or 2 in 2 out), looks the same
as a room correction. Only the user knows. So jrp chose, the same day, a tick
box the user sets, saved with the project and shipped with this panel:
**Never play unfiltered sound**.

- **One box for the instance,** above the speaker rows. One driver's filter has
  no other speaker to tell apart, and a crossover with any driver to protect
  needs the whole of Bypass silent.
- **It is one more reason in `dry_signal_rule()`,** so Bypass, Mix, Status and
  the windows follow it together and give the reason: "you chose never to play
  unfiltered sound".
- **It covers an instance with no filter,** which otherwise passes its input.
- **It is off at first,** because Bypass is how most people compare a reverb or
  a correction with the original, and a silent Bypass that nobody chose looks
  like a fault. The crossover guide gives ticking it as its first
  step.
- **Turning it off asks first:** "Bypass, and Mix below 100%, will play the
  input unfiltered through every speaker. Don't do this with a tweeter
  connected directly." Turning it on never asks.
- **It stays on** through every change of filter, and **Reset Alignment…** does
  not touch it.
- **It cannot hold** when the host's own bypass goes round Convolver, or before
  the host has restored the project. The box's help text says the first.

## The signal path

For each output, after everything the processor does today (gain, matching,
Mix, Bypass, the crossfade between filters):

```text
today's output → delay line → × trim × polarity × mute or solo → meters → host
```

- **The delay comes first,** so that Mute and Solo act at once on every
  output instead of up to 50 ms later on a delayed one.
- **One factor for each output,** between −1 and 1. It ramps
  linearly from the value playing to its target, and a change during a ramp
  starts from the value playing. Its size never exceeds the larger of the two
  ends, so no transition is louder than both the settings it joins.
- **The present mixing loop is untouched.** With every output neutral the
  factor is exactly 1 and the delay 0, and the output is bit-identical.
- **The delay line** holds 50 ms for each output at the host's rate (2,400
  samples at 48 kHz, 9,600 at 192 kHz), allocated when the processor is
  built. It is written from the first time any setting arrives, so an
  instance that never adjusts anything does no extra work. A first delay
  starts once the line holds that much audio, at most 50 ms later, so nothing
  is missing or clicks.
- **Nothing allocates, locks or prepares a filter** on the audio thread. The
  control side publishes one complete set of settings, and the audio thread
  takes the newest at the start of a call, so several outputs changed
  together (Solo, Reset All) change at the same sample.
- **Reset** clears the delay line with the rest of the history, and settings
  apply at once with no ramp.
- **Latency** is unchanged. **The tail** grows by 50 ms while any output has a
  delay, whatever its length, so editing a delay never makes a tail the host
  has already read too short.
- **The silence flag** the host receives and the level meters are found after
  this stage, from what the host receives.

## When the filter changes

The settings belong to the instance, not to the filter or to a slot. **They
describe the speaker wired to an output**, and choosing another filter does
not rewire the room.

They stay with their output number through every change of filter: a reload, a
chosen file, another slot, another entry of a list. When the new filter feeds
its outputs differently from the one before while something is adjusted, a
notice in the problems area says so, whichever view is open. Nothing stops
playing. The notice stays until the user opens Speakers from it or resets the
settings:

> The speaker settings stay as they were: Out 5 muted, Out 6 −3.0 dB. This
> filter feeds its outputs differently, so check them. **Show Speakers**

- Settings for outputs the new filter lacks are kept and listed as "not used
  by this filter", so that going back restores them.
- "Differently" means another output count, or another set of inputs feeding
  some output. It is found by comparing the two filters at the load, so
  nothing extra is saved.
- With a trim that only cuts, keeping a setting that no longer fits can make a
  speaker too quiet, late or inverted, and the window shows why. It can never
  make one too loud.

**What this replaces.** On 12 December 2026 the rule was that settings made for
one layout are never applied to another, so that a tweeter's trim could not
reach a woofer. It compared which inputs feed each output. Adding a mono
subwoofer to a working crossover changes that, so an Auto-Reload of the
revised file would have unmuted a muted tweeter and raised one trimmed by
10 dB by those 10 dB, while music played. Keeping the settings can only be too
quiet. It also needs no saved layout signature, no "held" state and no
**Apply Anyway**.

## Gain and clipping

- **Trims stay out of the calculated gains.** Auto (Estimated) and
  Clip-safe (Static) use the filter's own figures, as today. The earlier
  design counted each output's trim in them, so trimming or muting the loudest
  output would have raised all the others: for two outputs whose bounds are
  0.5 and 0.25, `filter_gains()` gives a Clip-safe gain of +6.0 dB, and
  +12.0 dB once the first is cut by 6 dB. Someone aligning speakers one at a
  time would have been chasing a moving level.
- **Clip-safe stays true without new rules.** It keeps every filtered output
  within full scale, and a factor between −1 and 1 cannot take one over, in a
  transition either.
- **The theoretical peak** in Details stays the filter's. A speaker's own row
  shows what actually left.
- **Match levels** (EDGE-4) compares the filters without the output settings.
  They apply alike to both sides of a comparison.

## Saving, presets and undo

- **Saved** in CNVS version 7, in one block for the instance. The filter bank
  design defines its bytes, rewritten for these rules in
  [pull request 881](https://github.com/jrp2014/convolver/pull/881); they
  replace what that design said of output settings on 12 December. The block
  holds, for each output, its name (up to 64 bytes of UTF-8), trim in dB,
  delay in milliseconds, polarity and mute; and for the instance, **Never play unfiltered sound**. A project in which nothing was
  ever adjusted, named or ticked keeps today's version.
- **Solo is never saved.** Reopening a project plays every output that is not
  muted. Until then a solo lasts until it is cleared, through a closed window, a
  change of filter and a Latency change. An export made meanwhile holds only
  the soloed speakers, so the warning stays up in every view.
- **A state that holds output settings** brings them whole, as it brings Gain
  and Mix.
- **A state that holds none** leaves the instance's settings alone,
  with the notice above. Every preset made before this feature, and every one
  `convolver-preset` makes from a filter, holds none; applying "nothing
  adjusted" from it would lift a mute the moment someone picked a preset in
  the host's menu. A project opens in a new instance, which starts neutral, so
  it still sounds as saved, and a state the host marks as a session it is
  opening (VST3) always starts neutral.
- **Once anything has been adjusted** in an instance, or a state it opened
  held output settings, its state holds the settings even after they return to
  neutral, so that an undo or a preset saved then restores neutral. The one
  case left is an undo to before the first adjustment, which keeps the adjustment; **Reset Alignment…** clears it.
  jrp chose that: a protective mute comes before an exact undo.
- **A state that does not record Never play unfiltered sound** leaves the
  instance's setting as it is, whatever else that state carries, output
  settings included. So a preset that adjusts speakers never lifts or sets the
  protection. Only a new instance, or one in which a VST3 host opens a
  project, starts from the default. Once the user has set the box, or a
  state the instance opened has recorded it, every state the instance writes
  records it, ticked or not. A project opened and saved again therefore never
  loses the tick.
- **The 64 MiB check** counts the settings the instance already holds when a
  state brings none. If the filter and those settings together pass the limit,
  the preset or restore is refused before it replaces anything, with the
  sizes.
- **A state that does record a lifted mute, or the box unticked, is obeyed,**
  because the Audio Unit and LV2 cannot tell a preset from a project that must
  reopen as saved. A notice names what it lifted, and so does the log.
- **A preset chosen in Convolver's window** changes the output settings only
  when it holds some, as it does Gain and Mix. A filter file never does.
- **Undo.** The settings are not host parameters, so the host is told only
  that the project changed. Whether REAPER then records an undo step is
  checked in the host before the guide says anything.
- **Host automation** stays deferred, as decided on 12 December 2026.

## Delays finer than a sample

EDGE-9 asked for a fractional delay baked into the filter. jrp decided on
26 December 2026 to build whole samples for now, so EDGE-9 is a
[deferred item](../../project/deferred.md#longer-horizon-and-specialist-features) until
someone's measurement shows that the rounding matters.

Rounding is wrong by at most half a sample. For one driver against another:

| Rate | Largest error | At a 3 kHz crossover | Loss where the drivers meet |
| --- | --- | --- | --- |
| 44.1 kHz | 11.3 µs, 3.9 mm of air | 12.2° | 0.05 dB |
| 48 kHz | 10.4 µs, 3.6 mm | 11.2° | 0.04 dB |
| 96 kHz | 5.2 µs, 1.8 mm | 5.6° | 0.01 dB |

At an unusual 8 kHz crossover the loss is 0.3 dB at 48 kHz and 0.36 dB at
44.1 kHz. These figures are calculated: for two equal drivers whose phase
error is φ, the sum falls by cos(φ/2).

If it is built later, it belongs in the output stage and not in the filter:
a short interpolating filter on each delayed output changes while playing,
covers Bypass, and needs no new preparation for each edit. The saved delay is
already in milliseconds, so a finer delay needs no new state version.

The window always shows the delay that plays: "0.46 ms = 22 samples", not the
0.45 typed.

## Keeping an alignment in a `.cfg`

An alignment found in the panel lives only in that project. The same crossover
often runs elsewhere too, in a player that reads the `.cfg`.

**Save Aligned Copy…**, the last step, writes a new `.cfg` beside the original
with the settings in it: each trim and polarity in the output routes' gains,
each delay added to the output delay line. It is offered when the filter came
from a `.cfg` that is still there and unchanged. A mute is written only if the
user confirms it.

- **The original is never overwritten,** and neither is any other file: the
  save dialog refuses an existing name.
- **An alignment never applies twice.** **Use the Copy** loads it and returns
  Trim, Delay and Polarity to neutral in one step; names, mutes and
  **Never play unfiltered sound** stay. The output stage comes after the
  crossfade between filters, so an ordinary crossfade would play the old
  filter without its trims for a few milliseconds. This one change therefore
  fades to silence, swaps the filter and the settings together, and fades in.
  If the user chooses the copy by hand instead, Convolver finds that it equals
  the filter before with the present settings written in, and does the same
  with a notice. Where **Use the Copy** would be refused, so is this: what
  plays stays, and the notice gives the reason and the way on, a copy of each
  filter or **Reset Alignment…** first.
- **Every loaded filter keeps the gain it was playing at,** the version kept
  for Before and Now included. The trims are now in the filter, so its own
  calculated gains differ: cut every output by 6 dB, and Clip-safe would raise
  the copy by the same 6 dB. In Auto or Clip-safe, taking over the copy
  therefore sets Gain mode to Manual and Gain to the gain that was playing, as
  changing to Manual does (PLUG-119). The note under Gain says so ("Gain is
  Manual at −3.0 dB, the level you aligned at. Clip-safe would play the copy
  6.0 dB louder."). Full-scale input still cannot clip where it could not
  before.
- **Gain is shared, so one value alone could make the other filter louder.**
  Convolver first notes what each filter plays at: its Gain mode's gain, its
  own offset and any **Match levels** reduction. Gain becomes the highest of
  these, and each other filter keeps the rest as its
  [own offset](../../project/plans/2026-12-12-filter-banks-outputs-and-display.md#level-matching-and-blind-mode),
  a reduction that version 7 already saves. With A at −6 dB and B at −12 dB in
  Clip-safe, Gain becomes −6 dB and B's own offset −6 dB, so B still plays at
  −12 dB. **Match levels** is turned off if it was on, because it would work
  new levels out from the copies; the levels it gave are kept, the notice says
  so, and ticking it again matches the copies afresh. In Manual with no
  matching, nothing changes.
- **If any filter's gain cannot be kept, nothing changes.** Where Gain's range
  (−100 to +24 dB) or an own offset's (−200 to 0 dB) cannot hold one of them,
  **Use the Copy** is refused and says which filter and why.
- **Unfiltered sound loses the alignment,** because it is now in the filter.
  Where some of it is playing, with Mix below 100% or with **No filter** as a
  side of the comparison, the copy cannot sound the same, so **Use the Copy**
  is not offered. The save itself still is.
- **With two filters loaded** (EDGE-4) the panel applies to both, so one copy
  would leave the other side unaligned. **Use the Copy** then needs a copy of
  each, and offers to save both.
- **The copy is checked** by loading it and comparing its output with the
  panel's: delays exact to the sample, levels within the rounding of the
  written numbers, in every Gain mode. The `.cfg` reader cuts a delay down to
  whole samples, so each is written as a number that reads back as the sample
  count playing.

A route holds a gain below 1 in one number, so a cut needs only that number to
change.

## Every place it reaches

| Place | What changes |
| --- | --- |
| macOS and Windows windows | The panel and the notices |
| Linux window | [Below](#linux) |
| Response view | The effective curve includes trim, delay and polarity; a muted output is drawn faint and labelled; **Filter only** leaves all of it out |
| Status | Mute and Solo do not change it: they are the user's choice, not a fault. A silent Bypass gives **Never play unfiltered sound** as its reason |
| Convolver log and Copy Diagnostics | One line for each change ("Out 5, Left treble: −2.0 dB, 22 samples, inverted") and the full list in the report |
| Host parameters and automation | None (deferred) |
| VST3, Audio Unit | The same shared settings through `HostInstance`; saved in each format's component state |
| LV2 | Applies and saves what a project or preset holds, **Never play unfiltered sound** included, and logs it. It has no control of its own |
| Presets, `convolver-preset` | Carries the settings of a converted preset. An option to set them is part of the Linux choice |
| `convolver`, `--inspect`, `--compare` | None: a `.cfg` already says all of this |
| `convolver-equalizer-apo` | None: it exports a filter file |
| `convolver-stream` | Its `outputs` request sets the same settings, applied together at one block (EDGE-21) |
| Convolver Doctor, library API | None |
| A new instance | Neutral. Output settings are never remembered as a default |
| Guides, A to Z index, release notes | A task page, "Line up speakers while listening"; the window page; the crossover check |

## Linux

The first Linux window
([pull request 777](https://github.com/jrp2014/convolver/pull/777)) chooses a
filter and shows its status. It ships before this panel. A project aligned on a Mac can therefore open on
Linux with a muted tweeter and no control that shows it.

- **From the first release with the panel**, the Linux window says what is
  applied ("Out 5 muted, Out 6 −3.0 dB, 22 samples") and offers
  **Reset Alignment…**. It also has the **Never play unfiltered sound** box,
  because a setting that protects a speaker must be within reach wherever
  Convolver has a window.
- **The full panel** is rows of ordinary check boxes and number fields, with
  no plot, so it suits that window better than Response does.
- The words, the rules and the settings are in the shared code, so the window
  program only draws them and sends edits back.

The line, the button and the box come first, and the full panel is the next
step of the Linux window. They are
[built as this](../../project/plans/2026-12-22-linux-plugin-window.md#the-speakers-in-the-small-window),
the button with the name it has in the other windows, **Reset All
Alignment…**.

## Tests

The output is checked against an independent double-precision calculation, as
the engine's is.

1. **Neutral is today's output**, bit for bit, on every existing processor
   test.
2. **Each setting is exact:** trim and polarity to float rounding, delay to
   the sample, at 44.1, 48, 96 and 192 kHz and callbacks of 1 to 4,096 frames.
3. **No transition is louder than its ends:** full-scale input, every pair of
   settings, a change in the middle of a ramp, a crossfade between filters and
   a gain change at the same time.
4. **No click:** the largest step between samples in each ramp stays within
   the ramp's own slope.
5. **Tweeter cases,** with a tone below the crossover: solo, mute, polarity,
   Bypass, Mix, **Never play unfiltered sound** with and without a filter, a
   refused load, a reload with another routing, a Latency
   change, a rate change and a restored project. The tweeter outputs never
   carry more than the filter alone gives them.
6. **One output never moves another,** in all three Gain modes.
7. **Nothing allocates** on the audio thread, and a change published during a
   call applies whole.
8. **State:** round trips, the 64 MiB limit, unknown flags and values out of
   range refused, Solo absent, projects with nothing adjusted unchanged; a state
   without output settings, or without the box recorded, leaves both alone; a
   project that holds them, opened and saved again untouched, still does.
9. **The windows' own tests** on macOS and Windows: names, Tab order, typed
   values, refusals, 16 outputs at 560 × 640, and Reset asking first.
10. **Save Aligned Copy…:** the copy sounds as the panel did, in all three
    Gain modes, with every output cut by the same amount and with only the
    loudest cut; with two filters whose calculated gains differ, each plays at
    the gain it had, with **Match levels** on and off, and a gain that cannot
    be kept refuses the change whole; the original keeps its bytes, and an
    alignment never applies twice, whichever way the copy is loaded, nor is it
    missing for a moment while the copy takes over.
11. **jrp's check:** one crossover in REAPER through the shipped example, with
    the change heard and seen on the meters.

## Steps

Built: every step.

**Where the panel differs from this page** as built:

- The input's own peak is a line of words under the summary, without a bar.
- **Reset All Peaks** kept today's name, **Clear Peaks**.
- A speaker is named in a **Name** box in Adjust, not by a **Rename
  Speaker…** dialog.
- While Speakers is open, a solo is said in the line under Adjust, not in the
  problems area, so that soloing one speaker after another moves no box from
  under the pointer. **Clear Solo** and the reset buttons are always there,
  grey when they have nothing to do, for the same reason.
- The words while bypassed are at the end of the filter's line: "The alignment
  still applies while bypassed."
- **Save Aligned Copy…** is in the Choose Filter menu, with what else is done
  to the filter's file: Speakers' row of buttons has no room for it in the
  smallest window.
- A mute is never written into the copy, not even when confirmed: a `.cfg` has
  no gain of 0 and no mute. The message after saving names what is muted.
- With two filters loaded, using a copy is refused, with the way on (keep one
  filter alone), instead of saving a copy of each. So no other filter's gain
  has to be kept, and **Match levels** is off when it happens.
- **Use the Copy** is always offered after a save. Where it cannot sound the
  same, it is refused as any file is, with the reason and the way on.
- One notice, above the rows, says that the settings went back to neutral and
  what Gain is now; nothing more is written under Gain.
- A chosen configuration list, or preset of two filters, that holds the copy is
  refused, as its other filters may need the settings. One that arrives from
  the host's own preset menu is not recognised, and the settings stay.
- LV2 refuses the copy beside the settings it holds, because its host cannot be
  given a new Gain. It plays the copy in a new instance.
- The Linux window has no **Save Aligned Copy…** until it has the panel; a copy
  chosen there is recognised as elsewhere.
- The rows' words can no longer be selected; Copy Diagnostics has them.

| Step | What | Depends on |
| --- | --- | --- |
| 0. Nothing unfiltered from a crossover | The Bypass and Mix fix, a pull request of its own | Nothing. It fixes today's behaviour |
| 1. The output stage | `HostProcessor`'s stage, the settings in `HostFilter`, saving, log and report, `convolver-stream` | CNVS 7's layout, agreed and independently reviewed |
| 2. The panel | Both windows, the Response curve, notices, Linux's line, Reset and box, guides | Step 1 |
| 3. **Save Aligned Copy…** | The `.cfg` writer and its button | Step 2 |

Step 1 needs nothing from filter banks except the agreed CNVS 7 layout.

## jrp's choices

All on 26 December 2026:

| Choice | Decision |
| --- | --- |
| Trim | Only cuts, −24 to 0 dB (was up to +12 dB) |
| Settings when the filter's routing changes | Kept by output number, with a prominent notice (were withheld) |
| Bypass and Mix for a crossover | Nothing unfiltered; a fix of its own, first |
| Filters Convolver cannot recognise as a crossover | A **Never play unfiltered sound** box, saved with the project |
| That box's default | Off, asking before it is turned off. Told to jrp as going ahead unless he objects |
| A preset or undo without output settings | Leaves the present ones alone, with a prominent notice |
| Delays finer than a sample | Not now; the saved format has room |
| **Save Aligned Copy…** | The last step; never overwrites the original or applies an alignment twice |
| Gain when the copy takes over | Manual, at the gain that was playing. Every loaded filter keeps its own gain, or the change is refused |
| How long Solo lasts | Until it is cleared or the project reopens, with a warning in every view |
| What Linux gets first | The settings in words, Reset and the box, then the full panel. Told to jrp as going ahead unless he objects |

**Already decided** (12 to 19 December 2026,
[decisions 9, 14, 16, 17, 19, 22 and 23](../../project/plans/2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions)):
settings per instance; alignment stays on during Bypass; Delay 0 to 50 ms;
Mute saved, Solo not, Mute over Solo; names up to 64 bytes; the panel's name
and layout; Reset asks first; host automation deferred.
