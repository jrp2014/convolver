<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4

## Decisions: Direction

- **12 December 2026.** jrp approved the direction of the design for
  filter banks, an Outputs panel, the filter display and a processing-time
  line, in that order (his study of BruteFIR's users ranks them so), with
  the visual design for all four developed together, as one set of
  mock-ups of the whole window, before the window work starts. The
  mock-up's visual language (native typography and colours, consistent
  spacing, tabular numbers, restrained plots, plain explanations, no
  gratuitous graphics or animation, equal care for Light and Dark mode)
  applies throughout Convolver's window, the existing controls included:
  "professional looking and functional", not "cyberpunk candy for kids".
  He named the four things he is least willing to compromise:
  reproducible project recall, deterministic switching, attenuation-only
  level matching, and keeping the crossover and Clip-safe guarantees. See
  [the plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions).
- **12 December 2026.** EDGE-2 is done when `--inspect --response` reports
  each input-to-output pair's impulse response, magnitude, phase, group
  delay, decay, decay times and routing, with text and JSON output checked
  against independent double-precision calculations; the macOS and Windows
  plug-in windows present the same information graphically and
  accessibly, including comparisons between filters; individual
  contributing paths remain identifiable where the source information is
  available. The installed library API is considered separately after
  API-1, and plain `--inspect` stays fast. See
  [computing the analysis](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#computing-the-analysis).
- **12 December 2026.** jrp, reviewing the whole-window mock-ups: "The
  window should help someone make a listening decision. The measurements
  support that decision." Every interpretation in the window distinguishes
  what Convolver measured, what it might mean audibly and what the
  listener can try next, and claims nothing a filter alone cannot show
  (a 63 Hz cut does not establish a room resonance or a successful
  correction without a room measurement). The suggested next step is a
  neutral question ("Which correction do you prefer?") with one prominent
  action, not a button repeated beside each finding. Hear Without
  Correction is offered only when a slot is marked as an uncorrected
  reference that keeps the crossover, never as Bypass. The plot keeps its
  annotations and gains a precision cursor on demand, with keyboard and
  screen-reader access; speakers show "Peak so far: 4 dB below clipping"
  and a visible indication of current activity; a reverb's plain
  interpretation is backed by its individual decay times in an optional
  Details disclosure and in Copy Data. The column layout must work in 720
  points of available height with the essential controls and any failure
  message immediately accessible. See
  [the window](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#the-window).
- **13 December 2026.** jrp adopted Option E for the plug-in window: one
  window that gains detail as it grows, with the listening decision always
  at its centre. The smallest size is the complete everyday window, the
  selected speaker's strip included (560 × 600 points in the mock-ups, a
  target that step 0 confirms or changes with native controls); 760 × 640 adds a larger plot and
  precision controls and keeps the strip, since widening a window should
  never cost the user a capability; 960 × 680 replaces the strip with the
  full speaker table. The selected speaker, comparison pair, view and
  cursor survive resizing, and everything stays reachable at the smallest
  size through disclosures. Choosing a comparison partner never switches
  playback: it selects a candidate and shows its warnings, and pressing
  its button plays it. Findings follow the selected speaker, and
  bank-wide findings say so. Problems appear as exceptions instead of a
  permanent checklist. The plot shows the effective response by default
  (speaker settings and level matching included), with Filter only for
  the design alone, and the cursor, findings and copied data follow the
  mode. The uncorrected reference slot replaces a Hear Without Correction
  button. Native sizing, accessibility and Dark mode are to be checked
  before the window design is signed off. See
  [the window](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#the-window).
- **13 December 2026.** A single filter stays simple: slot letters "are
  fine if there are several filters to test, but confusing otherwise"
  (jrp). With one filter the window shows no slot letters, comparison
  controls or bank wording, and Before and Now carry no letters; Choose
  Filter's menu adds only Compare With Another Filter…, and letters appear
  once a second filter is added, with a line saying what they are. See
  [what a bank is](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#what-a-bank-is).
- **13 December 2026.** jrp's corrections after reviewing Option E. Clip-safe
  guarantees that full-scale input cannot make the filtered signal exceed
  full scale at any output, trims included, at every sample: each
  output's factors (gain, matching, Mix, level, trim, polarity, mute,
  solo) ramp as one linear product, since separate trim and gain ramps
  overshoot (+1.02 dB halfway for a +6 dB trim), and a numerical test
  checks the transition. Clip-safe never scales the dry signal; a positive
  trim's effect on the dry share is included in the peak bound and raises
  a warning. The plot's effective response includes the gain each slot
  plays at, with Mix explained in its caption. Clipping warnings come from
  the effective peak bound, not from a boost's size; a large bass boost is
  a separate advisory. The playing slot always stays in the comparison.
  The panel is called Speakers, or Outputs where the filter names no
  speakers. A filter's purpose is never inferred from its length. See
  [the outputs panel](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#the-outputs-panel).

## Decisions: Plug-in behaviour

- **12 December 2026.** Filter banks: eight slots, A to H, with names the
  user can edit, each holding a filter, `.cfg` or configuration list
  (lists keep choosing by the host's format); a slot keeps its letter when
  another is removed; a single filter stays as simple as today, and a bank
  of two gets one-click comparison. Host switching (automation, VST3
  program changes, the LV2 port) is offered only for a bank whose every
  slot, with its gain and matching figures, is prepared inside the load;
  whether a bank qualifies follows from its sizes alone, never from
  machine load, with 256 MiB as the first memory target, to be fixed by
  measurement. A host switch is never late: a selection that cannot be
  honoured leaves the accepted filter playing, explains why and recalls
  correctly. Larger banks switch from the window, which says each switch
  prepares the filter first. "Repeatable rendering is fundamental." See
  [switching](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#switching).
- **12 December 2026.** After an accepted Auto-Reload the version before
  is kept automatically: "Before (19:42)" and "Now (19:47)", with Keep
  Before and Keep Now (on 13 December jrp dropped the slot letters, which
  confuse a user with one filter). Later revisions replace Now until the user starts
  comparing; then Auto-Reload pauses. Keeping never writes the source file
  or makes it reload at once; closing the window keeps the comparison. A
  project saved during a comparison holds whichever version is selected:
  a project reopens sounding exactly as it did when saved. See
  [Auto-Reload keeps the version before](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#auto-reload-keeps-the-version-before).
- **12 December 2026.** Level matching uses EDGE-14's K-weighted pink-noise
  measure (uncorrelated inputs, outputs weighted equally), is off by
  default, and turns the compared filters down to the quietest one's
  effective level, never up; the adjustment is shown, Clip-safe stays
  safe, silent filters are left out, and it is stated to apply to the
  filtered signal. Blind comparison randomises labels, hides what would
  tell the filters apart (the display by default), keeps the log, offers
  level matching (declinable) when it starts, has an obvious Reveal and
  restores the previous settings when it ends; ABX is deferred. See
  [level matching and blind mode](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#level-matching-and-blind-mode).
- **12 December 2026.** The Outputs panel is per instance and acts after
  the filter, Mix and Bypass, with alignment staying on during Bypass and
  saying so: Trim −24 to +12 dB in 0.1 dB steps; Delay 0 to 50 ms in whole
  samples, entered in ms or samples with single-sample steps; Polarity
  Normal or Inverted; Mute saved, Solo a temporary audition, Mute taking
  precedence over Solo, with Clear Solo, Reset Peaks and Reset Alignment.
  Settings made for one speaker layout are never applied to another;
  theoretical peaks and Clip-safe include the trim; the table stays
  compact. Host automation of these settings is deferred. See
  [the outputs panel](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#the-outputs-panel).
- **12 December 2026.** The filter display follows the mock-up: all five
  views, the overlay, difference, summary, cursor, smoothing and Copy Data;
  it says what it leaves out (on 13 December jrp made the default the
  effective response, with speaker settings and level matching, and the
  designed response the Filter only option). The user's display preferences are remembered; refusal
  messages stay immediately beneath Choose Filter; the display opens by
  default only where the host and the screen's height allow. The load
  figures under Technical details are called "Processing time" and are
  figures only (callback budget, average, maximum, overruns), with no
  gauge or coloured indicator. See
  [the filter display](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#the-filter-display).

## Decisions: Identities and file formats

- **12 December 2026.** Filter banks and the output settings share one new
  saved-state version, CNVS 7, written only when either is used, so
  instances that use neither keep writing an earlier version (made precise
  on 13 December: written whenever any bank or output information remains,
  such as a single slot C after A and B are removed). Every slot is
  saved whole within the 64 MiB limit for the whole state, which is checked
  before any change is accepted; the comparison itself is not saved. The
  host controls are named "Filter Slot" (parameter, default A), "Filter
  Bank" (VST3 program list, replacing VST3-2's program list over a
  configuration list's entries) and `filter_slot` (LV2 port), with eight
  stable values. The plan reserves VST3 and Audio Unit parameter ID 1005,
  VST3 program list ID 1 and the LV2 port after `overs`, for the
  registry when host switching is built. See
  [which slot plays](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#which-slot-plays-one-record).
