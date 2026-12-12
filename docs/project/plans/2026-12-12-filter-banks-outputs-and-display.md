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

The design is against `main` at `84b20c5` (1.3.3), which has jrp's new
order and the new items (pull request #639), with pull requests #633, #634
and #637 (window keyboard access, background file checks, and catching
edits that keep a file's size and time) still open.

**In short:**

- **What the window is for.** It helps someone make a listening decision:
  which correction, which space, whether a change helped. Measurements
  support that decision and never replace it. Every interpretation keeps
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
- **Switching.** From the window at once; from host automation, VST3
  program changes and an LV2 port only for a bank whose every slot is
  prepared inside the load, so that a host-driven switch lands where the
  format allows (the sample on VST3) and the same in every render, a bounce
  included. Whether a bank qualifies follows from its sizes alone, never
  from how busy the machine is, and a host switch is never late: one the
  bank cannot honour is refused and explained.
  Every switch uses the existing crossfade. **Match levels** turns the
  louder slots down to the quietest one's loudness, by the K-weighted
  measure jrp chose for EDGE-14, never up; **Blind** hides which slot plays.
- **The previous version, kept.** When Auto-Reload replaces the playing
  filter, the version before is kept beside it, so the user can compare
  **A · Before (19:42)** and **B · Now (19:47)**, matched and blind if they
  like, then **Keep A** or **Keep B**. Once the user starts comparing,
  Auto-Reload pauses. A slot the user marks as the **uncorrected
  reference**, which keeps the crossover, is what **Hear Without
  Correction** plays; Bypass is never offered for that.
- **Recall.** A project reopens sounding exactly as it did when saved,
  whichever version was selected, comparison included.
- **Outputs panel.** The window's Output meters become a compact table with,
  for each output, its live level, its **peak so far** in dB below
  clipping, what has been adjusted, **Mute** and **Solo**, and one editing
  line for the selected output's **Trim**, **Delay** and **Polarity**, applied after the filter, ramped so that nothing clicks, never
  letting unfiltered audio reach a crossover's driver, and never applied to
  a filter with a different speaker layout.
- **The display.** A disclosure section with **Impulse**, **Frequency**,
  **Phase**, **Decay** and **Routing** views of each input-to-output
  response as it plays, with the crossovers and the largest cut and boost
  labelled on the plot, a plain interpretation under it, a precision
  cursor on demand (keyboard and screen reader included) and macOS Audio
  Graphs, computed in double precision on a background thread
  and checked against a direct DFT. `--inspect --response` gives the same
  data on the command line.
- **Processing time** under Technical details: Convolver's own time per
  callback against the time the host allows, as figures, with a plain
  caution that the host and the device are not measured.
- **The window.** A neutral suggested next step at the top ("Which
  correction do you prefer?", with **Start Blind Test**), then **Checks**,
  each a verdict, its reason and at most one fix with its cost, then the
  filters, the display and the speakers. Recommended layout: a 560-point
  column whose essentials fit 720 points of height, with tabs for the
  rest, widening to two columns where the host's window allows
  ([the window](#the-window)).
- **Look.** A measurement instrument, not a product skin: native controls,
  system colours, a plain plot with a hairline grid and engineering scales
  ([visual style](#visual-style)), adopted throughout the window.
- **Delivery.** The whole window's visual design first, then eight steps in
  jrp's order, each a pull request. The audio
  path gains three things, each bit-identical while unused: a fixed gain per
  filter (level matching), prepared slots switched by the audio thread, and
  an output stage. The saved state gains one new version, CNVS 7, for the
  bank and the output settings together, written only when they are used.

Contents: [the gate](#the-gate) · [filter banks](#filter-banks) ·
[level matching and blind mode](#level-matching-and-blind-mode) ·
[the outputs panel](#the-outputs-panel) ·
[the filter display](#the-filter-display) ·
[processing time](#processing-time) · [the window](#the-window)
([what it says](#what-the-window-says), [checks](#checks-and-the-suggested-next-step),
[layout](#layout)) ·
[visual style](#visual-style) · [accessibility](#accessibility) ·
[memory and the saved-state limit](#memory-and-the-saved-state-limit) ·
[phased delivery](#phased-delivery) · [deferred](#deferred) ·
[risks](#risks) · [jrp's decisions](#jrps-decisions)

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

A bank of one slot is today's instance: the window shows no bank controls
and, unless the Outputs panel has been changed, the saved state is today's,
so nothing changes for a user who never adds a slot. A bank of two filled
slots, the commonest comparison, gets a one-click **Switch** button beside
the two segments, so comparing needs no aiming at a letter.

**Building one.** In the window, Choose Filter's menu gains **Add Slot
from File…** (a new slot, which then plays), **Replace Slot from File…**
(today's Choose File…, renamed only once a bank has two slots),
**Rename Slot…**, **Mark as Uncorrected Reference** and **Remove Slot**
(which empties the slot; the others keep their letters). On the command line,
`convolver-preset` gains a way to write a preset holding a bank, so LV2
users, who have no window, can build one too (the option's name is a
decision).

**The uncorrected reference.** The user can mark one slot as the
uncorrected reference: a filter that keeps the crossover and the speaker
alignment but no room correction, which only its author can know. Only
while a slot is so marked does the window offer **Hear Without
Correction**, which switches to it like any other slot (matched when
**Match levels** is on), and the next step compares against it
([checks](#checks-and-the-suggested-next-step)). Bypass is never offered
in its place: for a crossover it plays silence, and for any other filter
it removes more than the correction. The mark is refused for a slot
whose speaker layout (output count and speaker names) differs from the
others', since it could not then be the same system without correction,
and the window says what Convolver cannot check: "D is marked as the
reference: no room correction, crossover kept." Without a mark there is
no such button and no claim.

### Switching

There are two ways: from the window by re-preparing, and from the host
with every slot prepared.

**From the window: re-prepared.** A switch is a load of the other slot's
filter through `HostFilter::load()`, by a new overload that takes the shared
snapshot (`HostSnapshot`), so the samples are never copied (today's `load()`
takes a `HostState` holding its `Configuration` by value). It is a new
request kind beside `restore`, `session` and `chosen_file`
(`HostRequestKind` in `include/convolver/host.hpp`), so every rule the
[contract](../../develop/plugin-contract.md) sets for a load applies: the
newest request wins, a refusal keeps what plays, the report and the log
say what happened, and the processor's `replace()` warms the new filter for
one Latency block and crossfades over 5.33 ms (256 frames at 48 kHz). Its
row in the contract's
[scope of each change](../../develop/plugin-contract.md#scope-of-each-change):

| What | A slot switch |
| --- | --- |
| Settings and bypass | Unchanged |
| The filter already playing | Replaced (a switch is always to another slot) |
| A slot that does not suit the host | Refused; its button is unavailable beforehand and says why |
| Files and name | The slot's own, so Auto-Reload watches what plays |
| Meters and fault count | Start afresh, as after every accepted load |
| Log | One line ("Request 7: slot C, Quiet listening.cfg, plays") |

The switch takes the preparation time (24 to 49 ms for a 30 s stereo reverb
at 48 kHz, up to about 200 ms for the largest supported filters, by the
[measurements](../../develop/fft-measurements.md#supported-workloads)) plus
`load()`'s checks of the taps, then the crossfade. Only one filter is ever
prepared, so memory is what an instance uses today plus the other slots'
samples.

**From the host: prepared slots.** A host switches through a parameter,
which arrives on the audio thread, often in a bounce that runs faster than
real time. A switch that waited for preparation would land later in a fast
bounce than in playback, so the same project could render differently. So
host switching is offered only for a bank whose every slot is **prepared
inside the load** that restores or builds it:

- `HostProcessor` holds a prepared engine per slot. The audio thread,
  adopting a switch, calls the chosen engine's `Engine::reset()` (which
  already exists, allocates nothing and costs the same whatever the
  filter's length, because it clears only the rings and delays and marks
  the stage history stale), then starts the usual warm-up and crossfade.
  No allocation, lock or I/O, in every processing mode, so realtime,
  anticipative and offline processing all render the same.
- Every slot is prepared in the load, so a render started the moment a
  project opens finds them ready. There is no later preparation that a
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
  the machine is or how long a load took. The budget starts at 256 MiB;
  step 3 measures preparation and memory for banks at the limits and fixes
  both constants before host switching ships. A bank of room corrections
  fits easily (a 65,536-tap correction prepares in about a millisecond and
  takes a few MiB); two 30 s true-stereo reverbs (76 MiB each prepared) do
  not.
- **A bank that does not qualify** says so in the bank bar and the Status,
  with the sizes ("Host switching is off: this bank's prepared filters
  would need 340 MiB, and at most 256 MiB is prepared for host
  switching"). The window still switches it, and the bank bar says that
  each switch prepares the filter first, so it takes a moment.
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

A switch asked for during another switch's warm-up and crossfade (one
Latency block and 5.33 ms) waits for that crossfade to end, the newest
request winning, since `HostProcessor` adopts a new filter only when no
crossfade is running. That wait is counted in samples, so it is the same in
every render. Step 3's tests switch rapidly (every block, and faster than
the crossfade), with filters of long delay, and render the same automation
in real time and offline at several callback sizes, comparing the outputs
sample for sample.

### Which slot plays: one record

The host's parameter (or LV2 port) is the one record of which slot plays,
so automation, the host's undo and the saved project always agree with
what is heard:

- A switch in the window sets the parameter as a user's edit
  (`beginEdit`, `performEdit` and `endEdit` on VST3; a parameter set with
  gesture events on the Audio Unit), as the window's other settings do
  (PLUG-93's `SettingEdits`).
- The processor switches on a parameter change only to a prepared slot.
  With host switching off, a window switch is a load by the control side
  (the new request kind above), which sets the parameter once the load is
  accepted, so the processor finds the parameter already naming what plays.
- **A selection that cannot be honoured** (an empty slot, a slot with no
  entry for the host's format, any slot while host switching is off) leaves
  the accepted filter playing, and the Status and log say why ("Filter Slot
  chose E, which is empty; A plays"). It is refused the same way in every
  render, so a bounce matches playback.
- **Recall.** Each format saves the parameter as it saves the others
  (VST3's component state, the Audio Unit's class info, LV2 hosts' port
  values), and the state also records the slot that plays. On restore the
  parameter decides when it names an available slot; otherwise the recorded
  slot plays, as it did when the project was saved.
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
- **An LV2 control port**, symbol `filter_slot`, with eight enumerated
  values (0 to 7, labelled A to H), default 0, appended after the present
  ports in `plugins/lv2/plugin.hpp` and `generate_ttl.py`.
- **Audio Unit effects** receive no MIDI, so program changes reach the slot
  parameter through the host's own MIDI assignment (Logic's Learn, for
  example).

**Identities reserved.** jrp approved the names; these numbers, checked
against `plugins/identities.json` and the open pull requests on
12 December 2026, are reserved for them, and step 3 adds them to the
registry and [plug-in identities](../../develop/plugin-identities.md):

| Format | Identity | Value |
| --- | --- | --- |
| VST3 | Filter Slot parameter ID | `1005` (after Latency's `1004`; IDs 1 and 2 stay free for VST3-6) |
| VST3 | Filter Bank program list ID (`IUnitInfo`, on the root unit) | `1` |
| Audio Unit | Filter Slot parameter ID (global scope) | `1005`, as on VST3 |
| LV2 | Port symbol and index | `filter_slot`, the port after `overs` (`overs_port(inputs, outputs) + 1`) |
| Saved state | Version | CNVS `7` (versions 1 to 6 exist) |

### Auto-Reload keeps the version before

When Auto-Reload loads a changed file for the playing slot and the load is
accepted, the version before is kept automatically beside it, and the
revised version plays as a reload plays today. The window shows the pair
with the files' times, **A · Before (19:42)** and **B · Now (19:47)**, and
offers **Keep A** and **Keep B**; the user can switch them, match them and
go blind like any slots.

- **Until the user compares**, further reloads replace Now and leave
  Before, so the comparison stays against the version the user started
  from.
- **Once the user compares** (switches to Before, or ticks **Match levels**
  or **Blind**), Auto-Reload pauses, so what they are comparing does not
  change under them. A change to the file meanwhile is noted, not loaded
  ("Paused while you compare: Living room.cfg changed at 19:51"), and
  Auto-Reload resumes when they keep one.
- **Keeping never writes or reloads the file.** Keep B ends the comparison
  with Now playing; Keep A ends it with Before playing in place of Now. In
  both cases Auto-Reload takes the file as it now stands as seen, so only a
  later change reloads it: keeping Before does not bring Now straight back.
  Convolver never writes a filter file.
- **In a bank of two or more slots**, where A and B already name slots, the
  pair takes the slot's letter instead: **C · Before (19:42)** and
  **C · Now (19:47)**, with **Keep Before** and **Keep Now**.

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

The new slot starts from silence behind the crossfade, as every replacement
does. A short filter (a correction, a crossover) is settled within its own
length, a few hundred milliseconds at most; a long reverb's tail builds
again from the switch, so for a 5 s hall the first seconds after a switch
are not yet the whole reverb. The guide says so and suggests switching
between phrases. Keeping the tail across a switch needs every slot running
at once and is [deferred](#deferred).

### Where the bank lives and how the window reaches it

`HostInstance` (PLUG-90), which holds each instance's `HostFilter` in every
format, gains a `HostBank` beside it: the slots as shared snapshots with
their names and files, which plays, the version before, the matching
figures and the blind round. The window sends its bank commands (switch, add,
replace, rename, remove, keep, match, blind, reveal) through a new Audio
Unit property (set only) and a matching `Controller` call on VST3 that the
bridge passes to the processor's control side, as `load_file()` does; the
bank's state reaches the window in the report (`portable/host_report`), as
the status does.

### Saving

jrp's rule: **a project reopens sounding exactly as it did when saved.**

- **CNVS version 7** holds the bank and the output settings together, so
  the format changes once for both features. It is written only when they
  are used (a bank of two or more slots, **Match levels** ticked, or an
  output setting away from neutral); otherwise Convolver goes on writing
  the version it writes today, so a project that uses neither opens in an
  earlier release as before.
- **Every slot is saved whole**, its samples included, as a single filter
  is today, so a project never depends on the files still being there.
- **What is heard is what is saved**: the slot that plays (beside the
  host's parameter, [recall](#which-slot-plays-one-record)), during a
  Before and Now comparison whichever version is selected (saved as that
  slot's filter), **Match levels** with each slot's figure, which slot is
  marked as the uncorrected reference, and the output settings, Mute
  included. The comparison itself is not saved: the version
  not selected, the blind round and its labels, and a Solo, which is a
  temporary audition. A project saved while an output is soloed reopens
  with every unmuted output playing, the one exception, which the Solo
  control's tooltip states.
- **The whole state is measured before a change is accepted.** Adding,
  replacing or reloading a slot, and any change to names or output
  settings, is accepted only once the complete encoded state, every slot
  together, is known to fit the 64 MiB limit, so what is accepted can
  always be saved (PLUG-12's rule). A change that would pass it is refused,
  naming the sizes ("Adding Cinema.cfg would make the bank 71 MiB; a
  project holds at most 64 MiB"), and what plays is unchanged. Slot names
  are at most 64 bytes of UTF-8; they and the fixed-size output settings
  fit in the room the state already keeps beside the settings
  (`host_settings_room_bytes`, 4096 bytes, of which the preset name uses at
  most 200), so a rename or an output change never makes a project
  unsaveable.
- **The project is marked changed** whenever the bank or the output
  settings change, or the window switches slots or versions (VST3's
  `setDirty`; the Audio Unit's present preset, as a chosen file marks a
  GarageBand project changed); a switch by automation does not, as no
  automated parameter does.

## Level matching and blind mode

**Measure.** jrp chose K-weighted loudness of pink noise for
[EDGE-14](2026-11-06-edges-over-other-convolvers.md#automatic-gain)
(7 November 2026); unlike energy it is the same at every rate. For more
than one channel (jrp approved this on 12 December 2026): uncorrelated
pink noise on every input, the K-weighted power summed over all outputs
with equal weight (BS.1770
weights surround channels by 1.41, but Convolver does not know which
outputs are surrounds), computed from the magnitude response between 20 Hz
and 20 kHz by the analysis library below. EDGE-14's Match loudness checkbox
can then use the same function.

**What it does.** Off by default. With **Match levels** ticked, every
slot being compared (every filled slot of the bank, or Before and Now) is
turned down to the **quietest** one's effective level, and none is ever
turned up, so matching cannot raise a peak. A slot's effective level is
`L_s + g_s`, where `L` is its loudness and `g` the gain its Gain mode plays
(in Manual mode the Gain setting, the same for every slot); its offset is
the quietest effective level minus its own, zero or less. For example,
with effective levels A 0.0, B −1.6 and C +2.4 dB, A plays 1.6 dB down, B
unchanged and C 4.0 dB down.

- **The adjustment is shown**: each slot's offset in the bank bar ("A
  −1.6 dB, B 0.0 dB, C −4.0 dB"), and the playing slot's in the Status
  and in Technical details. A slot reopened with an offset from a saved
  comparison shows it beside Choose Filter, with **Clear Matching**.
- **Clip-safe stays safe**: an offset only attenuates, so a slot playing
  in Clip-safe mode keeps its guarantee, and the theoretical peak shown
  includes the offset.
- **A silent filter** (every path zero, or a loudness more than
  100 dB below full-scale pink noise, so it has no level to match) is left
  out of the matching and plays at its own gain, marked "silent: not
  matched", rather than pulling every other slot down to silence.
- **Only the filtered signal is matched.** With Mix below 100% the dry
  share is the same for every slot, so the outputs differ by less than the
  offset; the checkbox's label says "Match filtered levels" and its tooltip
  explains the Mix case.

**Where it is applied.** A fixed gain per filter, carried in its
`HostPlayback` beside the Gain-mode figures (`FilterGains`). Two things
change in the processor: the gain target gains the per-filter offset in
every mode, and a replacement starts the new filter at its own target in
Manual mode too (today only Estimated and Clip-safe do, since Manual has
one gain for every filter). During a switch each filter plays at its own
figure, so the crossfade covers the level change. Unticking **Match
levels** ramps over the usual 1.33 ms through `update_gains()`'s path,
which neither allocates nor blocks. While no offset is set the gain is
multiplied by exactly 1, so the output is bit-identical to today's, which
the oracle tests and a render comparison check.

**When it is computed.** In the load that adds, replaces or reloads a
slot of a bank of two or more, or keeps a version before, with the slot's
other figures, so ticking **Match levels** applies at once and a slot is
never heard unmatched. A single filter's everyday load is unchanged.

**Blind.** Starting a blind round first offers level matching if it is
off ("Match levels for the blind comparison? A level difference is the
easiest tell", **Match** as the default button, **Don't Match**). Then
**Blind** relabels the slots **1** to **n** (or the pair **1** and **2**)
in a random order, hides names, times, offsets and every other fact that
would tell them apart in the window (the heading reads "Blind
comparison"), sets the Status to "Blind comparison: 1 plays", hides the
display for the round (**Hide display**, ticked by default, since curves
can give the answer away) and offers an obvious **Reveal** button. During a
round the slot parameter's value strings and the VST3 program names read
"Blind 1" to "Blind n" too (VST3's `restartComponent(kParamValuesChanged)`
and `notifyProgramListChange`; the Audio Unit's parameter-value-strings
property change), since a host shows them. **Reveal** shows which number
was which, and ending the round restores the settings it changed (**Match
levels** and the display) to what they were before it. It is a listening
aid, not a guarantee: the log keeps recording the truth for diagnostics,
and a host may show facts it learns, such as a changed tail length. ABX
with a score is [deferred](#deferred).

## The outputs panel

The window's **Output** section (PLUG-10's meters) becomes a compact table,
one row per output, so the user can isolate a driver, measure it, align it
and listen again without editing the `.cfg`. The settings belong to the
instance, not to a slot: speaker alignment applies to every treatment.

| Output | Now (live, dBFS) | Peak so far (below clipping) | Adjusted (after the filter) | Mute | Solo |
| --- | ---: | ---: | --- | :---: | :---: |
| Left bass, Out 1 | ▬▬▬ −12.3 | 4 dB | Unchanged | ☐ | ☐ |
| Left treble, Out 5 | ▬ −28.7 | 20 dB | −2.0 dB, +0.45 ms, inverted | ☐ | ☐ |

Adjust **Left treble**: Trim [−2.0] dB · Delay [0.45] ms = [22] samples ·
Polarity [Inverted]

(Figures illustrative.) Output names come from the filter's speaker names
where it gives them.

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
  louder material can still reach clipping, which is why the checks say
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
- **Resets.** **Reset Peaks** resets the meters, as today; **Reset
  Alignment** returns every Trim, Delay and Polarity to neutral and
  unmutes every output, after a confirmation that names what will change.
- **Where it acts.** A new output stage in `HostProcessor`, after the
  filter, the Mix and Bypass, before the meters, so the meters show what
  leaves. For each output: gain (trim, times −1 for inverted polarity,
  times 0 when muted or not soloed), then a whole-sample delay.
- **Alignment stays on during Bypass**, so the speakers stay aligned when
  comparing corrected and uncorrected sound, and Mix at 0% and Bypass sound
  the same, as today. It is clearly indicated: while bypassed and any
  output setting is away from neutral, the Outputs heading reads "Outputs
  (alignment still applies while bypassed)", and the Status says so too.
- **Safe by construction.** It only scales, inverts and delays each output
  of what the processor made: it never routes, so solo never sends
  unfiltered audio to a driver, and a crossover's filtering stays
  throughout. What Bypass and a failure play is unchanged before the stage
  (silence where there is no dry signal), so a crossover stays silent.
- **One layout's calibration never reaches another.** The settings record
  the layout they were made for: the output count and the filter's speaker
  names. When the playing filter's layout differs (another slot, a reload,
  a list entry for another format), the settings are held but not applied:
  the outputs play as the filter makes them, and the Outputs heading and
  the Status say why ("Output settings were made for 6 outputs (Left bass,
  …); this filter has 2, so they are not applied"), with **Apply Anyway**
  for a user who renamed speakers on purpose and **Reset Alignment**.
- **Peaks include the trim.** The theoretical peak in Technical details and
  the Clip-safe gain use each output's bound times its trim, so a positive
  trim lowers the Clip-safe gain and Clip-safe stays safe. A trim change
  changes the Clip-safe figure, which ramps like a Gain change.
- **No clicks.** Gain, mute, solo and polarity ramp over the 1.33 ms gain
  ramp (PLUG-17); polarity ramps through zero. A delay change crossfades
  between the old and new read positions over 5.33 ms. All are audio-thread
  changes of preallocated state.
- **Latency.** Output delays shift outputs against each other and add no
  reported latency, as `.cfg` output delays do today; the Tail grows by the
  longest delay.
- **Bit-identical at neutral.** With every row at 0 dB, 0 ms, Normal,
  unmuted and no solo, the stage is skipped and the output is bit-identical
  to today's, which the oracle tests check.
- **Saved** in CNVS 7 with the bank ([saving](#saving)). **Host
  automation** of the output settings is deferred (jrp, 12 December 2026),
  so LV2 users, who have no window, cannot reach the panel yet. On VST3 the
  window's changes reach the processor's control side through the bridge,
  as `load_file()` does, and travel in the component state, so a processor
  the host never pairs with a controller plays what its state holds.

## The filter display

### What it shows

Each view shows **pairs**: the response from one input to one output, the
sum of every path between them with its route gain and sign
([route numbers](../../use/configuration.md#route-numbers-combine-a-channel-and-a-gain),
a signed zero included) and the input and output delays applied. That is
what a listener hears from that input at that output; a single path would
hide a crossover leg's summing. A picker chooses the input; every output
that input reaches is drawn, up to eight curves, told apart by line style
and a label at each curve's end as well as colour. The display shows the
playing slot's filter as designed, with its routing gains and delays, and a
caption under the plot says what it leaves out: "The filter as designed,
with its routing gains and delays; not including Gain, level matching, Mix
or the output settings." During a comparison it overlays the other slot
([the overlay](#the-overlay)).

**Contributing paths stay identifiable.** Where a pair is the sum of more
than one path (a `.cfg` that routes two IR channels to one output, a
crossover leg), **Show Paths** draws each path's curve thinly under the
pair's, labelled with its file, channel, gain and delay, and the Routing
view and the JSON list every path. A single file has one path per pair,
so the option is hidden.

**Annotations.** The Frequency view labels on the plot what a reader
would otherwise hunt for: each **crossover** (where two outputs of the
same input meet, with a dashed line and its frequency), and each curve's
**largest cut** and **largest boost** beyond 1 dB, or during a comparison
the largest difference from the other slot ("3.4 dB more cut than A at
63 Hz"). Labels are in the caption font with a background halo, at most
four, placed clear of the curves; the other views label their own
landmarks (the first arrival; the decay time of each band). The
annotations are the summary's figures, so they and the text agree.

**A precision cursor on demand.** **Show Cursor** (off by default, and
remembered) or focusing the plot shows a vertical cursor and a readout
line under the plot with every curve's value at that point ("Cursor at
63 Hz: Left bass B −1.9 dB, A +1.5 dB · Left mid −28.4 dB"); keyboard
and screen-reader use is in [accessibility](#accessibility).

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
sessions and hosts, beside the Recent Filters list in the Convolver log's
folder and never in a project: whether the display is open, the view, the
smoothing and **Show difference**. Until the user chooses a view,
**Frequency** opens for a filter whose decay ends within 0.5 s (a
correction, a crossover, a cabinet) and **Decay** for a longer one.

### The overlay

When two slots are compared (Before and Now, or the playing slot and one the
user picks to compare with), every view draws both: the other dashed, the
playing one solid, both labelled. **Frequency** adds the difference in a
strip under the plot, ±6 dB unless it needs more (**Show difference**, on
by default); **Impulse** and **Decay** overlay both; **Routing** marks the
cells whose file, gain or delay differ. The summary becomes a comparison:
"B · Now vs A · Before: +1.8 dB at 63 Hz, within ±0.3 dB above 200 Hz; first
arrival 0.21 ms later; T30 at 1 kHz 1.92 s → 2.05 s."

### Computing the analysis

A new private static library, `convolver_analysis`, holds the analysis, the
loudness for level matching and the summary text, so both the plug-ins
(`convolver_host`) and the command line (`convolver_cli`, which links only
`Convolver::core` and `Convolver::io` today) can link it. It stays out of
the installed library until someone asks for it there, after API-1.

```cpp
// portable/response.hpp (sketch)
struct ResponseOptions { std::size_t max_pairs = 64; };
struct PathResponse {                           // One route that feeds a pair.
    std::string file; std::size_t channel;      // Where its samples came from.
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
- **Pairs, then one transform each.** Each pair is summed in double
  precision, zero-padded so the bin spacing is at most the narrowest grid
  cell (0.145 Hz at 10 Hz), and transformed once; group delay uses a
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
double precision at every bin of the same padded grid, forms the same cell
averages and sums the decay energy directly. Acceptance, for short synthetic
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
   (by `filter_identity()`, which the report carries) only while the display
   is open and on screen, on its 500 ms refresh (`view::refresh_ms`).
2. **A worker, not the host's thread.** The control side hands the shared,
   immutable `Configuration` (`HostFilter::filter()`, PLUG-39 step 4a) to
   one worker per plug-in library at low priority (macOS's utility quality
   of service; Windows' below-normal priority), newest request first, with a
   weak reference to the instance's result, so an instance destroyed
   mid-analysis drops its result. The same worker computes level-matching
   figures and prepares a bank's other slots.
3. **Its lifetime follows PERF-50's reclaimer**
   (`portable/host_processor.cpp`): started on demand, returning when idle,
   never joined from static destruction or under Windows' loader lock
   (ROBUST-20), so unloading the plug-in mid-analysis neither hangs nor
   crashes.
4. **Cached by filter identity**, the playing slot's and a compared slot's,
   so switching redraws at once.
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
time** line gives these figures, since the last Reset Peaks, as plain
numbers with no gauge, bar or coloured indicator (jrp, 12 December 2026):

| Fact | Example |
| --- | --- |
| Callback budget: the host's block and the time it allows | 128 frames, 2.67 ms |
| Convolver's time per callback, average and maximum | 0.08 ms, 0.42 ms |
| Maximum as a share of the budget | 16% |
| Overruns: callbacks that took longer than the budget | 0 |

- **Measured per host callback** in each adapter (VST3's `process()`, the
  Audio Unit's render, LV2's `run()`), which also knows the block and the
  rate, with the monotonic clock at its start and end, not per
  `HostProcessor::process()`, which VST3 calls once per segment between
  bypass and slot changes. Published with the output meters, so the facts
  are of one moment and Reset Peaks resets both: no allocation or lock,
  and no system call beyond the clock read (no production code reads a
  clock on the audio thread today; `tests/native/callback_benchmark.cpp`
  does).
- **Said plainly**: "Time spent inside Convolver's processing, measured by
  the clock, so it includes any time the system took the processor away;
  the host, other plug-ins and the audio device can still cause dropouts."
  When the
  longest block passes 50% of the time allowed, the line suggests a larger
  Latency, which uses less processor time per block.
- **Bit-identical audio**; the cost is two clock reads a callback.

## The window

jrp's principle (12 December 2026): **the window helps someone make a
listening decision; the measurements support that decision.** People
choose a correction or a space by ear, and the figures tell them where to
listen, what to try and whether anything needs fixing first. Users of
room-correction and reverb tools ask for exactly that: they judge a target
by ear days later, distrust a correction they cannot hear against the
uncorrected sound, and want to know when a boost is risky, when latency
gets in the way of recording, and when a reverb's tail is cut short.

### What the window says

Every interpretation, in the checks and under the plot, has three parts,
kept apart and labelled:

| Part | What it holds | Example |
| --- | --- | --- |
| **Measured** | A fact Convolver established from the filter or the signal, with its figure | "B cuts the left bass 1.9 dB at 63 Hz and lifts it 1.0 dB at 40 Hz." |
| **Might mean** | What a listener might hear, hedged, naming what the filter alone cannot show | "Less boom on notes near 63 Hz, if your room has a peak there. Only a room measurement can show whether it does." |
| **Try** | A listening action, with at most one button that does it | "Listen to a bass-heavy track in the blind comparison above." |

- **Only what the filter shows.** A filter's response says what it does,
  not why. Convolver never says that the room has a resonance, that a
  correction worked or that drivers arrive together: it says what was cut,
  boosted or delayed, and names the measurement that would show the rest.
- **One action per decision.** When every finding leads to the same
  comparison, that comparison is the one prominent action at the top
  ([the suggested next step](#checks-and-the-suggested-next-step)) and the
  findings point to it in words, never with a repeated button. A **Try**
  row has its own button only for a different action (**Switch to A**,
  **Solo Left treble**).
- **Reverbs too.** The Decay view's interpretation is plain ("Measured:
  the bass rings for 3.1 s, the voice range 2.2 s, the treble 1.1 s.
  Might mean: a warm, dark space; long bass can blur a busy low end.
  Try: …"), and the individual decay times (T30 or T20, and EDT, by
  octave band) are in a **Decay times by band** disclosure under it, closed
  by default and remembered, and in Copy Data.
- **Where the words come from.** The Measured text is
  `response_summaries()`'s, shared with `--inspect --response`; the Might
  mean and Try text comes from rules in `portable/window_model`, one rule
  per finding, each tested for its wording and for the conditions that
  produce it.

### Checks and the suggested next step

**The suggested next step** is a single sentence and one button at the
top of the window, phrased as the question the listener is answering, so
it never prejudges the result:

- room correction (a filter whose decay ends within 0.5 s) with a second
  slot: "**Which correction do you prefer?**" with **Start Blind Test**,
  comparing the playing slot with the uncorrected reference when one is
  marked, otherwise with the other slot, at matched loudness;
- a reverb with a second slot: "**Which space suits this mix?**" with
  **Compare A and B**;
- during a blind round it shows the round's state and **Reveal**; with a
  single filter and nothing to fix there is no suggested step.

**Checks** list what could stop the listener trusting what they hear, for
every loaded slot, not only the one playing. Each is a verdict (✓, or ! for
something worth acting on), a sentence of what was measured, a sentence of
why it matters, and at most one fix button that names its cost:

| Check | Example | Fix offered |
| --- | --- | --- |
| Headroom | "Peak so far 3.5 dB below clipping. Clip-safe lowers the level 3.0 dB to cover B's largest boost and the speaker trims, so even full-scale input cannot clip." | Clip-safe, when it is off and the peak reached clipping |
| Delay added | "12.8 ms of delay added. Fine for listening, as the host compensates; you would notice it monitoring yourself while recording." | "Lower to 2.7 ms", naming the cost: "about three times the processor time" |
| Large boosts | "Filter C boosts 9.5 dB at 28 Hz. If chosen, C needs 9.5 dB more headroom and drives the woofers hard below 30 Hz." (more than 6 dB, the plan's proposed threshold) | **Show C** in the display |
| Speaker timing | "Speaker timing set: mid +0.21 ms, treble +0.45 ms. Only a measurement at your seat can confirm the drivers arrive together." | None |
| Reverb tail and level | "The whole 4.2 s tail plays." "Matched to the dry signal: −6.4 dB." | None, or the setting that cuts the tail |
| Keeping up | "Processing uses at most 16% of each buffer's time." | A larger Latency, when overruns occurred |

The delay check needs the filter's own delay (EDGE-13) and the Lower fix's
cost needs an estimate of processor time by block size (PERF-2); until
they exist, the check gives the Latency alone and the fix names no cost
it cannot support.

### Layout

Top to bottom, whatever the arrangement:

1. **The heading**: the filter's name, the Status ("Active, filtering"),
   a plain sentence of what the filter does ("Correcting the room and
   splitting each channel into bass, mid and treble. Playing the 48 kHz
   version to suit this session."), and **Choose Filter** with the
   Auto-Reload line.
2. **The refusal note and message**, immediately beneath Choose Filter,
   as today, so a refusal is always next to the control that caused it
   ("Could not load “Living room 96k.cfg”: it names left_bass_96k.wav,
   which is not in its folder. B keeps playing.").
3. **The suggested next step.**
4. **Checks.**
5. **The filters** (the bank bar), only when the bank has two slots or a
   version before: the slots as native segments with names, **Match
   loudness** with each slot's offset, **Blind test**, **Hear Without
   Correction** when a reference is marked, and during a Before and Now
   comparison **Keep A** and **Keep B**. It also says when host switching
   is off and why.
6. **The display**, with its interpretation.
7. **Playback**: Gain, Gain mode, Mix, Latency, Bypass.
8. **Speakers** (the Outputs panel).
9. **Host and signal** and **Technical details**, closed, with the
   Processing time line.

Three arrangements were mocked up (12 December 2026) with a room
correction of four slots on six speakers and a reverb of two:

| Layout | Size | What it does |
| --- | --- | --- |
| A. One column | 560 points wide, about 2000 tall | Everything in order; scrolls on any laptop |
| B. Column with tabs | 560 × 720 points | Items 1 to 5 and the Playback row fixed at the top (about 315 points), then **Response**, **Speakers** and **Details** tabs whose content scrolls below them |
| C. Two columns | 1080 points wide, about 1060 tall | Items 1 to 5 and Playback on the left; the display and Speakers on the right |

**Recommended: B by default, C when the window is widened.** B works in
720 points of available height, what a 13-inch laptop leaves once the
host's own window furniture is drawn: the filter's name, the Status, Choose
Filter, any failure message, the next step, the checks, the slots and the
playback controls never scroll out of sight, and a failure message pushes
the tabs down rather than hiding. Where the host's window is resizable and
made at least 1000 points wide, the same panels rearrange into C, which
shows the plot and the speakers together. A remains the fallback for a
host that cannot hold 720 points. The arrangement follows the window's
size alone and is never saved in a project. The display's opening rule
([decision 10](#jrps-decisions)) applies where it is a disclosure, in A;
in B it is the Response tab, chosen first unless the user last chose
another, and in C it is always shown.

The first rendered mock-up of the display and the comparison bar, in
Light and Dark mode with synthetic data, was adopted by jrp as the visual
baseline on 12 December 2026. The whole-window mock-ups of the three
layouts, Light mode, were reviewed by him the same evening and are in the
project's shared folder (`2026-12-12-filter-display/layouts/`) with the
script that draws them.

- **Controls are native** (`NSSegmentedControl`, `NSPopUpButton`,
  `NSButton`, `NSTextField` with a stepper; on Windows push-like radio
  buttons, combo boxes, edit boxes with up-down controls and check boxes),
  so they have names, roles, keyboard focus, dark mode and increased
  contrast without extra work. Only the plot is drawn.
- **Shared behaviour.** What each control means, the summaries, axis ranges,
  ticks and labels come from shared C++ (`portable/window_model`, with the
  analysis library's text), and each system only draws, the
  [PLUG-34 split](2026-11-10-windows-linux-plugin-windows.md#what-comes-first).
- **Disclosure states** and layout B's chosen tab are remembered, never
  saved in projects: the Filter display's across sessions with the user's other display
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
  figures in Hz, ms and s).
- **Restrained colour.** Curves are 1.5-point lines in the system accent
  colour for the first and a fixed order of system colours for the rest,
  following Light and Dark mode and increased contrast; line style and end
  labels carry the distinction too. A compared slot is dashed in the same
  colour; the difference curve is the plain label colour in its own strip.
  The Decay view's bands are shades of one blue, each labelled with its
  decay time. The Outputs table's levels are figures with one plain
  activity bar each, in a single colour with no zones; a check's verdict
  is a small ✓ or ! symbol in the label colour, never a coloured light.
- **Typography and spacing.** The system font at the window's existing
  sizes, the same 20-point margins and 10-point gaps, controls aligned with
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
([decisions](../decisions.md#direction)). Native controls make the bank bar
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
- **Checks and interpretations are text.** Each check is read as its
  verdict, measurement, reason and fix ("Needs attention: 12.8 ms of delay
  added. …, button Lower to 2.7 ms"), and each interpretation row with its
  label (Measured, Might mean, Try).
- **Not colour alone; no motion.** Line style and labels tell curves apart;
  the slot that plays is the selected radio button, announced as it
  changes; nothing animates.

Each step's host check includes VoiceOver (macOS) or Narrator (Windows),
and the tests check accessible names and the summary text.

## Memory and the saved-state limit

| What | When | Memory |
| --- | --- | --- |
| A bank's slots | While the instance holds them | Each slot's samples as 32-bit floats, shared and never copied; together at most the 64 MiB the saved state holds |
| The version before | During a comparison | Its samples, likewise (22 MiB for a 30 s true-stereo filter at 48 kHz); only the selected version is saved, so it never counts twice against the limit |
| Prepared slots, for host switching | While host switching is on | Each slot's prepared filter (76 MiB for a 30 s true-stereo reverb; a few MiB for a 65,536-tap correction), within the budget ([which banks qualify](#switching)) |
| A switch from the window | For the switch | What any replacement uses today: 76 MiB playing and 165 MiB while being replaced for that reverb ([measurements](../../develop/fft-measurements.md#supported-workloads)) |
| The display's results | While shown | About 30 KiB a pair; 2 MiB for an 8 × 8 matrix |
| The analysis's buffers | While the worker runs | One pair's transforms: about 32 MiB for a 30 s filter at 48 kHz |
| The output stage | Always, once built | A 50 ms delay line per output at the host's rate: 75 KiB for 8 outputs at 48 kHz |

## Phased delivery

In jrp's order. Each step is one pull request with its own TODO line,
fragment and independent review, passes the
[non-negotiables](2026-11-06-edges-over-other-convolvers.md#non-negotiables),
and covers the macOS and Windows windows unless it says otherwise.

| Step | What | Audio path | Effort | Verified by |
| --- | --- | --- | --- | --- |
| 0. The window's design | Mock-ups of the whole window with the bank bar, the Outputs table, the display and Processing time, and the present controls in the same visual language; Light and Dark; default size and a laptop's height. Light mode of layouts A, B (at 720 points) and C reviewed by jrp on 12 December 2026; Dark mode and his choice of layout remain | None (no code) | S | jrp's approval of the mock-ups |
| 1. Banks in the window (EDGE-4) | Slots with stable letters and names, the uncorrected-reference mark and Hear Without Correction, CNVS 7 (bank and neutral output settings, written only when used), re-prepared switching through the new request kind, Before and Now on Auto-Reload with the pause and Keep, the bank bar, the suggested next step and the checks that need no analysis (headroom, delay, keeping up), `convolver-preset` banks, the present controls restyled to step 0 in layout B | None: a switch is an ordinary replacement | M | `native.journeys` (add, remove keeping letters, switch, refuse unsuited, Before kept, paused and ended, Keep A not reloading, same-filter restore), state round trips (saving during a comparison reopens the selected version; earlier versions written while unused) and the 64 MiB refusal, a render test of a switch (crossfade, no gap), `native.window_model` |
| 2. Level matching and blind (EDGE-4, the EDGE-14 measure) | `convolver_analysis` with the double-precision transform and loudness; the per-filter offset, attenuation only | A fixed gain per filter, bit-identical while unset | S–M | Oracle tests with the worst error reported; loudness against the oracle; matched slots within 0.1 dB of the quietest and never raised; silent slots left out; Clip-safe peaks still within full scale; blind hides names in the window and Status and restores the settings after |
| 3. Host switching (EDGE-4, VST3-2) | Prepared slots in `HostProcessor` with their figures, the size rule's constants fixed by measurement, the Filter Slot parameter and its recall, the Filter Bank program list, the `filter_slot` port, the identities registered | Prepared engines chosen by index and reset on the audio thread | M–L | A switch lands at its format's precision (the sample on VST3) in renders at several callback sizes, real-time and offline sample-identical; rapid switching and a switch during a switch; filters of long delay; refused selections keep playing and recall correctly; `engine_tests.cpp`'s allocation check; `vst3.unload` and lifecycle tests; jrp's REAPER program-change check |
| 4. Outputs panel (EDGE-20) | The output stage, its saved settings and layout check, peaks with trim, the compact table in both windows | A per-output gain and delay, skipped at neutral | M | Exact gain, delay and polarity against the oracle; bit-identical at neutral; ramps without clicks (render test); solo never passes unfiltered audio and mute wins over solo; settings withheld for another layout; Clip-safe with positive trim |
| 5. Analysis on the command line (EDGE-2) | `analyse_response()`, `response_summaries()`, `--inspect --response` with paths and routing | None | M | The direct-DFT oracle; plain `--inspect` no slower; the cost for PERF-3's workloads |
| 6. The display on macOS (EDGE-2) | Disclosure with the height rule, five views, paths, annotations, interpretations, the cursor on demand, the decay-times disclosure, the boost check, Audio Graph, Copy Data, the overlay, remembered preferences, layout C | None | M | `vst3.editor` and `au.editor`; `vst3.unload` with an analysis running; Light and Dark screenshots; jrp's check with VoiceOver |
| 7. The display on Windows (EDGE-2) | The same from the shared model | None | M | The Windows editor tests; `vst3.unload` on Windows; a tester's Narrator or NVDA check |
| 8. Processing time (EDGE-23) | The timing atomics and the Technical details line | Two clock reads a callback | S | Counts and resets in `native.host_report`; the line's wording |

The window steps wait for pull requests #633, #634 and #637, which change
the same files. jrp's other ranked items stay separate designs: the
filter's own delay and alignment (EDGE-13, EDGE-9), runtime control from
other applications (EDGE-21), and combining filters offline (EDGE-22).

## Deferred

- **Keeping the tail across a switch**: every slot running at once, so a
  reverb is already built when chosen. Its processor time grows with the
  number of slots.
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
- **Saving the comparison** (both versions) in the project: the project
  holds the version selected.
- **Host automation of the output settings** (jrp, 12 December 2026).
- **LV2 and the Linux VST3 plug-in windows**: neither has one (the Linux
  window, VST3-13, is not built); LV2 gets banks through presets and its
  slot port, and `--inspect --response`.
- **The installed library API** for the analysis, after API-1.
- **Unwrapped phase**, a waterfall or spectrogram, and per-band decay
  reshaping (EDGE-7).

## Risks

| Risk | Effect | Mitigation |
| --- | --- | --- |
| A bounce switches late | The same project renders differently from playback | Host switching only when every slot is prepared inside the load; never a late switch, a selection that cannot be honoured is refused the same way every time; engines reset on the audio thread in every mode; render tests compare real-time and offline output |
| A bank too large to prepare in the load | Host switching is off for it | Decided by sizes alone, so the same on every machine; the bank bar and Status say so with the sizes; the window still switches |
| Saving during a comparison | The project reopens with a different version | The version selected is saved, and a test reopens it |
| Matching hides a level problem | A slot sounds quieter than it plays outside the comparison | The offsets are always shown; matching only attenuates; off by default |
| Output settings on another layout | A delay or trim meant for a tweeter reaches another driver | Settings record their layout and are withheld when it differs |
| A switch during a switch | The second switch waits for the first crossfade (one Latency block and 5.33 ms) | Stated; the same in every render; newest request wins |
| Preparing every slot | Memory and load time grow with the bank, and a Latency or rate change prepares every slot again | Host switching only within the load-timing limits and a memory budget, refused clearly past them |
| The 64 MiB limit with several reverbs | A bank of long reverbs does not fit | Refused with the sizes; EDGE-12 raises the limit later |
| A switch's tail rebuild is mistaken for a fault | Users think a slot is drier | The guide and tooltip say so; tail keeping is deferred |
| An output change clicks or passes unfiltered audio | Damage to a tweeter | The stage only scales and delays, with ramps; render tests for clicks and for solo |
| The analysis competes with audio | Dropouts while a window is open | Low priority, one filter at a time, only while shown; the cost measured |
| Unload while a worker runs | A hang or crash | The reclaimer's pattern; weak references; `vst3.unload` and lifecycle tests |
| An interpretation overclaims | A user trusts a correction because the window said it worked | Measured, Might mean and Try kept apart; wording rules tested; nothing claimed about the room or the seat; the next step is a question |
| Noisy measured IRs | Misleading decay times | Lundeby's truncation; T20 or "not measurable" when the range is short |
| A drawn plot misses screen readers | Blind users are left out | Summaries, cursor, Audio Graphs, Copy Data, tables |
| The window grows | Taller than a laptop screen | Layout B keeps the essentials in 720 points and scrolls the rest; #633's scrolling Technical details |
| Blind mode leaks | A determined user can find out | Stated as a listening aid; the log keeps the truth |
| Overlap with open pull requests | Conflicts in the window and TODO | Window steps start after #633, #634 and #637; TODO links follow #639 |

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
   written only when they are used; the 64 MiB limit for the whole state,
   checked before any change is accepted; every slot saved whole; the
   project reopens sounding exactly as it did when saved, a comparison
   saving whichever version is selected; the comparison itself not saved.
4. **Before and Now.** Labelled **A · Before (19:42)** and **B · Now
   (19:47)** with **Keep A** and **Keep B**; kept automatically after an
   accepted Auto-Reload; later revisions replace Now until the user
   compares, then Auto-Reload pauses; keeping never writes the file or
   reloads it; closing the window keeps the comparison.
5. **Host control identities.** **Filter Slot** parameter, **Filter Bank**
   VST3 program list, LV2 port `filter_slot`, default A, eight stable named
   values, replacing VST3-2's list-entry programs; an unavailable selection
   keeps the accepted filter, explains why and recalls correctly; numbers
   reserved [above](#which-slot-plays-one-record).
6. **Prepared slots.** Every selectable slot prepared, with its gain and
   matching figures, in the load when host switching is on; never a late
   switch; eligibility by sizes, independent of machine load, with 256 MiB
   as the first memory target, fixed by measurement; window switching for
   larger banks, clearly marked. Tests: rapid switching, delayed filters,
   offline renders at different callback sizes. "Repeatable rendering is
   fundamental."
7. **Level matching.** The K-weighted pink-noise measure, uncorrelated
   inputs, equal output weighting, off by default; matched to the quietest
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
   saved, Solo temporary, Mute over Solo, Clear Solo; Reset Peaks and
   Reset Alignment; protection against another layout; peaks including
   trim; a compact table; host automation deferred.
10. **The display.** The mock-up is the visual baseline; all five views
    with the overlay, difference, summary, cursor, smoothing and Copy Data;
    the designed response with routing gains and delays, its exclusions
    stated; preferences remembered; Frequency first for corrections, Decay
    for reverbs; messages kept under Choose Filter; open by default only
    where the height allows.
11. **EDGE-2's acceptance**, to replace TODO's wording: "**Done when**
    `--inspect --response` reports each input-to-output pair's impulse
    response, magnitude, phase, group delay, decay, decay times and
    routing, with text and JSON output checked against independent
    double-precision calculations. The macOS and Windows plug-in windows
    present the same information graphically and accessibly, including
    comparisons between filters. Individual contributing paths remain
    identifiable where the source information is available. The installed
    library API is considered separately after API-1." Plain `--inspect`
    stays fast.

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
    ([the window](#the-window)).

Also decided: the load figures are called **Processing time** and shown as
figures only, with no gauge or traffic-light colours; and the mock-up's
visual language applies throughout Convolver's window.

**Still open**, for the step that needs it: which layout (the plan
recommends [B widening to C](#layout)) and the Dark-mode mock-ups (step
0); whether the Outputs panel is headed "Outputs" or, as in the mock-ups,
"Speakers", and the threshold of the boost check (6 dB proposed) (steps
1 and 4); the name of `convolver-preset`'s bank option (step 1); and the
constants of the size rule, which step 3 fixes by measurement and reports
to jrp. TODO's EDGE-2,
EDGE-4, EDGE-20 and EDGE-23 lines and the edges plan link here.
