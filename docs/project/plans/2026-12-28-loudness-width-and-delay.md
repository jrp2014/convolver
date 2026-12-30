<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Match loudness, Width and Report filter delay: design

For whoever builds the three settings (TODO EDGE-14, EDGE-26 and EDGE-13)
or reviews them. They are designed as one set, so that saved projects and the
formats' parameters change once. jrp's decisions are in the
[decisions log](../decisions.md#configuration-and-sound).

**In short:**

- **Match loudness** plays a reverb file as loud as the sound going in, so
  that stepping through reverbs compares their sound and not their level.
- **Width** narrows or widens the filtered sound of a stereo filter. The dry
  sound is untouched.
- **Report filter delay** adds a linear-phase filter's own delay to the
  latency the host compensates.
- **All three are off by default.** With them off the output is the same, bit
  for bit, and a project is saved in the same bytes as before.

Contents: [as one set](#as-one-set) · [Match loudness](#match-loudness) ·
[Width](#width) · [Report filter delay](#report-filter-delay) ·
[saving](#saving) · [every place it reaches](#every-place-it-reaches) ·
[tests](#tests) · [steps](#steps) · [measurements](#measurements)

## As one set

| | Match loudness | Width | Report filter delay |
| --- | --- | --- | --- |
| Range and default | Off or on; off | 0 to 200%; 100% | Off or on; off |
| Automation | No, as Gain mode | Yes, as Mix | No, as Latency |
| VST3 and Audio Unit parameter | 1006 | 1007 | 1008 |
| LV2 port, on every layout | `match_loudness` | `width` | `report_filter_delay` |
| Place in the window | The new Show entry, **Reverb** | **Reverb** | Beside the Latency row |
| On Linux, which has no Show entries | Beside Gain mode | A row under Mix | Beside the Latency menu |

Parameter 1005 and the LV2 port `filter_slot` are kept for choosing among
filters (EDGE-4). The three LV2 ports come after it, so that work ships first
or in the same release, with one minor LV2 version step for both.

EDGE-6 (pre-delay, start, length and fades of a reverb) joins **Reverb** later,
under Width, with a state version of its own.

The command-line tools and `convolver-stream` do not gain these settings.

## Match loudness

**What it does.** When a filter is accepted, Convolver works out how much
louder or quieter than the input it plays pink noise, K-weighted from 20 Hz to
20 kHz (`pink_level_db()`, which **Match levels** uses). While the setting is
on, that much is taken off in Manual mode, or added, up to 24 dB. The gain that
plays is Gain plus this figure. It is one fixed gain for each filter, the same
at every sample rate, and never follows the music.

**Which filters.** Sound files used directly: on each channel, or as true
stereo. A `.cfg` plays as it was designed. The saved filter does not say which
it came from, so the rule is its shape: paths at unity, without delays, routed
as Convolver routes a sound file. A `.cfg` that does no more than its sound
file does alone is therefore matched too.

**Which Gain modes.** Manual only. Auto and Clip-safe play their own figures
as before, and the window says that Match loudness waits for Manual.

**In the window.**

- **Ticking it** sets Gain mode to Manual and Gain to 0 dB, so the filter plays
  as loud as the input. The note under Gain says what they were.
- **Unticking it** keeps the level that plays, by moving the match into Gain.
- **A filter it does not match** keeps its Gain and Gain mode at both, so that
  a crossover that Auto turned down does not play louder.
- **Choosing Manual while it is on** takes over the level that plays, less the
  match.
- The rule for a file far too loud for the defaults (PLUG-119), which turns
  Gain mode to Auto, does not apply to a file that is matched.

The host's own control only turns the setting on and off.

It is a tick box and not a fourth Gain mode, because VST3 hosts store a list
parameter as a fraction of its length: a fourth entry would turn a stored
Clip-safe into another mode.

## Width

**What it does.** After Gain and before Mix, the two outputs' middle
M = (L + R) / 2 and side S = (L − R) / 2 are weighted:

| Width | Middle | Side |
| --- | --- | --- |
| 0% | 1 | 0: both outputs play the same |
| 50% | 1 | 0.5 |
| 100% | 1 | 1: not calculated, so bit for bit as before |
| 150% | 0.67 | 1 |
| 200% | 0.5, 6 dB down | 1 |

Neither weight is above 1, and each output's two weights add up to at most 1,
so the largest peak never rises and Clip-safe still holds. A change
ramps over 1.33 ms, as Gain and Mix do.

**Which filters.** Filters that play two inputs to two outputs and have a dry
signal ([bypass](../../develop/plugin-contract.md#bypass)). For any other filter, and while **Never play
unfiltered sound** is on, it stays at 100% and the slider is grey with the
reason beside it: narrowing would mix one speaker's sound into another's.

When two filters are compared, both play at the same Width. Match levels and
Match loudness go by the level at 100%.

## Report filter delay

**What it does.** The host is told the Latency plus the filter's own delay, and
the dry sound (Mix and bypass) is delayed by as much, so a linear-phase
correction lines up with the project's other tracks.

**Which filters.** Every path must mirror about its centre, with every centre,
its `.cfg` input and output delays included, at the same time. The part that
does not mirror must be at least 40 dB below the filter in energy. A centre
between two samples is rounded down. The delay may be up to 2 seconds. Delays
set in Speakers do not count. For any other filter nothing is added, and the
window, Status and the log say why; Details gives the time of the loudest
sample, for those who want to set a delay by hand.

**When it changes.** Latency cannot change while a processor plays. Turning the
setting on or off, or loading a filter with another delay while it is on, builds
a new processor, with a gap, as a new Latency does. A filter with the same
delay crossfades as before.

**Several filters held.** The delay is reported when all of them have one and
the same once Match timing has lined them up, because the host switches among
them without asking for a new latency.

**Playing live.** The guide advises leaving it off, as hosts delay everything
else to match.

## Saving

- **VST3** writes state version 8 when one of the three is not at its default,
  and the version and bytes it wrote before otherwise. Version 8 is version 7
  with three more words after the settings
  ([host state](../../develop/plugin-state-format.md#host-state)).
- **The Audio Unit and LV2** save them as their own parameters and ports.
- **State with settings but without these** sets them to their defaults. A
  preset that holds only a filter leaves them alone.
- **Convolver 1.6 and earlier** refuse a version 8 VST3 state as newer. The
  Audio Unit and LV2 of those ignore the new settings, so a matched reverb plays
  there at its full level. The release notes say both.

## Every place it reaches

| Place | What changes |
| --- | --- |
| Hosts' own controls and automation | The three parameters or ports, in each format |
| The gain shown and logged | Total gain, with the match named beside it |
| Gain reduction reported to PreSonus hosts, the predicted peak | Total gain |
| Status and the log | The settings line names each that is not at its default; the delay line says why none is reported |
| Copy Diagnostics | The three settings, the match in dB, the delay or why there is none |
| Comparing two filters | Each filter is matched on its own; one Width; the delay rule above |
| Keeping a filter at the level it was compared at | Gain is worked out less the match |
| Projects, presets, host undo | [Saving](#saving) |
| The window | **Reverb**, the Latency row, the notes under Gain |
| Guides | Settings, the window, the A to Z, crossovers and bypass, the plug-in contract |

## Tests

- **At the defaults** the output is bit-identical to a processor built without
  the settings, for every host layout and block size already tested, and the
  state's bytes are those of the version before.
- **Match loudness:** the measured K-weighted level of the output for pink
  noise equals the input's within 0.1 dB, for mono, stereo and true-stereo
  files at 44.1, 48 and 96 kHz; a `.cfg` with a gain, a delay or another
  routing is untouched.
- **Width** against a direct calculation in double precision at 0, 50, 100, 150
  and 200%, with the worst error reported; ramps without a step; no effect on
  other layouts, on the dry sound or on a crossover.
- **Report filter delay:** the delay found equals the constructed one for odd
  and even linear-phase filters, 16-bit and 24-bit files and `.cfg` delays;
  minimum-phase and mixed-delay filters report none; the dry sound cancels
  against the filtered sound of a pure delay.
- **State:** round trips, each refused value, the bytes of version 8, and older
  versions read as defaults.
- **Each format:** the parameters or ports in its harness, old projects, and
  automation of Width.

## Steps

1. The shared code: the figures, `HostProcessor`, state version 8, the log and
   the report, with tests.
2. The parameters and ports in VST3, the Audio Unit and LV2, with the identities
   list and the guides.
3. The window on macOS, Windows and Linux, on the same branch as the rest, which
   waits for the release of the first weekend of January 2027.
4. Host checks: long delays in REAPER and Ardour.

**Long delays, 28 December 2026.** A linear-phase filter with a delay of one
second, at 48 kHz on Linux, each host at Latency 1024 or 256:

- **Ardour 9.11** compensated all of it in the VST3 and LV2 plug-ins, in a
  reopened session's export too: worst error 4.7e-8. It is now a case of the
  [Ardour test](../../develop/plugin-testing.md#ardour-headless).
- **REAPER 7.86** followed the box while its audio ran: it showed 256, 48,256,
  256 and 48,256 frames as the box went on, off and on. Rendered with an
  untreated track beside it, the filter's middle was in time with that track,
  within the 24-bit file's rounding (1.8e-7); with the box off it was one second
  late.

## Measurements

28 December 2026, with 20 synthetic reverbs of 0.4 to 12 s, bright and dark,
with and without a direct sound, each at full scale:

- **Played as they are** they are 3.7 to 34.0 dB louder than the input.
- **In Auto (Estimated)** they are 4.0 to 9.4 dB quieter than the input, 5.5 dB
  apart. Matched, all play as loud as the input.
- **Width**, with one sound in both inputs: about 3 dB quieter at 0% and about
  2 dB quieter at 200%.
- **Linear phase:** constructed filters pass the −40 dB rule by 3 dB or more,
  also after 16-bit rounding with dither; minimum-phase ones miss it by more
  than 20 dB.
