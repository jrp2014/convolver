<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Filter display and A/B comparison: design

For jrp, who approves the design and answers the open decisions, and for
whoever then builds EDGE-2 (show what a filter does) and EDGE-4 (compare two
filters, level-matched). It proposes no code until jrp approves it. jrp asked
for it on 12 December 2026, in his review "Convolver: what makes it worth
installing?" (posted in the project's discussion, not in the repository),
which puts these two items first among the edges ("Make the filter
visible"; "Compare the previous filter with the revised one"), and added
that the interface must look professional and work well, not decorative.
The design is against `main` at `d4eeb4e` (1.2.27), with pull requests #633
(scrolling reports and keyboard access in the window), #634 (checking
filter files in the background) and #637 (catching edits that keep a file's
size and time) still open.

**In short:**

- **The display.** A new section of the plug-in window, under Choose
  Filter, with five views chosen by a segmented control: **Impulse**,
  **Frequency**, **Phase** (with group delay), **Decay** and **Routing**.
  It shows what plays: each input-to-output response with the `.cfg`'s
  route gains and delays applied, not the Gain or Mix settings. It looks
  like a measurement instrument, not a product skin: native controls,
  system colours, a plain plot with a hairline grid and conventional
  engineering scales ([visual style](#visual-style)).
- **Usable without seeing it.** Every view has a written summary, a
  keyboard cursor that reads values aloud, and on macOS an Audio Graph for
  VoiceOver; Routing is a table.
- **Where the numbers come from.** One function in a new private library
  computes the responses in double precision on a background thread, only
  while a window shows the display: never on the audio thread and never
  inside a load, so the load-timing limits are unchanged. The command
  line's `--inspect --json` reports the same data when asked for it, and a
  direct-DFT oracle checks it independently.
- **The comparison.** When Auto-Reload picks up a changed filter, the
  filter that played before is kept as **A** and the new one plays as
  **B**, as today. A bar above the display switches between them with the
  existing crossfade, can match their loudness, can hide which is which,
  overlays both in every view with their difference, and ends with **Keep
  A** or **Keep B**. Nothing about the comparison is saved: a project saves
  whichever filter plays, as now.
- **Simplest first.** A switch re-prepares the other filter (24 to 49 ms
  for a 30 s stereo reverb, by the
  [measurements](../../develop/fft-measurements.md#supported-workloads)),
  so only one filter is ever prepared; the comparison adds the kept
  filter's samples and nothing else. Instant switching, keeping the tail
  across a switch, hearing the difference, ABX scoring and an A/B host
  parameter are [deferred](#deferred).
- **Delivery.** Five pull requests: the analysis and `--inspect` output;
  the macOS display; the Windows display; A/B with Keep (no change to the
  audio path); then level matching and blind mode. The only audio-path
  change is the last step's fixed gain per filter, which leaves the output
  bit-identical while it is unused.

Contents: [the gate](#the-gate) ·
[what the display shows](#what-the-display-shows) ·
[the window layout](#the-window-layout) · [visual style](#visual-style) ·
[computing the analysis](#computing-the-analysis) ·
[data flow](#data-flow) · [the comparison](#the-comparison) ·
[level matching](#level-matching) · [blind mode](#blind-mode) ·
[accessibility](#accessibility) · [memory and the saved-state
limit](#memory-and-the-saved-state-limit) ·
[phased delivery](#phased-delivery) · [deferred](#deferred) ·
[risks](#risks) · [decisions for jrp](#decisions-for-jrp)

## The gate

Every EDGE item passes the edges plan's
[gate](2026-11-06-edges-over-other-convolvers.md#before-an-item-starts)
before it starts.

| Gate | EDGE-2 (display) | EDGE-4 (comparison) |
| --- | --- | --- |
| A reproducible Convolver limitation | The window and `--inspect` give rate, channels, length and peak, never the response: checked on `main`. | Auto-Reload replaces the playing filter and discards the one before (`FileWatch` in `portable/window_model.hpp`, then the same load as Choose File…): checked on `main`. |
| An affected intended workflow | Room correction (checking a filter before playing it), reverb (seeing the decay and the reflections), crossovers (checking each output's band). | Designing a filter in another program with Auto-Reload on: hearing what the last change did means remembering the previous sound. |
| A measurable acceptance criterion | Analysis matches a direct double-precision DFT and a direct energy sum ([computing the analysis](#computing-the-analysis)); the window's summary text equals the shared code's. | A switch plays the other filter after the crossfade with no gap or click, measured by a render test; level matching leaves the two within 0.1 dB of each other by the stated measure; unused, output is bit-identical. |

## What the display shows

Each view shows **pairs**: the response from one input to one output, which
is the sum of every path between them with its route gain and sign
([route numbers](../../use/configuration.md#route-numbers-combine-a-channel-and-a-gain),
a signed zero included) and the input and output delays applied. That is
what a listener hears from that input at that output; a single path would
hide a crossover leg's summing. A picker chooses the input; every output
that input reaches is drawn, up to eight curves, told apart by line style
and a label at each curve's end as well as colour. Pairs that carry nothing
are left out. The display does not apply the Gain, Gain mode or Mix
settings: it shows the filter as designed, and its tooltip says so.

The **first arrival** of a pair is its first sample whose magnitude reaches
20 dB below the pair's peak, the onset ISO 3382-1 uses.

| View | What it draws | What it is for | Summary text (examples) |
| --- | --- | --- | --- |
| **Impulse** | Two scales, switched by a small control: **Start**, the waveform from 5 ms before the first arrival to 50 ms after it, linear; and **Whole**, the envelope of the whole response in dB below its peak, one column per pixel (the largest sample in it). | Arrival time, polarity, pre-ringing, early reflections; tail length and noise floor. | "Out 1: first arrival at 2.08 ms, positive; peak at 2.10 ms; falls 60 dB below the peak by 1.84 s." |
| **Frequency** | Magnitude in dB on a logarithmic frequency axis, 20 Hz to 20 kHz (to the Nyquist frequency when that is higher), with smoothing of none, 1/24, 1/6 or 1/3 octave (default 1/6). | What the filter boosts or cuts. | "Out 1: within ±1 dB from 45 Hz to 12 kHz; −6 dB at 32 Hz and 17 kHz; largest boost +4.2 dB at 63 Hz." |
| **Phase** | Phase in degrees, wrapped to ±180°, after removing the delay of the first arrival; group delay in ms on a second plot under it, left blank where the magnitude is more than 40 dB below its maximum. For a filter whose decay lasts longer than 0.5 s (a reverb, whose diffuse tail has noise-like phase), both are computed over the **Start** window only, and the view says so. | Timing and alignment; linear-phase or minimum-phase behaviour. | "Out 1: group delay 0.4 ms at 1 kHz, 6.1 ms at 50 Hz, after a 2.08 ms arrival." |
| **Decay** | The energy decay curve (Schroeder's backward integral) in dB against time, broadband and, with **By band** on, in octave bands from 125 Hz to 8 kHz; the reverberation time and early decay time (EDT) as numbers per band. | How a reverb dies away, and how that differs by frequency. | "Broadband T30 2.21 s, EDT 1.95 s; 125 Hz 2.9 s … 8 kHz 1.1 s." |
| **Routing** | A grid of inputs (rows) by outputs (columns); each cell names the IR file and channel with its gain (`×0.5`, `−6.0 dB`, sign) and delay; the input and output delays label the rows and columns. A native table, not a drawing. | How inputs, filters and outputs connect: the most direct check that a crossover or a true-stereo file is wired as intended. | "4 paths: In 1 → Out 1 (hall.wav ch 1), In 1 → Out 2 (ch 2), …; Out 3 delayed 1.25 ms." |

**Decay numbers follow ISO 3382-1.** EDT is fitted between 0 and −10 dB of
the decay curve, T20 between −5 and −25 dB and T30 between −5 and −35 dB.
The curve is integrated only down to where the response meets its noise
floor, found by Lundeby's iterative method (1995); a response with no
noise floor (a synthetic filter whose tail ends in exact zeros or decays
far below the float floor) is integrated to its end. T30 is shown when the
decay spans at least 45 dB above the floor, T20 (labelled as such) when it
spans 35 to 45 dB, and otherwise "Reverberation time not measurable (the
decay reaches only 28 dB above the noise)".

**Which view opens first.** The display opens at the view last chosen in
this plug-in session; the first time, at **Frequency** for a filter whose
decay ends within 0.5 s (room correction, a crossover, a cabinet) and at
**Decay** for a longer one, so an unfamiliar file shows its most telling
view at once. This is a starting point, not a mode: every view works for
every filter.

## The window layout

The window keeps the single column, fixed width (560 points) and content
height of PLUG-73's shared layout (`view::layout` in
`portable/window_model.hpp`). The display is one disclosure section,
**Filter display**, directly under Choose Filter and its watch note and
above the message and the settings, open by default while a filter is
loaded. It adds about 280 points of height when open:

```text
  Living room 48k.cfg                                       ● Active
  Sample rate 48000 Hz   Channels 2 in → 2 out   Length 0.34 s
  [Choose Filter ▾]  Reloads when Living room 48k.cfg changes.

  Comparing   (•) A  as of 19:42    ( ) B  as of 19:47      only during
              [ ] Match levels   [ ] Blind   [Keep A] [Keep B]   a comparison

  ▾ Filter display
    [Impulse | Frequency | Phase | Decay | Routing]      Input [In 1 ▾]
    +12 ┼────────┼────────┼────────┼────────┼────────┼──
     +6 ┼        ┆        ┆        ┆        ┆        ┆
      0 ┼━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━┓  Out 1
     −6 ┼ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ┃  Out 2
    −12 ┼────────┼────────┼────────┼────────┼────────┼──
        20 Hz    100      500      1k       5k      20k
    Out 1: within ±1 dB from 45 Hz to 12 kHz; …   Smoothing [1/6 oct ▾]
    1.00 kHz   Out 1 −0.4 dB   Out 2 −0.6 dB                 [Copy Data]

  [the message, Gain, Gain mode, Mix, Latency, Output, Host and signal …]
```

- **Controls are native** (`NSSegmentedControl`, `NSPopUpButton`,
  `NSButton`; on Windows a row of push-like radio buttons, combo boxes and
  push buttons), so they have names, roles, keyboard focus, dark mode and
  increased contrast without extra work. Only the plot is drawn.
- **The plot** is a custom view (`NSView` on macOS, a child window on
  Windows) 520 by 200 points. Axis ranges, ticks, labels and curve labels
  are computed by shared C++ and only drawn by each system, the
  [PLUG-34 split](2026-11-10-windows-linux-plugin-windows.md#what-comes-first)
  that keeps the two windows the same.
- **The disclosure state** is remembered for the plug-in library's
  session, not saved in projects, so it changes no saved state.

## Visual style

jrp asked on 12 December 2026 for an interface that is professional and
functional, "not cyberpunk candy for kids". The model is a measurement
instrument or a system settings panel: everything drawn carries data or is
a control, and it matches the window around it and the host's own panels.

- **Nothing decorative.** No skins, textures, gradients, glows, shadows,
  bevels, drawn knobs, neon colours, logos, background images or animation.
  The plot has the plain background of a text view
  (`textBackgroundColor`; `COLOR_WINDOW` on Windows) and a one-pixel
  border in the system separator colour.
- **A quiet grid.** Hairline grid lines in the separator colour; heavier
  only at 0 dB. Frequency lines at 20, 50, 100, 200, 500 Hz, 1, 2, 5, 10
  and 20 kHz, labelled in the same small system font as the window's
  captions, with tabular digits so numbers do not jitter.
- **Engineering scales.** Logarithmic frequency; decibel axes in steps of
  3, 6 or 10 dB chosen from the data and kept while the same filter is
  shown, so the scale does not jump as the cursor or smoothing changes;
  time in ms or s. Units on every axis and every number; values rounded to
  what is meaningful (0.1 dB, three significant figures in Hz, ms and s).
- **Restrained colour.** Curves are 1.5-point lines in the system accent
  colour for the first and a fixed order of system colours for the rest,
  which follow Light and Dark mode and increased contrast. Line style
  (solid, dashed, dotted) and end labels carry the distinction too. During
  a comparison A is dashed and B solid in the same colour; the difference
  curve is the plain label colour in its own strip. The Decay view's bands
  are shades of one blue, keyed by the table of decay times under the
  plot rather than by labels on every curve.
- **Typography and spacing.** The system font at the window's existing
  sizes, the same 20-point margins and 10-point gaps as the rest of the
  window, the control row aligned with the form above it. The comparison
  bar uses ordinary radio buttons, checkboxes and push buttons.
- **The look is checked.** Each window step's pull request includes
  screenshots in Light and Dark mode at the default size, for jrp's review
  before it is marked ready.

## Computing the analysis

A new private static library, `convolver_analysis`, holds the analysis and
the summary text, so that both the plug-ins (`convolver_host`, which the
windows use) and the command line (`convolver_cli`, which links only
`Convolver::core` and `Convolver::io` today) can link it. It stays out of the
installed library until someone asks for it there, after API-1 settles that
API.

```cpp
// portable/response.hpp (sketch)
struct ResponseOptions { std::size_t max_pairs = 64; };
struct PairResponse {
    std::size_t input, output;                  // 0-based.
    std::vector<float> magnitude_db, phase_deg, group_delay_ms; // Per grid cell.
    std::vector<float> start;                   // Impulse view, Start scale.
    std::vector<float> envelope_db;             // Impulse view, Whole scale.
    std::array<std::vector<float>, 8> decay_db; // Broadband, then 125 Hz to 8 kHz.
    double first_arrival_s, peak_s;
    std::array<std::optional<double>, 8> t30_s, t20_s, edt_s;
    double loudness_db;                         // For level matching.
};
struct FilterResponse {
    int sample_rate;
    std::vector<float> cell_edges;              // 1/48 octave from 10 Hz.
    std::vector<PairResponse> pairs;
    std::size_t pairs_left_out = 0;             // Beyond max_pairs.
};
FilterResponse analyse_response(const Configuration&, const ResponseOptions& = {},
                                const std::atomic<bool>* cancel = nullptr);
std::vector<std::string> response_summaries(const FilterResponse&); // One line per view and pair.
```

- **A double-precision transform must be added.** The engine's vendored
  Ooura transform is single precision (`portable/third_party/ooura/`, whose
  README asks for it to stay as it is), and only the PFFFT and Ooura
  builds compile it; Accelerate and FFTW builds do not. The library adds
  Ooura's real transform with a double-precision type (as upstream and
  `historical/fft/fftsg.cpp` have it) as its own vendored copy, compiled in
  every configuration, so the analysis is the same on every platform
  whatever FFT the engine uses.
- **Pairs, then one transform each.** Each pair is summed in double
  precision (paths with their gains and delays), zero-padded so that the
  bin spacing is at most the narrowest grid cell (0.145 Hz at 10 Hz, so a
  transform of at least the rate divided by 0.145), and transformed once;
  group delay uses a second transform of `n·h[n]` (the derivative
  property), which needs no phase unwrapping.
- **Cells, not point samples.** The frequency grid is 1/48-octave cells
  from 10 Hz (about 540 to 24 kHz). Each cell's magnitude is the power
  average of every bin in it; its group delay is the average weighted by
  each bin's power; its phase is the angle of the sum of the bins after
  removing the first arrival's delay. A long reverb's fine structure is
  averaged, not sampled, so its summaries are stable. The window's
  smoothing averages cells in power over the chosen width, so changing it
  needs no recomputation.
- **Small results.** 1,000 columns for the envelope, 400 points per decay
  curve, and the Start window at the filter's own rate (at most 11,000
  samples at 192 kHz): about 30 KiB a pair, about 2 MiB for an 8 × 8
  matrix. A filter with more pairs than `max_pairs` (the command line
  accepts more than 8 channels) reports how many it left out, in the
  window and in the JSON.
- **Cost.** One pair of a 30 s filter at 48 kHz is two transforms of 2^21
  points, a few tens of milliseconds; the octave-band decay curves are
  time-domain band filters, linear in the length. Transient memory is one
  pair's transform buffers (about 32 MiB at 2^21 points), freed after each
  pair. Step 1 measures and states the cost for PERF-3's workloads.
- **Cancellation.** The function checks `cancel` between pairs and between
  transforms, so a window that closes, or a filter replaced mid-analysis,
  stops it promptly.

**Checked independently** (the
[non-negotiable](2026-11-06-edges-over-other-convolvers.md#non-negotiables)
"exact audio" applies to what the display claims, too). A test oracle sums
the pairs from the paths itself, evaluates `H(f) = Σ h[n]·e^(−jωn)` directly
in double precision at every bin of the same padded grid, forms the same
cell averages, and sums the decay energy directly. Acceptance, for short
synthetic filters, sound files and the examples' lists: each cell's
magnitude within 0.01 dB of the oracle's wherever it is within 60 dB of the
maximum (smoothing off); the group delay of a pure delay of `d` samples
equal to `d/rate` within 10^−9 s; T30 of a synthetic exponential decay of
RT60 2.0 s within 2%; the first arrival exact to the sample by the
definition above; routing sums exact.

**On the command line**, a new option, `--response`, adds a `response`
object to each configuration `--inspect --json` inspects in detail, and the
summaries to the text report. It is opt-in because plain inspection
promises no FFT work and a quick answer (`include/convolver/inspection.hpp`);
added keys keep the report at schema 1, as
[the JSON rules](../../use/command-line-checks.md) allow.

## Data flow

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

1. **Only while shown.** The window asks for the response of the playing
   filter (by `filter_identity()`, which the report already carries) only
   while the display is open and on screen, on its existing 500 ms refresh
   (`view::refresh_ms`). A plug-in whose window is never opened never
   analyses anything.
2. **A worker, not the host's thread.** The control side hands the
   `std::shared_ptr<const Configuration>` that `HostFilter::filter()`
   already shares (immutable, PLUG-39 step 4a) to one worker thread per
   plug-in library, which analyses at low priority (macOS's utility
   quality of service; Windows' below-normal priority), one filter at a
   time, newest request first. The worker sees only that pointer and a weak
   reference to the instance's result slot, as the background file check of
   #634 sees only copied paths, so an instance destroyed mid-analysis
   cancels its request and the result is dropped.
3. **The worker's lifetime follows PERF-50's reclaimer**
   (`portable/host_processor.cpp`): started on demand, returning when it has
   no work, never joined from static destruction or under Windows' loader
   lock (ROBUST-20: detached at unload on MSVC builds), so a host that
   unloads the plug-in while an analysis runs neither hangs nor crashes.
4. **Cached by identity.** The result is kept with its filter identity;
   the playing filter's and, during a comparison, the other filter's are
   kept, so switching A and B redraws at once. A new filter discards stale
   results.
5. **To the window by value.** On the Audio Unit a new custom property,
   64006 (`reset_meters_property` is 64005 in
   `plugins/au/view_properties.hpp`), returns the encoded response for the
   input given as the property's element, as the report travels by value
   today (Apple's rule for views that may run in another process). VST3's
   controller already shares the report with the processor in process
   (`PairView`); the response travels the same way. LV2 has no window and
   gets nothing new; its users have `--inspect --response`.
6. **Meanwhile** the plot shows "Analysing room.cfg…" with the filter's
   length, and the summary says the same, so a screen reader hears that it
   is working.

## The comparison

**What starts it.** When Auto-Reload loads a changed filter and the load is
accepted, the control side keeps the filter that played before as **A**
instead of letting it go. **B**, the new one, plays at once, exactly as a
reload plays today; the only visible change is the comparison bar. A load
that is refused keeps A playing, as now, and starts nothing. A filter the
user chooses (Choose File…, Recent, Try an Example), a session change, and
a host's state restore or preset that holds a different filter each end
the comparison, keeping only what they load. A restore of the filter that
already plays (PLUG-38's `keep()`, such as a host's undo of an unrelated
change) leaves the comparison as it is.

**Telling a reload from a choice.** Today Auto-Reload and Choose File… load
through the same entry point (the window's `loadFile:` on macOS, the Audio
Unit's `load_property` with a path, VST3's `Controller::load_file()`). The
request gains a flag saying it comes from Auto-Reload. The property's
encoding is private between our window and our plug-in, which always ship
together, so this is not a saved or permanent format.

**What A is.** A stays the filter last *kept* while further reloads arrive:
each reload replaces B and leaves A, so the comparison is always against
the version the user started from, until they press **Keep A** or **Keep B**
(which makes the kept one the baseline for the next reload). Both are
labelled with the file's modification time ("A as of 19:42"), since the
file name is the same.

**Where A lives.** `HostInstance` (PLUG-90), which holds each instance's
`HostFilter` in every format, gains a `HostComparison` beside it. It holds
only the filter *not* playing, as a `HostSnapshot` (the shared
configuration, or the whole list for a configuration list), with that
filter's name and the files it was read from, so Auto-Reload, the Reload
item and the heading follow whichever filter plays. It also holds which
side plays, the labels and times, the level-matching figures and the blind
round.

**How a switch works.** A switch is a load of the kept snapshot through
`HostFilter::load()`, by a new overload that takes the shared snapshot, so
the samples are never copied (the present `load()` takes a `HostState`
holding its `Configuration` by value). It is a new request kind beside
`restore`, `session` and `chosen_file` (`HostRequestKind` in
`include/convolver/host.hpp`), which reads no file, and its row in the
contract's
[scope of each change](../../develop/plugin-contract.md#scope-of-each-change)
says:

| What | A comparison switch |
| --- | --- |
| Settings and bypass | Unchanged |
| The filter already playing | Replaced (a switch is always to the other filter) |
| A filter that does not suit the host | Refused; the button is unavailable beforehand and says why |
| Files and name | The kept filter's own, so Auto-Reload watches what plays |
| Meters and fault count | Start afresh, as after every accepted load |
| Log | One line per switch ("Request 7: comparison, A plays") |

Every other rule the [contract](../../develop/plugin-contract.md) sets for a
load applies: the newest request wins, a refusal keeps what plays, the
report says what happened, and the processor's `replace()` warms the new
filter for one Latency block and crossfades over 5.33 ms (256 frames at
48 kHz). The filter that stops playing becomes the kept one. A switch takes
the preparation time (24 to 49 ms for a 30 s stereo reverb at 48 kHz; up to
about 200 ms for the largest supported filters) plus `load()`'s own checks
of the taps, then the crossfade: quick enough to press A, B, A while
listening, and nothing extra reaches the audio thread.

**From the window to the plug-in.** The window sends Switch, Keep A, Keep B,
Match levels, Blind and Reveal as one command: a second new Audio Unit
property, 64007 (set only), and a matching `Controller` call on VST3 that
the bridge passes to the processor's control side, as `load_file()` does.
The comparison's state (whether one is open, which side plays, the labels,
the offset, the blind round) travels to the window in the report
(`portable/host_report`), so every window reads it the way it reads the
status.

**What the user hears at a switch.** The new filter starts from silence
behind the crossfade, as every replacement does. A short filter (room
correction, a crossover) sounds settled within its own length, a few
hundred milliseconds at most. A long reverb's tail builds again from the
switch: for a 5 s hall, the first seconds after a switch are not yet the
whole reverb. The user guide says so and suggests switching between
phrases. Keeping the tail across a switch needs both filters running at
once and is [deferred](#deferred).

**Keep A or Keep B.** **Keep A** switches to A if B plays, then drops B;
**Keep B** drops A. Either ends the comparison and frees the other filter.
The project is marked changed whenever what plays changes (VST3's
`setDirty`; the Audio Unit's present preset, the way a chosen file marks a
GarageBand project changed), because the saved project holds what plays.

**What is saved.** Nothing new, if jrp agrees ([decision 6](#decisions-for-jrp)).
A project or preset saved during a comparison holds the filter playing at
that moment, as it would after a reload today, and the comparison itself is
not saved: reopening the project plays that filter with no comparison. The
Status line says "Comparing: A plays" or "B plays" while one is open, so a
host's own Status display and the log show it too.

**When the window closes.** The comparison carries on; hosts close plug-in
windows casually (switching tracks), and losing A silently would be worse
than keeping it. Auto-Reload stops with the window as today, so nothing new
replaces B meanwhile. Reopening shows the bar again.

**When the host's format changes.** The playing filter is rebuilt as today.
If the kept filter does not suit the new rate or channels (a single filter
made for 48 kHz after a change to 96 kHz), its button is unavailable and
says why; a configuration list is judged again for the new format, as
EDGE-1 does.

**The overlay.** During a comparison every view draws A and B together, A
dashed and B solid, both labelled. **Frequency** adds the difference B − A
in a strip of its own under the plot, ±6 dB unless the difference needs
more (**Show difference**, on by default);
**Impulse** and **Decay** overlay both; **Routing** marks the cells whose
file, gain or delay changed. The summary becomes a comparison: "B vs A:
+1.8 dB at 63 Hz, within ±0.3 dB above 200 Hz; first arrival 0.21 ms later;
T30 at 1 kHz 1.92 s → 2.05 s."

## Level matching

**Measure.** jrp chose K-weighted loudness of pink noise for
[EDGE-14](2026-11-06-edges-over-other-convolvers.md#automatic-gain)
(7 November 2026), which unlike energy is the same at every rate. Proposed
here for more than one channel: uncorrelated pink noise on every input, the
K-weighted power summed over all outputs with equal weight (BS.1770 itself
weights surround channels by 1.41, but Convolver does not know which outputs
are surrounds), computed from the magnitude response between 20 Hz and
20 kHz. One function serves both items, so EDGE-14's Match loudness checkbox
can follow with no second measure.

**What it does.** With **Match levels** ticked, B plays at A's loudness:
B's gain is offset by `(L_A + g_A) − (L_B + g_B)` dB, where `L` is each
filter's loudness and `g` the gain its Gain mode plays (in Manual mode both
are the Gain setting, which cancels). A plays at its own level, so the level
the user was listening to stays put. The offset shows in the bar ("B −2.3
dB to match A"). It matches the filtered signal; with Mix below 100% the
dry share is the same for both, so the outputs differ by less than the
offset, and the bar's tooltip says so.

**Where it is applied.** A fixed gain per filter, carried in its
`HostPlayback` beside the Gain-mode figures (`FilterGains`). This changes
two things in the processor: in Manual mode, today's default, the gain is
the Gain setting alone and a replacement adopts it unchanged, so the gain
target gains the per-filter offset in every mode, and a replacement starts
the new filter at its own target in Manual mode too, as it already does
for Estimated and Clip-safe. During a switch each filter plays at its own
figure, so the existing crossfade covers the level change. Unticking
**Match levels**, or **Keep B**, returns B to its own level over the usual
1.33 ms gain ramp through `update_gains()`'s path, which neither allocates
nor blocks. While no offset is set the gain is multiplied by exactly 1, so
the output is bit-identical to today's, which the oracle tests and a render
comparison check.

**When it is computed.** Before B plays, so B is never heard unmatched: a
reload during a comparison with **Match levels** ticked computes B's
loudness (and A's, the first time) on the thread that prepares B, from one
transform per pair, about the cost of preparing it. With **Match levels**
unticked, and for every load outside a comparison, loads are unchanged and
stay within the load-timing limits; step 5 measures the matched reload and
states its cost.

## Blind mode

**Blind** relabels the two filters **1** and **2** in a random order chosen
when it is ticked, hides the file names, times and every difference that
would tell them apart in the window (the heading reads "Blind comparison",
the facts and the summary show only what the two share), forces **Match
levels** on (an unmatched level is the easiest tell) and offers **Reveal**,
which unticks it and shows which was which. The Status line says "Blind
comparison: 1 plays". A new reload while blind starts a new round with a
new order. The display can show both curves as 1 and 2 or be hidden for
the round (**Hide display**, ticked by default), since the curves
themselves may give the answer away.

It is a listening aid, not a guarantee against someone determined to find
out: the log keeps recording the truth for diagnostics, and a host may show
facts it learns, such as a changed tail length.

## Accessibility

jrp chose native windows partly for accessibility
([decisions](../decisions.md#direction)); a drawn plot is the one part of
the window that native controls do not make accessible by themselves, so
the design adds what they would.

- **Every view has a written summary**, from `response_summaries()` so both
  windows and the command line say the same, in a selectable text field
  under the plot. The plot's accessible name is its view and pair
  ("Frequency response, In 1 to Out 1 and Out 2") and its description is
  the summary.
- **A keyboard cursor.** The plot takes focus (it is in the Tab order);
  Left and Right move a cursor by one grid step (Shift for ten), Up and
  Down choose the curve, Home and End go to the ends. The cursor line under
  the plot ("1.00 kHz, Out 1 −0.4 dB") is announced as it changes (an
  accessibility notification on macOS; a UI Automation live region on
  Windows).
- **macOS Audio Graphs.** The plot gives VoiceOver an
  `AXChartDescriptor` (macOS 12 and later; Convolver needs 15), so a
  VoiceOver user can hear each curve as a rising and falling tone and step
  through its values with VoiceOver's own chart commands.
- **Windows.** UI Automation has no chart pattern, so the plot is a
  focusable custom control whose name and value are the summary and the
  cursor line; Narrator and NVDA read both.
- **Routing is a table**, not a drawing (`NSTableView`; a report-style list
  view on Windows), so it is read cell by cell with headers.
- **Copy Data** copies the shown curves as tab-separated values with their
  units, for a spreadsheet or another tool, and for anyone who prefers
  numbers.
- **Not colour alone; no motion.** Line style and end labels tell curves
  apart; the plot follows the system's appearance and increased contrast;
  nothing animates.
- **The comparison bar** is native controls: A and B are a radio pair
  whose selected one is the one playing, announced as it changes.

Each step's host check includes VoiceOver (macOS) or Narrator (Windows),
and the tests check the accessible names and the summary text.

## Memory and the saved-state limit

| What | When | Memory |
| --- | --- | --- |
| The response of one filter | While the display is shown | About 30 KiB a pair; about 2 MiB for an 8 × 8 matrix |
| The analysis's buffers | While the worker runs | One pair's transforms: about 32 MiB for a 30 s filter at 48 kHz, freed after each pair |
| The kept filter (A or B) | During a comparison | Its samples as 32-bit floats, shared, never copied: 22 MiB for a 30 s true-stereo filter at 48 kHz; up to about 63 MiB for the Reservoir example's whole list |
| A switch | For the switch | What any replacement uses today: a 30 s true-stereo filter took 76 MiB playing and 165 MiB while being replaced ([measurements](../../develop/fft-measurements.md#supported-workloads)) |

Only one filter is prepared at a time, so the processor's memory is
unchanged; the comparison adds the kept filter's samples and nothing else.
With the recommended answer to [decision 6](#decisions-for-jrp) the saved
state holds one filter, as now, and the 64 MiB limit is untouched.

## Phased delivery

Each step is one pull request with its own TODO line, fragment and
independent review, and passes the
[non-negotiables](2026-11-06-edges-over-other-convolvers.md#non-negotiables).

| Step | Item | What | Audio path | Effort | Verified by |
| --- | --- | --- | --- | --- | --- |
| 1 | EDGE-2 | `convolver_analysis`: the double-precision transform, `analyse_response()`, `response_summaries()`; `--inspect --response`; the shared plot geometry in `view::` | None | M | The direct-DFT oracle ([computing the analysis](#computing-the-analysis)); `native.window_model` for geometry; cost stated for PERF-3's workloads |
| 2 | EDGE-2 | The macOS display: disclosure, five views, input picker, cursor, Audio Graph, Copy Data, the analysis worker, Audio Unit property 64006 | None | M | `vst3.editor` and `au.editor` (view present, names, summary equals the shared text, request cancelled on close); `vst3.unload` and the lifecycle tests with an analysis running; Light and Dark screenshots; jrp's REAPER and GarageBand check with VoiceOver |
| 3 | EDGE-2 | The Windows display, from the same model | None | M | The Windows editor tests (names, summary); `vst3.unload` on Windows; a tester's Narrator or NVDA check |
| 4 | EDGE-4 | The comparison: the reload flag, `HostComparison`, the switch overload and request kind with its contract row, property 64007 and the VST3 call, Keep A and Keep B, overlay and difference, Status and log lines | None: a switch is an ordinary replacement | M | `native.journeys` (keep, switch, refusal, ending on a chosen file and on a different restore, surviving a same-filter restore, format change), a render test of a switch (crossfade, no gap), `native.window_model` for the bar |
| 5 | EDGE-4 | Level matching (the per-filter gain) and blind mode | A fixed gain per filter, bit-identical while unused | S–M | Oracle tests with the worst error reported; loudness matched within 0.1 dB; the matched reload's cost; blind mode hides names in window and Status (tests on the report text) |

Steps 1 to 3 need no saved-state, parameter or `.cfg` change. Step 4 needs
jrp's answers to decisions 5 to 8 below; step 5 to 9 and 10. EDGE-14's
checkbox can then reuse step 5's loudness, and the user guide's
[window page](../../use/plugin-window.md) gains a section per step.

Step 2 waits for #633, #634 and #637, which change the same window files,
and step 4 builds on #634's background file check.

## Deferred

Each is a later item, taken up when someone asks or a measurement shows
the need:

- **Instant switching**: keeping both filters prepared, so a switch takes
  only the crossfade. Costs a second prepared filter (76 MiB for a 30 s
  true-stereo filter). Worth it only if the preparation delay proves
  noticeable.
- **Switching that keeps the tail**: running both filters all the time, so
  B's reverb is already built when it is chosen. Twice the processor time
  during a comparison.
- **Hearing the difference**: playing B − A. Needs both running, as above.
- **ABX with a score**, and saving blind results.
- **An A/B host parameter**, so a control surface or automation can switch.
  A parameter is a permanent identity in every format, so jrp's decision.
- **Comparing any two files**, not only a reload's before and after (a
  **Compare With…** item). The comparison's design allows it; the entry
  point is the question.
- **Saving the comparison** in the project. A state-format change, and both
  filters would share the 64 MiB limit.
- **LV2 and the Linux VST3 plug-in**: neither has a window (the Linux
  window, VST3-13, is not built), so no display or comparison there;
  `--inspect --response` serves their users.
- **The installed library API** for `analyse_response()`, after API-1.
- **Unwrapped phase**, a waterfall or spectrogram, and per-band decay
  reshaping (EDGE-7, deferred by jrp's review).

## Risks

| Risk | Effect | Mitigation |
| --- | --- | --- |
| The analysis competes with audio on a small machine | Dropouts while a window is open | Low-priority worker, one filter at a time, only while the display is shown; step 1 measures the cost and step 2's host check watches the meters during an analysis |
| A plug-in is unloaded while an analysis runs | A hang or crash at unload, as PERF-50's reclaimer once risked | The reclaimer's pattern (on demand, idle exit, no join at unload); weak references to instances; `vst3.unload` and the lifecycle tests with an analysis running |
| A switch's tail rebuild is mistaken for a fault | Users think B is drier | The guide and the bar's tooltip say so; deferred tail-keeping switch |
| Preparation delay on large filters | A switch of a 10 s 7.1 filter at 96 kHz waits 75 to 133 ms | Acceptable for A/B; instant switching is deferred and measured first |
| Each switch is an accepted load | The Output peaks and fault count start afresh, and the log gains a line per switch | Stated in the contract row and the guide; peaks then describe the filter now playing, which is what a comparison wants |
| Noisy measured IRs give wrong decay times | A misleading reverberation time | Lundeby's truncation; T20 or "not measurable" when the range is short; tested on noisy synthetic decays |
| A drawn plot misses screen readers | The feature excludes blind users | Summaries, cursor, Audio Graphs, Copy Data, Routing as a table; screen-reader checks each step |
| The window grows by about 280 points | Taller than a laptop screen with Technical details open | The disclosure closes it; #633's scrolling Technical details |
| Blind mode leaks | A determined user can find out | Stated as a listening aid; the window and Status hide it, the log does not |
| A project marked changed by each switch | Hosts prompt to save after listening | The saved project does change; GarageBand's present-preset route is already proven for chosen files |
| Overlap with open window pull requests | Conflicts in `diagnostic_view.mm`, `editor_win.cpp`, `window_model` | Step 2 starts after #633, #634 and #637 merge |

## Decisions for jrp

1. **Order.** Your review puts EDGE-2 and then EDGE-4 first among the
   edges, ahead of EDGE-13, EDGE-12 and EDGE-9 in the
   [ranked list](2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build).
   Record that order? Recommended: yes, as a decision in step 1's fragment.
2. **EDGE-2's acceptance.** TODO says `--inspect --json` "and the library"
   report "each path's" response. Recommended new wording: "**Done when**
   `--inspect --response` reports each input-to-output pair's magnitude,
   phase, group delay, decay and decay times, checked against a direct
   double-precision computation, and the macOS and Windows windows show
   them; the installed library offers them after API-1, on request." Pairs
   rather than paths, because a pair is what is heard.
3. **Layout.** A disclosure under Choose Filter in the single 560-point
   column, open by default (recommended), or a wider two-column window
   with the display beside the controls?
4. **The first macOS step's views.** All five (recommended: the analysis is
   shared, and Routing needs no DSP), or Frequency, Impulse and Routing
   first?
5. **Starting a comparison.** Automatically on every accepted Auto-Reload,
   with B playing as today (recommended), or only after a menu item such as
   **Keep Previous for Comparison** is ticked?
6. **Saving.** The project saves whichever filter plays and the comparison
   is not saved (recommended, no state change), or a new state version
   that saves both within the 64 MiB limit?
7. **Baseline.** A stays the last kept filter across further reloads
   (recommended), or A is always the version just before the newest?
8. **Closing the window.** The comparison carries on until Keep, a chosen
   file or a restore of a different filter (recommended), or closing the
   window ends it, keeping what plays?
9. **Level matching.** Off by default (recommended, as for EDGE-14), with
   the multichannel measure proposed above (uncorrelated inputs, outputs
   summed in power with equal weight), B moved to A's level, and **Keep B**
   returning B to its own level?
10. **Blind mode.** Hides names in the window and Status but not the log,
    forces level matching, hides the display by default during a round?
11. **What the display includes.** The `.cfg`'s route gains and delays, but
    not the Gain, Gain mode or Mix settings (recommended: it shows the
    filter as designed)?
