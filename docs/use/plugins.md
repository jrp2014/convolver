<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# How the plug-ins behave

[Using Convolver](README.md)

For anyone using Convolver in a plug-in host who needs to know exactly what
it does. This page covers the formats, channels and audio, and projects
saved by earlier versions; each other topic has its own page, listed below.
Installing is in [install](install.md); making presets is in
[plug-in presets](presets.md).

**In short:**

- Convolver comes as a VST® 3 plug-in (Windows, macOS, Linux), an Audio Unit
  (macOS) and an LV2 plug-in (Linux). They behave the same way; the table
  below lists the differences.
- VST3 and the Audio Unit take 1 to 16 channels on each side. The counts
  may differ, for example 2 in and 6 out for a crossover. LV2 has fixed layouts.
- You choose the filter file itself (an IR file, a `.cfg` or a
  configuration list) with **Choose Filter** in Convolver's window (the Audio
  Unit and the VST3 plug-in), which also opens a
  Convolver `.vstpreset`, or with the host's file chooser
  (LV2, in hosts that show it); a preset from the host's preset menu is
  the other way ([loading a filter](plugin-filters.md#loading-a-filter)). The host saves
  the filter inside your project. A read-only Status
  parameter says what is playing, and the
  [Convolver log](plugin-status.md#the-convolver-log) says why a filter failed.
  The Audio Unit and the VST3 plug-in on macOS and Windows also have a
  [window](plugin-window.md) that shows the status, why it is silent and
  what to change, the filter and settings, what plays in plain words, with
  Copy Diagnostics and Show Log in Finder (in Explorer on Windows). The VST3 plug-in on Linux has a
  [smaller window](plugin-window.md#on-linux), with the filter, any
  problem and the settings; the LV2 plug-in has no window.
- Convolver adds no processing delay by default: the filtered sound comes
  out as the filter shapes it, with no wait for blocks of audio. (A filter
  can still delay the sound itself, with a delay in its impulse response or
  the phase delay of its filtering.) Every format has [settings](plugin-settings.md#settings) for
  the gain, the wet/dry mix and the latency.
- A filter that does not fit the host's sample rate or channel counts never
  plays unfiltered audio in its place. A file chosen in the window while a
  working filter plays is refused, and the working filter plays on. Any
  other filter that does not fit, such as a project opened at another
  rate, is kept and plays silence, even bypassed and at any Mix, until the
  host's settings suit it
  ([when a filter does not fit](plugin-filters.md#when-a-filter-does-not-fit)).

## Pages about the plug-ins

| Page | What it covers |
| --- | --- |
| [Loading a filter](plugin-filters.md) | What each way of loading reads, configuration lists, what plays when a filter does not fit, and replacing a filter during playback |
| [Compare filters by ear](compare-two-filters.md) | Choose a pair, match levels, listen blind or switch with the host's Filter Slot control |
| [Settings, latency and bypass](plugin-settings.md) | Gain modes, loudness, width, wet/dry mix, delay compensation, the tail and bypass |
| [Status and the Convolver log](plugin-status.md) | What each Status means, what the log records and where to find it |
| [Convolver's window](plugin-window.md) | Each part of the window of the Audio Unit and of the VST3 plug-in on macOS and Windows, and the smaller VST3 window on Linux |
| [Notes for particular hosts](plugin-hosts.md) | Host controls, channels and workarounds, with [tested versions](../project/host-compatibility.md) |
| [The LV2 plug-in](plugin-lv2.md) | Its channel layouts, ports and Filter parameter |

Contents: [formats](#formats) · [channels](#channels) · [audio](#audio) ·
[projects from earlier versions](#projects-from-earlier-versions) ·
[identities](#identities)

## Formats

| | VST3 | Audio Unit (AU) | LV2 |
| --- | --- | --- | --- |
| Systems | Windows, macOS, Linux | macOS | Linux |
| How to get it | Package, or build | Package (macOS), or build | Package (Linux), or build |
| Channel counts | Any pairing of 1 to 16 in and out | Any pairing of 1 to 16 in and out | [Fixed layouts](plugin-lv2.md#lv2-channel-layouts) |
| Preset file | `.vstpreset` | `.aupreset` | A `NAME.preset.lv2` folder |
| Libraries it needs on macOS | None beyond macOS: Accelerate for the FFT, AudioToolbox to read the files chosen in its window | None beyond macOS: Accelerate for the FFT, AudioToolbox to read the files chosen in its window | Not on macOS |
| Choose a `.cfg` or IR file directly | [Yes](plugin-window.md), in its window (on Linux it needs [Qt 6 or GTK 4](plugin-window.md#on-linux)) | [Yes](plugin-window.md), in its window | [Yes](plugin-lv2.md#lv2-filter-files) |
| Where a failure is explained | The Status parameter and the [Convolver log](plugin-status.md#the-convolver-log) | The Status parameter and the [Convolver log](plugin-status.md#the-convolver-log), also in the macOS system log | The `status` output and the host's log |
| Tail reported to the host | Yes | Yes, in seconds | No |
| [Settings](plugin-settings.md#settings): gain, gain mode, mix, latency | Yes | Yes | Yes, as control ports ([LV2 ports](plugin-lv2.md#lv2-ports)) |
| Licence ([why](install.md#licences)) | GPL-3.0-or-later; GPL-2.0-or-later on macOS | GPL-3.0-or-later | GPL-3.0-or-later |

## Channels

VST3 and the Audio Unit have one input bus and one output bus, each with
1 to 16 channels. LV2 has [fixed layouts](plugin-lv2.md#lv2-channel-layouts)
up to 16 in and 16 out. For wider filters use the [command-line tool](command-line.md).

For 7.1.4 or 9.1.6, check that the host gives the plug-in all 12 or 16
outputs on one bus. Route the filter in the host's channel order. Convolver
does not move a channel to match a speaker name. Check each output at low
level before playing the mix.

**More inputs than the filter needs.** A filter plays on its own number of
outputs, exactly, and on at least its number of inputs: it reads the first
ones and ignores the rest, whether it comes from a preset, a saved project
or a file chosen in the window. Some hosts give a plug-in as many inputs as
outputs: REAPER gives the VST3 plug-in six inputs on a six-channel track, so a
2→6 crossover reads inputs 1 and 2 and ignores 3 to 6. Status then ends with
"plug-in inputs 3-6 ignored.", and the [Convolver log](plugin-status.md#the-convolver-log)
and the window's Host channels line say the same (`6 in → 6 out (inputs 3–6
ignored)`). Make sure the source plays on
the inputs the filter reads. A filter with more inputs than the host gives,
or with a different number of outputs, is refused, except a mono filter on a
track with as many outputs as inputs, which plays on each channel
([when a filter does not fit](plugin-filters.md#when-a-filter-does-not-fit)). From a configuration
list, an entry with exactly the host's inputs comes first; otherwise the
entry for the host's rate and outputs with the most inputs below the host's
is chosen. The Convolver log (for LV2, the host's log) and the window's
**Technical details** lines (List entry) name that entry.

Channels are numbered in the host's order, and the `.cfg` routes refer to them
in that order. For VST3 the order follows the speaker arrangement: 5.1 is left,
right, centre, LFE, left surround, right surround, the same order as the WAV
speaker mask `3F`. Any arrangement with the right number of channels is
accepted. In Ardour the channels depend on the track's Pin Mode
([Ardour](plugin-hosts.md#ardour)).

**Speaker check (VST3).** If the `.cfg` names its output speakers (the mask at
the end of its first line, which presets keep) and the host's output
arrangement names different ones, the filter still plays, routed by channel
number. For example, a 7.1 filter with side speakers on outputs 7 and 8, on a
7.1 Cine output whose channels 7 and 8 are left and right of centre, plays
those outputs on the centre pair. The Status text then ends with "Speaker
labels differ; see the Convolver log.", and the
[Convolver log](plugin-status.md#the-convolver-log) names the speakers on each
side. The check never refuses a preset;
in a layout with side speakers and no back ones (5.1 written as `60F`), the
side speakers count as the back pair.

**A filter that plays as silence.** If every tap of a filter's IRs is zero
or below the smallest normal float (about 1.2e-38, which processing reads
as zero), the filter still loads and plays, silently. In the VST3 and the
Audio Unit, the Status is Silent, at any Mix.
Its text says "The filter plays as silence; see the
Convolver log.", the window and the log say why and what to check, and
Estimated and Clip-safe play 0 dB. The command line warns about such a
filter in the same way. LV2, which has no Status text or window,
shows Active and does not warn.

## Audio

- Processing is single precision, including with 64-bit host buffers. Dither
  does not apply: the host receives floating-point audio.
- Input that is not a finite number becomes silence.
- Variable buffer sizes, processing in place and calls with no audio are
  handled.
- The Audio Unit takes 32-bit float audio at a whole-number sample rate, the
  same on input and output. It marks its output silent only once the tail has
  died away.
- The VST3 marks each output channel silent in any call that leaves it
  silent, so hosts can skip work after it. A filter's tail is never cut short:
  silent input does not mark the output while the tail is still sounding.

<a id="projects-from-earlier-previews"></a>

## Projects from earlier versions

Nothing yet promises that a project or preset saved by one version opens
in another ([old and new versions](presets.md#old-and-new-versions)).
So far every published release's projects open in this one, with the
differences and the one exception below. The other way round is less certain:
see [opening a project in an earlier version](#a-project-from-this-version-in-an-earlier-one).

- **Latency.** Earlier versions had no 0 in the Latency menu and used 256
  frames by default. A project or preset saved with one of them opens at
  the Latency it was saved with, except sometimes at 256, the old default:
  - **VST3:** a project saved with Gain, Mix and Latency all at their
    defaults saved no settings, so it opens at the new default, 0 frames.
    One where Gain or Mix had been changed saved its Latency too, and opens
    at 256.
  - **Audio Unit:** 256 always opens at 0 frames, even if you chose it on
    purpose, because a project or preset the Audio Unit saved cannot tell the
    two apart.

  Choose 256 again if you want its delay back, then save. With delay
  compensation on, the host lines the audio up either way.
- **A filter near the size limit.** Earlier versions (up to 0.19) kept
  less room, so a project or preset they saved with a filter within 960
  samples, counted over all its impulse responses (20 ms of a mono filter
  at 48 kHz, 10 ms of each channel's in stereo), of their own limit no
  longer opens: it is refused, as a filter too large to save, rather than
  shortened ([size limit](plugin-filters.md#when-a-filter-does-not-fit)). Shorten its
  impulse responses and load it again, or keep the earlier version for
  that project: saving the project after the refusal keeps no filter.
- **LV2 sessions** saved before the controls existed open at the default
  settings.
- **Gain mode Auto (Estimated).** Earlier versions found the estimate by
  filtering one run of noise; this one works out the typical peak from the
  filter, so a project saved in Estimated can play at another level: for
  reverbs within about 0.4 dB, the first-use crossover example 0.02 dB,
  and narrow filters, such as a steep low-pass or a resonance, from about
  1.6 dB quieter to 2.3 dB louder among those measured (a pure tone up to
  about 2 dB quieter), where one run of noise happened to peak
  low or high. Manual and
  Clip-safe play as before.

### A project from this version in an earlier one

It may not open, or may play differently. What matters is what the project
holds:

| The project holds | In an earlier version |
| --- | --- |
| [Match loudness, Width or Report filter delay](plugin-settings.md#settings) away from its default | VST3 up to 1.6.19 refuses it and plays silence. The Audio Unit and LV2 up to 1.6.19 open it without the setting, so a reverb can play **much louder**: turn the volume down first |
| More than two [filters to compare](compare-two-filters.md#compare-more-than-two) | Refused up to 1.6.19 |
| Two filters to compare, or the one kept after you removed A | Refused up to 1.5.0 |
| A filter that fits only as 16-bit or 24-bit samples | Refused up to 1.5.0 |
| A [speaker's setting](line-up-speakers.md#when-the-filter-changes) or name, or **Never play unfiltered sound** | Refused up to 1.4.99 |

Where an earlier version refuses a project's filter, don't save the project
there: that saves it without the filter.

With none of these, the limits are older:

- VST3 and the Audio Unit up to 1.3.22, and LV2 up to 1.3.32, take at
  most eight inputs and eight outputs, so they refuse a project or preset
  whose filter, or any entry of whose configuration list, has more. Later
  versions keep a list's entries for 9 to 16 channels even on a stereo
  track, so a stereo project that holds such a list opens only in a later
  version. To open it in an earlier version, choose the list again there,
  which keeps only the entries it can play.
- Versions up to 1.3.32 have only the LV2 layouts 1→1, 2→2, 1→2, 2→4,
  2→6, 2→8, 6→6 and 8→8, so an LV2 session that uses one of the
  [newer layouts](plugin-lv2.md#lv2-channel-layouts) (4→4, 9→9, 12→12,
  16→16 or an Ambisonic one) cannot find that plug-in there.
- A project or preset that holds a preset's own name is refused by the
  previews up to 0.18.29, as saved by a newer version.
- In VST3, every published preview from 0.13 on reads Gain, Mix and Latency.
  The first preview, 0.12.12, had no Latency 0, so it refuses a project
  saved at Latency 0 (the default) as damaged, plays silence and says so in
  the log; a build from before the settings existed refuses any such
  project as saved by a newer version.
- A project saved with Gain mode Estimated or Clip-safe needs a build with
  the Gain mode: earlier VST3 builds refuse it as saved by a newer version. The Audio
  Unit and LV2 plug-ins of earlier builds have no Gain mode either, but
  they play such a project at its Gain setting instead of refusing it,
  which can be louder.

## Identities

These plug-ins have new identities. Projects saved with the old Windows
Convolver's VST 2 plug-in do not open them automatically. Each format's
identifier is permanent, so presets and projects made today keep loading in
later versions; the Audio Unit is `aufx Conv CONV`.

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
