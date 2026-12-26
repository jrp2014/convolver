<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Filter banks, an Outputs panel and the filter display: design

For whoever builds these features, and for jrp, who approved the design's
direction on 12 December 2026 with qualifications that this version
includes ([his decisions](#jrps-decisions)). It answers three requests jrp
made on 12 December 2026, posted in the project's discussion rather than in
the repository:

- his review "Convolver: what makes it worth installing?", which asked to
  show what a filter does (EDGE-2) and to compare the previous filter with
  the one Auto-Reload replaced (EDGE-4);
- his follow-up asking for an interface that is professional and works
  well, "not cyberpunk candy for kids", and his review of the whole-window
  mock-ups that evening: the window should **help someone make a listening
  decision**, with the measurements supporting that decision;
- his study of BruteFIR's users, which ranks first **selectable filter
  banks with level-matched comparison** (EDGE-4 with VST3-2), second
  **individual output mute, solo, trim and delay** (EDGE-20, building on
  PLUG-10's meters), third the display (EDGE-2), and adds a
  **processing-time display** (EDGE-23) further down. That study replaces the
  narrower A/B design of this plan's first draft: the comparison of a
  reloaded filter with its previous version is now one use of a bank.

The design was written against `main` at `84b20c5` (1.3.3), which has
jrp's new order and the new items (pull request #639), and checked again
against 1.3.19 (13 December 2026), by which #633 (window keyboard
access), #634 (background file checks), API-1 (#629, engine internals kept
private) and PLUG-29 (#636, the Recent list out of the log folder) had
merged and #637 had closed unmerged.

**Where it stands (26 December 2026).** The window (PLUG-101, PLUG-102,
PLUG-110), the Response view (EDGE-2) and the processing time (EDGE-23)
are built. The engine for comparing two to eight prepared filters is on
`main` as a private class (`portable/comparison.cpp`, pull request #721),
which no plug-in uses yet. What remains of the banks is
[phased delivery](#phased-delivery)'s steps 2 to 4, brought up to date on
that day, with [what is still with jrp](#still-with-jrp).

**In short:**

- **What the window is for.** One window that gains detail as it grows,
  with the listening decision always at its centre: which correction,
  which space, whether a change helped. Measurements support that decision
  and never replace it. Every interpretation keeps
  apart **what Convolver measured**, **what it might mean audibly** and
  **what the listener can try next**, and never claims what a filter alone
  cannot show, such as a room's resonance or whether a correction
  succeeded ([what the window says](#what-the-window-says)).
- **Filter banks.** An instance can hold up to eight filters, slots **A**
  to **H**, each a filter file, a `.cfg` or a configuration list with its
  own sample-rate variants; one plays. Banks choose between *treatments*
  (original correction, revised, quiet listening, cinema, an uncorrected
  reference); configuration lists keep choosing the variant for the
  *format*, and the two stay separate. A bank of one slot is today's
  instance, so nothing changes for anyone who does not add a slot; a bank of
  two gets a one-click switch between them.
- **Switching.** Both filters of a comparison run all the time, so a switch
  never leaves a hole. From the window at once; from host automation, VST3
  program changes and an LV2 port only for a bank whose every slot is
  prepared inside the load, so that a host-driven switch lands where the
  format allows (the sample on VST3) and the same in every render, a bounce
  included. Whether a bank qualifies follows from its sizes alone, never
  from how busy the machine is, and a host switch is never late: one the
  bank cannot honour is refused and explained.
  Every switch uses the existing crossfade. **Match levels**, on from the
  moment a second filter is added, turns the
  louder slots down to the quietest one's loudness, by the K-weighted
  measure jrp chose for EDGE-14, never up; **Match timing** lines up two
  filters that delay the sound by different amounts; **Blind** hides which
  slot plays.
- **The previous version, kept.** When Auto-Reload replaces the playing
  filter, the version before is kept beside it, so the user can compare
  **Before (19:42)** and **Now (19:47)**, matched and blind if they like,
  then **Keep Before** or **Keep Now**; no slot letters appear unless the
  user has added a second filter. Each later save replaces Now and never
  Before; only a blind round pauses Auto-Reload. A slot the user marks as the **uncorrected
  reference**, which keeps the crossover, is the natural partner for a
  correction, and **No filter** is one wherever Bypass is safe, never for
  a crossover.
- **Recall.** A project reopens sounding exactly as it did when saved,
  whichever version was selected, comparison included.
- **Speakers panel** (the Outputs panel). The window's Output meters become a compact table with,
  for each output, its live level, its **peak so far** in dB below
  clipping, what has been adjusted, **Mute** and **Solo**, and one editing
  line for the selected output's **Trim**, **Delay** and **Polarity**, applied after the filter, ramped so that nothing clicks, never
  letting unfiltered audio reach a crossover's driver, and kept with
  their output number whatever filter plays.
- **The display.** The centre of the window, with **Impulse**, **Frequency**,
  **Phase**, **Decay** and **Routing** views of each input-to-output
  response as each speaker receives it (speaker settings and matching
  included, with **Filter only** for the design alone), the crossovers and
  the largest difference labelled on the plot, a plain interpretation of
  the selected speaker under it, a precision cursor on demand (keyboard
  and screen reader included) and macOS Audio Graphs, computed in double precision on a background thread
  and checked against a direct DFT. `--inspect --response` gives the same
  data on the command line.
- **Processing time** under Technical details: Convolver's own time per
  callback against the time the host allows, as figures, with a plain
  caution that the host and the device are not measured.
- **The window** (jrp's Option E). "Listening is the default activity.
  Analysis is available when wanted. Calibration is available when
  needed. Problems are impossible to overlook." The compared pair is the
  main control under the question "Which correction do you prefer?": the
  playing slot shown as playing, the other with its own Play button and a
  separate Compare with… menu to choose another slot without switching. The
  plot takes most of the space and follows the selected speaker; one
  finding and one suggestion sit under it; problems appear as exceptions
  in a bounded area that never hides one, not a permanent checklist; the
  plot, the speakers' calibration and the technical details each have a
  workspace (Response, Speakers, Details), and the selected speaker keeps
  one row in Response; playback controls stay at the bottom. 560 × 640
  points is the complete window; 760 × 680 adds a larger plot and
  precision controls; 960 × 680 a wider plot; where both fit, the user
  can put Speakers beside Response, a remembered choice
  ([the window](#the-window)).
- **Look.** A measurement instrument, not a product skin: native controls,
  system colours, a plain plot with a hairline grid and engineering scales
  ([visual style](#visual-style)), adopted throughout the window.
- **Delivery.** The whole window's design validated with native
  mock-ups first, then today's window rebuilt to it with nothing else,
  then the steps of [phased delivery](#phased-delivery). The audio
  path gains three things, each bit-identical while unused: a second
  filter running beside the one that plays, each with its own matching gain,
  prepared slots switched by the audio thread, and
  an output stage. The saved state gains one new version, CNVS 7, for the
  bank and the output settings together, written whenever the state holds
  anything an earlier version cannot.

Contents: [the gate](#the-gate) · [filter banks](#filter-banks) ·
[level matching and blind mode](#level-matching-and-blind-mode) ·
[the outputs panel](#the-outputs-panel) ·
[the filter display](#the-filter-display) ·
[processing time](#processing-time) · [the window](#the-window)
([what it says](#what-the-window-says), [the comparison](#the-comparison),
[exceptions](#exceptions), [layout and sizes](#layout-and-sizes)) ·
[visual style](#visual-style) · [accessibility](#accessibility) ·
[memory and the saved-state limit](#memory-and-the-saved-state-limit) ·
[phased delivery](#phased-delivery) · [deferred](#deferred) ·
[still with jrp](#still-with-jrp) · [risks](#risks) · [jrp's decisions](#jrps-decisions)

## The gate

Every EDGE item passes the edges plan's
[gate](2026-11-06-edges-over-other-convolvers.md#before-an-item-starts)
before it starts.

| Gate | Filter banks (EDGE-4, VST3-2) | Outputs panel (EDGE-20) | Display (EDGE-2) |
| --- | --- | --- | --- |
| A reproducible Convolver limitation | An instance holds one filter or one list; Auto-Reload discards the version it replaces; checked on `main` | Output gain, delay, polarity and mute exist only in a `.cfg`, so each change is an edit and a reload; checked on `main` | The window and `--inspect` give rate, channels, length and peak, never the response |
| An affected intended workflow | Room correction switched from the listening chair (BruteFIR users since 2011, in jrp's study); designing a filter with Auto-Reload on | Aligning and measuring a crossover's drivers (BruteFIR users, 2025) | Checking a correction or a reverb before playing it |
| A measurable acceptance criterion | A switch, from the window or the host, plays the other slot after the crossfade with no gap, host-driven at the precision its format allows and the same in a real-time and an offline render; matched slots within 0.1 dB | Each control's effect is exact (gain to the bit, delay to the sample, polarity exact) and every control at its neutral value leaves the output bit-identical | The analysis matches a direct double-precision DFT ([computing the analysis](#computing-the-analysis)) |

## Filter banks

### What a bank is

A bank is an ordered set of up to eight **slots**, lettered **A** to **H**.
Each slot holds what an instance holds today: one filter file, `.cfg` or
configuration list, with the files it was read from, and a name the user
can edit (the file's name until they do). One slot **plays**. A slot's
letter is its identity: removing a slot empties it and leaves every other
slot's letter, so automation and program changes that chose C still choose
the same filter. A configuration list inside a slot still chooses its entry for
the host's rate and channels, as EDGE-1 does; the bank chooses between
slots, never between formats. A switch to a slot that does not suit the
host is refused; if the host's format changes so that the playing slot no
longer suits it, it plays the same Mismatch silence as an unsuited filter
does today.

A bank of one slot is today's instance, and the window never mentions
slots, letters or banks to a user who has one filter (jrp, 13 December
2026): no comparison buttons, no Match levels or Blind, no slot items in
Choose Filter's menu, just the filter's name, a plain sentence of what it
does, the plot and the speakers. Choose Filter's menu holds today's items
and one more, **Compare With Another Filter…** ("Adds a second filter, so
you can switch between them"). Unless the Speakers panel has been changed,
the saved state is today's, so nothing changes for a user who never adds a
filter. The one place a letter can show is the host's own parameter list,
which cannot change with the bank: the Filter Slot parameter's value there
reads the filter's name ("A · Living room 48k"). Auto-Reload's
[Before and Now](#auto-reload-keeps-the-version-before) is a comparison of
versions, not of slots, so it shows no letters either. A bank of two filled
slots, the commonest comparison, is shown as the two sides of the
[comparison](#the-comparison), so one click on the other side switches.

**Building one.** **Compare With Another Filter…** opens a file dialog;
the chosen filter becomes slot **B**, named after its file, and the first
filter becomes **A**, named after its own; B does not play until its
button is pressed. Only then does the [comparison](#the-comparison)
appear, with a one-time line under it: "Two filters are loaded: A and B.
Click either to hear it." From step 4 it adds "The host can switch them
too, with Filter Slot." **Match levels** is ticked as the second filter
arrives, and where that turns the playing filter down the line says so ("A
now plays 1.1 dB lower, to match B").
From two slots on, Choose Filter's menu holds **Add Filter to Compare…**,
**Replace This Filter…** (today's Choose File…, for the playing slot),
**Rename…**, **Mark as Uncorrected Reference** and **Remove** (which
empties the slot; the others keep their letters). Removing down to one
filter returns the window to the single-filter view. On the command line,
`convolver-preset` gains a way to write a preset holding a bank, so LV2
users, who have no window, can build one too: `--bank`, with a repeatable
`--slot LETTER=FILE` (jrp, 13 December 2026), leaving every single-filter
command as it is:

```sh
convolver-preset --bank --slot A=reference.cfg --slot B=corrected.cfg --name "Living room" comparison.vstpreset
```

**The uncorrected reference.** The user can mark one slot as the
uncorrected reference: a filter that keeps the crossover and the speaker
alignment but no room correction, which only its author can know. While a
slot is so marked it is the default partner for the playing correction
([the comparison](#the-comparison)), so hearing the system without
correction is one click on its side, matched when **Match levels** is on;
there is no separate Hear Without Correction button. The mark is refused for a slot
whose speaker layout (output count and speaker names) differs from the
others', since it could not then be the same system without correction,
and the window says what Convolver cannot check: "D is marked as the
reference: no room correction, crossover kept." Without a mark Convolver
makes no such claim.

**No filter.** **Compare With Another Filter…** has a second choice, **No
Filter**, so that "is this better than nothing?" needs no file and is asked
at matched levels, which Bypass cannot do. It is a slot named **No filter**
that plays the input as Bypass does, delayed by the Latency and untouched by
Gain, Gain mode and Mix, and turned down only by **Match levels**.

- **One rule decides where it is safe**, the one that decides whether
  Bypass plays anything, checked against the other filter of the pair. It is
  the corrected rule that the crossover fix (pull request 883)
  puts in one place: a filter has a dry signal only with as many outputs as
  inputs and every output fed by the input of its own number. Where it has
  none, **No Filter** is dimmed and says why ("Not for a crossover:
  unfiltered sound could reach a tweeter."), and the host cannot choose it.
  In a preset or a restored project that holds the two together it is kept
  but unavailable, and silent if it is the one that plays, never unfiltered.
- **What that rule cannot see.** A crossover that sums its inputs into every
  output, or one driver's own filter, looks like a room correction, so No
  filter would send it full-range sound, as Bypass does. The **Never play
  unfiltered sound** tick box, which ships with the Outputs panel, closes
  that for both: with it ticked No Filter is unavailable too. Until it
  ships, choosing **No Filter** says that the speakers will get unfiltered
  sound.

### Switching

The window and the host switch the same way: both filters of the pair run
all the time, and a switch is a 5.33 ms crossfade between two filters that
have already heard the music.

**Never by replacing the filter.** The design of 12 December 2026 switched
from the window by loading the other slot's filter again, as Choose File…
replaces a filter. That leaves a hole in the sound: a replacement warms up
for one Latency block, not for the filter's own length, so a filter fades in
before it has heard what its output depends on. Measured on 26 December
2026 on `main` at `9661a1f`, with steady noise at 44.1 kHz and Latency 0,
switching between two copies of the same filter, whose level should not
change at all:

| Filter | Replaced, as Choose File… does | Within a running pair |
| --- | --- | --- |
| Room correction, 65,536 taps (`historical/Media/Filter.wav`) | Falls by 46 dB; within 3 dB again after 30 ms | No change |
| Reverb, 6.4 s (`historical/Media/iR_cathedral.wav`) | Falls by 17 dB; within 3 dB again after 420 ms | No change |
| Linear phase, 65,536 taps, one tap at the centre | Silent for about 740 ms | No change |

(The lowest 10 ms level against an uninterrupted processor.) jrp's rule of
19 December 2026 is that a wait is acceptable and a gap in the music is
not, so no switch in a comparison is ever a replacement.

**In the processor.** `HostProcessor` gains a second place beside the
filter that plays, the **partner**, and takes over what
`PreparedComparison` does, whose tests then drive `HostProcessor`; the
private class goes, so there is one implementation.

- Adding, replacing or removing the partner never touches the engine that
  plays, so its tail rings on. A partner is prepared off the audio thread
  and handed over as a replacement is today.
- Both engines get every input sample at the same Latency. Each keeps its
  own gain, matching offset and dry signal, and the crossfade carries each
  one's own, Mix's dry share included.
- A partner that has not yet heard its full declared tail is still warming
  up. Pressing **Play** on it then waits for the rest, says so ("Playing D
  in 0.8 s"), and never fades early. With two filters that can only happen
  just after one was added or replaced.
- **A restore that holds the pair that is running** (a host's undo of a
  switch, or of any setting) keeps both engines and only selects, by
  extending the check that lets a filter play on today (`keep()`, PLUG-38)
  to the pair. A restore that holds other filters is a replacement, with the
  wait above.
- With one filter there is no partner: one engine, today's cost and a
  bit-identical output, except while a replacement waits. One engine more
  runs during that wait, so three where Now is replaced beside Before, and
  `HostProcessor` has a third place for it.
- A selection is one atomic value the audio thread reads at the start of
  each call. From step 4 the Filter Slot parameter sets the same value, at
  its own sample.

**Every replacement waits for the new filter** (jrp, 26 December 2026),
because the same hole opens today whenever Choose File…, Reload,
Auto-Reload or a preset replaces a filter while audio plays. The new filter
is prepared and accepted as today, then hears the music silently while the
old one plays on at full level, and the 5.33 ms crossfade follows. This is
the first pull request of step 2 and useful before any bank exists.

- **How long.** The new filter's whole declared tail or 3 seconds, whichever
  is shorter, counted in samples and fixed when it is prepared. A
  65,536-tap correction at 44.1 kHz changes after 1.5 s with no drop. It is
  installed at once, as today, when nothing has been processed yet, when the
  host is stopped and resets, when what plays is already silent, and when
  the host opens a project (`HostRequestKind::session`), so nothing of one
  project is heard in the next.
- **A reverb longer than 3 seconds** fades in with the part of its tail
  that 3 seconds of music has built, and the rest fills in as it plays on.
  Calculated for steady sound and an even decay, a reverb that falls by
  60 dB in 5 s then starts at its full level with only what lies 36 dB down
  missing; at 10 s it starts 0.1 dB low, and at 20 s 0.6 dB low.
- **It says so.** The filter's name changes at once to the one accepted,
  which is also the one a save holds, with "plays in 1.4 s" beside it until
  it does. Status and the log name both moments.
- **The newest request wins.** Another file or another save during the wait
  replaces the one waiting, which is never heard, and starts a wait of its
  own; the filter that plays goes on. Saves closer together than the wait
  therefore hold the change back until they pause, rather than let one in
  before it is ready. A request that arrives during the crossfade waits for its 5.33 ms.
- **The filter that plays can be stopped at once**: Bypass and Mute act on
  what is heard, as always, and never wait.
- **A Latency or sample-rate change** rebuilds the processor as today and is
  no replacement.

Its row in the contract's
[scope of each change](../../develop/plugin-contract.md#scope-of-each-change):

| What | A slot switch |
| --- | --- |
| Settings and bypass | Unchanged |
| The filter already playing | Keeps running as the partner |
| A slot that does not suit the host | Refused; its button is unavailable beforehand and says why |
| Files and name | The slot's own, so Auto-Reload watches what plays |
| Meters and fault count | Start afresh, as after every accepted load |
| Log | One line ("Slot C, Quiet listening.cfg, plays") |

**What it costs.** Two filters take twice the processor time of one for as
long as both are loaded, whether or not anyone is switching: 7.2 µs in
place of 3.5 µs of each 1,333 µs for a stereo correction, and 15.3 in place
of 7.5 µs for a 30 s stereo reverb, on an M5 Max at 48 kHz and 64 frames
([measurements](../../develop/fft-measurements.md#continuous-ab-comparison)).
Processing time in Details shows it, and removing the second filter ends
it.

**From the host: prepared slots.** A host switches through a parameter,
which arrives on the audio thread, often in a bounce that runs faster than
real time. A switch that waited for preparation would land later in a fast
bounce than in playback, so the same project could render differently. So
host switching is offered only for a bank whose every slot is **prepared
inside the load** that restores or builds it:

- `HostProcessor` will hold a prepared engine per slot. The private
  processor feeds the playing filter and its partner the same input
  continuously. All other slots stay idle. Within the pair a selection
  starts a 5.33 ms crossfade without resetting either engine. Only a new
  partner needs [warm-up](#what-switching-sounds-like). Neither engine
  allocates, locks or does I/O on the audio thread.
- Reset marks stage history stale. Each input and output delay line
  resets in constant time by counting how many more samples to read as
  zero. Reset still clears output rings, recent input and direct tap
  history. Only banks of three or more can replace a partner. For those
  banks the private processor limits clears to 1 MiB per slot, separately
  from the bank's memory budget. Step 4 measures the reset
  and both engines running together against the shortest callback
  before fixing the limit for host switching.
- Every slot is prepared in the load, so a render started the moment a
  project opens finds them ready, and the pair that runs from its first
  sample is the saved one ([saving](#saving)), so the first switch waits
  the same in every render. There is no later preparation that a
  switch could overtake: a slot is either prepared when the load is
  accepted or not offered to the host at all.
- **Which banks qualify follows from their sizes alone.** Host switching
  is on for a bank of two or more slots whose prepared memory, computed
  from each slot's length, paths and channels and the Latency by the same
  closed form as the [memory table](#memory-and-the-saved-state-limit),
  is within a budget, and whose taps (every path of every slot) are within
  the largest workload the [load-timing limits](../../develop/load-timing.md)
  cover (100 ms for filters up to 10 s, 250 ms for 30 s), so the load stays
  within them. Both are fixed constants, so a bank qualifies or not the
  same way on every machine and at every moment, never because of how busy
  the machine is or how long a load took. The budget starts at 256 MiB
  (jrp, 13 December 2026); step 4 measures preparation time, memory and the
  worst-case switching cost for banks at the limits and fixes both
  constants before host switching ships. Larger banks keep switching from
  the window. A bank of room corrections
  fits easily (a 65,536-tap correction prepares in about a millisecond and
  takes a few MiB). Two 30 s true-stereo reverbs at 48 kHz fit the
  memory budget. The private processor matches them in full, but their
  [preparation time](../../develop/fft-measurements.md#preparing-matched-reverbs)
  exceeds 250 ms on the M5 Max: 484 ms for stereo and 872 ms for true
  stereo, nearly all of it the loudness figure. Step 2 computes that figure
  with the Response view's transform, which took 98 and 179 ms in the same
  measurement, and saves it with the filter, so a project that reopens
  measures nothing. Host switching still needs load qualification.
- **A bank that does not qualify** says so in the comparison and the Status,
  with the sizes ("Host switching is off: this bank's prepared filters
  would need 340 MiB, and at most 256 MiB is prepared for host
  switching"). The window still switches it: the pair always runs, and
  **Compare with…** prepares a new partner and warms it up while the
  playing filter carries on.
- Each prepared slot's Gain-mode figures (Estimated, Clip-safe) and its
  loudness for level matching are found in the same load, so neither a
  switch nor ticking **Match levels** ever waits for a figure; the
  qualifying sizes count that work. Since PLUG-87 the estimate is in
  closed form, a pass over the taps like the bound.
- A Latency or sample-rate change rebuilds the processor, preparing every
  slot again with its figures, and a list in a slot chooses its entry for
  the new rate. A slot with no entry for the host's format is unavailable;
  the others stay switchable.

**Where a host switch lands.**

| Format | Precision |
| --- | --- |
| VST3 | The sample: `process()` already splits a host block at bypass changes, and splits at a slot change the same way |
| Audio Unit | The render call: today's adapter reads parameters once per render (`GetParameterRT`); the sample needs the Audio Unit's scheduled parameter events, a piece of work of its own |
| LV2 | The `run()` call: a control port holds one value per call |

A request during another switch's warm-up replaces that switch, since
nothing of the pending slot has been heard yet (jrp, 20 December 2026). A
request for the slot still playing cancels the switch, and its output
carries on unchanged. A request for a different partner starts that
slot's warm-up from the request's sample. A request during a crossfade waits for
the crossfade to end, and the newest request wins. `HostProcessor`
adopts a new filter only when no crossfade is running. Today it adopts only at the start of a
`process()` call, so a waiting switch would land at the first call after
the crossfade ends, which depends on the callback size. For host
switching the processor therefore splits its own work at the sample where
the crossfade ends and adopts the waiting slot there, so the wait is
counted in samples and the same in every render whatever the callback
size. Step 4's tests switch rapidly (every block, and faster than
the crossfade), with filters of long delay, and render the same automation
in real time and offline at several callback sizes, comparing the outputs
sample for sample.

**A repeatable comparison test.** Give A a single tap of 0.25 and B a
single tap of 0.5, at the same rate, with both gains at unity. With
matching on, switching to B anywhere in a constant signal must leave
the output at one quarter of the input throughout the fade. Reverse B's
polarity to expose the exact start and end of the fade. Ask for A again
one sample into the fade, then repeat with a different callback size.
The return to A must start on the same sample both times. A silent third
slot must leave both adjustments unchanged.

### Which slot plays: one record

The host's parameter (or LV2 port) is the one record of which slot plays,
so automation, the host's undo and the saved project always agree with
what is heard:

- A switch in the window sets the parameter as a user's edit
  (`beginEdit`, `performEdit` and `endEdit` on VST3; a parameter set with
  gesture events on the Audio Unit), as the window's other settings do
  (PLUG-93's `SettingEdits`).
- The processor switches on a parameter change only to a prepared slot.
  With host switching off, choosing a slot outside the pair prepares it on
  the control side, which sets the parameter once the slot is accepted, so
  the processor finds the parameter already naming what plays.
- **A selection that cannot be honoured** (an empty slot, a slot with no
  entry for the host's format, any slot while host switching is off) leaves
  the accepted filter playing, and the Status and log say why ("Filter Slot
  chose E, which is empty; A plays"). It is refused the same way in every
  render, so a bounce matches playback.
- **Recall.** The state records the slot that plays, and on a restore that
  record decides. The parameter then takes the recorded slot's value: VST3's
  controller reads it from the component state, and the Audio Unit sets it
  after its class info, which may lack it (a project from step 2, or a
  preset from `convolver-preset`). Only a change of the parameter after the
  restore switches again.
- During a Before and Now comparison the window chooses between the two
  versions without moving the parameter, which stays on the slot whose
  file was reloaded; the state saves whichever version is selected
  ([saving](#saving)).

The host controls:

- **A Filter Slot parameter** (VST3 and the Audio Unit), discrete, eight
  values A to H whatever the bank holds (so its information never
  changes), default A, its value strings the letter and the slot's name
  ("C · Quiet listening"), "C · (empty)" for an empty one.
- **VST3 program changes** (VST3-2): a program list named **Filter Bank**
  of eight entries over the slots (`IUnitInfo`, with that parameter flagged
  `kIsProgramChange`), so a host maps MIDI program changes to it and lists
  the slots as programs. This replaces the present VST3-2 entry, a program
  list over a configuration list's entries, since lists choose by format.
- **An LV2 control port**, symbol `filter_slot`, with nine enumerated
  values: 0, the default, labelled "As saved", then 1 to 8, labelled A to H
  (with jrp: decision 5 has eight values and A as the default). An LV2 host
  hands over every port's value with no sign of whether anyone chose it, so
  with A at 0 a preset or project saved with B playing would reopen on A. It
  is appended after the present
  ports in `plugins/lv2/plugin.hpp` and `generate_ttl.py`. Like the
  meters before it, a port added under the same URI is marked
  `lv2:connectionOptional`, and the plug-in's `lv2:minorVersion` must rise, as
  lv2core asks. `generate_ttl.py` derives it from `VERSION`'s major and
  minor alone (`lv2_version()`: 2 × (100 × MAJOR + MINOR)), so a patch
  release would not raise it: step 4's pull request is labelled
  `version:minor`. An unconnected port, like 0, is not a selection: `run()`
  leaves playing the slot that recall chose (the recorded slot of a restored
  state, A in a new instance).
- **Audio Unit effects** receive no MIDI, so program changes reach the slot
  parameter through the host's own MIDI assignment (Logic's Learn, for
  example).

**Identities reserved.** jrp approved the names; these numbers, checked
against `plugins/identities.json` and the open pull requests on
12 December 2026, are reserved for them, and step 4 adds them to the
registry and [plug-in identities](../../develop/plugin-identities.md):

| Format | Identity | Value |
| --- | --- | --- |
| VST3 | Filter Slot parameter ID | `1005` (after Latency's `1004`; IDs 1 and 2 stay free for VST3-6) |
| VST3 | Filter Bank program list ID (`IUnitInfo`, on the root unit) | `1` |
| Audio Unit | Filter Slot parameter ID (global scope) | `1005`, as on VST3 |
| LV2 | Port symbol and index | `filter_slot`, the port after `overs` (`overs_port(inputs, outputs) + 1`) |
| Saved state | Version | CNVS `7` (versions 1 to 6 exist) |

### The tail a bank reports

A host reads the tail to know how long to keep rendering after the input
ends, above all in an offline bounce, and VST3 has no notice for a change
of the tail alone (hosts read `getTailSamples()` when they activate the
plug-in or start a render). So the tail must already cover whatever the
project can play:

- **With host switching on**, the reported tail is the longest of every
  prepared slot's, from the load that prepares them, so automation that
  switches to a longer slot during a bounce is never cut short. With it
  off, and from step 2, it is the longer of the pair's, a **Match timing**
  delay included, since a switch between them loads nothing and so announces
  nothing.
- **While any output has a delay** it adds 50 ms, the output delay line's
  length whatever the delay ([the outputs panel](#the-outputs-panel)).
- **Published as today**, by `publish_timing()` in each adapter after
  every change to the newest processor or the accepted filter. The Audio
  Unit tells its listeners (`kAudioUnitProperty_TailTime`) whenever it
  changes; VST3 hosts read the new value at their next activation or
  render, which is why it is the bank's longest from the start rather
  than the playing slot's. LV2 reports no tail.
- **Tested in step 2 for the pair and in step 4 for the bank**: a bounce that switches by automation to the slot
  with the longest tail renders that tail whole on VST3 and the Audio
  Unit, and adding or removing a slot tells the Audio Unit's listeners.

### Auto-Reload keeps the version before

When Auto-Reload loads a changed file for the playing slot and the load is
accepted, the version before is kept automatically beside it, and the
revised version plays as a reload plays today. The window shows the pair
with the files' times, **Before (19:42)** and **Now (19:47)**, and offers
**Keep Before** and **Keep Now**; the user can switch them, match them and
go blind like any slots. The labels carry no slot letter, since the
version before is not a slot.

- **Each later save replaces Now** and leaves Before, comparing or not
  (jrp, 26 December 2026), so the comparison stays against the version the
  user started from and tuning goes on: save, listen, compare, save again.
  While Now plays, the new version follows it as any replacement does; while
  Before plays, Now changes silently and its time with it ("Now (19:51)"),
  ready for the next switch. A save that cannot be loaded leaves both
  versions and says why.
- **Only a blind round pauses Auto-Reload.** A save meanwhile is noted once
  the round is revealed, and loads as Now then.
- **Keep means keep** (jrp, 13 December 2026). Keeping never writes or
  reloads the file. Keep Now ends the comparison with Now playing; Keep
  Before ends it with Before playing in place of Now. The file on disk then
  holds the version set aside, so Auto-Reload takes it as seen: only
  **Reload** or a later save loads it. The line under the pair says so:
  "Playing Before (19:42). The 19:47 version is on disk: Reload it from
  Choose Filter to compare it with this one, or save again." A version set
  aside and reloaded can be compared again (the second walkthrough of
  19 December 2026 found it lost). Convolver never writes a filter file.
- **In a bank of two or more slots** the pair adds the slot's letter, so
  it is clear which slot was revised: **C · Before (19:42)** and
  **C · Now (19:47)**.

The version before is not one of the slots A to H: host switching ignores
it, and it is not saved as a version of its own (a project saved during the
comparison holds whichever version is selected, [saving](#saving)). It ends
when the user keeps one, chooses another file, or a host restores a
different filter. A restore of the filter that already plays (PLUG-38's
`keep()`, such as an undo of an unrelated change) leaves it. Closing the
window leaves it too: hosts close plug-in windows casually, and Auto-Reload
stops with the window, so nothing replaces Now meanwhile.

Today Auto-Reload and Choose File… load through the same entry point (the
window's `loadFile:`, the Audio Unit's `load_property` with a path, VST3's
`Controller::load_file()`). The request gains a flag saying it comes from
Auto-Reload. The property's encoding is private between our window and our
plug-in, which always ship together, so this is no saved or permanent format.

### What switching sounds like

**Within the pair.** Both filters receive every input sample from the
start, including silence. Selecting the other side starts the 5.33 ms
fade on the requested sample when no fade is in progress. The old side
keeps running after the fade, so switching back is just as quick. A
65,536-tap correction at 44.1 kHz keeps its history across the switch
without a 1.49 s wait. A reverb retains reflections of earlier sounds.

**Changing the pair.** In a larger bank, **Compare with…** replaces only
the partner. It starts that engine without changing what plays. **Play**
waits only for any warm-up still left. A direct selection outside the
pair does both together. After the fade the previous playing slot is
the new partner. Two engines run, and a third only while a
[replacement](#switching) waits. A bank of two never
needs a reset to switch. Ordinary single-filter playback uses one engine.

The private zero-latency processor warms a new partner for its full
declared tail, fixed at preparation. This is the longest routed path's
input delay plus its impulse length minus one plus its output delay.
A single tap with no delays is ready immediately. A 4,800-frame delay
at 48 kHz needs 100 ms of history. Long reverbs can take seconds.
The current filter plays at full level throughout. Changing callback
size or machine load must never change the wait.

**Open: a shorter warm-up.** The full tail stays until rendered
comparisons and listening justify a shorter wait (jrp, 20 December 2026).
The proposal is to end each slot's warm-up, fixed at preparation, where
every routed pair's remaining energy, delays included, falls below about
−80 dB of that pair's total. The historical DRC corrections
(`historical/Media/Filter.wav`, `32bitFilterDRC.wav` and `Filter3.wav`,
65,536 taps at 44.1 kHz) peak at 25 to 27 ms. Just after the peak, the
energy still to come is only 2 to 4 dB below their total, and 5 ms later
it is still 7 to 18 dB below. Warming up only to the peak or first
arrival would therefore lose much of the correction at the fade.
Their remaining energy falls below −80 dB after 0.42 to 0.87 s, against
1.49 s for the full tail. The evaluation renders a switch both ways with
music and compares the fades by ear and against an uninterrupted engine.

**Another way to shorten it, for step 4 to weigh first.** Keep the last
input, as long as the longest slot's tail, and play it through the new
partner faster than real time, so that the partner has its whole history
and nothing has to be cut at −80 dB. On the cloud machine of 26 December
2026 one core replayed the whole tail of a 65,536-tap stereo correction in
10 ms and of a 30 s stereo reverb in 0.34 s, about 90 to 140 times real
time. The audio thread would catch up by a fixed number of samples for each
sample it plays, so the wait stays a count of samples and the same in every
render. It costs memory for the kept input (11 MiB for 30 s of stereo at
48 kHz) and a higher load during the wait, which step 4 measures against
the shortest callback.

### Where the bank lives and how the window reaches it

`HostInstance` (PLUG-90), which holds each instance's `HostFilter` in every
format, gains a `HostBank` beside it: the slots as shared snapshots with
their names and files, which plays and which is its partner, the version
before, each filter's loudness and the blind round. The window sends its
bank commands (switch, add, replace, rename, remove, keep, match, blind,
reveal) through a new Audio Unit property (set only) and a matching
`Controller` call on VST3 that the bridge passes to the processor's control
side, as `load_file()` does; the bank's state reaches the window in the
report (`portable/host_report`), as the status does.

**On Linux.** The first Linux window (VST3-13, pull request #777) ships
before this work, so banks join a window that exists. It is a small
program of its own that shows the shared report and sends commands back, so
what it needs is in the report and the commands above, never in the macOS
or Windows code:

- Under the filter's name, one row for each of the two filters with its
  name, a mark on the one that plays and a **Play** button on the other,
  then **Match levels** and the reduction it makes. All are ordinary
  buttons, labels and check boxes, and none needs a plot.
- **Compare With Another Filter…**, **Replace** and **Remove** in its
  existing Choose Filter flow.
- Blind needs nothing more than the relabelled report, because this window
  draws no curves that could give the answer away.
- Every state a project can hold plays on Linux without the window: LV2
  and VST3 restore the bank, and from step 4 the host's own controls switch
  it.

Any choice here that only a plot could explain would leave Linux out, so
the comparison's words and figures carry the whole meaning, and the plot's
overlay only adds to it.

### Saving

jrp's rule: **a project reopens sounding exactly as it did when saved.**

- **CNVS version 7** holds the bank and the output settings together, so
  the format changes once for both features. It is written whenever any
  bank or output information remains that an earlier version cannot
  represent: two or more slots, a single slot whose letter is not A (remove
  A and B and C is still C, which automation and program changes name), a
  slot name the user set, the uncorrected-reference mark, an offset or a
  delay kept from a comparison, output settings, which the instance holds
  from the first time any is set or a speaker is named, even once all are
  neutral again, or a recorded **Never play unfiltered sound**. Only when none remains
  does Convolver write the version it writes today, so a project that
  never used either feature opens in an earlier release as before, and
  nothing is lost by writing the older version.
- **Every slot is saved whole**, its samples included, as a single filter
  is today, so a project never depends on the files still being there.
- **What is heard is what is saved**: the slot that plays (beside the
  host's parameter, [recall](#which-slot-plays-one-record)), during a
  Before and Now comparison whichever version is selected (saved as that
  slot's filter), **Match levels** and **Match timing** with each slot's loudness, delay and
  [own offset](#version-7-byte-by-byte), which slot is
  marked as the uncorrected reference, and the output settings, Mute
  included. The comparison itself is not saved: the version
  not selected, the blind round and its labels, and a Solo, which is a
  temporary audition. The state does record which filter was the partner, so
  the same pair runs when the project reopens. A project saved while an
  output is soloed reopens
  with every unmuted output playing, the one exception, which the Solo
  control's tooltip states.
- **The whole state is measured before a change is accepted**, so what is
  accepted can always be saved (PLUG-12's rule). A change that would pass
  the 64 MiB limit is refused, naming the sizes ("Adding Cinema.cfg would
  make the bank 71 MiB; a project holds at most 64 MiB"), and what plays is
  unchanged. What is measured is the state the instance would then save, not
  the one that arrives:
  - **every slot together**, with every name counted at its longest once the
    state needs version 7, so a rename never makes it too large;
  - **the output settings the instance would hold**: those that arrive or,
    where none do, the ones already there, which stay. They are counted for
    every output of the filter and every stored one past it. So a preset at
    the limit, chosen in an instance whose speakers are adjusted, is refused
    before it replaces anything;
  - **whichever version is larger, Before or Now**, wherever an instance
    holds both, because either can be the one selected at the next save, and
    counted as version 7, since the one saved may need its own offset;
  - **Put Back**, checked again when it is pressed, since other changes may
    have come in between.

  A host's own restore is held to the same check, and one that fails is a
  load that fails, with the sizes in Status. A project opened in a new
  instance, or as a VST3 session, finds no settings there, so it can never
  fail for them. That is a new reason to refuse a restored state, which the
  [plug-in contract](../../develop/plugin-contract.md) gains when it is
  built. A single filter with no version before beside it that needs no version 7 is checked as today, so none that 1.4.99
  accepts is refused, and the first change that needs version 7 is the one
  refused if it does not fit.
- **Layout of version 7**: [below](#version-7-byte-by-byte).
- **The project is marked changed** whenever the bank or the output
  settings change, or the window switches slots or versions (VST3's
  `setDirty`; the Audio Unit's present preset, as a chosen file marks a
  GarageBand project changed); a switch by automation does not, as no
  automated parameter does.

#### Version 7, byte by byte

Proposed on 26 December 2026 for jrp's one decision on the format; nothing
writes it yet. It covers the bank (EDGE-4), the output settings (EDGE-20 and
EDGE-9) and compact samples (EDGE-12) together, so those need one change of
format, not three. Later features that save a setting of their own (EDGE-6,
EDGE-13, EDGE-14, EDGE-26) will each need another version, as every new
setting has.
jrp accepted a positional layout in principle on 13 December 2026. When it
is built, [the state format](../../develop/plugin-state-format.md) becomes
its home. Words are 32-bit and little-endian. A double is two words, the low
one first. Text is a length in bytes and then UTF-8, zero-padded to whole
words. All are as in versions 1 to 6. The names of presets, slots and
outputs hold no control characters. A source name can come from a file whose
name has one, so the writer puts a space for each. A list entry's label
keeps version 6's rule, any valid UTF-8, so no list that a project holds
today becomes impossible to save.

**What is small comes first, then the filters**, so a reader that needs only
the names, such as VST3's controller for the Filter Slot values, never reads
the samples. That part is at most 4,224 bytes before the output settings, so
the 4,108 that `host_state_header_bytes` allows today rise to that.

| Field | Words | Notes |
| --- | --- | --- |
| Magic `CNVS`, version 7 | 2 | |
| Flags | 1 | 2 bypass and 8 settings as before; 4 a failed first load, never with 32; 32 slots, 64 output settings; 128 **Never play unfiltered sound** is recorded, and 256, only with 128, that it is ticked; at least one of 32, 64 and 128; 1, 16 and any other refused |
| Preset name, settings | as version 6 | So `decode_host_state_header()` reads versions 5 to 7 alike. The name is the whole bank's, for a preset that holds one |
| **With flag 32: the bank** | | Without it the instance is empty, or has flag 4 |
| Slot count | 1 | 1 to 8 |
| Slot that plays | 1 | 0 to 7 for A to H; a slot listed below |
| Its partner | 1 | A listed slot other than the one that plays; 8, for none, exactly when there is one slot |
| Matching | 1 | Bit 0 **Match levels**, bit 1 **Match timing**, neither with one slot; bit 2, the delays below are worked out, without which all are zero; other bits refused |
| **For each slot, in letter order** | | |
| Letter | 1 | 0 to 7, strictly increasing |
| Kind | 1 | 1 a filter, 2 a list, 3 no filter; at most one slot of kind 3, and never alone |
| Marks | 1 | Bit 0 the uncorrected reference, on at most one slot and never on kind 3; bit 1 the slot's name is its preset's, only with a name and two or more slots; other bits refused |
| Entry | 1 | For a list with Matching's bit 2, which of its stored entries the delay was worked out for: its index, from 0 and below the entry count, not the position the entry itself stores; otherwise 0 |
| Offset | 2 | A double, −200 to 0 dB: the slot's own offset, a reduction [kept from a comparison](#level-matching-and-blind-mode), on top of which **Match levels** is worked out; 0 for most |
| Delay | 2 | A double: the timing delay it plays with or, with one slot, keeps, 0 to 2,000 ms, rounded to a whole sample at the host's rate |
| Slot name | text | 0 to 200 bytes: the user's name for it or, with bit 1 of its marks, the name of the preset it came from |
| Source name | text | 0 to 255 bytes: the file's name with its extension, cut as a list entry's label is; 0 where it is not known, and always for kind 3 |
| **With flag 64: the output settings, for the instance** | | From the Outputs panel's plan. Without it the state holds none, which differs from settings that are all neutral |
| Output count | 1 | 1 to 256. Outputs of the filter past it are neutral; settings past the filter's outputs are kept |
| For each output: name | text | 0 to 64 bytes |
| Trim, Delay | 4 | Two doubles: −24 to 0 dB, and 0 to 50 ms, so delays finer than a sample need no later version |
| Flags | 1 | Bit 0 polarity inverted, bit 1 mute; other bits refused |
| **With flag 32: the filters** | | One for each slot of kind 1 or 2, in letter order |
| A filter | | The version 7 filter record |
| Or a list | | As version 6 stores one, from its entry count on, with version 7 filter records |

The **version 7 filter record** is the earlier one with two changes:

- **Its loudness** comes first: one word (0 not measured, 1 measured, 2
  silent) and a double in dB, −100 to 200 and zero unless measured. It is
  the figure for the filter as stored: one below the range is written as
  silent and one above it as not measured, and a slot's own offset is limited to its
  own range, so no filter that plays is impossible to save. What being played on several
  channels adds is worked out at the load. It saves measuring when a
  project opens. When a filter is added or replaced, all are measured
  again, so one comparison never mixes two measures.
- **Each impulse** is its tap count, one word for its encoding, and its
  samples: 0 for 32-bit floats as today, 1 for 16-bit and 2 for 24-bit
  integers, which stand for their value over 2^15 and 2^23. The integers are
  two's complement, low byte first, one after another with no gaps, and
  zero-padded to a whole word at the end. The writer uses one only where
  decoding gives back every float of that impulse bit for bit (a negative
  zero, for one, stays float), so packing never changes the sound, whichever
  reader the samples came from. It is worked out once, when the filter is
  accepted, because VST3 writes the state's length first.

**Never play unfiltered sound** (jrp, 26 December 2026) is the tick box that
ships with the [Outputs panel](#the-outputs-panel), for tweeter filters
Convolver cannot recognise. The state tells three things apart: ticked, not
ticked, and not recorded. **A state that does not record it leaves the
instance's setting as it is**, whatever else that state carries, output
settings included. So a preset that adjusts speakers never lifts, or sets,
the protection without saying so. A new instance, and one in which a VST3
host opens a project, start from the default, which that plan proposes.
Once the user has set the box, **or a state the instance opened has recorded
it**, every state the instance writes records it, ticked or not, so opening
a project and saving it again never loses it. LV2 applies the same rule.

**How matching comes back.** It must sound as it did when saved, and stay
matched wherever the state is opened.

- **What Match levels adds is never saved, only the loudness it comes
  from.** The audio thread works the matching out from the loudness, each
  slot's own offset and the Gain and Gain mode in force, before the first
  block it plays and again whenever either moves ([where it is
  applied](#level-matching-and-blind-mode)). A project reopened at the
  settings it was saved with gets the same figures. A preset opened in an
  instance that keeps its own Gain or Gain mode, as LV2's ports and a host's
  preset menu do, is matched for those from its first block: LV2 reads its
  ports at the start of `run()`, before that.
- **The delays are saved**, because the lag takes a measurement. The load
  works them out again, before anything is heard, where Matching's bit 2 is
  clear, as `convolver-preset` leaves it for a bank it makes, or where a
  list in a bank plays another entry than the one recorded, at another
  sample rate or channel layout. After that only a change to the bank does.
- **A loudness that is not measured** is measured in the load, before
  anything is heard. A filter whose figure is past the format's range is
  left out of the matching, as a silent one is, and says so.
- **A slot's own offset is saved** as what nothing else in the state could
  give back: the reduction that a filter kept from a comparison with one the
  state does not hold. A project saved during a Before and Now comparison
  holds only the version selected. If that version was turned down, its slot
  is written with the reduction as its own offset. In a bank whose level was
  set by the version not selected, every slot is written with the difference,
  so the whole bank reopens at the level it had.
- **A slot that is alone keeps its offset and its delay**, at another sample
  rate, layout or list entry too, until the user clears them: there is
  nothing left to measure the delay against. `convolver-preset` keeps both when it converts such a state.

**Which name goes where.** With one slot, a preset's name is in the state's
preset name, as in version 5, and the slot's name is only what the user
typed. When a second filter is added, that preset's name moves to its slot,
marked as such, unless the user has named the slot, whose name wins, and the state's preset name is then the whole bank's. When
one slot is left, a name so marked moves back, so a filter that came from a
preset needs no version 7 for its name; otherwise the state's preset name
is empty, since the bank it named is gone.

**What packing buys.** A 16-bit IR file takes half the room and a 24-bit one
three quarters. Of the filters in `historical/Media`, the two reverbs
`iR_cathedral.wav` and `IR_theater.wav` pack to half and `Orwellian Assembly
Hall.wav` to three quarters, while the room corrections, written as 32-bit
floats, stay as they are. They are small: eight stereo corrections of 65,536
taps take 4 MiB. So packing makes room for a third 30 s true-stereo reverb
at 48 kHz where it was recorded at 24 bits (22 MiB each becomes 16.5), and
the 64 MiB limit stays. General compression saved another quarter of the
float corrections (deflate over regrouped bytes), which does not pay for a
new shipped dependency.

**When it is written.** Only when the state holds something no earlier
version can: the list [above](#saving), or one filter or list that passes
64 MiB unpacked and fits packed, which earlier versions refused to load in
any case. So a project that opens in 1.4.99 today still does.

**What 1.4.99 and earlier do with it.** They refuse it whole, as saved by a
newer Convolver, and the release notes say so:

- a project that opens in one plays silence there, and the filter that
  already plays in an instance goes on playing;
- **saving such a project there loses the bank**: the older version saves
  what it holds, which is a failed load and no filter;
- an older LV2 plug-in would go on to load the file whose path is saved
  beside the state: one filter in place of a bank, or a crossover without
  the mute that protected a tweeter. So no path is saved beside a version 7
  state, and an older LV2 plug-in is silent as the others are. The cost is
  that the host's file field is empty when such a project reopens; the log
  names each slot's file from its source name.

**What a reader does with the hard cases.** It refuses a letter out of
order, a slot that plays or a partner that is not listed, a value outside
its range or not finite, an unknown bit, kind or encoding, nonzero padding,
a count larger than the bytes left can hold, and bytes left over, each
before it allocates or changes anything. These it accepts, because only the
host's side makes them unsuitable:

- **a slot that does not suit the host** is kept and unavailable, as a
  filter that does not suit is today; if it is the one that plays, the
  instance is silent until the host suits it or the user plays another;
- **No filter beside a crossover**, which the window never makes, is kept
  and unavailable in the same way: silent, never unfiltered;
- **in LV2**, a bank that does not suit the host never gives way to a saved
  file, which would replace every slot by one filter.

**Room.** The eight slots' names, marks and figures take at most 4.0 KiB and
the names and settings of 256 outputs 22 KiB, beside the 4,096 bytes kept
for the preset name and the settings.

**Compatibility tests** (`native.state`, before anything writes version 7):

- every version from 1 to 6 decodes as today, and each state that needs no
  version 7 still encodes to the same bytes as 1.4.99;
- a filter of exactly the largest size 1.4.99 accepts is still accepted, and
  a second filter or an output setting is what is refused;
- a bank opened at another Gain or Gain mode than it was saved with, made by
  the tool, or with a list at another rate, is matched to 0.1 dB from its
  first block, in every format and for LV2 both with the instance new and
  with it playing;
- a filter kept at −106 dB plays at −106 before and after it is saved, and
  after a louder second filter joins it;
- a bank saved with **Before** or **Now** selected, the other the quietest
  filter of all, reopens at the level it had;
- a preset that carries output settings and does not record **Never play
  unfiltered sound** leaves a ticked box ticked and an unticked one unticked;
- a state exactly at the limit is refused where the instance's own output
  settings would take it past, and where the version not selected would;
- **Never play unfiltered sound**, ticked, survives a project being opened,
  saved and opened again with the box untouched;
- a slot that is alone reopens with its delay, at another rate too;
- a filter kept from a bank of two, and a slot removed from one of three,
  the quietest included, leave every level as it was;
- a list label with a newline, a filter of 240 dB, and a name that moves
  between its two places as a second filter comes and goes, all save and
  reopen;
- a round trip of every field at its least, its greatest and its default,
  and of banks with gaps in their letters;
- packed impulses decode bit for bit, over every 16-bit value and random
  24-bit ones, with a negative zero, a value past full scale and a
  not-quite-24-bit value kept as floats;
- cut short at every word, and each field damaged in turn, it is refused
  with nothing changed (and `tests/fuzz` gains a version 7 seed);
- the encoded size computed without encoding equals the bytes written;
- each hard case above, in every format, and the released 1.4.99 plug-ins
  given a version 7 state, for what they play and what they then save;
- a committed version 7 project from each format joins `tests/upgrade`
  with the first release that writes one.

## Level matching and blind mode

**Measure.** jrp chose K-weighted loudness of pink noise for
[EDGE-14](2026-11-06-edges-over-other-convolvers.md#automatic-gain)
(7 November 2026); unlike energy it is the same at every rate. For more
than one channel (jrp approved this on 12 December 2026): uncorrelated
pink noise on every input, the K-weighted power summed over all outputs
with equal weight (BS.1770
weights surround channels by 1.41, but Convolver does not know which
outputs are surrounds), computed from the magnitude response between 20 Hz
and 20 kHz by the analysis library below. EDGE-14's level matching can then
use the same function.

The figure is for the filter as it is stored, relative to the same noise on
one channel. A filter with one input and one output that plays on each of
`n` channels (PLUG-57) counts 10 · log10(n) dB more, which is also the whole
figure of **No filter**: without it a mono filter matched to a stereo one
would play 3 dB too loud. The step's tests match a mono filter, a stereo one
and No filter on one, two and six channels.

**What it does.** On when a second filter is added or a version before is
kept, off with one filter, and the user's to change after that; a project
or preset opens with what it saved (jrp, 26 December 2026: the louder of two
filters tends to win for being louder, and the two corrections in
`historical/Media`, `Filter.wav` and `32bitFilterDRC.wav`, differ by
1.1 dB). With **Match levels** ticked, every
slot being compared (every filled slot of the bank, or Before and Now) is
turned down to the **quietest** one's effective level, and none is ever
turned up, so matching cannot raise a peak. A slot's effective level is
`L_s + g_s`, where `L` is its loudness and `g` the gain its Gain mode plays
(in Manual mode the Gain setting, the same for every slot), plus its own
offset if a comparison left it one; its matching offset is
the quietest effective level minus its own, zero or less. For example,
with effective levels A 0.0, B −1.6 and C +2.4 dB, A plays 1.6 dB down, B
unchanged and C 4.0 dB down.

- **The adjustment is shown**: each slot's offset in the comparison ("A
  −1.6 dB, B 0.0 dB, C −4.0 dB"), and the playing slot's in the Status
  and in Technical details. A project saved during a Before and Now
  comparison holds one version, with the offset and the delay it was heard
  with ([version 7](#version-7-byte-by-byte)); reopened, it says so beside
  Choose Filter, with **Clear Matching**, which moves the offset into Gain
  as keeping a filter does. Until then it is that slot's **own offset** and
  counts as part of its level: a second filter is matched with it included,
  and a reloaded version takes it over. In a bank **Clear Matching** is on
  each slot that has one and, as Gain is shared, removes that slot's own
  offset alone, saying first how much louder the slot will play.
- **The output settings take no part**: a speaker's trim applies alike to
  both sides.
- **Clip-safe stays safe**: an offset only attenuates, so a slot playing
  in Clip-safe mode keeps its guarantee, and the theoretical peak shown
  includes the offset.
- **Clip-safe never breaks the matching.** The offsets are worked out
  from each slot's effective level with the gain its Gain mode plays, so
  choosing Clip-safe works every offset out again and the slots stay
  matched; Clip-safe's reduction simply takes part of a slot's matching
  attenuation, or pulls the others down with it where the quietest slot
  needed it. Each side of the comparison says, at a glance, whether the
  pair is matched and the total the slot plays at ("matched −4.0 dB", or
  "Clip-safe −2.5 dB, not level-matched" with **Match levels** off), so a
  preference cannot come from an unnoticed level difference; Details'
  Filter and signal breaks each total down ("C plays at −4.0 dB (level
  matching −1.5, Clip-safe −2.5)"). What **Use Clip-safe** will do is said
  before it is pressed and confirmed after, in words about the pair, not
  about each slot's reduction, which read as two extra cuts: with
  matching on, "B keeps playing. Use Clip-safe protects both filters from
  clipping and keeps their levels matched." and then "Clip-safe is on:
  full-scale input cannot clip, and B and C are still level matched";
  with matching off, how much lower each plays, and that they stay
  unmatched (the walkthroughs of 19 December 2026).
- **Changing to Manual takes over the calculated gain** (jrp,
  26 December 2026, PLUG-119), and there is one Gain for every slot. With
  **Match levels** on, Gain takes the level the filters are matched at, less
  the loudness of the quietest filter, its own offset included (No filter
  apart, which Gain does not touch). Every filter then plays exactly as it did, the one that plays
  included, and so does No filter. (A calculated at −9 dB with loudness +6,
  and B at −4 dB with loudness +2, are matched at −3: A plays 9 dB down and
  B 5 dB down. In Manual, Gain becomes −3 − 2 = −5 dB; B plays at −5, and A,
  4 dB louder than B, at −9.) With one filter that is its calculated gain,
  as PLUG-119 has it. A value above Gain's range
  stops at +24 dB, and the note under Gain says so. One below −100 dB would
  play louder than before, so the window then leaves Gain mode as it is and
  says why. With **Match levels**
  off, Gain takes the playing filter's calculated gain (the other filter's
  while No filter plays, since it has none), and the other filters
  change level by the difference between their own figure and that one; the
  comparison shows each filter's gain, so the change is in view.
- **The filter kept when the other goes keeps the level it was heard at**
  (jrp, 26 December 2026), whether by **Remove**, **Keep Before** or **Keep
  Now**, so choosing one never makes it suddenly louder. If matching was
  turning it down, that reduction moves into Gain: Gain becomes the total it
  played at, and Gain mode becomes Manual if it was not. The note under Gain
  explains ("Gain is −1.1 dB, the level you compared at. It was 0 dB.").
  The slot's own offset is part of that total and becomes 0. Where nothing
  was turning it down, Gain and Gain mode stay as they are.
  **With two or more slots left**, Gain is shared and does not move. Where
  the filter that goes was the quietest, the difference is added to every
  remaining slot's own offset, so the bank stays at its level.
  **A total outside Gain's range**, −100 to +24 dB, cannot move into it. Gain
  and Gain mode then stay as they are and the slot keeps the reduction as
  its own offset, saved with it: a filter heard at −106 dB, from a Gain of
  −100 and a match of −6, still plays at −106. **Clear Matching** then asks
  first, saying how much louder the filter will play. A **Match timing** delay ends with the comparison, so the filter kept
  may move once. If No filter is kept, the instance is empty and plays its
  input at the level just heard: Gain becomes the reduction No filter had,
  0 dB where it had none, with Gain mode Manual and Mix 100%, in the same
  edit.
- **It can be undone.** The two settings reach the host as one edit. A
  host's undo that restores the whole state brings the other filter back
  with it; for a host that restores parameters alone, Choose Filter offers
  **Put Back** with the removed filter's name, which restores the filter,
  Gain and Gain mode, until another file is chosen or the instance closes.
- **Gain mode is the instance's, so adding or replacing a filter that does
  not play never changes it**: that would change the level of the one that
  does. PLUG-119's rule for loud files (Gain still at 0 dB in Manual, and a
  file chosen in the window that needs more than 12 dB of reduction: Gain
  mode changes to Auto; jrp, 26 December 2026) applies only where the chosen
  file becomes the filter that plays. A second filter far louder than the first is turned down by
  **Match levels**, and with it off the problems area says that it could
  clip before it is played.
- **A silent filter** (every path zero, or a loudness more than
  100 dB below full-scale pink noise, so it has no level to match) is left
  out of the matching and plays at its own gain, marked "silent: not
  matched", rather than pulling every other slot down to silence.
- **Only the filtered signal is matched.** With Mix below 100% the dry
  share is the same for every slot, so the outputs differ by less than the
  offset; the checkbox keeps its one name, **Match levels**, and its
  tooltip says that only the filtered signal is matched, so with Mix below
  100% the outputs differ by less than the offset.

**Where it is applied.** A fixed gain per filter, carried in its
`HostPlayback` beside the Gain-mode figures (`FilterGains`). Two things
change in the processor: the gain target gains the per-filter offset in
every mode, and a replacement starts the new filter at its own target in
Manual mode too (today only Estimated and Clip-safe do, since Manual has
one gain for every filter). During a switch each filter plays at its own
figure, so the crossfade covers the level change. Unticking **Match
levels** ramps over the usual 1.33 ms through `update_gains()`'s path,
which neither allocates nor blocks. The control side publishes each filter's
loudness, and the audio thread works the offsets out from it, a few
additions, whenever Gain or Gain mode moves. So the match holds at the
same sample under automation and in a bounce, including against No filter,
whose offset follows Gain in Manual mode. While no offset is set the gain is
multiplied by exactly 1, so the output is bit-identical to today's, which
the oracle tests and a render comparison check.

**When it is computed.** In the load that adds, replaces or reloads a
slot of a bank of two or more, or keeps a version before, with the slot's
other figures, so ticking **Match levels** applies at once and a slot is
never heard unmatched. A single filter's everyday load is unchanged.

**Match timing** (jrp, 26 December 2026). Two filters can delay the sound by
different amounts, and then each switch skips or repeats a little music,
which spoils a comparison and gives a blind one away. The corrections in
`historical/Media` are 25 ms behind no filter, and a linear-phase filter of
65,536 taps is 683 ms behind at 48 kHz.

- A **Match timing** check box appears beside **Match levels** only while
  two filters being compared differ by 1 ms or more, with the figure ("B
  arrives 25.1 ms later"). It is off at first, because a reverb's pre-delay
  is part of its sound, and always on during a blind round.
- Ticked, it delays every earlier filter to meet the latest one in the bank,
  as level matching turns every louder one down to the quietest, so that
  changing the partner never moves the filter that plays. The delay is in
  whole samples and the same for every output, so the timing between
  speakers never changes. It crossfades in over 5.33 ms. Each side shows its
  own ("delayed 25.1 ms"), and the reported tail includes it; the reported
  latency does not change.
- **How the difference is measured.** From the two filters together, not
  from a figure for each: the lag at which their K-weighted
  cross-correlation, summed over the routes they share, is largest in size,
  whatever its sign, so a filter that inverts polarity is matched too. A figure
  for each filter, such as its largest sample, fails for a crossover: a
  small change of level between two drivers can move it from one driver to
  the other, and the match would then add the skip it is there to remove.
  Each filter is measured against the bank's first one, once, off the audio
  thread, when it is added; No filter is an impulse on each channel. Before
  the windows are built, step 2 checks it on corrections, crossovers whose
  drivers differ in level, and reverbs.
- **At most 2 seconds**, which covers a linear-phase filter of 131,072 taps
  at 44.1 kHz (1.49 s). Past that the check box is dimmed and says why, and
  a blind round asks for filters that are closer together.
- With Mix below 100% the added delay also moves the filtered sound against
  the dry signal, and the check box's tooltip says so.

**Blind.** Starting a blind round turns **Match timing** on and first offers
level matching if it is
off ("Match levels for the blind comparison? A level difference is the
easiest tell", **Match** as the default button, **Don't Match**). Then
**Blind** relabels the pair **1** and **2**
in a random order, hides names, times, offsets and every other fact that
would tell them apart in the window, wherever it would be read: the
words, tooltips and accessible names, the findings, the problems area and
Details (the heading reads "Blind comparison"; switching workspaces or
resizing during the round reveals nothing), sets the Status to "Blind comparison: 1 plays", hides the
display for the round (**Hide display**, ticked by default, since curves
can give the answer away) and offers an obvious **Reveal** button. During a
round the slot parameter's value strings and the VST3 program names read
"Blind 1" and "Blind 2" for the pair too (VST3's `restartComponent(kParamValuesChanged)`
and `notifyProgramListChange`; the Audio Unit's parameter-value-strings
property change), since a host shows them. **Reveal** shows which number
was which, and ending the round restores the settings it changed (**Match
levels**, **Match timing** and the display) to what they were before it. It is a listening
aid, not a guarantee: the log keeps recording the truth for diagnostics,
and a host may show facts it learns, such as a changed tail length. ABX
with a score is [deferred](#deferred).

**Rounds and the tally** (jrp, 26 December 2026). One round between two
filters proves little, since a guess is right half the time.

- Each round ends with **I Prefer This One**, for the side that plays, or
  **No Preference**, so nobody has to invent a difference. Then **Again**
  starts another and **Reveal** ends the test.
- Every round draws its labels afresh, independently of the rounds before,
  and starts on **1**. **Again** fades to silence for half a second first:
  otherwise hearing the sound change, or not, as the round begins would tell
  which filter the new **1** is. It is the one intended silence.
- **Reveal** names the two and gives the tally, "You preferred Revised in 3
  of 5 rounds and Reference in 1, with no preference in 1", and nothing
  about what it proves. During the test the window shows only how many
  rounds are done.
- The tally lives in the window's session. It is not saved, logged or
  carried to another comparison, and replacing or removing a filter ends the
  test. A test left without Reveal keeps nothing.
- In a bank of three or more, a blind test compares the pair.

## The outputs panel

The window's **Output** section (PLUG-10's meters) becomes a panel titled
**Speakers** (jrp, 13 December 2026), or **Outputs** when the filter names
no speakers; every row keeps its output number ("Left treble, Out 5";
"Out 5" alone without a name). It is a compact table,
one row per output, so the user can isolate a driver, measure it, align it
and listen again without editing the `.cfg`. The settings belong to the
instance, not to a slot: speaker alignment applies to every treatment.

| Output | Now (live, dBFS) | Peak so far (below clipping) | Adjusted (after the filter) | Mute | Solo |
| --- | ---: | ---: | --- | :---: | :---: |
| Left bass, Out 1 | ▬▬▬ −12.3 | 4 dB | Unchanged | ☐ | ☐ |
| Left treble, Out 5 | ▬ −28.7 | 20 dB | −2.0 dB, +0.45 ms, inverted | ☐ | ☐ |

Adjust **Left treble**: Trim [−2.0] dB · Delay [0.45] ms = [22] samples ·
Polarity [Inverted]

(Figures illustrative.) Output names come from the user, from the
filter's channel mask, or from neither. A channel mask names positions
("Front left"), not drivers, and a crossover `.cfg` usually has none, so
the panel offers **Rename Speaker…** for each row ("Left treble"), saved
with the output settings in CNVS 7; without a name a row is "Out 5" and
the panel is titled **Outputs**. (jrp, 13 December 2026: user names are
saved in CNVS 7, up to 64 bytes of UTF-8 each.) The table and the
selected speaker's adjustments are the **Speakers** workspace (decision
19), beside Response where the user chooses and both fit (decision 21); Response keeps the
**selected speaker's row** (its name in a menu, live level, Mute, Solo and
**Adjust…**) ([sizes](#layout-and-sizes)).
Selecting a row, or a speaker in the strip's menu, selects that speaker's
curve on the plot.

- **Compact.** Each row shows what has been adjusted in words
  ("Unchanged", or "−2.0 dB, +0.45 ms, inverted"); the selected row's
  settings are edited in one line of controls under the table (Trim, Delay
  in ms and in samples, Polarity), so eight outputs show 16 check boxes and
  one editing line, not forty editable fields. Mute and Solo are check
  boxes in each row, as they are toggled often.
- **Activity and peaks.** **Now** is the live level with a plain level bar
  beside its figure (one colour, no zones), so the user sees at a glance
  which speakers are playing. **Peak so far** gives the highest peak since
  the last reset as a distance below clipping ("4 dB"; "Clipped" at or
  above full scale). It describes what has happened, never a promise:
  louder material can still reach clipping, which is why the quiet line says
  "Peak so far 3.5 dB below clipping", not "3.5 dB to spare".
- **Ranges** (jrp, 12 December 2026): Trim −24 to +12 dB in 0.1 dB steps;
  Delay 0 to 50 ms (17 m of sound travel) in whole samples, entered in ms or
  in samples, its stepper moving one sample, as `.cfg` delays are whole
  samples (EDGE-9's fractional delays come later); Polarity Normal or
  Inverted. Delays are kept in milliseconds and rounded to whole samples at
  each rate, so a rate change keeps the time. The delay line is allocated
  for 50 ms at the host's rate when the processor is built.
- **Mute and Solo.** Mute is saved with the project. Solo is a temporary
  audition, not saved: soloing outputs plays only them, and **Mute takes
  precedence over Solo**, so a muted output stays silent when soloed. While
  any output is soloed a **Clear Solo** button shows above the table.
- **Resets.** **Clear Peaks** clears the meters, as today; **Reset
  Alignment** returns every Trim, Delay and Polarity to neutral and
  unmutes every output, after a confirmation that names what will change.
- **Where it acts.** In `HostProcessor`'s per-output mix, after the
  filter, where Mix and Bypass already combine the filtered and dry
  signals. Each output's Trim, its polarity (× −1 when inverted) and its
  Mute and Solo (× 0 when silenced) become part of that output's filtered
  gain and dry gain, ramped as one product (below); a whole-sample delay
  follows, before the meters, so the meters show what leaves. There is no
  separate trim stage after Mix and Bypass.
- **Alignment stays on during Bypass**, so the speakers stay aligned when
  comparing corrected and uncorrected sound, and Mix at 0% and Bypass sound
  the same, as today. It is clearly indicated: while bypassed and any
  output setting is away from neutral, the panel's heading reads "Speakers
  (alignment still applies while bypassed)", and the Status says so too.
- **Safe by construction.** It only scales, inverts and delays each output
  of what the processor made: it never routes, so solo never sends
  unfiltered audio to a driver, and a crossover's filtering stays
  throughout. What Bypass and a failure play is unchanged before the stage
  (silence where there is no dry signal), so a crossover stays silent.
- **One layout's calibration never reaches another.** The settings record
  the layout they were made for: the output count, the speaker positions
  the filter's channel mask names when it has one, and, for every output,
  its **routing signature**: which inputs feed it, taken from the filter's
  paths. A crossover `.cfg` usually has no channel mask
  (`channel_mask = 0`), so for it the signature is what tells one
  six-output layout from another: a three-way stereo crossover, where
  each input feeds three outputs, from a six-channel correction, where
  each input feeds its own output. It uses only what the configuration
  holds, which a reopened project has too (a `Configuration` keeps no file
  names), so a revised crossover keeps its calibration whatever its files
  are called. The state saves it as a 64-bit hash of the output count, the
  channel mask and each output's inputs. When the playing filter's layout
  differs (another slot, a reload,
  a list entry for another format), the settings are held but not applied:
  the outputs play as the filter makes them, and the panel's heading and
  the Status say why ("Output settings were made for 6 outputs (Left bass,
  …); this filter has 2, so they are not applied"), with **Apply Anyway**
  for a user who renamed speakers on purpose and **Reset Alignment**.
- **What Clip-safe guarantees, exactly.** With Gain mode Clip-safe,
  full-scale input cannot make the **filtered** signal exceed full scale at
  any output, its trim included: the Clip-safe figure uses each output's
  bound times its trim, so a positive trim lowers it. It holds at every
  sample, transitions included (below). Clip-safe never scales the **dry**
  signal, which Mix and Bypass pass as set, because a comparison with Mix
  or Bypass must keep the dry level the user chose. So at an output with a
  positive trim, the dry share (Mix below 100%, or Bypass) is raised by the
  trim and can exceed full scale: that output's bound is
  trim × (Mix × filtered bound × gain + (1 − Mix)), using the shares the
  processor plays. With Clip-safe holding the filtered share at its bound
  (filtered bound × gain × trim = 1) this is Mix + (1 − Mix) × trim: a
  +3.0 dB trim (× 1.41) at Mix 70% gives 0.7 + 0.3 × 1.41 = 1.12, 1.0 dB
  over, and under Bypass, where only the dry signal plays, the whole
  trim. The theoretical peak in Technical details includes the dry share,
  and when it exceeds full scale an [exception](#exceptions) says so
  ("Left treble's +3.0 dB trim also raises the dry signal at Mix 70%:
  full-scale input could exceed clipping by up to 1.0 dB"), suggesting a
  lower trim or a lower input level.
- **One ramp per output, never two that multiply** (jrp, 13 December
  2026). Ramping a trim and the gain that compensates for it separately
  overshoots: with an identity filter, a trim from 0 to +6 dB and the
  Clip-safe gain from 0 to −6 dB, both ends are at full scale, but two
  independent linear ramps reach 1.5 × 0.75 = 1.125, +1.02 dB, halfway.
  So the output stage does not ramp Trim on its own. At each change the
  processor computes, for each output, the product of every factor that
  reaches it from each filter (that filter's gain and matching offset,
  Mix, its level, Trim, polarity, mute and solo), one product for the
  filtered share and one for the dry, and ramps each product linearly from
  its present value to its new target. A linear ramp between two values
  stays between them, and a sum of such terms stays below the larger of
  its two end bounds, so a transition never exceeds the bound at either
  end; during a switch the two filters' crossfade shares sum to 1, so the
  bound holds there too. A change that arrives during a ramp starts a new
  ramp from the values playing.
- **No clicks.** Those products ramp over the 1.33 ms gain ramp
  (PLUG-17); polarity ramps through zero. A delay change crossfades
  between the old and new read positions over 5.33 ms. All are audio-thread
  changes of preallocated state.
- **Latency and tail.** Output delays shift outputs against each other
  and add no reported latency, as `.cfg` output delays do today. While any
  output setting is away from neutral the reported tail includes the delay
  line's whole 50 ms, so editing a delay never changes a tail the host has
  already read ([the tail a bank reports](#the-tail-a-bank-reports)).
- **Bit-identical at neutral.** With every row at 0 dB, 0 ms, Normal,
  unmuted and no solo, the stage is skipped and the output is bit-identical
  to today's, which the oracle tests check.
- **Saved** in CNVS 7 with the bank ([saving](#saving)). **Host
  automation** of the output settings is deferred (jrp, 12 December 2026),
  so LV2 users, who have no window, cannot reach the panel yet. LV2
  restores the output settings with the rest of the state and applies
  them, the layout check included, so a project or preset sounds the same
  in every format; with no window, its log lists them when they apply
  ("Output settings from the saved state apply: Out 5 −2.0 dB, 0.45 ms,
  inverted"). On VST3 the
  window's changes reach the processor's control side through the bridge,
  as `load_file()` does, and travel in the component state, so a processor
  the host never pairs with a controller plays what its state holds.

## The filter display

**Built in steps 7 and 8** (EDGE-2, pull request #762) as one model,
[`portable/response_view.hpp`](../../../portable/response_view.hpp), that
both windows draw: AppKit with an Audio Graph on macOS, GDI with a chart
role on Windows ([the window](../../use/plugin-window.md#what-the-window-shows)).
It follows this section except in these details:

- The analysis runs on a low-priority thread of each instance's own
  (`portable/response_worker.hpp`), started when Response first asks for a
  filter and stopped when the window leaves Response, not on one worker
  for the library; it keeps the last two results, so switching back to a
  filter shown a moment ago needs no new analysis. When the library
  closes, every instance's analysis stops and its thread is waited for,
  leaked instances' included (`ResponseAnalysis::close_all()`). No VST3
  interface reaches the analysis, so `vst3.unload` cannot start one;
  `native.response_worker`'s `closed_while_leaked` checks this instead.
- The effective response is the routing and the gain the filter plays at,
  with what Mix and Bypass do said in the caption: per-output trims,
  delays, mute and solo wait for the Outputs panel (EDGE-20), and the
  overlay for banks in the window (EDGE-4).
- The window resizes where the host allows it (the follow-up pull
  request, #767): from 560 points wide with no widest, the plot taking the
  extra height and width; PLUG-110 (#772) then made the frame stable, the
  height shared out by `frame_layout()` in `portable/window_model.hpp`
  (see the layout policy above); Show Cursor and Copy Data move beside Plot
  shows where that line has room; prose (messages, notes, Technical
  details) keeps to lines of about 75 characters and the settings' rows
  keep their controls together, while the plot, tables and file names
  take the width (jrp, 21 December 2026: "readability the constraint on
  the contents, and available screen space the constraint on the
  window"); the size the user gave is remembered
  with the display preferences. Speakers beside Response (decision 21)
  and the other speakers' annotations a larger window adds are not built.

### What it shows

Each view shows **pairs**: the response from one input to one output, the
sum of every path between them with its route gain and sign
([route numbers](../../use/configuration.md#route-numbers-combine-a-channel-and-a-gain),
a signed zero included) and the input and output delays applied. That is
what a listener hears from that input at that output; a single path would
hide a crossover leg's summing. A picker chooses the input; every output
that input reaches is drawn, up to eight curves, told apart by line style
and a label at each curve's end as well as colour. During a comparison
it overlays the other slot ([the overlay](#the-overlay)).

**What the plot includes** (jrp, 13 December 2026). By default the plot
shows the **effective response**: what each speaker receives from the
playing slot, its routing gains and delays, the gain it plays at (the
Gain setting in Manual mode, the slot's own figure in Estimated and
Clip-safe, which differ between slots), its level-matching offset, and
each output's Trim, Delay and Polarity. A muted output, or
one silenced by another's Solo, is listed in the legend as "muted" and not
drawn. **Filter only** shows the filter as designed, with its routing
gains and delays and nothing after it, which is what
`--inspect --response` reports. So a comparison of two slots shows the
level difference the listener hears, Gain mode included. **Mix** is not
drawn into the curves, since the dry share is not a filter response; while
Mix is below 100% the caption says how it changes what is heard ("At Mix
70%, you hear this at −3.1 dB plus the dry signal at −10.5 dB"), and under
Bypass the caption says that the plot shows what will play when Bypass is
off. The caption always names the mode ("As each speaker receives it:
gain, matching and speaker settings included"). The effective response is the analysis's result with each output's gain,
sign and whole-sample delay applied (a scale, a sign and a linear phase),
so a trim or delay change redraws at once without recomputing. The
cursor, the annotations, the findings and Copy Data all describe the mode
shown, and Copy Data's first line names it.

**Contributing paths stay identifiable.** Where a pair is the sum of more
than one path (a `.cfg` that routes two IR channels to one output, a
crossover leg), **Show Paths** draws each path's curve thinly under the
pair's, labelled with its number, route, gain and delay ("Path 2: In 1 →
Out 5, −6.0 dB, 0.20 ms"), and the Routing view and the JSON list every
path. The command line adds each path's file and channel, which
inspection reads from the `.cfg` (`InspectedFilterPath`); the plug-in's
configuration, restored from a project as often as loaded from a file,
holds no file names, so the window identifies paths by route (EDGE-2's
acceptance: paths stay identifiable "where the source information is
available"). A single file has one path per pair,
so the option is hidden.

**The selected speaker.** One output is selected at a time, in the
legend, the speaker strip or the table; its curve is drawn heavier and the
others fainter, and the findings under the plot are about it
([what the window says](#what-the-window-says)). The selection survives
resizing, a switch and a change of view.

**Annotations.** The Frequency view labels on the plot what a reader
would otherwise hunt for: each **crossover** (where two outputs of the
same input meet, with a dashed line and its frequency), and the selected
speaker's **largest cut** and **largest boost** beyond 1 dB, or during a
comparison its largest difference from the other slot ("B is 1.0 dB below
D at 9 kHz"); the larger window adds the other speakers' and the speaker
settings ("Treble trim −2.0 dB, inverted"). Labels are in the caption font with a background halo, at most
four, placed clear of the curves; the other views label their own
landmarks (the first arrival; the decay time of each band). The
annotations are the summary's figures, so they and the text agree.

**A precision cursor on demand.** **Show Cursor** (off by default, and
remembered) or focusing the plot shows a vertical cursor and a readout
line under the plot with every curve's value at that point, in the mode
shown ("Cursor at 63 Hz, as heard: Left bass B −1.8 dB, D 0.0 dB · Left
mid −28.4 dB"); its position survives resizing and a switch. Keyboard and
screen-reader use is in [accessibility](#accessibility).

The **first arrival** of a pair is its first sample whose magnitude reaches
20 dB below the pair's peak, the onset ISO 3382-1 uses.

| View | What it draws | What it is for | Summary text (examples) |
| --- | --- | --- | --- |
| **Impulse** | **Start**: the waveform from 5 ms before the first arrival to 50 ms after it, linear; **Whole**: the envelope of the whole response in dB below its peak, one column per pixel | Arrival time, polarity, pre-ringing, early reflections; tail length and noise floor | "Out 1: first arrival at 2.08 ms, positive; peak at 2.10 ms; falls 60 dB below the peak by 1.84 s." |
| **Frequency** | Magnitude in dB on a logarithmic axis, 20 Hz to 20 kHz (to the Nyquist frequency when higher), smoothed by none, 1/24, 1/6 or 1/3 octave (default 1/6) | What the filter boosts or cuts | "Out 1: within ±1 dB from 45 Hz to 12 kHz; −6 dB at 32 Hz and 17 kHz; largest boost +4.2 dB at 63 Hz." |
| **Phase** | Phase in degrees, wrapped to ±180°, after removing the first arrival's delay; group delay in ms under it, blank where the magnitude is more than 40 dB below its maximum. For a filter whose decay lasts longer than 0.5 s, whose diffuse tail has noise-like phase, both cover the **Start** window only, and the view says so | Timing and alignment; linear-phase or minimum-phase behaviour | "Out 1: group delay 0.4 ms at 1 kHz, 6.1 ms at 50 Hz, after a 2.08 ms arrival." |
| **Decay** | The energy decay curve (Schroeder's backward integral) in dB against time, broadband and, with **By band**, in octave bands from 125 Hz to 8 kHz, each curve labelled with its decay time; the decay times by band in a **Details** disclosure under it ([interpretation](#what-the-window-says)) | How a reverb dies away, by frequency | "Broadband T30 2.21 s, EDT 1.97 s; longest at 125 Hz (2.90 s), shortest at 8 kHz (1.10 s)." |
| **Routing** | A native table of inputs (rows) by outputs (columns); each cell names the IR file and channel with its gain (`×0.5`, `−6.0 dB`, sign) and delay; the input and output delays label the rows and columns | Whether a crossover or a true-stereo file is wired as intended | "4 paths: In 1 → Out 1 (hall.wav ch 1), In 1 → Out 2 (ch 2), …; Out 3 delayed 1.25 ms." |

The summaries in the table are the **Measured** line of each view's
interpretation; what they might mean, and what to try, follow the rules
in [what the window says](#what-the-window-says).

**Decay times follow ISO 3382-1.** EDT is fitted between 0 and −10 dB of
the decay curve, T20 between −5 and −25 dB, T30 between −5 and −35 dB. The
curve is integrated down to where the response meets its noise floor, found
by Lundeby's iterative method (1995); a response with no noise floor (a
synthetic tail ending in exact zeros or far below the float floor) is
integrated to its end. T30 is shown when the decay spans at least 45 dB
above the floor, T20 (labelled as such) for 35 to 45 dB, and otherwise
"Reverberation time not measurable (the decay reaches only 28 dB above the
noise)".

**Which view opens first.** The user's preference is remembered across
sessions and hosts, beside the Recent Filters list
(`recent_files_path()`: Application Support on the Mac since PLUG-29,
beside the log elsewhere) and never in a project: the view, the smoothing, **Show
difference**, **Show Cursor** and **Filter only**. Until the user chooses a view,
**Frequency** opens for a filter whose decay ends within 0.5 s and
**Decay** for a longer one: a choice of view by length alone, which names
no purpose (decision 14).

### The overlay

When two slots are compared (Before and Now, or the playing slot and its
partner in [the comparison](#the-comparison)), every view draws both: the other dashed, the
playing one solid, both labelled. **Frequency** adds the difference in a
strip under the plot, ±6 dB unless it needs more (**Show difference**, on
by default); **Impulse** and **Decay** overlay both; **Routing** marks the
cells whose file, gain or delay differ. The summary becomes a comparison:
"Now vs Before: +1.8 dB at 63 Hz, within ±0.3 dB above 200 Hz; first
arrival 0.21 ms later; T30 at 1 kHz 1.92 s → 2.05 s."

### Computing the analysis

**Built in step 6** (EDGE-2, pull request #735) as
[`portable/response.hpp`](../../../portable/response.hpp), behind
[`--inspect --response`](../../use/command-line-checks.md#what-a-filter-does).
It follows this section except in these details, which steps 7 and 8
build on:

- The summaries are a `ResponseSummary` for each pair (the Impulse,
  Frequency, Phase and Decay lines), and `routing_summary()` names each
  path with what the caller knows of its source.
- Group delay is kept in double precision: the 10^−9 s acceptance for a
  long delay is finer than a float holds.
- Each decay curve's 400 points cover its own band's integration limit, so
  no full-length curve is kept.
- Every pair lists its paths with their gains; a path's own magnitude is
  computed only when the pair has more than one.
- **No decay times (jrp, 20 December 2026).** EDT, T20 and T30 were taken
  out of step 6 after five review rounds kept finding curves that each
  acceptance rule misjudged; deciding when a curve supports a time is
  EDGE-27. The energy-decay curves stay. Each band's curve starts at that
  band's own onset (its first sample within 20 dB of its peak before the
  integration limit), and the noise floor and the range are measured from
  the first sound, so a delay changes nothing. #735's commit 862cc58 keeps
  the last attempt and its acceptance suite of every counterexample.
  *Since:* EDGE-27 added the times, each given only when its curve passes
  coverage, linearity and reliability checks chosen on measured responses
  ([research record](../../archive/test-results/2026-12-20-edge-27-decay-times/README.md)).
- Loudness is not part of `FilterResponse`: EDGE-4's `pink_level_db()`
  (`portable/comparison.hpp`) already gives it.
- With four bins needed in a cell, some cells use direct sums until the
  transform reaches four times `rate / 0.145 Hz`. The transform is a power
  of two, so at 48 kHz only filters longer than 2^20 frames (21.8 s) need
  none; 65,536 taps at 48 kHz need them below 25 Hz. The cost on PERF-3's
  workloads is in the
  [measurement record](../../archive/test-results/2026-12-20-edge-2-response-cost/README.md).

A new private static library, `convolver_analysis`, holds the analysis, the
loudness for level matching and the summary text, so both the plug-ins
(`convolver_host`) and the command line (`convolver_cli`, which links only
`Convolver::core` and `Convolver::io` today) can link it. It stays out of
the installed library until someone asks for it there, now that API-1
has merged (#629).

```cpp
// portable/response.hpp (sketch)
struct ResponseOptions { std::size_t max_pairs = 64; };
struct PathResponse {                           // One route that feeds a pair.
    std::size_t index;                          // In Configuration::paths.
    double gain, delay_s;                       // As routed, sign included.
    std::vector<float> magnitude_db;            // Per grid cell.
};
struct PairResponse {
    std::size_t input, output;                  // 0-based.
    std::vector<float> magnitude_db, phase_deg, group_delay_ms; // Per grid cell.
    std::vector<float> start, envelope_db;      // Impulse view's two scales.
    std::array<std::vector<float>, 8> decay_db; // Broadband, then 125 Hz to 8 kHz.
    double first_arrival_s, peak_s;
    std::array<std::optional<double>, 8> t30_s, t20_s, edt_s;
    std::vector<PathResponse> paths;            // When more than one path makes the pair.
};
struct FilterResponse {
    int sample_rate;
    std::vector<float> cell_edges;              // 1/48 octave from 10 Hz.
    std::vector<PairResponse> pairs;
    std::size_t pairs_left_out = 0;             // Beyond max_pairs.
    double loudness_db;                         // For level matching.
};
FilterResponse analyse_response(const Configuration&, const ResponseOptions& = {},
                                const std::atomic<bool>* cancel = nullptr);
std::vector<std::string> response_summaries(const FilterResponse&); // Per view and pair.
```

- **A double-precision transform is added.** The engine's vendored Ooura
  transform is single precision (`portable/third_party/ooura/`, whose README
  asks for it to stay as it is), and only the PFFFT and Ooura builds compile
  it. The library adds Ooura's real transform with a double-precision type
  (as upstream and `historical/fft/fftsg.cpp` have it) as its own vendored
  copy, compiled in every configuration, so the analysis is the same on
  every platform whatever FFT the engine uses.
- **Pairs, then one transform each.** Each pair of length `L` is summed
  in double precision and transformed once, zero-padded to the power of
  two at or above `max(L, min(8L, rate / 0.145 Hz))`: fine enough for the
  narrowest grid cell (0.145 Hz at 10 Hz) when the filter is long enough
  to vary that finely, and only eight times the length when it is not.
  **A cell's value does not depend on how it was computed**: it is the
  power average of `H` at the cell's frequencies, which are the
  transform's bins inside the cell when there are at least four, and
  otherwise four frequencies evenly spaced across the cell, evaluated
  directly from the taps. The direct sums cost 4 × narrow cells × taps,
  which peaks for mid-length filters and never exceeds roughly the work of
  the full-size transform it replaces: at 192 kHz, about 17 million
  complex multiply-adds for a 65,536-tap pair (64 cells below 25 Hz), about
  as much as one 2^21-point transform; 8 million at 131,072 taps; none from
  262,144 taps, where the transform resolves every cell; 0.14 million for
  a 64-tap crossover, which takes a 512-point transform. A 30 s filter at
  48 kHz still takes 2^21 points. Group delay uses a
  second transform of `n·h[n]` (the derivative property), which needs no
  phase unwrapping.
- **Cells, not point samples.** The grid is 1/48-octave cells from 10 Hz
  (about 540 to 24 kHz). A cell's magnitude is the power average of its
  bins; its group delay the power-weighted average; its phase the angle of
  the sum of its bins after removing the first arrival's delay. A long
  reverb's fine structure is averaged, not sampled. The window's smoothing
  averages cells in power, so changing it needs no recomputation.
- **Small results.** 1,000 envelope columns, 400 points per decay curve,
  the Start window at the filter's rate (at most 11,000 samples at
  192 kHz): about 30 KiB a pair, about 2 MiB for an 8 × 8 matrix. Pairs
  past `max_pairs` (the command line accepts more than 8 channels) are
  counted, in the window and the JSON.
- **Cost.** One pair of a 30 s filter at 48 kHz is two transforms of 2^21
  points, a few tens of milliseconds, with one pair's buffers (about
  32 MiB) at a time; a pair of several paths adds one transform a path.
  The first step measures it for PERF-3's workloads.
- **Cancellation** between pairs and transforms, so a closed window or a
  replaced filter stops it promptly.

**Checked independently** (the
[non-negotiable](2026-11-06-edges-over-other-convolvers.md#non-negotiables)
"exact audio" applies to what the display claims). A test oracle sums the
pairs from the paths itself, evaluates `H(f) = Σ h[n]·e^(−jωn)` directly in
double precision at each cell's frequencies as defined above (its bins of
the padded grid, or its four evenly spaced frequencies), forms the same
cell averages and sums the decay energy directly. Acceptance, for short synthetic
filters, sound files and the examples' lists: each cell's magnitude within
0.01 dB of the oracle's wherever it is within 60 dB of the maximum
(smoothing off); a pure delay of `d` samples has group delay `d/rate`
within 10^−9 s; T30 of a synthetic exponential decay of RT60 2.0 s within
2%; first arrival exact to the sample; routing sums exact; loudness within
0.01 dB of the oracle's integral.

**On the command line**, `--response` adds a `response` object to each
configuration `--inspect --json` inspects in detail (each pair's impulse,
magnitude, phase, group delay, decay curves and decay times, its paths, and
the routing), and the summaries to the text report. It is opt-in because plain inspection promises no FFT work
and a quick answer (`include/convolver/inspection.hpp`); added keys keep
the report at schema 1, as [the JSON rules](../../use/command-line-checks.md)
allow.

### Which work finishes before a filter is accepted

A load (adding, replacing or reloading a slot, keeping a version before,
restoring a project, or a Latency or rate change rebuilding the processor)
is accepted only when the work that a switch or Match levels could need
has finished, on the load's own thread as loads run today:

| Work | When it must be finished |
| --- | --- |
| The playing slot's preparation and its Gain-mode figures (Estimated, Clip-safe, the bound) | Before acceptance, as today |
| Each filled slot's loudness for level matching | Before acceptance of the load that adds, replaces or reloads it, in a bank of two or more or with a version before, so ticking Match levels never waits and a slot is never heard unmatched |
| Every slot's preparation and figures, when the bank qualifies for host switching | Before acceptance of any load of that bank, so a host switch never waits ([switching](#switching)) |
| Other slots' preparation, when host switching is off | Not before acceptance: the pair is prepared, and any other slot when it is chosen as the partner |
| The display's analysis (responses, decay, findings) | Never before acceptance: the analysis worker computes it on demand while the display is shown, and the plot says "Analysing…" meanwhile |

The load-timing limits cover the first three, which is why the size rule
counts them.

### Data flow

Nothing new runs on the audio thread, and nothing new runs inside an
everyday load.

```mermaid
flowchart LR
    W[Window timer, UI thread] -- "wants response for filter id N, input i" --> C[Control side]
    C -- "shared_ptr to the immutable Configuration" --> A[Analysis worker, low priority]
    A -- "FilterResponse, tagged with id N, via a weak reference" --> C
    C -- "VST3: controller bridge; AU: property, by value" --> W
    P[HostProcessor, audio thread] -. "unchanged" .- C
```

1. **Only while shown.** The window asks for the playing slot's response
   only while the display is open and on screen, on its 500 ms refresh
   (`view::refresh_ms`), by the identity of the **configuration that
   plays**: `HostFilter::filter_identity()`, the `configuration_identity()`
   of `filter()`, which for a configuration list is the entry chosen for
   the host's format. The report's present `filter_identity` field is
   `saved_identity()`, the list's identity whenever a list plays, so it
   stays the same when a format change moves a list from its stereo entry
   to its six-output one (checked on 1.3.18, `host_report.cpp`); it keeps
   naming what is saved, and the report gains a separate field for the
   playing configuration's identity, which the analysis request, the cache
   and the overlay use.
2. **A worker, not the host's thread.** The control side hands the shared,
   immutable `Configuration` (`HostFilter::filter()`, PLUG-39 step 4a) to
   one worker per plug-in library at low priority (macOS's utility quality
   of service; Windows' below-normal priority), newest request first, with a
   weak reference to the instance's result, so an instance destroyed
   mid-analysis drops its result. It computes the display's analysis and
   nothing else: no figure that a switch, matching or acceptance waits for
   ([which work finishes before acceptance](#which-work-finishes-before-a-filter-is-accepted)).
3. **Its lifetime follows PERF-50's reclaimer**
   (`portable/host_processor.cpp`): started on demand, returning when idle,
   never joined from static destruction or under Windows' loader lock
   (ROBUST-20), so unloading the plug-in mid-analysis neither hangs nor
   crashes.
4. **Cached by the playing configuration's identity** and the input, the
   playing slot's and a compared slot's, so switching slots or list entries
   redraws at once and never shows another filter's response.
5. **To the window by value**: on the Audio Unit a new custom property
   whose element is the input, as the report travels by value today
   (`plugins/au/view_properties.hpp`; `reset_meters_property` is 64005, so
   the new properties take the next numbers); on VST3 through the
   controller bridge (`PairView`), as the report does. LV2 has no window;
   its users have `--inspect --response`.
6. **Meanwhile** the plot and the summary say "Analysing room.cfg…".

## Processing time

BruteFIR reports a real-time index; Convolver's measurements of callback
time stay in developer pages. Under **Technical details** a **Processing
time** line gives these figures, since the last Clear Peaks, as plain
numbers with no gauge, bar or coloured indicator (jrp, 12 December 2026):

| Fact | Example |
| --- | --- |
| Callback budget: the host's block and the time it allows | 128 frames, 2.67 ms |
| Convolver's time per callback, average and maximum | 0.08 ms, 0.42 ms |
| Maximum as a share of the budget | 16% |
| Overruns: callbacks that took longer than the budget | 0 |

- **Calls that are not real time are not counted.** A call with no
  frames is skipped. An offline render (VST3's `kOffline` process mode,
  the Audio Unit's offline render property) runs at whatever speed the
  host chooses, so it is neither timed against a budget nor counted as an
  overrun, and the line says "Offline render: not measured". LV2 is not
  measured: it has no window to show the line and no offline flag, so it
  pays no clock reads.
- **Measured per host callback, around Convolver's own work**: VST3's
  `process()` from start to end, and the Audio Unit's render from after
  `PullInput()` returns (which runs the host's upstream graph, not
  Convolver) to its end, with the monotonic clock; not per
  `HostProcessor::process()`, which VST3 calls once per segment between
  bypass and slot changes.
- **Judged against the host's largest block.** The budget is the time
  of the host's maximum block (VST3's `maxSamplesPerBlock`, the Audio
  Unit's maximum frames per slice), and a call is an overrun only when it
  takes longer than that. A host that splits a block (3 frames at a loop
  point, then the rest) gives the pieces the device's time together, and
  partitioned convolution may do a whole block's transform in the small
  piece, so a per-call budget would report false overruns. The average
  share is the total time over the audio time processed.
- **Counters of its own.** Each adapter keeps the count, the total, the
  maximum and the overruns in relaxed atomics that only the audio thread
  writes, with a reset generation that Clear Peaks advances and the audio
  thread honours at its next call. They are not part of the meters'
  publication (`HostProcessor::publish_meters()`, once per processing
  chunk, which one host callback can span several times). No allocation
  or lock, and no system call beyond the clock read (no production code
  reads a clock on the audio thread today;
  `tests/native/callback_benchmark.cpp` does).
- **Said plainly**: "Time spent inside Convolver's processing, measured by
  the clock, so it includes any time the system took the processor away;
  the host, other plug-ins and the audio device can still cause dropouts."
  When the
  longest block passes 50% of the time allowed, the line suggests a larger
  Latency, which uses less processor time per block.
- **Bit-identical audio**; the cost is two clock reads a callback.

**Built** (EDGE-23, 17 December 2026; [the window](../../use/plugin-window.md#what-the-window-shows),
[diagnostics contract](../../develop/plugin-diagnostics.md)) as above, except
that the counters live once in the shared `HostProcessor` that VST3 and the
Audio Unit both play through (`count_time()`, apart from the meters'
publication), reset with the Output measurements (Clear Peaks, an accepted
load, a new start) so both cover the same audio, and the figures are
shown, after jrp's review of PR 697, as short labelled lines (Processing
time, Average block, Longest block, Blocks over the largest block's time,
Suggestion, Offline render) with an **About these figures** line under
them that also says many hosts send smaller blocks than the largest they
name.

## The window

jrp's principle (12 and 13 December 2026): **one window that gains
detail as it grows, with the listening decision always at its centre.**
People choose a correction or a space by ear; the figures tell them where
to listen, what to try and whether anything needs fixing first. What the
user selects, what they hear, what they see and what Convolver explains
always correspond. Users of room-correction and reverb tools ask for
exactly that: they judge a target by ear days later, distrust a correction
they cannot hear against the uncorrected sound, and want to know when a
boost is risky, when latency gets in the way of recording, and when a
reverb's tail is cut short. The design is jrp's Option E, adopted on
13 December 2026 from five whole-window mock-ups.

The rule that settles every layout question (jrp, 13 December 2026,
after two outside reviews of the step 0 measurements):

> **Listening is the default activity. Analysis is available when wanted.
> Calibration is available when needed. Problems are impossible to
> overlook.**

So the playing state and the next listening action are always in view;
analysis, the speakers' monitoring and calibration, and technical
details each have a **workspace** of their own (decision 19); and no
problem is ever silently hidden or dismissed: a persistent summary gives
its severity and the count, the most serious problem shows with its
remedy, and the complete list is one click away.

### What the window says

Every interpretation, under the plot and in an exception, has three parts,
kept apart:

| Part | What it holds | Example |
| --- | --- | --- |
| **Measured** | A fact Convolver established from the filter or the signal, with its figure | "Left bass: B has 1.8 dB less bass than D at 63 Hz." |
| **Might mean** | What a listener might hear, hedged, naming what the filter alone cannot show | "Less boom near 63 Hz, if your room has a peak there; only a room measurement can show that." |
| **Try** | A listening action | "Try switching between B and D during a steady bass line." |

**What shows at once** (jrp, 13 December 2026, from an outside review):
the Measured line as a plain headline, then the Try line, then
**▸ More about this difference** (with one filter **▸ More about this
filter**, so nobody wonders what is compared), which opens the Might mean
line, the rest of the measurement ("above 200 Hz they differ by under
1 dB") and the other findings. That is the finding's only form, at every size, so a
window never has to shorten it to make room; a newcomer gets something to
do at once, and the hedged reading stays one click away.

- **Only what the filter shows.** A filter's response says what it does,
  not why, and not what it is for: wording about rooms or corrections
  appears only once a reference is marked. Convolver never says that the room has a resonance, that a
  correction worked or that drivers arrive together: it says what was cut,
  boosted or delayed, and names the measurement that would show the rest.
- **One finding, then more on demand.** Under the plot is one finding and
  one suggestion, about the **selected speaker**, whose headline starts
  with its name ("Left bass: …"): during a comparison the largest
  difference between the pair at that speaker, otherwise its largest cut
  or boost. **▸ More about this difference** lists the rest, each headed with its scope:
  another speaker, or **All speakers** for a finding about the whole bank
  (a crossover's slopes, the delay added). Selecting another speaker
  changes the finding; it never describes one speaker while another is
  highlighted.
- **One action per decision.** The comparison's question and its two
  buttons are the action; findings point to them in words ("Switch between
  B and D on cymbals"), never with a repeated button.
- **Reverbs too.** The Decay view starts with one broadband decay curve
  and a plain finding ("Fades by 60 dB in 2.4 s across the whole range."),
  and **Show Bands** adds the octave bands, each labelled with its decay
  time ("The bass takes 3.1 s to fade by 60 dB, the treble 1.1 s"). The
  individual decay times (T30 or T20, and EDT, by octave band) are in a
  **Decay times by band** disclosure, closed by default and remembered,
  and in Copy Data.
- **Where the words come from.** The Measured text is
  `response_summaries()`'s, shared with `--inspect --response`; the Might
  mean and Try text comes from rules in `portable/window_model`, one rule
  per finding, each tested for its wording and the conditions that
  produce it.

### The comparison

With two or more filled slots, the comparison is the window's main
control: a heading that asks the listener's question, and the two slots of
the **pair** side by side. A listener must be able to answer three
questions at a glance: what am I hearing, what happens if I press this,
and is there anything to attend to first (jrp, 13 December 2026, from an
outside review).

| Playing side (a status) | Other side (a button, and a menu beside it) |
| --- | --- |
| **✓ Playing B · Revised** | **Play D · Reference** |
| Version 3 · matched −1.6 dB | Uncorrected · matched 0.0 dB |
| | **Compare with…** (a menu of its own) |

- **Every filter's figures are its own.** A slot's curve, findings,
  peak bound and level are the same whether it plays, is the candidate,
  is Before or Now, or has just been kept; only the overlay and the
  difference change with the pair (the walkthrough of 19 December 2026).
- **The playing side is a status, not a button**: a check mark, the word
  Playing and the slot, in the label colour inside an outline in the
  accent colour, so it reads in Light and Dark alike (white text on the
  accent measured only 4.0:1 on macOS, under the 4.5:1 text needs). Its
  line gives the version and its matching offset; revision times go to
  its tooltip and Technical details.
- **The other side says what pressing it does**: **Play D · Reference**,
  with the slot's own line under it. Pressing it switches by the ordinary
  switch and crossfade, and each slot **keeps its side**: D's side becomes
  the playing status and B's becomes **Play B · Revised**.
- **Choosing and playing are different controls.** **Compare with…**, a
  menu beside the Play button and visibly separate from it, chooses the
  **candidate** for the other side; it never plays. It replaced **Change
  D…** in jrp's revision of 13 December 2026, since it says what the
  listener means to do rather than which slot it replaces. The two sides
  are equal and keep their full words; the menu takes its own natural
  width ([layout policy](#layout-policy)), and a name too long for its
  side is cut in the middle, whole in its tooltip and accessible name.
  The walkthrough checks that a newcomer reads **Compare with…** as
  choosing without playing.

- **The question** is neutral, so it never prejudges the result:
  "**Which do you prefer?**", or "**Which correction do you prefer?**"
  once the user has marked an uncorrected reference, which says the bank
  holds corrections. Convolver never infers the purpose from a filter's
  length: a guitar cabinet and a short reverb are as short as a
  correction. The length chooses only which view opens first. Beside the
  question are **Match levels** (the one name for it everywhere) and
  **Start Blind Test**.
- **The playing slot is always in the pair** (jrp, 13 December 2026).
  Only the other side has **Compare with…**, to choose another filled slot as
  the **candidate**: the plot overlays it, the findings compare with it and
  any [exception](#exceptions) it raises shows beside it at once, but
  nothing plays until **Play** is pressed.
- **The default pair** is the playing slot and the uncorrected reference
  when one is marked, otherwise the slot played before.
- **Before and Now** separate listening from deciding: **Play Before** and
  the playing status switch between the versions as above, and a
  separate row under the pair puts **Keep Now** under Now and **Keep
  Before** under Before, with a line that says why the pair is there and
  what Auto-Reload does
  ([Auto-Reload keeps the version before](#auto-reload-keeps-the-version-before)):
  "Living room 48k.cfg changed at 19:47; the version before is kept to
  compare. Each save replaces Now." Keeping one says what plays and what
  waits. There is no Compare with…, since a
  version is compared only with its predecessor.
- **Host switching** (automation, program changes, the LV2 port) changes
  the playing slot. The sides never move: if the new slot was the
  candidate, the two sides exchange roles where they stand; otherwise the
  new slot takes the playing side and the slot it replaced becomes the
  candidate on the other side.
- **Level matching is bank-wide** ([level matching](#level-matching-and-blind-mode)),
  so changing the partner never changes the level of the slot that plays;
  each side shows its slot's offset.
- **Blind** relabels the pair **1** and **2** and hides the names and the
  plot for the round, as decided.

With one filter there is no comparison and no slot letter anywhere in the
window ([what a bank is](#what-a-bank-is)): the heading is the filter's
name and a plain sentence of what it measurably does, never what it is
for ("True stereo, 4.2 s long: each input reaches both outputs.";
"Two inputs to six outputs, crossing over at 300 Hz and 3 kHz."), and
Choose Filter's menu offers **Compare With Another Filter…**. Where the
filter leaves no dry signal, playback says so beside Mix, in today's
words ("The filter's inputs and outputs differ, so there is no dry
signal: Mix has no effect, and bypass plays silence.").
Someone loading one reverb meets none of the machinery for eight
corrections.

### Exceptions

Normal operation needs little explanation, so there is no permanent
checklist. When nothing is wrong, one quiet line under the comparison
gives the two facts listeners check routinely: "Peak so far 3.5 dB below
clipping · delay 12.8 ms (Latency 10.7 ms + 2.1 ms in the filter)". The
total delay is the reported latency, which the Latency setting chooses,
plus the delay inside the filter itself before its first arrival; the two
figures appear together wherever the total does, so they never seem to
disagree. Until the filter's own delay is measured (EDGE-13), the line
gives the Latency alone and calls it that.

Anything that deserves attention appears as an **exception**: a
headline that says what happened and what still plays, a line of detail,
and at most one fix that says what it will change. Every exception,
a refusal or one about the candidate included, belongs to the
**problems area** near the top (decision 19), under the workspace bar
since PLUG-110, described below.

**What was chosen, what plays and what was refused are never confused.**
A refusal names the choice (**Could not load** and the file or preset),
then what is heard (**Still playing**, with the slot and the filter's
name, and **From** the list it came from when a list plays), then the
reason and the fix, as PR #709 makes today's window say (jrp,
19 December 2026): where two files share a name, enough of each folder to
tell them apart; the full paths in Technical details. Where nothing
plays (bypassed, silent, waiting for the host, only the dry signal), the
problem says what is heard instead. In a comparison, a refused
replacement names the slot it was for; that slot keeps its previous
filter, or is marked empty, and never shows as playing, and **Still
playing** always names the playing side.

**Each problem is a record, not a string** (the outside review of
19 December 2026): a stable identity (its kind and what it concerns, so
an update replaces it in place rather than adding another), what it
concerns (a slot, a speaker, or the whole plug-in), its kind (below), its
words, and its fix as an action. The identity keeps the order steady as
problems arrive, change and clear in any order, keeps a fix button's
keyboard focus while its problem's words change, and makes VoiceOver and
Narrator announce a problem once when it arrives, not again when the
window redraws.

| Exception | Example | Fix offered |
| --- | --- | --- |
| A refused filter | "**Could not load “Living room 96k.cfg”.** Still playing B · “Living room 48k.cfg”. left_bass_96k.wav is missing from its folder." | **Choose File…** where another file puts it right |
| Clipping | "**Left bass reached clipping at 21:04.** Clip-safe would lower the level 3.0 dB so that full-scale input cannot clip." | **Use Clip-safe** |
| A candidate that could clip | "**C could clip Left bass by up to 2.5 dB at full input.** B keeps playing. Use Clip-safe protects both filters from clipping and keeps their levels matched." | **Use Clip-safe** |
| An unusually expensive setting | "Latency 1.3 ms uses up to 70% of each buffer's time; dropouts are likely." (needs PERF-2's estimate) | "Use 2.7 ms" |
| Late buffers | "3 buffers were late since 21:00. The computer could not keep up." | A larger Latency |
| An active Solo | "Left treble is soloed: the other speakers are silent." | **Clear Solo** |
| Routing changed | "The speaker settings stay as they were: Out 5 muted, Out 6 −3.0 dB. This filter feeds its outputs differently, so check them." | **Show Speakers** |
| Host switching off | "This bank is too large to switch from the host (310 MiB prepared; the limit is 256 MiB)." | None |

Clip-safe guarantees the filtered signal, and a speaker's trim only lowers
it, so no output setting can break the guarantee.

Clipping exceptions come from the **effective peak bound**: the
theoretical peak of the slot as it would play, with its gain in the
current mode, its matching offset and the dry share, against
full scale, never from the size of a boost alone (a 9 dB boost played
15 dB down is safe). The bound is a worst case for full-scale input, so
the wording is "could", never "will". An unusually large bass boost (more
than +6 dB below 100 Hz, jrp's starting figure of 13 December 2026) is a separate **advisory**
among the findings, not an exception: "C boosts 9.5 dB at 28 Hz, which
asks much more of the woofers and amplifier there". An exception about a
slot that is not playing (a candidate or any other loaded slot) says so
("B keeps playing"), so a risk is known before the first switch, not
after it clips. Exceptions are ordered most serious first, then by when
each first appeared: a **failure** (a refusal or a fault, saying what
plays instead), then what **has happened** (clipping, late buffers: kept
until Clear Peaks starts the measurements afresh or its fix is used,
never acknowledged away), then what **could happen** (a candidate that
could clip, naming the slot before any switch), then **notes**. An
**advisory**, such as the large bass boost, stays with the finding it
belongs to and in Details, not in the problems area; a plain
**information** note, such as why Bypass plays silence, takes the quiet
line's place. **No problem is silently hidden
or dismissed** (jrp, 15 December 2026, decision 19, which replaces the
13 December rule that none was ever shortened): the problems area is
bounded, so that the window stays usable with any number of them.

- **With one problem**, the area is that problem: its symbol, headline,
  detail and fix, as above.
- **With more than one**, a summary line comes first, with the most
  serious one's symbol and the count ("2 problems · the most serious
  first"), and **Review All…** at its end; under it, the most serious
  problem with its fix. **Review All…** opens the **Details** workspace
  at its **Problems** section, where every problem shows whole with its
  fix.
- **A problem too long for the area** (the fallback): its headline
  takes at most two lines and its detail at most three, ending with an
  ellipsis; the summary line then appears even for one problem ("1
  problem · shortened here"), so **Review All…** shows it whole. The fix
  button is always in view, and an accessible name reads the whole text.
- **The count changes only with the problems**: a problem leaves when
  its cause does or when its fix is used, never because something else
  needed the room.

How the window makes room is the [layout policy](#layout-policy).

**Today's states keep their meaning.** No filter, Load failed, Waiting
for host, Mismatch, Audio fault, Silent and Bypassed stay the status
beside the filter's name, in today's words; where the listener has
something to do, the state also appears as a problem at the top in the
form above, with its fix (**Choose File…**, **Try an Example**). With no
filter the Status says so once ("No filter"), the name's place is empty,
and the problem leads with what to do ("Choose a filter to start.") above
its two buttons, naming what an example gives ("Try an Example plays one
at once, such as a concert hall reverb."); with no filter, or after a first load fails, the plot's
place says what will appear there once a filter plays.

### Layout and sizes

Top to bottom, at every size (decision 19; PLUG-110 moved the description
and the bar above the problem, so one arriving or clearing moves neither):

1. **Choose Filter**, the filter's name, the Status and **Bypass** on one
   line (decision 20): Bypass sits with the Status that says whether the
   filter is processing, and stays in view however the window scrolls.
2. **The filter's description**, one line whose room is kept while there
   is no filter. A comparison takes its place; since its height can change,
   whether it stays above the bar is settled when it is built.
3. **The workspace bar**: **Show:** then **Response**, **Speakers** and
   **Details**, a native segmented control (decision 22). Response is the
   default; the label says the bar chooses what the lower part shows, so
   someone who only wants a reverb sees there is nothing to pick.
4. **The problems area**, when there is a problem
   ([exceptions](#exceptions)), with a line across the window under it, or
   **the quiet line** when there is none.
5. **The workspace**, which takes the height left:
   - **Response**: view, input, the legend that selects the speaker, the
     plot, the **difference strip** under a Frequency comparison (about
     50 points, ±6 dB unless it needs more; on by default, as
     [the overlay](#the-overlay) says), the caption with **Plot shows:
     Effective response ▾** (or Filter only) and **▸ Plot options**
     (contextual to the plot: smoothing, Show Cursor, Show difference,
     Show Paths, Copy Data), the finding, and **the selected speaker** in
     one row (jrp, 13 December 2026): the speaker menu, its live level as
     a bar and in dBFS, **Mute**, **Solo** and **Adjust…**, which says
     when the speaker has adjustments ("Adjusted…") and opens the Speakers
     workspace with that speaker selected.
   - **Speakers**, the complete monitoring and calibration workspace:
     **Reset All Peaks** and **Reset All Alignment…**, the table of every
     speaker (its name and output with Mute and Solo; its activity bar,
     live level and peak so far; its adjustments, or "No adjustments"),
     which scrolls within its place past three rows, then the selected
     speaker's **Adjust** box, always open here: Trim, one **Delay** box
     with a unit menu (ms or samples) and the other unit's value beside it
     where there is room, **Polarity:** with its menu, the peak so far and
     **Reset Alignment…**; directly under its heading, before any control,
     a line saying that these settings apply to every filter in the bank,
     so the edit's scope is known before the edit (the walkthrough of
     19 December 2026).
   - **Details**, for technical and infrequently needed information:
     **Problems** (every problem whole, when there is one), **Filter and
     signal** (the host, the filter, the delay, the peak bound: the facts
     today's window shows), **Processing time** (today's labelled lines
     from EDGE-23: the blocks and audio measured, Average block as a share
     of the audio's time, Longest block as a share of the host's largest
     block, Blocks over that time, any Suggestion, and About these
     figures), then **Technical details** with **Copy Diagnostics** and
     **Show Log**.
6. **Playback**, always at the bottom in the same place, with today's
   controls as they are: the **Gain** and **Mix** sliders, each with its
   typed value and unit (and Mix's Dry and Wet ends), **Gain mode** and
   **Latency**. Bypass moved to the top line (decision 20).

Every figure says what it is relative to: live levels in dBFS, the peak
so far in dBFS or as dB below clipping (saying which), gains, trims and
offsets as dB changes, and responses in dB relative to the input, with
the plot's level axis titled.

The window **gains detail as it grows and never loses a capability**
(jrp, 13 December 2026). The rule is decided; the sizes are working
targets. Step 0 lays the window out with native controls at their system
sizes on macOS and Windows; where the complete window needs more height,
the design is simplified and measured again before a size grows, and jrp
sees the measured sizes.

| Size (points) | What it shows |
| --- | --- |
| **560 × 640** (working target), the smallest | The complete window: the comparison, the problems area, the three workspaces and playback. In Response, **▸ More about this difference** and **▸ Decay times by band** are disclosures, and **Plot options** is a menu (PLUG-111) |
| **760 × 680** (working target) | All of the above, with a larger plot and the cursor readout under it (frequency, the selected speaker, both slots' levels and their difference) |
| **960 × 680** (working target) | All of the above, with a wider plot |
| **Speakers beside Response**, where both columns fit (about 950 points on macOS) and the user chooses it | **Speakers beside Response**, a check box at the end of the workspace bar shown only where both fit, puts Speakers in a column of its own width beside Response, which takes all the width left; the bar then offers Response and Details. The choice is remembered with the display preferences; where the window becomes too narrow, Speakers is a workspace again, the workspace the user was in stays, and widening brings the column back (decision 21) |

**Measured so far** (13 December 2026, macOS 26 and Windows at 96 DPI,
before the decisions above): at 560 × 640 the everyday comparison needed
613 points with the finding shortened, the refusal with a candidate that
could clip 687 (679 on Windows), and Before and Now 659; at 760 × 680 the
precision view needed 655. jrp's own check with the one-row speaker
strip and a 50-point difference strip needed 605 to 709 points at the
smallest size, before the sliders were restored. The second
measurements (1092986, 13 December 2026), with today's controls and all
thirteen mock-ups, gave on macOS 651 for the everyday comparison, 715 for
Before and Now, 773 for the exceptions, 685 at 760 and 651 at 960; on
Windows at 100 to 150% scaling 631 to 646, 690 to 710, 775 to 778, 660 to
676 and 627 to 642. jrp's trial with 8 points between sections brought
the macOS figures to 631, 695, 753, 663 and 631 (decision 18).

**Measured with decision 19** (15 December 2026, macOS 26 and Windows at
100% to 150%): the workspace bar added about 30 points, so at ad58a23 the
comparison needed 668 points at 560 × 640 and 687 at 760 × 680 on macOS
(650 and 671 on Windows, up to 686 at 125%), while Speakers at 960 × 680
(627) and Speakers beside Analysis at 1,152 × 680 (655) fitted. With
Bypass beside the Status on the top line and 12-point top and bottom
margins (577b44f, jrp's decision 20), the comparison needs 640
and 659 on macOS and at most 634 and 656 on Windows, so it fits all three
sizes; Before and Now, several problems, a sample rate that does not
suit the filter, a problem too long for its area, long names, Details and
every disclosure open scroll the workspace, as the policy says.

- **State survives resizing**: the selected speaker, the comparison pair,
  the view, the input and the cursor position. Thresholds follow the
  window's width alone; heights between the sizes go to the plot.
- **The smallest size is complete on its own**, because many hosts will not resize
  a plug-in window or resize it badly: larger sizes add space and detail,
  never a feature. The window is resizable where the format allows (VST3
  `canResize` and `checkSizeConstraint`, the Audio Unit view's frame, the
  Win32 window), and each host's behaviour is checked before sign-off.
- **The size is remembered** with the user's display preferences, never
  in a project.

### Layout policy

One policy, owned by shared C++ and followed by both systems (decision
19), decides the layout from the content's measured needs and the space
available; each system measures its own controls and draws. It replaces
rules tuned to fit a set of examples.

- **Regions.** The top (Choose Filter, the comparison or description, the
  workspace bar, the problems area or the quiet line) and playback stay
  in view; the workspace takes the height between them. Which parts of
  the top line give way in a narrow window, how the least height is
  composed and what of a message stays in view are decided once, in
  `portable/window_model` (`top_line_fit()`, `least_height()`,
  `kept_message()` and `explanation_heights()`).
- **Bounded content.** The top's height has a ceiling whatever the
  content: the filter's name takes one line, cut short in the middle with
  the whole in its tooltip and accessible name; the problems area at most
  a summary line, a two-line headline, a three-line detail and its fix
  ([exceptions](#exceptions)); each comparison side's detail at most
  three lines; the quiet line at most two. Playback has a fixed height.
- **Minimum usable dimensions.** 560 points wide. The workspace's least
  height is the Response workspace with the plot at its least (110
  points of curves), the difference strip, the finding's headline and Try,
  and the speaker row; Speakers with three table rows and the Adjust
  box; Details with three lines of its text.
- **A stable frame** (PLUG-110, jrp's decisions of 21 December 2026).
  Nothing moves under the user's pointer unless the user moves or
  resizes it. Once opened, the window changes size only when the user or
  the host resizes it; what it shows never changes its outside
  dimensions. It opens at the size the user last gave a window, or
  560 × 640 the first time, within the screen's visible area; a host's
  or a screen's limit never replaces the size the user chose. It never
  asks the host for another size after opening. The window's size is an
  input to the layout, not something the layout negotiates with the
  host: the top keeps the top edge, playback the bottom edge, and the
  workspace takes the height between them.
- **The least size** the window gives the host (VST3
  `checkSizeConstraint`) is measured from the system's own controls, at
  the display's scaling and text size, and never from what is showing:
  the top with a problem at its least (a two-line headline and three
  lines of explanation), a workspace of a few lines and playback.
- **Overflow, in order of priority.** (1) The problems area's
  explanation gives up height, down to its least, and scrolls; its least
  keeps what was refused (the headline), what still plays and the fix in
  view, and is never less than three lines; a reason too long for the
  window keeps only the three lines, the rest scrolling, so content never
  forces a window at its least height or taller. (2) In the workspace, the
  plot gives up height down to its least. (3) The workspace scrolls as
  one inside its height, under the top, whose workspace bar stays where
  it is, and above playback, with a scroll bar that stays visible while
  there is more to read (as PLUG-109 does for Technical details). Parts
  inside it, such as Speakers' rows and Technical details, take their
  whole height rather than scrolling inside a scrolling workspace. Each
  workspace keeps its scroll position and the keyboard focus when the
  user switches away and back. Space a problem or a disclosure gives back
  goes to the workspace. The height is shared out in this order when the
  window's size, the problem or the workspace shown changes, or Response
  first draws an analysis; any other change inside the workspace (a
  disclosure opening, Speakers' rows, a new answer) keeps the
  explanation's and the plot's heights and scrolls the workspace, so the
  disclosure clicked never moves; another View or Input, chosen above the
  plot, lets the plot fill its room again. (4) A host that forces the window below its
  least height: everything under the line with **Bypass** scrolls as one,
  the workspace at its whole height inside it, so everything stays
  reachable and Bypass stays in view. Words are never cut off: a name is
  cut short with an ellipsis and read whole by its tooltip and
  accessible name, and nothing lies past the window's edge.
- **Playback has a fixed height.** The notes under Gain and Mix and
  beside Latency wrap in full, in slots as tall as the longest of their
  texts at the window's width, so a change of Gain mode, of the dry
  signal or of Latency moves no control and no note is cut; a little
  space is better than either.
- **The host decides the size.** A host may refuse a resize, grant part
  of it, or grant it later; the window lays itself out for the size it
  is given, whatever that is, and remembers only a size the user gave
  it. Problems arriving or clearing, a workspace, a disclosure, a filter
  and a changing level never resize it.
- **Readability is a test.** Making the window wider never makes it
  harder to read or operate: plots and tables take the extra width,
  prose keeps a comfortable line length, and related controls stay
  together.
- **Responsive width.** Thresholds follow the content's measured needs,
  not fixed sizes: the cursor readout appears where the plot is wide
  enough for it; Speakers can go beside Response where both columns'
  measured least widths fit, and only when the user chooses it
  (decision 21). **A wider window never makes the plot narrower and never
  loses a capability**: Response takes all the width Speakers leaves, so
  the plot narrows only when the user puts Speakers beside it. A menu
  takes its own width ("Compare with…" needs 143 points on macOS).
- **More content goes in a workspace.** A new feature joins the workspace
  it belongs to (more outputs in Speakers, processing time in Details);
  it does not add a row to the top or to playback.
- **Continuity.** Switching workspaces, resizing and a problem arriving
  or clearing keep the selected speaker, the comparison pair, adjustments,
  a value the user is still typing, the view, the plot's scale, the
  input, the cursor position, the keyboard focus where its control
  remains, and each workspace's scroll position. **Review All…** opens
  Details at its Problems; the workspace it left keeps its place, so
  choosing it again returns to where the user was. The windows identify
  controls by stable identifiers, never by their visible or accessible
  words, so a change of wording cannot break behaviour or tests.
- **Permanent tests.** When the probes are retired, the window's tests
  keep their checks on each system at the three sizes and the extremes
  (long names, many outputs, several problems, a long problem, every
  disclosure open, each workspace): every control inside the window,
  no words cut off without an ellipsis, the regions within their bounds,
  every control named, and the policy's decisions tested in shared C++
  ([step 1](#phased-delivery)). The outside review of 19 December 2026
  added these, each where its step builds the behaviour:

  | Test | Expected |
  | --- | --- |
  | Laptop, desktop and ultrawide widths, from 560 points (jrp, 21 December 2026, replacing a range to 1,600) | Making the window wider never makes it harder to read or operate: the plot never narrows, except where the user has put Speakers beside it; prose keeps to about 75 characters a line; nothing cut off or lost |
  | Resizing back and forth across the width where Speakers can go beside Response | The selection, focus and scroll positions survive |
  | A host that refuses a resize, or grants part of it | Every control reachable; Bypass in view |
  | A problem arriving while the user types a value | The typed value survives |
  | Command-A, then typing, in a typed value, in each host | The typed text replaces the value |
  | A workspace taller than the height granted, with Speakers beside Response or not | The window keeps the height; the fade shows exactly while more lies below; the workspace scrolls to its end |
  | Reload, Keep Before, Reload | The version on disk is compared again with the one kept |
  | Use Clip-safe with Match levels on, then off | The pair stays matched and the wording says so; off, each slot's reduction is given |
  | Several problems arriving and clearing in different orders | A stable order and the right problems left |
  | A replacement refused during a comparison | What plays and what was refused stay unambiguous |
  | Switching workspaces during a blind round | Nothing reveals a slot |
  | Windows scaling at 100% to 200% and larger system text | Every control readable and usable |
  | Moving between displays of different scaling | The layout is worked out again for the new display |

The first rendered mock-up of the display and the comparison bar, in
Light and Dark mode with synthetic data, was adopted by jrp as the visual
baseline on 12 December 2026. The whole-window mock-ups (layouts A, B and
C on 12 December; Option E at its three sizes, with a single reverb and
with exceptions, on 13 December) are in the project's shared folder
(`2026-12-12-filter-display/`) with the scripts that draw them. Native
sizing, accessibility and Dark mode are still to be checked before the
window design is signed off ([step 0](#phased-delivery)).

- **Controls are native** (`NSSegmentedControl`, `NSPopUpButton`,
  `NSButton`, `NSSlider`, `NSTextField` with a stepper; on Windows push-like radio
  buttons, combo boxes, trackbars, edit boxes with up-down controls and check boxes),
  so they have names, roles, keyboard focus, dark mode and increased
  contrast without extra work. Only the plot, the difference strip and the
  playing side's outline are drawn.
- **Shared behaviour.** What each control means, the summaries, axis ranges,
  ticks and labels come from shared C++ (`portable/window_model`, with the
  analysis library's text), and each system only draws, the
  [PLUG-34 split](2026-11-10-windows-linux-plugin-windows.md#what-comes-first).
- **The workspace, disclosure states** and the window's size are remembered, never
  saved in projects: the display's across sessions with the user's other display
  preferences, the others for the plug-in library's session as today.

## Visual style

jrp asked on 12 December 2026 for an interface that is professional and
functional, "not cyberpunk candy for kids", and later that day adopted the
mock-up's visual language for the whole of Convolver's window, the
existing controls included. The model is a measurement instrument or a
system settings panel: everything drawn carries data or is a control, and
it matches the window around it and the host's own panels. Light and Dark
mode get equal care.

- **Nothing decorative.** No skins, textures, gradients, glows, shadows,
  bevels, drawn knobs or LEDs, neon colours, logos, background images or
  animation. The plot has the plain background of a text view
  (`textBackgroundColor`; `COLOR_WINDOW` on Windows) and a one-pixel border
  in the system separator colour.
- **A quiet grid.** Hairline grid lines in the separator colour, heavier
  only at 0 dB. Frequency lines at 20, 50, 100, 200, 500 Hz, 1, 2, 5, 10
  and 20 kHz, labelled in the window's small caption font with tabular
  digits.
- **Engineering scales.** Logarithmic frequency; decibel axes in steps of
  3, 6 or 10 dB chosen from the data and kept while the same filter is
  shown, so the scale does not jump; time in ms or s. Units on every axis
  and number, rounded to what is meaningful (0.1 dB, three significant
  figures in Hz, ms and s), and each decibel figure says what it is
  relative to ([layout and sizes](#layout-and-sizes)).
- **Restrained colour.** Curves are 1.5-point lines in the system accent
  colour for the first and a fixed order of system colours for the rest,
  following Light and Dark mode and increased contrast; line style and end
  labels carry the distinction too. Every curve keeps 3:1 against the
  plot's background: in Light, orange and green are drawn 35% darker
  (step 0 measured 4.4:1 and 4.3:1 on macOS, against 2.3:1 and 2.2:1 for
  the system colours themselves). A compared slot is dashed in the same
  colour; the difference curve is the plain label colour in its own strip.
  The Decay view's bands are shades of one blue, each labelled with its
  decay time. The Outputs table's levels are figures with one plain
  activity bar each, in a single colour with no zones; a check's verdict
  is a small ✓ or ! symbol in the label colour, never a coloured light.
- **Typography and spacing.** The system font at the window's existing
  sizes, 20-point margins at the sides and 12 points above and below
  (decision 20), 8-point gaps between sections (decision 18), controls aligned with
  the form above them, tabular digits wherever numbers line up (meters,
  tables, facts).
- **Plain language.** Every control and figure has a plain explanation in
  its label or tooltip; no gratuitous graphics or animation.
- **Designed together, then checked.** The whole window, with all four
  features and the present controls brought into the same language, is
  designed first as one set of mock-ups (Light and Dark, at the default
  size and at a laptop's height) for jrp's approval
  ([step 0](#phased-delivery)). Each window step's pull request then
  includes Light and Dark screenshots at the default size, for jrp's review
  before it is marked ready.

## Accessibility

jrp chose native windows partly for accessibility
([decisions](../decisions.md#direction)). Native controls make the comparison
and the Outputs table accessible by themselves; the plot needs more.

- **Every view has a written summary** from `response_summaries()`, in a
  selectable text field under the plot, so both windows and the command
  line say the same. The plot's accessible name is its view and pair
  ("Frequency response, In 1 to Out 1 and Out 2"), its description the
  summary.
- **A keyboard cursor.** The plot is in the Tab order; focusing it shows
  the cursor even when **Show Cursor** is off. Left and Right move
  the cursor one cell (Shift for ten), Up and Down choose the curve, Home
  and End go to the ends. The cursor line ("1.00 kHz, Out 1 −0.4 dB") is
  announced as it changes (an accessibility notification on macOS; a UI
  Automation live region on Windows).
- **macOS Audio Graphs.** The plot gives VoiceOver an `AXChartDescriptor`
  (macOS 12 and later; Convolver needs 15), so a VoiceOver user can hear
  each curve as a rising and falling tone and step through its values.
- **Windows.** UI Automation has no chart pattern, so the plot is a
  focusable custom control whose name and value are the summary and the
  cursor line; Narrator and NVDA read both.
- **Tables, not drawings.** Routing and the Outputs panel are read cell by
  cell with their headers; each Outputs control's accessible name includes
  its output ("Out 3 Left treble, delay, milliseconds").
- **Copy Data** copies the shown curves as tab-separated values with units,
  and for the Decay view the decay times by band.
- **Exceptions and findings are text.** Each exception is announced when
  it appears and read as its measurement, reason and fix ("Needs
  attention: C could clip Left bass by up to 2.5 dB at full input … Nothing
  has switched. Button, Use Clip-safe"); each finding is read with its
  scope and labels (Measured, Try, and Might mean once opened).
- **The plot's selection has a twin.** Clicking a curve or its legend
  entry selects that speaker, and so do the legend's radio buttons, the
  speaker menu and the table, each announced. The playing side is read
  as a status ("Playing B · Revised, version 3, matched −1.6 dB"), the
  other side as a button ("Play D · Reference"), and **Compare with…**
  says that choosing does not switch.
- **Not colour alone; no motion.** Line style and labels tell curves apart;
  the slot that plays is named by its status ("Playing B · Revised"), with
  a check mark as well as the outline, announced as it changes; nothing
  animates.

- **Typed values edit as everywhere else.** Command-A (Control-A on
  Windows), Cut, Copy, Paste and Undo work in every typed value: Command-A
  then typing replaces the value. A plug-in's window has no menu bar of
  its own and a host's may not pass these keys on, so the editors handle
  them in the field themselves (the second walkthrough of 19 December
  2026 typed −2 after Command-A and got −20.0 in a probe without an Edit
  menu).
- **Names that are names.** Every control's accessible name says what it
  sets, never only its value: a typed value, menu, slider or up-down
  control is named for its setting ("Left treble, delay"), as UI
  Automation and the macOS accessibility API read it.
- **Windows display scaling.** The Windows window is laid out at 100%,
  125%, 150% and 200%, and each size is checked at each.
- **Increase Contrast** cannot be checked by asking AppKit for its
  appearance by name: jrp checked on 13 December 2026 that doing so returns
  ordinary Aqua and Dark Aqua. It is checked on a Mac with the setting on,
  with Windows' contrast themes, as a host step.

Each step's host check includes VoiceOver (macOS) or Narrator (Windows),
and the tests check accessible names and the summary text.

## Memory and the saved-state limit

| What | When | Memory |
| --- | --- | --- |
| A bank's slots | While the instance holds them | Each slot's samples as 32-bit floats, shared and never copied; what they take in memory is at most twice the 64 MiB the saved state holds, since a packed 16-bit sample opens as a float |
| The version before | During a comparison | Its samples, likewise (22 MiB for a 30 s true-stereo filter at 48 kHz); only the selected version is saved, so it never counts twice against the limit |
| Prepared slots, for host switching | While host switching is on | Each slot's prepared filter (76 MiB for a 30 s true-stereo reverb; a few MiB for a 65,536-tap correction), within the budget ([which banks qualify](#switching)) |
| The running pair | While two filters are loaded | Both engines: 4.7 MiB for two 65,536-tap stereo corrections, 91 MiB for two 30 s stereo reverbs, 179 MiB for true stereo ([measurements](../../develop/fft-measurements.md#continuous-ab-comparison)) |
| The display's results | While shown | About 30 KiB a pair; 2 MiB for an 8 × 8 matrix |
| The analysis's buffers | While the worker runs | One pair's transforms: about 32 MiB for a 30 s filter at 48 kHz |
| The output stage | Always, once built | A 50 ms delay line per output at the host's rate: 75 KiB for 8 outputs at 48 kHz |

## Phased delivery

In jrp's order. Each step is one pull request with its own TODO line,
fragment and independent review, passes the
[non-negotiables](2026-11-06-edges-over-other-convolvers.md#non-negotiables),
and covers the macOS and Windows windows unless it says otherwise.

**Three stages, kept apart** (jrp, 13 December 2026). First the design is
validated, with nothing of the plug-in changed (step 0). Then today's
window is rebuilt to the agreed layout with today's functionality and
nothing else, and checked in hosts (step 1). Only then do filter banks and
the later features arrive, one step at a time, into a layout that already
exists (steps 2 to 9). Rebuilding the window together with banks would tie
a large interface change to switching, saved state and the audio
lifecycle, making the pull request harder to review and a regression
harder to trace.

**Steps 2 to 4 as revised on 26 December 2026.** They were cut by feature:
eight slots with replaced filters, then matching, then prepared switching.
That would have released a comparison with holes in it, then one without
matched levels, before the version worth using. They are now cut by what a
user can finish: two filters compared properly, then blind, then the rest
of the bank and the host's controls. Steps 0, 1 and 6 to 9 are done, but
for EDGE-2's comparison overlay, which needs step 2. Step 5 has
[its own plan](#the-outputs-panel).

| Step | What | Audio path | Effort | Verified by |
| --- | --- | --- | --- | --- |
| 0. Validate the window's design (PLUG-101) | **Done 19 December 2026** (pull request #663). Layouts A, B and C reviewed by jrp on 12 December 2026; Option E adopted on 13 December 2026 and agreed on 19 December 2026 (decision 23). Native mock-ups of the complete window on macOS (Light and Dark) and Windows (100% to 200%), laid out with each system's own controls: today's controls beside the new ones, every everyday state, legitimate extremes, each workspace, accessible names, how many controls Tab reaches (no keyboard order was recorded), contrast and every word as drawn; and an interactive mock-up whose 63 scripted checks repeat the walkthrough's journeys. Two walkthroughs on 19 December 2026 were run for jrp by an agent, not by a listener new to Convolver, so that walkthrough moves to step 1. The measurements, pictures and checks are in the [archived record](../../archive/test-results/2026-12-19-option-e-design/README.md); the probes and their CI steps were removed | None: no plug-in code | M | jrp's agreement of the measured design (decision 23) |
| 1. Today's window in the agreed layout (PLUG-102) | Both windows rebuilt to the agreed layout with today's functionality only: Choose Filter, the name and Status on one line, problems in the agreed form, the filter described from what `HostFilter` already knows (rate, channels, length, true stereo, the list's entry: the crossover points wait for the analysis in step 6), the workspace bar with each output's speaker, route and level in Speakers and today's Host and signal and Technical details in Details, playback with today's controls; nothing removed, no bank or display feature yet. Kept lean (decision 25): what is deferred to later steps and what is superseded is listed there. The editor tests check that the meters move nothing, the bottom edge, long messages, many outputs and a host that keeps the window short. The window still fits its content, as today: the larger sizes and resizing arrive with the plot and the table, so no step leaves an empty space to fill | None | M | `vst3.editor`, `au.editor` and the Windows editor tests; accessible names; Light and Dark screenshots; jrp's REAPER and GarageBand checks with VoiceOver; a Windows tester's check; the usability walkthrough with a listener new to Convolver, without coaching, on the real window ([step 0's record](../../archive/test-results/2026-12-19-option-e-design/README.md#the-walkthroughs)); the sizes and pictures checked against that record |
| 2. Two filters, compared properly (EDGE-4, with EDGE-12's packing) | The pair in `HostProcessor`; version 7 of the state; slots A and B with names and the uncorrected-reference mark; the comparison in both windows and in the Linux window if it has shipped; **No filter**; **Match levels** and **Match timing**; Before and Now for a single watched filter; the exceptions that need no analysis; `convolver-preset --bank`. Four pull requests, in this order: replacements that wait for the new filter, which users get at once; the running pair with its loudness, lag and tail; the state and the preset tool; then the windows | A second engine while two filters are loaded, a fixed gain and a whole-sample delay per filter; bit-identical with one | L | A render of each switch within 0.1 dB of an uninterrupted processor for corrections, reverbs and linear phase; a replacement during playback likewise, for a reverb past three seconds and for requests that arrive during the wait and the fade; the switch on the same sample at several callback sizes; an export after a switch to the longer filter keeps its whole tail; a restore of the running pair interrupts nothing; removing a filter changes no level; adding, replacing and removing B while A's tail rings on unbroken; matched filters within 0.1 dB and never raised; the oracle tests with the worst error reported; `engine_tests.cpp`'s allocation check; [version 7's tests](#version-7-byte-by-byte); `native.journeys` (add, switch, replace, refuse an unsuited one, remove, Before and Now through several saves, kept and put back); the window tests at every size; jrp's REAPER and GarageBand checks |
| 3. Blind comparison (EDGE-4) | Blind rounds over the pair with their labels, **No Preference**, **Again** and the tally at Reveal, matching offered first, the settings they changed put back | None | S | Nothing in the window, the Status, the report the Linux window reads or a screen reader's names tells the filters apart during a test; a repeated draw is even and independent of the last; the silence between rounds hides every change of side; the settings return after it |
| 4. Three to eight, and the host's controls (EDGE-4, VST3-2) | Idle prepared slots beside the pair and **Compare with…**; Before and Now inside a bank; the Filter Slot parameter and its recall, the Filter Bank program list, the `filter_slot` port and their identities; the size rule's constants and the shorter warm-up settled by measurement; the bank's tail; labelled `version:minor` for LV2 | Reset and warm-up of a new partner only | L | A switch lands at its format's precision (the sample on VST3) in renders at several callback sizes, real-time and offline sample-identical; the playing filter at full level while a new partner warms up; delayed impulses, identical linear-phase corrections and rapid requests during warm-up and the fade; the reset's time at the size rule's limit; a bounce switching by automation to the longest-tailed slot renders its whole tail; refused selections keep playing and recall correctly; `vst3.unload` and lifecycle tests; jrp's REAPER program-change check |
| 5. Outputs panel (EDGE-20) | The output stage, its saved settings and the Speakers panel in both windows ([its own plan](#the-outputs-panel)) | A per-output gain and delay, skipped at neutral | M | The tests in the Outputs plan |
| 6. Analysis on the command line (EDGE-2) | `analyse_response()`, `response_summaries()`, `--inspect --response` with paths and routing | None | M | The direct-DFT oracle; plain `--inspect` no slower; the cost for PERF-3's workloads |
| 7. The display on macOS (EDGE-2) | Five views of the effective response and Filter only, the selected speaker, paths, annotations, findings, the cursor on demand, the decay-times disclosure, the large-bass-boost advisory, Audio Graph, Copy Data, the overlay, remembered preferences, the 760 and 960 sizes and resizing | None | M | `vst3.editor` and `au.editor`; `vst3.unload` with an analysis running; Light and Dark screenshots; jrp's check with VoiceOver |
| 8. The display on Windows (EDGE-2) | The same from the shared model | None | M | The Windows editor tests; `vst3.unload` on Windows; a tester's Narrator or NVDA check |
| 9. Processing time (EDGE-23), built 17 December 2026 | The adapters' timing counters and the Technical details line | Two clock reads a callback (VST3 and the Audio Unit; LV2 not measured) | S | Counts and resets in `native.host_report`; split blocks against the largest block; the Audio Unit's time excludes `PullInput()`; the line's wording |

The window steps build on #633's keyboard access and #634's background
file checks, both merged. jrp's other ranked items stay separate designs: the
filter's own delay and alignment (EDGE-13, EDGE-9), runtime control from
other applications (EDGE-21), and combining filters offline (EDGE-22).

## Deferred

- **Running every slot in a larger bank** would keep all their tails
  ready. Processor time would grow with the number of slots.
- **Hearing the difference** between two slots. Needs both running.
- **ABX with a score**, and saving blind results (jrp, 12 December 2026).
- **Volume-dependent correction** chosen automatically by playback level
  (EDGE-24): a plug-in cannot tell the listening level from its input.
  A bank of loudness-compensation filters switched by the user, or by host
  automation tied to the volume control, covers it first.
- **Runtime control from other applications** (EDGE-21): a documented
  control interface for the command-line engine, a separate design.
- **Fractional output delays** (EDGE-9), and the filter's own delay
  (EDGE-13).
- **Saving Before and Now** (both versions) in the project: the project
  holds the version selected.
- **Host automation of the output settings** (jrp, 12 December 2026).
- **LV2 and the Linux VST3 plug-in windows**: neither has one (the Linux
  window, VST3-13, is not built); LV2 gets banks through presets and its
  slot port, and `--inspect --response`.
- **The installed library API** for the analysis, considered separately
  now that API-1 has merged.
- **Unwrapped phase**, a waterfall or spectrogram, and per-band decay
  reshaping (EDGE-7).

## Still with jrp

One decision, put to jrp once the independent review of it is answered:
[version 7](#version-7-byte-by-byte) of the saved state, for this plan, the
Outputs panel and compact samples together, with the LV2 port's extra value
["As saved"](#which-slot-plays-one-record).

## Risks

| Risk | Effect | Mitigation |
| --- | --- | --- |
| A bounce switches late | The same project renders differently from playback | Host switching only when every slot is prepared inside the load; never a late switch, a selection that cannot be honoured is refused the same way every time; engines reset on the audio thread in every mode; render tests compare real-time and offline output |
| A bank too large to prepare in the load | Host switching is off for it | Decided by sizes alone, so the same on every machine; the comparison and Status say so with the sizes; the window still switches |
| Saving during a comparison | The project reopens with a different version | The version selected is saved, and a test reopens it |
| Matching hides a level problem | A slot sounds quieter than it plays outside the comparison | The offsets are always shown, the change is announced when matching starts, and matching only attenuates |
| An output setting no longer fits a revised filter | A speaker is too quiet, late or inverted, never too loud | Trims only cut; a notice names the settings |
| A switch during a switch | During warm-up the second request replaces the first, and a request for the playing slot cancels it; during the 5.33 ms crossfade it waits | Stated; counted in samples, so the same in every render; newest request wins |
| Preparing every slot | Memory and load time grow with the bank, and a Latency or rate change prepares every slot again | Host switching only within the load-timing limits and a memory budget, refused clearly past them |
| The 64 MiB limit with several reverbs | A bank of long reverbs does not fit | Refused with the sizes; [compact samples](#version-7-byte-by-byte) make room for more where the files were 16-bit or 24-bit |
| A switch leaves a hole in the sound | The comparison is spoiled, and a blind one given away | No switch replaces a filter: both run ([switching](#switching)); a render test holds the level against an uninterrupted processor |
| Two filters cost twice the processor time | A project keeps paying after the choice is made | Processing time shows it; removing a filter ends it |
| An output change clicks or passes unfiltered audio | Damage to a tweeter | The stage only scales and delays, with ramps; render tests for clicks and for solo |
| The analysis competes with audio | Dropouts while a window is open | Low priority, one filter at a time, only while shown; the cost measured |
| Unload while a worker runs | A hang or crash | The reclaimer's pattern; weak references; `vst3.unload` and lifecycle tests |
| An interpretation overclaims | A user trusts a correction because the window said it worked | Measured, Might mean and Try kept apart; wording rules tested; nothing claimed about the room or the seat; the next step is a question |
| Noisy measured IRs | Misleading decay times | Lundeby's truncation; T20 or "not measurable" when the range is short |
| A drawn plot misses screen readers | Blind users are left out | Summaries, cursor, Audio Graphs, Copy Data, tables |
| The window grows | Taller than a laptop screen | The smallest size is complete; the top and playback are bounded and everything else is in a workspace; the [layout policy](#layout-policy) scrolls the workspace, then the whole window |
| A host cannot resize the window | The larger sizes are out of reach | Nothing is lost: every capability is at the smallest size |
| The plot and the sound disagree | A user adjusts a speaker and the curve does not move | The effective response is the default and includes every per-speaker setting and the matching; the caption names the mode |
| Blind mode leaks | A determined user can find out | Stated as a listening aid; the log keeps the truth |
| Overlap with other work in the window | Conflicts in the window code | Each window step starts from current `main` and checks open pull requests for the same files |

## jrp's decisions

jrp approved the design's direction on 12 December 2026 and asked for his
qualifications to be part of the plan before implementation; the sections
above now carry them, and `changes/EDGE-4-design.md` records them for the
[decisions log](../decisions.md). In short:

1. **Scope and order.** Banks and level-matched comparison, the Outputs
   panel, the display, then processing time, with the visual design for
   all four developed together ([step 0](#phased-delivery)).
2. **Slots.** Eight, A to H, with names the user can edit, each a filter,
   `.cfg` or list; lists keep following the host's format; a slot's letter
   stays when another is removed; a single filter stays as simple as today,
   and two get a one-click switch.
3. **Saved state.** CNVS version 7 for the bank and the output settings,
   written only when they are used (on 13 December made precise: whenever
   any bank or output information remains); the 64 MiB limit for the whole state,
   checked before any change is accepted; every slot saved whole; the
   project reopens sounding exactly as it did when saved, a comparison
   saving whichever version is selected; the comparison itself not saved.
4. **Before and Now.** Labelled **Before (19:42)** and **Now (19:47)**
   with **Keep Before** and **Keep Now** (letters dropped on 13 December,
   decision 15); kept automatically after an
   accepted Auto-Reload; later revisions replace Now until the user
   compares, then Auto-Reload pauses (*since amended by decision 31*); keeping never writes the file or
   reloads it; closing the window keeps the comparison.
5. **Host control identities.** **Filter Slot** parameter, **Filter Bank**
   VST3 program list, LV2 port `filter_slot`, default A, eight stable named
   values, replacing VST3-2's list-entry programs; an unavailable selection
   keeps the accepted filter, explains why and recalls correctly; numbers
   reserved [above](#which-slot-plays-one-record).
6. **Prepared slots.** Every selectable slot prepared, with its gain and
   matching figures, in the load when host switching is on. Only the comparison pair
   runs continuously. Eligibility by sizes, independent of machine load, with 256 MiB
   as the first memory target, fixed by measurement; window switching for
   larger banks, clearly marked. Tests: rapid switching, delayed filters,
   offline renders at different callback sizes. "Repeatable rendering is
   fundamental."
7. **Level matching.** The K-weighted pink-noise measure, uncorrelated
   inputs, equal output weighting, off by default (*since amended by
   decision 29*); matched to the quietest
   effective level, attenuation only; the adjustment shown; Clip-safe kept;
   silent filters handled; matching stated to apply to the filtered signal.
8. **Blind.** Random labels, information hidden, the display hidden by
   default, the log kept, an obvious Reveal, matching offered (and
   declinable) when a round starts, settings restored when it ends; ABX
   deferred.
9. **Outputs panel.** Per instance; after the filter, Mix and Bypass,
   alignment staying on during Bypass and saying so; Trim −24 to +12 dB in
   0.1 dB steps; Delay 0 to 50 ms in whole samples, entered in ms or
   samples with single-sample steps; Polarity Normal or Inverted; Mute
   saved, Solo temporary, Mute over Solo, Clear Solo; Clear Peaks and
   Reset Alignment; protection against another layout; peaks including
   trim; a compact table; host automation deferred. *Since amended*
   (26 December 2026): Trim only cuts, −24 to 0 dB, and settings stay with
   their output number.
10. **The display.** The mock-up is the visual baseline; all five views
    with the overlay, difference, summary, cursor, smoothing and Copy Data;
    the designed response with routing gains and delays, its exclusions
    stated; preferences remembered; Frequency first for corrections, Decay
    for reverbs; messages kept under Choose Filter; open by default only
    where the height allows. *Since amended:* the plot is always at the
    window's centre (decision 13), and the first view follows the decay's
    length without naming a purpose (decision 14).
11. **EDGE-2's acceptance**, to replace TODO's wording: "**Done when**
    `--inspect --response` reports each input-to-output pair's impulse
    response, magnitude, phase, group delay, decay, decay times and
    routing, with text and JSON output checked against independent
    double-precision calculations. The macOS and Windows plug-in windows
    present the same information graphically and accessibly, including
    comparisons between filters. Individual contributing paths remain
    identifiable where the source information is available. The installed
    library API is considered separately after API-1." Plain `--inspect`
    stays fast. *Since amended:* decay times moved to EDGE-27 (jrp,
    20 December 2026); EDGE-2 reports energy decay curves without them.

12. **The window's purpose** (jrp's review of the whole-window mock-ups,
    12 December 2026, evening). "The window should help someone make a
    listening decision. The measurements support that decision." Every
    interpretation distinguishes what Convolver measured, what it might
    mean audibly and what the listener can try next. With six
    qualifications: the suggested next step reads "Which correction do
    you prefer?", not prejudging the blind comparison; a cut at 63 Hz
    cannot establish a room resonance or a successful correction without
    a room measurement; **Hear Without Correction** only when an
    uncorrected reference that keeps the crossover is loaded, never
    Bypass; the plot's annotations stay, with a precision cursor on demand
    including keyboard and screen-reader access; the speakers read "Peak
    so far: 4 dB below clipping", not "4 dB to spare", and keep a visible
    indication of current activity; the reverb keeps its plain
    interpretation with the individual decay measurements in an optional
    Details disclosure as well as Copy Data. One prominent action at the
    top, not **Compare with B** beside each finding; layout B must work in
    720 points of available height with the essential controls and any
    failure message immediately accessible
    ([the window](#the-window)). *Since amended by decision 13:* Option E
    and its sizes replace layout B, and the reference slot replaces Hear
    Without Correction.
13. **Option E** (jrp, 13 December 2026, from five whole-window mock-ups;
    it supersedes layouts A to C, the permanent Checks, Hear Without
    Correction and decision 10's opening rule). "One window that gains
    detail as it grows, with the listening decision always at its
    centre." 560 × 600 is the complete everyday window, the selected
    speaker strip included; 760 × 640 adds the larger plot and precision
    controls and keeps the strip ("widening a window should never cost
    the user a capability"); 960 × 680 replaces the strip with the full
    speaker table and selected-row editor; the selected speaker, the
    comparison pair, the view and the cursor survive resizing; everything
    stays reachable at the smallest size through disclosures. Choosing a
    partner never switches playback: it selects a candidate and shows its
    warnings, and pressing its button plays it. The finding follows the
    selected speaker, and a bank-wide finding says so. The delay figures
    agree, the total explained as Latency plus the filter's own delay. The
    plot shows the effective response by default (speaker settings and
    matching included), with **Filter only**, and the cursor, findings and
    Copy Data follow the mode. The reference slot replaces Hear Without
    Correction. Native sizing, accessibility and Dark mode are still to be
    checked before implementation is signed off
    ([the window](#the-window)).
14. **Corrections from jrp's review of Option E** (13 December 2026).
    Each output's factors ramp as one product, so Clip-safe never
    overshoots in a transition, with a numerical acceptance test; Clip-safe
    guarantees the filtered signal, trims included, and a positive trim's
    effect on the dry share is in the peak bound and warned about; the
    effective plot includes the gain each slot plays at, with Mix explained
    in the caption; CNVS 7 is written while any bank or output information
    remains; the playing slot always stays in the comparison; the panel is
    called **Speakers** (**Outputs** where no speaker names are known);
    clipping warnings come from the effective peak bound, with large bass
    boosts a separate advisory; and the purpose of a filter is never
    inferred from its length ([what Clip-safe guarantees](#the-outputs-panel),
    [what the plot includes](#what-it-shows), [saving](#saving),
    [the comparison](#the-comparison)). *Since amended* (26 December 2026):
    Trim only cuts, settings stay with their output number, and Clip-safe,
    Auto and Match levels take no account of the output settings.
15. **A single filter stays simple** (jrp, 13 December 2026: slot letters
    "are fine if there are several filters to test, but confusing
    otherwise"). With one filter the window shows no slot letters,
    comparison controls or bank wording; Before and Now carry no letters;
    letters appear only once a second filter is added, with a line saying
    what they are ([what a bank is](#what-a-bank-is)).
16. **The questions left open** (jrp, 13 December 2026, accepting an
    outside review's recommendations): speakers get user names, saved in
    CNVS 7, up to 64 bytes of UTF-8 each ("Left tweeter" rather than
    "Output 5", above all for crossovers); the bass advisory appears for
    more than +6 dB below 100 Hz, informational and separate from the
    clipping exceptions; `convolver-preset`'s bank option is `--bank` with
    a repeatable `--slot LETTER=FILE`; host switching's memory budget
    starts at 256 MiB, with the final limits set by measuring preparation
    time, memory and worst-case switching cost, and window switching kept
    for larger banks; and version 7's positional layout is accepted in
    principle, its byte-level specification and compatibility tests to be
    confirmed before it is built.
17. **After the first native measurements** (jrp, 13 December 2026,
    accepting most of two outside reviews of step 0). The governing rule:
    "Listening is the default activity. Analysis is available when
    wanted. Calibration is available when needed. Problems are impossible
    to overlook." The work comes in three stages: step 0 validates the
    design only, a separate step 1 rebuilds today's window to the agreed
    layout with today's functionality, and banks and the later features
    follow. The selected speaker is one row with **▸ Adjust** (Trim, one
    Delay box with a unit menu, Polarity, the peak so far, Reset
    Alignment), showing when adjustments exist. The difference strip
    under a Frequency comparison is on by default and measured. Today's
    Gain and Mix sliders and typed values stay. The wording is **Plot
    shows: Effective response ▾**, **Match levels**, **Polarity:**,
    **Reset Alignment…** (which asks before it resets), the version under
    the playing slot's name ("Version 3 · matched −1.6 dB"), "Mix 30%
    wet", **More about this difference** (**More about this filter** with
    one filter) and legends with full names ("Now — Before
    ╌"), and every figure says what its decibels are relative to. "Which
    correction do you prefer?" stays once an uncorrected reference is
    marked. Exceptions are never collapsed to make room, and the playing
    side, the Play button and Change… are separate. 560 × 640, 760 × 680
    and 960 × 680 are working targets, simplified and measured again
    before any grows ([the window](#the-window),
    [phased delivery](#phased-delivery)).
18. **The second native measurements** (jrp, 13 December 2026, on
    1092986). The working sizes stay: with 8 points between sections
    instead of 10, the everyday layouts fit 560 × 640, 760 × 680 and
    960 × 680. Before and Now and the exceptions grow the window first,
    then scroll. The Play button keeps its full words ("Uncorrected ·
    matched 0.0 dB"): shortening them would hide which slot is the
    uncorrected reference and still fail with long names. Instead the two
    sides are equal and **Change D…** is a menu of its own beside them
    (192 + 8 + 192 + 8 + 120 points at 560), and the walkthrough checks
    that it reads as choosing without playing. Keep means keep: a
    version that changed on disk during a comparison never loads in place
    of the one kept; only Reload or the next save brings it.
19. **Bounded problems and three workspaces** (jrp, 15 December 2026,
    after an outside review of the measurements at 4eb92c1, which found
    the layout fitted its examples with almost no tolerance and that
    problems never shortened, fixed top and bottom regions and a host that
    will not resize cannot all be guaranteed). Option E's listening model
    and the agreed top and playback stay; the governing principle is
    unchanged. No problem may be silently hidden or dismissed: a persistent
    summary with severity and count, the most serious problem with its
    remedy, the complete list immediately accessible, and a fallback for a
    single problem too long for its area. The workspaces are **Analysis**
    (the default: the plot, the difference strip, the findings and the
    selected-speaker row, with Plot options contextual to the plot),
    **Speakers** (complete monitoring and calibration, beside Analysis
    where space permits) and **Details** (technical information and
    diagnostics). Switching workspaces keeps selections, adjustments, the
    cursor position and scroll positions. A shared, content-driven
    [layout policy](#layout-policy) sets minimum usable dimensions,
    overflow priorities and responsive behaviour, and permanent tests keep
    its checks. The design is measured again at 560 × 640, 760 × 680 and
    960 × 680 before any size grows.
20. **Bypass on the top line** (jrp, 19 December 2026, on the
    measurements of decision 19). The workspace bar added about 30 points,
    so the comparison no longer fitted 560 × 640 and 760 × 680. Bypass
    moves from playback to the top line, beside the Status that says
    whether the filter is processing, and the top and bottom margins go
    from 14 to 12 points. Measured at 577b44f, the comparison then fits all
    three sizes on both systems (macOS 640 and 659 points, Windows at most
    634 and 656) with "Which correction do you prefer?" kept; jrp preferred
    this to dropping the question, scrolling Analysis or growing the sizes.
21. **Speakers beside Analysis on request** (jrp, 19 December 2026, after
    an outside review found that the automatic column from 1,152 points
    narrowed the plot from 1,151 to 760 points wide, against the rule that
    a wider window never narrows it). Speakers goes beside Analysis only
    when the user chooses it and both columns' measured least widths fit;
    Analysis takes all the width left; the choice is remembered with the
    display preferences, and where the window becomes too narrow Speakers
    is a workspace again without moving the user from the workspace they
    were in. A draggable divider was not chosen.
22. **"Show: Response · Speakers · Details"** (jrp, 19 December 2026,
    after his walkthrough of the mock-up: someone who only wants to apply
    a reverb could not tell whether they should pick Analysis or another
    workspace). The bar is labelled **Show:**, and the workspace decision
    19 called Analysis is called **Response**, so the bar reads as a
    choice of view, not of what Convolver does; Response stays the
    default. Before and Now keep their names: the newer version on disk
    has its own line, and the note says what Reload replaces before it is
    pressed.
23. **Speakers scrolls at 560 × 640 where it must; Option E agreed**
    (jrp, 19 December 2026, after the second walkthrough). At display scaling of
    125% to 200%, Windows needs up to 662 points for Speakers at 560 × 640,
    22 more than the window has; the workspace scrolls rather than the scope
    sentence moving, and "These settings apply to every filter in the
    bank." stays immediately below the Adjusting heading on every system
    and at every display scale. That is acceptable provided the fade cue
    shows, every control and explanatory line stays reachable, and no
    text is cut at the bottom without the cue. Subject to the checks of
    the walkthroughs' findings (the Clip-safe wording and cut text, typed
    values, Reload after Keep Before, and walkthrough starts that can be
    repeated), jrp agreed Option E as the design direction; the final
    measurements, pictures and decisions are archived so that the
    production window can be checked against them.
24. **Speakers and Details until the plot** (jrp, 19 December 2026, for
    step 1). Without the plot, Response would be empty, so until step 7
    the bar offers **Show: Speakers · Details** and opens on Speakers,
    with today's output levels. Response joins in step 7 and becomes the
    default then. The bar and the workspace are laid out for all three
    now (the bar lists `view::workspaces` in `portable/window_model`), so
    adding Response adds an entry and its view, not another layout.
25. **Step 1 kept lean** (jrp, 19 December 2026, after an outside review
    of #675 found it built for later steps and confirmed, with his own
    AppKit reproduction, that each meter refresh rebuilt the problems,
    lost a selection, reset "Copied" and could resize the window). Option
    E, the Show bar and keeping step 1 apart from EDGE-4 stand; the
    window gains no abstraction without a production caller. In step 1:
    - The meters change only Speakers' words. A refresh never rebuilds
      the problems area or Details, never drops a selection, and never
      changes the window's size; samples over full scale move nothing.
    - The problems area shows today's one problem whole, its parts kept
      apart as data (what was refused and what still plays, DIAG-44's
      report fields; the cause and fix as labelled rows), scrolling past
      `most_text` as today's message box does. Its button acts on a typed
      `WindowAction`. A problem new while the window is open is announced
      once.
    - Speakers earns its place now: a row for each output with the
      speaker it is labelled for and its route, from the report's
      structured outputs, before anything plays; its level once audio
      does. Clipping stays in Speakers, in a slot of fixed height, with a
      sign on Speakers' segment of the bar that shows from Details too.
    - A host that keeps the window shorter than its content (VST3) gets
      the top line at the top and the long parts giving way, as far as
      they can.

    **Deferred**, to the step that first needs it: more than one problem,
    their ordering, the summary line, Review All… and a Problems section
    in Details (step 2, when banks bring more than one); the quiet line
    (step 2, with the comparison); the layout policy's widths, columns,
    heights and window scrolling of [Layout policy](#layout-policy) (step
    7, with the plot and the larger sizes). **Superseded** for step 1: the
    problems area's line bounds (a two-line headline and a three-line
    detail) give way to the whole problem scrolling; clipping as a problem
    in the problems area gives way to Speakers' slot and the bar's sign;
    fixes named by strings give way to `WindowAction`; and step 1's
    "layout policy in `portable/window_model` with tests of its
    decisions" gives way to the deferral above.

26. **The comparison's first release** (jrp, 26 December 2026). Two filters,
    complete, ship first; blind comparison follows; three to eight slots and
    the host's controls come after it. Both filters always run, so no switch
    leaves a hole ([switching](#switching)).
27. **No filter may be a side of the comparison** wherever unfiltered
    playback is safe, never for a crossover. It replaces "never Bypass" in
    decision 12 ([no filter](#what-a-bank-is)).
28. **Match timing**, offered from a difference of 1 ms and always on in a
    blind comparison ([matching](#level-matching-and-blind-mode)).
29. **Match levels starts on** when a second filter is added, turns the
    louder one down, and both adjustments show. It replaces "off by
    default" in decision 7.
30. **The filter kept keeps the level just heard**: the reduction moves into
    Gain, explained and undoable, with no sudden increase in volume
    ([level matching](#level-matching-and-blind-mode)).
31. **Comparing does not pause Auto-Reload**; only a blind comparison does.
    Before stays fixed and each save updates Now
    ([Before and Now](#auto-reload-keeps-the-version-before)).
32. **Blind rounds repeat and are counted**, each drawn independently, with
    **I prefer this one**, **No preference** and **Again**, and the tally at
    Reveal, for the session only.
33. **A replacement waits for the new filter**, at most three seconds, with
    the old one playing on, says that it is pending, and lets the newest
    request win ([replacements](#switching)).

Also decided: the load figures are called **Processing time** and shown as
figures only, with no gauge or traffic-light colours; and the mock-up's
visual language applies throughout Convolver's window.

**Still open**, for the step that needs it: the usability walkthrough
with a listener new to Convolver (step 1, on the real window, run on the first release with PLUG-119's simpler first use: jrp, 23 December 2026); version 7's byte-level
specification ([proposed](#version-7-byte-by-byte)); the most a host-switched
reset may zero (step 4); and the constants of the size rule, which step 4
fixes by measurement and reports to jrp. TODO's EDGE-2,
EDGE-4, EDGE-20 and EDGE-23 lines and the edges plan link here.
