<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# The Outputs panel: design

For jrp, who settles the open choices, and for whoever then builds the panel
(TODO EDGE-20, with EDGE-9). It completes the Outputs section of the
[filter banks, Outputs and display design](2026-12-12-filter-banks-outputs-and-display.md),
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
- **Three choices wait for jrp** and shape the rest: whether Trim only cuts,
  what happens to the settings when the filter's routing changes, and whether
  Bypass is silent for every crossover. Each is drafted here as recommended
  and marked **(proposed)**. See [choices for jrp](#choices-for-jrp).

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
[choices for jrp](#choices-for-jrp)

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
([Windows](../../archive/test-results/2026-12-19-option-e-design/windows/E-560-speakers-windows.png),
[macOS](../../archive/test-results/2026-12-19-option-e-design/macos/E-560-speakers-light.png),
[eight speakers](../../archive/test-results/2026-12-19-option-e-design/windows/E-960-eight-speakers-windows.png)),
in [the window's frame](2026-12-12-filter-banks-outputs-and-display.md#layout-and-sizes):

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

- While an output is soloed, the problems area says so and offers
  **Clear Solo**: "Left treble is soloed: the other speakers are silent."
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
| **Trim** **(proposed)** | −24.0 to 0.0 dB, in steps of 0.1 | Ramps over 1.33 ms, when the value is entered, not at each key |
| **Delay** | 0 to 50 ms, in whole samples; saved in milliseconds | Crossfades from the old delay to the new over 5.33 ms |
| **Polarity** | Normal or Inverted | Ramps through zero over 1.33 ms |
| **Reset Alignment…** | One output, or all | Asks first, naming what will change, unmuting included |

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
| A wrong trim is typed | At most the level the filter gives it **(proposed)**. With a range to +12 dB, typing 12 for 1.2 would send about 12 times the power meant |
| Another speaker is trimmed or muted | No change: a setting on one output never moves another ([gain and clipping](#gain-and-clipping)) |
| The filter is revised, switched or reloaded | Its mute, trim, delay and polarity still apply **(proposed)** ([when the filter changes](#when-the-filter-changes)) |
| A load fails | Silence with no filter kept, or the filter before with its settings, as today |
| **Convolver's Bypass** or Mix below 100% | Silence for a crossover **(proposed for every crossover)**; the settings apply to whatever plays |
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

**(Proposed)** a filter also has no unfiltered signal when any of its outputs
is not fed by the input of the same number. The rule stays one function
(`filter_playback()`), so Bypass, Mix, Status and the log keep agreeing. It
costs Bypass and Mix on filters that swap or spread channels with equal
counts. It does not catch a crossover that mixes both inputs into every
output, which the guide must say. This is a fix to today's behaviour, not
part of the panel, so it goes first and alone.

## The signal path

For each output, after everything the processor does today (gain, matching,
Mix, Bypass, the crossfade between filters):

```text
today's output → delay line → × trim × polarity × mute or solo → meters → host
```

- **The delay comes first,** so that Mute and Solo act at once on every
  output instead of up to 50 ms later on a delayed one.
- **One factor for each output,** between −1 and 1 **(proposed)**. It ramps
  linearly from the value playing to its target, and a change during a ramp
  starts from the value playing. Its size never exceeds the larger of the two
  ends, so no transition is louder than both the settings it joins.
- **The present mixing loop is untouched.** With every output neutral the
  factor is exactly 1 and the delay 0, and the output is bit-identical.
- **The delay line** holds 50 ms for each output at the host's rate (2,400
  samples at 48 kHz, 9,600 at 192 kHz), allocated when the processor is
  built. It is always written, so a first delay finds real audio there rather
  than a gap. The step that builds it measures that cost against a processor
  without it; if it is more than 1% of a stereo filter's time, writing starts
  when the first setting is made.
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

**(Proposed)** they stay with their output number through every change of
filter: a reload, a chosen file, another slot, another entry of a list. When
the new filter feeds its outputs differently from the one before while
something is adjusted, a notice says so once, without stopping anything:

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

**What this replaces.** jrp decided on 12 December 2026 that settings made for
one layout are never applied to another, so that a tweeter's trim could not
reach a woofer. The rule that carried it out compared which inputs feed each
output. Adding a mono subwoofer to a working crossover changes that, so an
Auto-Reload of the revised file would have unmuted a muted tweeter, raised one
trimmed by 10 dB by those 10 dB, and dropped its delay, while music played.
The protection failed in the loud direction. Keeping the settings fails in the
quiet one, and it also removes a saved layout signature, a "held" state and
**Apply Anyway**.

## Gain and clipping

- **Trims stay out of the calculated gains (proposed).** Auto (Estimated) and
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

If jrp keeps positive trims, three parts return from the earlier design: one
combined ramp for each output's trim and gain, the Clip-safe figure that
counts positive trims, and the exception that warns when a trim raises the
unfiltered signal under Mix or Bypass.

## Saving, presets and undo

- **Saved** in CNVS version 7, in one block for the instance, whose bytes the
  filter bank design defines: for each output its name (up to 64 bytes of
  UTF-8), trim in dB, delay in milliseconds, polarity and mute. A project
  with nothing adjusted or named keeps today's version.
- **Solo is never saved.** Reopening a project plays every output that is not
  muted.
- **Restored state is applied whole,** as the other settings are: a project,
  an undo or a preset chosen in the host's own menu brings its output
  settings, neutral ones included, because most hosts give the plug-in no way
  to tell these apart and a project must reopen exactly as saved. The log names every
  output whose mute was lifted this way.
- **A preset chosen in Convolver's window** changes the output settings only
  when it holds some, as it does Gain and Mix. A filter file never does.
- **Undo.** The settings are not host parameters, so the host is told only
  that the project changed. Whether REAPER then records an undo step is
  checked in the host before the guide says anything.
- **Host automation** stays deferred, as decided on 12 December 2026.

## Delays finer than a sample

EDGE-9 asked for a fractional delay baked into the filter. **Proposed: build
whole samples, and move EDGE-9 to the deferred items** until someone's
measurement shows that the rounding matters.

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

**Proposed, as the last step:** **Save Aligned Copy…** writes a new `.cfg`
beside the original with the settings in it: each trim and polarity in the
output routes' gains, each delay added to the output delay line. It never
changes the original. It is offered when the filter came from a `.cfg` that is
still there and unchanged. A mute is written only if the user confirms it. The
window then offers to load the copy and reset the panel, so that no setting
applies twice.

A route holds a gain below 1 in one number, so a cut needs only that number to
change. The copy is checked by loading it and comparing its output with the
panel's: delays exact to the sample, levels within the rounding of the
written numbers.

## Every place it reaches

| Place | What changes |
| --- | --- |
| macOS and Windows windows | The panel and the notices |
| Linux window | [Below](#linux) |
| Response view | The effective curve includes trim, delay and polarity; a muted output is drawn faint and labelled; **Filter only** leaves all of it out |
| Status | Unchanged words. Mute and Solo are the user's choice, not a fault |
| Convolver log and Copy Diagnostics | One line for each change ("Out 5, Left treble: −2.0 dB, 22 samples, inverted") and the full list in the report |
| Host parameters and automation | None (deferred) |
| VST3, Audio Unit | The same shared settings through `HostInstance`; saved in each format's component state |
| LV2 | Applies and saves what a project or preset holds, and logs it. It has no control of its own |
| Presets, `convolver-preset` | Carries the settings of a converted preset. An option to set them is part of the Linux choice |
| `convolver`, `--inspect`, `--compare` | None: a `.cfg` already says all of this |
| `convolver-equalizer-apo` | None: it exports a filter file |
| `convolver-stream` | Its `outputs` request sets the same settings, applied together at one block (EDGE-21) |
| Convolver Doctor, library API | None |
| A new instance | Neutral. Output settings are never remembered as a default |
| Guides, A to Z index, release notes | A task page, "Line up speakers while listening"; the window page; the crossover check |

## Linux

The first Linux window
([pull request 777](https://github.com/jrp2014/convolver/pull/777)) chooses a filter and shows its status. It
ships before this panel. A project aligned on a Mac can therefore open on
Linux with a muted tweeter and no control that shows it.

- **From the first release with the panel**, the Linux window says what is
  applied ("Out 5 muted, Out 6 −3.0 dB, 22 samples") and offers
  **Reset Alignment…**. That is one line and one button.
- **The full panel** is rows of ordinary check boxes and number fields, with
  no plot, so it suits that window better than Response does.
- The words, the rules and the settings are in the shared code, so the window
  program only draws them and sends edits back.

How far Linux goes in the first release is one of the choices for jrp.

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
   Bypass, Mix, a refused load, a reload with another routing, a Latency
   change, a rate change and a restored project. The tweeter outputs never
   carry more than the filter alone gives them.
6. **One output never moves another,** in all three Gain modes.
7. **Nothing allocates** on the audio thread, and a change published during a
   call applies whole.
8. **State:** round trips, the 64 MiB limit, unknown flags and values out of
   range refused, Solo absent, projects with nothing adjusted unchanged.
9. **The windows' own tests** on macOS and Windows: names, Tab order, typed
   values, refusals, 16 outputs at 560 × 640, and Reset asking first.
10. **jrp's check:** one crossover in REAPER through the shipped example, with
    the change heard and seen on the meters.

## Steps

| Step | What | Depends on |
| --- | --- | --- |
| 0. Bypass for equal-count crossovers | The rule in `filter_playback()`, its words in Status, the log and the guide **(proposed)** | Nothing. It fixes today's behaviour |
| 1. The output stage | `HostProcessor`'s stage, the settings in `HostInstance`, saving, log and report, `convolver-stream` | CNVS 7's layout |
| 2. The panel | Both windows, the Response curve, notices, Linux's line and Reset, guides | Step 1 |
| 3. **Save Aligned Copy…** | The `.cfg` writer and its button **(proposed)** | Step 2 |

Step 1 needs nothing from filter banks except the agreed CNVS 7 layout.

## Choices for jrp

| | Choice | Recommended | Status |
| --- | --- | --- | --- |
| 1 | Trim: cut only, or up to +12 dB as decided on 12 December | Cut only, −24 to 0 dB | Asked 26 December 2026 |
| 2 | Settings when the filter's routing changes: keep them by output number, withhold them as decided, or play silence until the user chooses | Keep, with a notice | Asked 26 December 2026 |
| 3 | Bypass and Mix for crossovers with equal counts: silent, as today, or a tick box for each speaker | Silent, as a separate fix first | Asked 26 December 2026 |
| 4 | Delays finer than a sample | Not now | To ask |
| 5 | **Save Aligned Copy…** | Yes, as the last step | To ask |
| 6 | How long Solo lasts | Until it is cleared or the project is reopened, window closed or not | To ask |
| 7 | What Linux gets first | The settings in words and Reset | To ask |

**Already decided** (12 to 19 December 2026,
[decisions 9, 14, 16, 17, 19, 22 and 23](2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions)):
settings per instance; alignment stays on during Bypass; Delay 0 to 50 ms;
Mute saved, Solo not, Mute over Solo; names up to 64 bytes; the panel's name
and layout; Reset asks first; host automation deferred.
