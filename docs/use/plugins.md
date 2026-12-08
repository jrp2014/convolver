<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# How the plug-ins behave

[Using Convolver](README.md)

For anyone using Convolver in a plug-in host who needs to know exactly what it
does: channels, latency, bypass, loading filters and what happens when a filter
does not fit. Installing is in [install](install.md); making presets is in
[plug-in presets](presets.md).

**In short:**

- Convolver comes as a VST® 3 plug-in (Windows, macOS, Linux), an Audio Unit
  (macOS) and an LV2 plug-in (Linux). They behave the same way; the table
  below lists the differences.
- One input and one output of 1 to 8 channels each; the counts may differ,
  for example 2 in and 6 out for a crossover.
- You choose the filter file itself (an IR file, a `.cfg` or a
  configuration list) with **Choose Filter** in Convolver's window (the Audio
  Unit, and the VST3 plug-in on macOS and Windows), which also opens a
  Convolver `.vstpreset`, or with the host's file chooser
  (LV2, in hosts that show it); a preset from the host's preset menu is
  the other way ([loading a filter](#loading-a-filter)). The host saves
  the filter inside your project. A read-only Status
  parameter says what is playing, and the
  [Convolver log](#status-and-the-convolver-log) says why a filter failed.
  The Audio Unit and the VST3 plug-in on macOS and Windows also have a
  [window](plugin-window.md) that shows the status, why it is silent and
  what to change, the filter and settings, what plays in plain words, with
  Copy Diagnostics and Show Log in Finder (in Explorer on Windows); the VST3 plug-in on Linux and the LV2
  plug-in have no window yet.
- Convolver adds no processing delay by default: the filtered sound comes
  out as the filter shapes it, with no wait for blocks of audio. (A filter
  can still delay the sound itself, with a delay in its impulse response or
  the phase delay of its filtering.) Every format has [settings](#settings) for
  the gain, the wet/dry mix and the latency.
- A filter that does not fit the host's sample rate or channel counts never
  plays unfiltered audio in its place: a first filter that fails to load
  plays silence, even bypassed, and one that replaces a working filter is
  refused, leaving the working filter playing. A filter that is kept but
  does not fit (a project opened at another rate, say) plays silence too;
  bypass and Mix pass the input only if that filter and the track each have
  as many inputs as outputs (see [bypass](#bypass)).

Contents: [formats](#formats) · [channels](#channels) ·
[loading a filter](#loading-a-filter) ·
[when a filter does not fit](#when-a-filter-does-not-fit) ·
[status and the Convolver log](#status-and-the-convolver-log) ·
[settings](#settings) · [latency and tail](#latency-and-tail) · [bypass](#bypass) ·
[replacing a filter](#replacing-a-filter) · [audio](#audio) ·
[host notes](#host-notes) · [LV2 channel layouts](#lv2-channel-layouts) · [LV2 ports](#lv2-ports) ·
[LV2 filter files](#lv2-filter-files) ·
[projects from earlier versions](#projects-from-earlier-versions) ·
[identities](#identities)

## Formats

| | VST3 | Audio Unit (AU) | LV2 |
| --- | --- | --- | --- |
| Systems | Windows, macOS, Linux | macOS | Linux |
| How to get it | Package, or build | Package (macOS), or build | Package (Linux), or build |
| Channel counts | Any pairing of 1 to 8 in and out | Any pairing of 1 to 8 in and out | [Fixed layouts](#lv2-channel-layouts) |
| Preset file | `.vstpreset` | `.aupreset` | A `NAME.preset.lv2` folder |
| Libraries it needs on macOS | None beyond macOS: Accelerate for the FFT, AudioToolbox to read the files chosen in its window | None beyond macOS: Accelerate for the FFT, AudioToolbox to read the files chosen in its window | Not on macOS |
| Choose a `.cfg` or IR file directly | [On macOS and Windows](plugin-window.md), in its window | [Yes](plugin-window.md), in its window | [Yes](#lv2-filter-files) |
| Where a failure is explained | The Status parameter and the [Convolver log](#status-and-the-convolver-log) | The Status parameter and the [Convolver log](#status-and-the-convolver-log), also in the macOS system log | The `status` output and the host's log |
| Tail reported to the host | Yes | Yes, in seconds | No |
| [Settings](#settings): gain, gain mode, mix, latency | Yes | Yes | Yes, as control ports ([LV2 ports](#lv2-ports)) |
| Licence ([why](install.md#licences)) | GPL-3.0-or-later; GPL-2.0-or-later on macOS | GPL-3.0-or-later | GPL-3.0-or-later |

## Channels

The plug-in has one input and one output. Each has 1 to 8 channels, and the
counts may differ. More channels, or more inputs and outputs, are refused; use
the [command-line tool](command-line.md) for wider filters.

**More inputs than the filter needs.** A filter plays on its own number of
outputs, exactly, and on at least its number of inputs: it reads the first
ones and ignores the rest, whether it comes from a preset, a saved project
or a file chosen in the window. Some hosts give a plug-in as many inputs as
outputs: REAPER gives the VST3 plug-in six inputs on a six-channel track, so a
2→6 crossover reads inputs 1 and 2 and ignores 3 to 6. Status then ends with
"plug-in inputs 3-6 ignored.", and the [Convolver log](#status-and-the-convolver-log)
and the window's Host channels line say the same (`6 in → 6 out (inputs 3–6
ignored)`). Make sure the source plays on
the inputs the filter reads. A filter with more inputs than the host gives,
or with a different number of outputs, is refused, except a mono filter on a
track with as many outputs as inputs, which plays on each channel
([when a filter does not fit](#when-a-filter-does-not-fit)). From a configuration
list, an entry with exactly the host's inputs comes first; otherwise the
entry for the host's rate and outputs with the most inputs below the host's
is chosen. The Convolver log (for LV2, the host's log) and the window's
**Technical details** lines (List entry) name that entry.

Channels are numbered in the host's order, and the `.cfg` routes refer to them
in that order. For VST3 the order follows the speaker arrangement: 5.1 is left,
right, centre, LFE, left surround, right surround, the same order as the WAV
speaker mask `3F`. Any arrangement with the right number of channels is
accepted. In Ardour the channels depend on the track's Pin Mode
([Ardour](#ardour)).

**Speaker check (VST3).** If the `.cfg` names its output speakers (the mask at
the end of its first line, which presets keep) and the host's output
arrangement names different ones, the filter still plays, routed by channel
number. For example, a 7.1 filter with side speakers on outputs 7 and 8, on a
7.1 Cine output whose channels 7 and 8 are left and right of centre, plays
those outputs on the centre pair. The Status text then ends with "Speaker
labels differ; see the Convolver log.", and the
[Convolver log](#status-and-the-convolver-log) names the speakers on each
side. The check never refuses a preset;
in a layout with side speakers and no back ones (5.1 written as `60F`), the
side speakers count as the back pair.

**A filter that plays as silence.** If every tap of a filter's IRs is zero
or below the smallest normal float (about 1.2e-38, which processing reads
as zero), the filter still loads and plays, silently. In the VST3 and the
Audio Unit, the Status text then says "The filter plays as silence; see the
Convolver log.", the window and the log say why and what to check, and
Estimated and Clip-safe play 0 dB. The command line warns about such a
filter in the same way. LV2, which has no Status text or window,
shows Active and does not warn.

## Loading a filter

Choose the filter file itself: an IR file, a `.cfg` or a configuration list,
from any folder. The plug-in reads it as the
[command-line tool](command-line.md) does, for the rate and channels the
host has set. A configuration list is kept whole and plays the entry
for the host's settings at every start
([configuration lists](#configuration-lists)). The project then holds a
copy of the whole filter, or of every entry of a list that could play:
moving or deleting the file afterwards changes nothing. In the Audio Unit and VST3 the project also keeps the
file's name, with its extension, so the window names the filter after
reopening; it does not keep the file's folder, so a project passed to
someone else does not carry your folder names. A filter loaded from a named
preset keeps the preset's own name instead, in every format, and choosing a
filter file directly drops it.

A preset, loaded from the host's preset menu, is the other way in. This is
the one list of what each way reads:

| Way in | Plug-ins | Reads |
| --- | --- | --- |
| **Choose Filter**, or dropping the file, in [Convolver's window](plugin-window.md) | The Audio Unit, and the VST3 plug-in on macOS and Windows | An IR file, a `.cfg` or a configuration list, or a Convolver `.vstpreset` ([a preset in the window](#a-preset-in-the-window)), with at least its inputs ([channels](#channels)); not an `.aupreset` or LV2 preset |
| The host's file chooser for the **Filter** parameter | LV2, in hosts that show it ([LV2 filter files](#lv2-filter-files)) | An IR file, a `.cfg` or a configuration list, with at least its inputs ([channels](#channels)) |
| The host's preset menu ("Load Preset…" or its preset browser) | Every format | Convolver's preset in that format: `.vstpreset` (VST3), `.aupreset` (Audio Unit) or a `NAME.preset.lv2` folder (LV2), with at least its inputs ([channels](#channels)) |
| A saved project | Every format | The filter and settings saved in it |

### A preset in the window

**Choose File…** and dropping a file in Convolver's window also open a Convolver
`.vstpreset`, in the Audio Unit as well as the VST3 plug-in, from any
folder: nothing has to be installed or imported first. It loads as the
host's preset menu loads it. Its filter must suit the host's rate and
channels as any preset's must, and the Gain, Gain mode, Mix and Latency
saved in it apply too; the host is told, so its controls and the saved project show
them. A preset made by `convolver-preset` holds only a filter and leaves
the settings as they are. A preset a host saved at the default
settings (0 dB, Manual, 100%, 0 frames) sets them back to the defaults, as the
host's own preset menu does. One saved at the defaults by an earlier
version holds no settings, since that version recorded only settings that
differed from the defaults, so it leaves them as they are; save it again
to have it reset them. Bypass stays as the host has it. Another plug-in's preset,
a damaged file or a preset saved with no filter is refused, and the
message says what to choose instead. The window then shows the preset's
own name, or, for a preset that holds none, the preset file's name. **Reload**, and **Auto-Reload While Window Is Open**,
read the preset again, which sets the settings back to the
preset's, as choosing it again would.

[Plug-in presets](presets.md) shows how to make a preset with
`convolver-preset`, which reads an IR file, a `.cfg`, a configuration list
or a Convolver `.vstpreset`, and lists the folders where hosts look for
presets. A preset is needed where the plug-in has no window (the VST3
plug-in on Linux), and in an LV2 host with no file chooser. In
Audacity 4.0.2 (VST3, on macOS) both routes are checked: its preset menu,
and the window, where a filter chosen with Choose File… was kept for exports and
saved projects and one chosen from the recent files for an export
([in Audacity](audacity.md)).

The filter is prepared away from the audio, then installed. A filter loaded
before any audio plays starts at once; one loaded during playback fades in
([replacing a filter](#replacing-a-filter)).

**When a chosen file is checked.** In the Audio Unit and the VST3 plug-in:

- **While the host plays audio through the plug-in,** a chosen file is
  checked at once against the host's sample rate and channels; one that
  does not fit is refused and the working filter keeps playing.
- **Before the host has played, or while it has stopped the plug-in**
  (some hosts keep it running after the transport stops), the host may not
  have given its real rate yet: Audacity sets up the plug-in at 44.1 kHz
  until it first plays, whatever the project's rate. A single IR file or
  `.cfg` is then kept, saved with the project, and checked when the host
  plays audio through the plug-in. (A four-channel file marked as
  Ambisonics B-format is refused as soon as the host has started the
  plug-in with two channels:
  [mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files).) Until then the window keeps the file's
  name and Status says "Filter selected. Waiting for the host's audio
  settings.", even if the host has started the plug-in briefly at another
  rate, as Audacity does at 44.1 kHz to pass on an edit. Once the host
  plays, the filter plays if it fits; if not, it plays silence and Status
  reads Mismatch, with the filter's and the host's rates.
- **When Convolver takes the result of that check:** when its window is
  open during playback, and in the Audio Unit also when the host reads
  Status. In the
  VST3 plug-in the host's Status control does not ask by itself, so with
  the window closed Status may keep saying it is waiting until the window
  is opened while the host plays, or a setting such as Bypass changes. If
  playback stops before the result is taken, Status may say it is waiting
  again, and the filter stays selected either way.

LV2 knows its host's rate and channels from the start, so it checks every
file at once.

### Configuration lists

**In short:** choose a list with a filter for each sample rate and channel
layout you use, and the plug-in plays the right one whenever the host
changes them, without choosing the list again.

When you choose a list, or load a preset or project holding one, the
plug-in keeps every entry that some host settings would play: for each
sample rate the list names and each count of 1 to 8 inputs and outputs, the
entry the [command-line tool](command-line.md) would choose, with the
plug-in's own [channels](#channels) rule (fewer inputs than the host gives)
and the default routings (a mono IR file on each channel, a four-channel
IR file as true stereo). An entry after another for the same rate and
channels is never used. Every file the list names must be there, but the IR
files named inside a `.cfg` that is never used need not be. Each time the host
starts the plug-in, it plays the entry for the host's rate and channels.
The Convolver log (for LV2, the host's log) and the window's **Technical
details** (List entry) say which entry plays. It does not matter whether the host has played yet when
you choose the list: the entry is chosen when it starts.

For example, a list naming `room-44100.cfg`, `room-48000.cfg` and
`room-96000.cfg` keeps all three. On a 48 kHz project the 48 kHz filter
plays; switch the project to 96 kHz and the 96 kHz filter plays; the saved
project holds all three, so it plays at any of those rates when reopened,
even on another computer without the files. To make a filter for a rate you
lack, see [a filter for another sample rate](configuration.md#a-filter-for-another-sample-rate).

To try it, choose `examples/first-use/formats/formats.txt` from the
package: on a 48 kHz stereo track the stereo example plays, at 96 kHz its
96 kHz copy (the same echoes), and on a track that gives the plug-in two
inputs and six outputs at 48 kHz the crossover example, each named in
Technical details as the List entry. Its `input.wav` and `expected.wav`
are at 96 kHz; the stereo and crossover folders hold the 48 kHz ones.

With Auto-Reload on, an edit to any file the list names, or to an IR of an
entry it keeps, reloads the whole list
([Auto-Reload](plugin-window.md#what-the-window-shows)).

If no entry suits the host, the plug-in plays silence and Status reads
Mismatch; the message lists the entries and says which host setting would
play one ([when a filter does not fit](#when-a-filter-does-not-fit)). A list
is refused when it is chosen if a file it names is missing or unreadable, if
an entry that could play has a missing or unreadable IR file, if no entry
has 1 to 8 inputs and outputs, or if it
keeps more than 256 entries. A list that keeps a single entry is saved as
that filter. Convolver 1.0 and earlier refuse a project or preset holding a
whole list, as saved by a newer version.

## When a filter does not fit

A filter, chosen as a file or loaded as a preset, has one sample rate and
fixed input and output channel counts. Each plug-in checks it against the
host. Two filters fit more than their own counts: one with one input and
one output (a mono IR file, say) plays on each channel of a track with as
many outputs as inputs, and a four-channel IR file chosen while the host
gives two inputs and two outputs plays as true stereo
([mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files)).
Status adds `on each of 2 channels` or `true stereo` to the loaded line, and
the Convolver log says so in a sentence.

| Situation | What plays |
| --- | --- |
| No filter loaded yet, equal input and output counts | The input, after the latency, at the level Gain and Mix give it: unchanged at their defaults or with bypass on ([settings](#settings)) |
| No filter loaded yet, different counts | Silence |
| The host gives more inputs than the filter needs, and the outputs match | The filter, from a preset, a saved project or a chosen file, reading the first inputs; the rest are ignored ([channels](#channels)) |
| The first filter does not fit, or its preset is damaged | Silence, in bypass and at any Mix too ([bypass](#bypass)). A filter that does not fit is kept and saved with the project: it plays when the host next starts the plug-in at its rate and with its channels. A configuration list with no entry for the host is kept whole the same way, and plays its entry for the host's settings when one fits |
| A file chosen in Convolver's window does not fit while another filter is playing | The working filter, unchanged; the project keeps saving it, and keeps it when the host restarts the plug-in, even with settings that fit the refused filter |
| A preset or project from the host does not fit while another filter is playing | The new filter is kept and saved, and plays silence until the host's settings suit it, as for a first filter (in LV2, until the session is opened at its rate and with its channels) |
| The filter is too large to save with the project | Refused in every format: silence for a first filter, with no dry signal ([bypass](#bypass)), otherwise the working filter |

**Size limit.** The host saves the whole filter in the project, and
Convolver can save at most 64 MiB in it, of which 4 KiB is kept for its
settings and a preset name: just under 16,776,192 samples counting every
impulse response in the filter together: a stereo filter with one impulse
response per channel can be about 2.9 minutes long at 48 kHz (for a
project saved by a preview up to 0.19 near its own limit, see
[projects from earlier versions](#projects-from-earlier-versions)). A larger filter is refused when it is loaded,
with the reason in Status and the log, so a project never plays a filter it
could not save. Shorten the impulse responses (the end of a long one is
usually near silence), or use the [command-line renderer](command-line.md),
which reads filters of up to 67,108,864 samples.

**Rates that are not a whole number of hertz.** Some hosts run video
projects at a pull-down rate, such as 48000 ÷ 1.001 (about 47952.048 Hz). The
VST3 plug-in accepts such a rate but plays silence, as for any filter made for
another rate, since filters are made for a whole number of hertz and
Convolver never resamples. Status and the log give both rates. The filter
stays loaded, and plays again when the host returns to its rate. Only a
difference far smaller than any real rate change, the rounding of a whole
rate, counts as that rate. The Audio Unit and LV2 plug-ins still refuse such
a rate: the Audio Unit refuses the stream format, and an LV2 host cannot
create the plug-in.

Convolver never falls back to unfiltered audio when a filter fails: a room
correction or crossover that quietly plays unfiltered audio can be worse than
an obvious failure, and could send full-range audio to a tweeter.

**A project opened at another sample rate or layout** plays silence. What
happens next depends on the format:

- **VST3 and Audio Unit** keep the filter. Set the host back to the filter's
  rate and layout and the filter returns; saving the project in between keeps
  it. Some hosts briefly try a default 44.1 kHz before setting the real rate,
  or, like REAPER, start the plug-in on stereo buses before giving it the
  track's channels; that does not count. A project or preset the host
  restores is always kept, whatever the host's settings, since hosts
  restore before they settle them; that includes a preset picked from the
  host's own preset menu while another filter plays. A file chosen in
  Convolver's window that does not fit is refused only while another filter
  that fits is playing, so that one stays; the refusal says so, and
  restarting playback does not switch to the refused filter, even with
  settings that fit it. Otherwise the new filter is kept, saved with the
  project, and plays silence, in bypass and at any Mix too, until the host
  starts the plug-in with its rate and channels. Status reads Mismatch and
  names what the filter waits for (`Silent, waiting for 44100 Hz: the host
  runs at 48000 Hz.`), since nothing was refused; the log says Convolver
  checks it each time the host starts the plug-in, and the window says it
  plays when the host starts the plug-in with them. A configuration list
  with no entry for the host's rate and channels is refused, since there is
  no entry to keep.
- **LV2** keeps the filter too, and `status` shows Load failed, with the
  reason in the host's log. An LV2 plug-in's rate and channels are fixed
  for the session, so it plays silence until the session is opened at the
  filter's rate and with its channels; saving in between keeps the filter.
  If the session saved a configuration list's file, the list's entry for
  the new rate plays instead, when it has one. A filter file chosen while
  the session plays that does not fit is refused, and the working filter
  plays on.

**Saving after a first filter failed** saves the failure, so reopening the
project plays silence again rather than unfiltered audio. Choose or load a
matching filter to replace it. This applies to a damaged preset or file; a
filter that only does not fit is kept and saved, as above.

How each format reports a refusal:

- **VST3 and Audio Unit:** the host is told the load failed and shows that in
  its own way, or not at all. The plug-in's **Status** parameter says in one
  line what is wrong, and the [Convolver log](#status-and-the-convolver-log)
  explains it in full.
- **LV2:** the host's restore fails, the `status` output shows Load failed
  until a filter loads, and the host's log explains what differs and what to
  change.

## Status and the Convolver log

The VST3 and the Audio Unit say what they are doing in two places, the Status
parameter and the Convolver log; on macOS, and the VST3 plug-in on Windows,
also in [Convolver's window](plugin-window.md).

**The Status parameter** is a read-only parameter that hosts can list with the
plug-in's controls, for example in their generic plug-in window or parameter
list. It never changes the sound, is never automated, and is not restored
from saved projects. Where the host shows parameter text, it reads, for
example (some hosts show only the status name in the first column):

| Status | Example text |
| --- | --- |
| Active | `Filter loaded: 48000 Hz, 2 in, 2 out.` |
| No filter | `No filter: audio passes unchanged. Choose a filter or load a Convolver preset.` (without a window, on Linux: `… Load a Convolver preset.`) |
| Load failed (silence) | `Silent: the plug-in could not start the filter. Details in the Convolver log.` (or, for a damaged first preset or file, what is wrong with it) |
| Load failed (previous filter kept) | `Load failed, previous filter kept: the filter has 2 in, 6 out, the host 2 in, 2 out. Details in the Convolver log.` |
| Waiting for host | `Filter loaded: 44100 Hz, 2 in, 2 out; waiting for audio settings from the host.` (for a file chosen in the window: `Filter selected. Waiting for the host's audio settings.`, see [when a chosen file is checked](#loading-a-filter); for a configuration list: `Configuration list loaded (3 entries); waiting for audio settings from the host to choose one.`) |
| Mismatch (a kept filter that does not suit the host) | `Silent, waiting for 44100 Hz: the host runs at 48000 Hz. Details in the Convolver log.` (`Silent, waiting for 2 in, 6 out: the host has 2 in, 2 out. …` for the channels; `Silent, bypass too, waiting for …` while bypassed) |
| Audio fault | `Audio fault: output too large, silenced and the filter restarted. Details in the Convolver log.` |
| Bypassed | `Bypassed: the input plays unfiltered.` (`Bypassed: silent, as the filter's inputs and outputs differ.` for a filter with different input and output counts, such as a crossover) |

**Active** means a filter is loaded and the host has started the plug-in at
a rate and channel layout the filter suits. It does not follow the host's
transport: a paused or stopped project still reads Active, as the filter is
ready to play the moment audio arrives. **Bypassed** shows while the host's
bypass (or, in VST3, the window's Bypass checkbox) is on and a filter is
loaded; a problem (Load failed, Audio fault) still shows first. A host that
switches the effect off altogether, rather than bypassing it, may route the
audio around Convolver and stop calling it, so the status can stay as it
was; what you hear then is the host's doing.

The text also follows the [settings](#settings) when no filter
is heard. With no filter loaded and Gain or Mix changed, it reads, for
example, `No filter: audio passes at -20.0 dB (Gain and Mix).` A kept
filter that does not fit plays silence whatever Mix is, so it reads
`Silent, waiting for ...` at any Mix. While bypassed it still shows a
failure, or what a kept filter waits for, but says what bypass plays, the
input unchanged where there is a dry signal: a kept filter that does not
fit reads `Silent, bypass too, waiting for 44100 Hz: the host runs at 48000
Hz.`, and with no filter loaded it reads `No filter. Bypass is on: audio
passes unchanged.` whatever Gain and Mix are. Where bypass plays silence,
after a failed load with no filter kept, with a kept filter that does not
fit, or when the filter's or the host's inputs and outputs differ, it still
says so. The
window's report and the Convolver log say what bypass plays. If the plug-in
could not start the selected filter and then refuses another, the selected
filter stays silent even with bypass on. A
filter at Mix
0% adds `Mix 0%: only the dry signal plays.`

**Audio fault** means something went wrong in the audio while it played, with or
without a filter loaded: the output became too large to represent (an extreme
input level or filter gain), the host sent invalid samples (not a number or
infinite, usually from a plug-in before Convolver), or the host passed
buffers that do not match its setup, such as more frames than its largest
block or other channels. Convolver silences invalid samples and output too
large to represent rather than pass them on. It refuses a call that does
not match the setup, with an error, and writes no output for it, so the host
may play whatever its buffers already held, such as the unfiltered input.
The log says what happened, how often and what to change. The status stays at
Audio fault until a filter loads or the host restarts the plug-in (stops
and starts it, for example by changing the sample rate). A load that fails
shows Load failed instead, as the more urgent message, and faults from before
a filter loaded do not come back once it plays; the log still records them. Some hosts show Audio fault
while playing but fill in the log line and the text only when the project is
saved or the host restarts the plug-in.

**Waiting for host** means a filter is loaded but the host has not sent its
audio settings (sample rate and channels) yet, usually because it has not
started the plug-in; pressing Play is not needed. Once it sends them, the
status becomes Active if the filter fits.

**Mismatch** means the host has sent its settings and the filter does not
suit them: the filter is kept, and Status says what it waits for (`Silent,
waiting for 44100 Hz: the host runs at 48000 Hz.`) until the host starts the
plug-in with settings that suit it. It is orange, not red, as nothing was
refused (the window's [status](plugin-window.md)). Load failed always means
a request was refused or a filter could not start. Some hosts show a
separate copy of the plug-in in its window, not the one that plays.
Audacity's real-time effects window is one: its copy usually reads Waiting
for host, but Audacity may start it briefly at 44100 Hz, whatever the
project's rate, and then it can read Mismatch (`Silent, waiting for 48000
Hz: the host runs at 44100 Hz`) while the playing copy is fine. When the window and the sound disagree, trust the log: each copy has its
own number (`VST3 #1`, `VST3 #2`), and the one playing logs `Started at` with
the rate the host plays at.

**Settings that do not play as chosen.** Status also says, after its own
words, when a setting you chose does not play as chosen: `Latency 1024
frames not in use yet.` when the Latency you chose has not been applied (the
log says why, if it could not be), `No estimate yet: Clip-safe gain plays.`
when the Gain mode is Estimated and the filter has no estimate, and `Silent: no gain figure for
this filter.` when the filter has no figure for the Gain mode at all (`No
gain figure for this filter: only the dry signal plays.` when Mix lets the
dry signal through). A load failure, a fault or a kept filter's wait
comes first, and the window's report gives the details. With Gain mode at
Estimated or Clip-safe, Status also gives the gain that mode plays
(`Filter loaded: 48000 Hz, 2 in, 2 out. Estimated gain -7.3 dB.`), for
hosts that show only their own controls, where Gain's value is not what
plays. LV2's `status` port keeps its five values (see
[LV2 ports](#lv2-ports)): Bypassed reads as Active, and while a new Latency
is applied or the estimate is found the filter plays on and the port stays
at Active; the host's log says what is happening.

**What Status leaves out.** In the VST3 and the Audio Unit nothing says that
a filter is still loading: the earlier status shows until it is done, as
these formats load on the host's own thread. Some things no plug-in
can see: a host that stops calling Convolver instead of bypassing it (see
Active above), a separate copy the host makes for export or playback (see
Mismatch above), and whether the host applied the latency Convolver
reports. If a track sounds late after a Latency change, stop and start
playback, and check that the host's delay compensation is on.

**The rate a host plays at can differ from the rate it exports at.** A
filter for another rate than playback's is refused during playback even
when an export at the filter's rate works. Audacity 4 plays real-time
effects at the rate in *Audio setup › Audio settings › Default sample rate*
(44100 Hz unless changed). Check the playing copy's `Started at` line in
the log for the rate it runs at (in Audacity the window's Host audio settings line
can belong to a copy that does not play), and set the host's playback rate
to the filter's. Every refusal for the rate ends its Fix with "The host may
play at a different rate from the one it exports at.", wherever the Fix is
shown: the window, Status details and the Convolver log, or LV2's host log.

**The Convolver log** is a text file with one line for each filter loaded,
each time the host sends its audio settings (the sample rate, channels and block
size), and each failure, explained in full with what to change. Each line
starts with the time, the Convolver version, the format and instance (`VST3 #2`),
the host program and its process number. Loads and refusals are numbered
(`Request 3:`), so you can follow a sequence of presets. A failure keeps to
one line: what plays instead, the problem, then its `Cause:`, `Fix:` and
`Note:`, as the window shows them, for example:

```text
Request 2: Not loaded; the previous filter keeps playing: the filter is for 44100 Hz, and the host runs at 48000 Hz. Cause: Convolver never resamples, so a filter plays only at the rate it was made for. Fix: Load a filter made for 48000 Hz, or set the host's project or audio device to 44100 Hz. The host may play at a different rate from the one it exports at.
```

The VST3 plug-in
also logs host settings it cannot use, with the reason: a sample rate outside
1 to 768000 Hz, a block size or sample type it does not take, or a change of
channel layout while it plays. A channel layout it cannot take (no channels,
more than 8, or more than one bus) is logged once for each instance as an
offer it declined, not as a problem: hosts often offer several, and REAPER
offers every instance 64 channels each way first. The `Started at` line
after it gives the layout in use. Every format logs, with how often, audio
the host sent while Convolver was not running (as a problem): none of it
played the filter, and Status does not change, since nothing was running
to show it. The VST3 plug-in also logs audio calls that gave it no input
or nowhere to write its output (as notes), which play no filter there and
leave Status unchanged. The first of each kind is logged at the next save,
start or stop, or within ten seconds while the VST3 or Audio Unit window
is open; later
ones at most every five minutes, and at each start and stop. A call the
host makes that Convolver must refuse while it runs, because it does not
match what the host set up (more frames than the largest block, other
channels, or, in the Audio Unit, an input that is not connected or could
not be fetched, or an output bus it does not have), shows Audio fault, and the log says what the last one
held. A save that fails is logged in every format,
since some hosts do not say so: the project or preset saved then does not
hold the filter. The first line each
time a host starts Convolver says what is running: the version, the FFT
library, the CPU kernels, the plug-in SDK it was built with (VST3 and Audio Unit) and the process. When something does not work, send
this file with your [report](report-a-problem.md).

If the file cannot be written (its folder cannot be created or written to, or
there is no home folder), the Status text ends with "The log could not be
written." instead of pointing to it, and the lines go to the
host's standard error output instead (and, on Windows, to the debugger output,
which DebugView shows). On macOS they are in the system log either way.

| System | Log file |
| --- | --- |
| macOS | `~/Library/Logs/Convolver/Convolver.log` (the Console application lists it under Log Reports) |
| Windows | `%LOCALAPPDATA%\Convolver\Convolver.log` |
| Linux | `~/.local/state/convolver/convolver.log` (or under `$XDG_STATE_HOME`) |

On macOS the same lines also go to the system log, which also works when a
sandboxed host such as GarageBand keeps the file inside its own container
(`~/Library/Containers/<host>/Data/Library/Logs/Convolver/`).
[Report a problem](report-a-problem.md#2-collect-convolvers-messages) gives
each system's commands to copy the log, or the system log's recent lines,
for a report.

When the file passes 1 MB it is renamed with `.old` added and a new one is
started. Setting the environment variable `CONVOLVER_LOG` to a file path
sends the log there instead; on macOS and Linux, setting it empty turns the file off (the Status text
still points to the log; on macOS the lines are in the system log). LV2 has
no file of its own: it writes to the host's log, including why it refused to
start at the host's sample rate and when a save failed. Each line names the
instance it comes from, as `Convolver LV2 #2:`, numbered as the instances
start, so the lines of two instances can be told apart; a refusal to start
says only `Convolver:`, as no instance started.

### Convolver's window

The Audio Unit, and the VST3 plug-in on macOS and Windows, have a window of
their own: the filter and its status, why it is silent and what to change,
Choose Filter and its menu, the settings, what plays in plain words, and the
technical details, with Copy Diagnostics and Show Log in Finder (in Explorer on Windows). Each
part is described in [Convolver's window](plugin-window.md).

## Settings

Every format has four settings, which hosts show with their other
parameters (in LV2, as the controls `gain`, `gain_mode`, `mix` and
`latency_frames`), and Convolver's window shows as sliders and menus (in
GarageBand, the window replaces the generic controls). Their
defaults play exactly as Convolver did before the settings existed.

| Setting | Values | Default | What it does |
| --- | --- | --- | --- |
| **Gain** | −100 to +24 dB | 0 dB | Scales the filtered signal, as the command line's `--gain-db` does. Negative values make room for a filter that boosts some frequencies; positive values make up level. |
| **Gain mode** | Manual, Auto (Estimated) or Clip-safe (Static) | Manual | Which gain plays. **Manual** plays Gain. **Auto (Estimated)** plays the filter's own estimate of how much to turn it down, found by playing noise through it, as the command line's `--gain-db auto`; music rarely clips at it, but it can. **Clip-safe (Static)** plays the gain at which no input within full scale can clip (up to the float rounding of the convolution), found from the filter's taps as `--gain-db no-clip`; it is usually quieter than Estimated, and louder than 0 dB for a filter that can only make input quieter. A filter that plays as silence (every tap zero or below the smallest normal float) has 0 dB for both. It is not a limiter: input above full scale, such as floating-point audio another plug-in makes louder than 0 dBFS, can still clip. Each filter plays at its own figure, so loading another filter changes the level to suit it, and Gain keeps its value for Manual. In the window the menu starts the Gain row, whose box then shows the gain the mode plays. When Clip-safe plays a filter far quieter than music needs, as it does a long reverb, the note under the Gain row says so and suggests Estimated, as does the log when Clip-safe is chosen. |
| **Mix** | 0 to 100% | 100% | The share of filtered sound; the rest is the input, delayed by the latency so the two line up. Whenever bypass plays silence there is no dry signal, so the mix stays at 100%: when the filter's input and output counts differ, and in the cases [bypass](#bypass) lists when no filter plays. Where bypass passes the input, the input share of Mix still plays while a kept filter is silent. |
| **Latency** | 0, 64, 128, 256, 512, 1024, 2048 or 4096 frames | 0 frames | How long Convolver delays the audio, in frames (samples per channel): at 48 kHz, 256 frames is 5.3 ms. At 0 Convolver adds no processing delay; any delay in the filter itself still plays. A larger value uses less processor time, most of all for short filters. It is the command line's `--block-size`. A change during playback leaves a short gap; see [latency and tail](#latency-and-tail). |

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

Where there is no dry signal, as with a crossover, Mix stays at 100% and
Bypass fades to silence; the Mix row above and [bypass](#bypass) say when
that is.

Which Gain mode to choose:

| Your filter | Gain mode | Why |
| --- | --- | --- |
| Room correction or a crossover that boosts some frequencies | **Clip-safe (Static)** | No input within full scale can clip, whatever the music |
| A reverb or another long filter | **Auto (Estimated)** | Clip-safe assumes every tap adds up at once, which music almost never does through a long reverb, so it plays the reverb far too quietly. Estimated suits typical music, though a loud transient can still clip |
| A filter you have already levelled, or one you compare with others at the same Gain | **Manual** | Plays the Gain you set, whatever the filter |

- In a host's own controls (its generic window or parameter list), a
  Latency value reads as its frames, with `0 frames` for 0, and in
  VST3 and the Audio Unit, once the host has started the plug-in, the time
  it adds at the host's rate: `256 frames (5.3 ms)`. Where a VST3 host lets you type a value, type one of
  the menu's frame counts (`256`); another number is refused. VST3 hosts with narrow controls show
  the short names Gain, Mode, Mix, Lat, Bypass and Status.
- Hosts may leave settings that cannot be automated out of their own
  controls: Ardour does so for the VST3 plug-in's Gain mode and Latency
  ([Ardour](#ardour)).
- Gain and Mix changes fade over 1.3 ms (64 samples at 48 kHz, 128 at
  96 kHz), so automating them does not click. Latency cannot be automated,
  except in LV2 hosts built on JUCE, which automate it anyway; each change
  leaves a gap ([latency and tail](#latency-and-tail)).
- **Gain mode** cannot be automated either. A change fades like Gain.
  Estimated needs a moment for a long filter (under half a second
  for a 10-second stereo filter, about a second and a half for 30 seconds,
  and more for longer ones: about 6 seconds for 60 seconds and 20 for
  120 seconds on a Linux cloud machine;
  [measurements](../develop/load-timing.md#a-hosts-playback-start)):
  until it is ready, Estimated plays the
  Clip-safe figure, then fades to its own. The plug-in finds it on a thread
  of its own (LV2 when Estimated is chosen or a file loaded: in the host's
  worker), so neither choosing Estimated nor opening a project waits
  for it: instances of different filters find theirs at the same time, up to
  one per processor and the rest in turn, and instances of the same filter share one search. When the host starts
  the plug-in it waits for the estimate first, so an export plays
  Estimated's own figure from its first sample, and the log names that
  figure. While the host renders
  offline, the VST3 plug-in also waits when a project is restored; in LV2
  hosts that run the plug-in's worker inside an offline render (Ardour
  does), choosing Estimated or a file there plays its estimate from the
  next block. Otherwise, Estimated chosen during a render plays the
  Clip-safe figure until the estimate is ready. The plug-in remembers the
  figures of the 64 filters it used most recently while the host runs: another
  instance of the same filter, the same project reopened, or Audacity's
  next Play (which starts a fresh plug-in each time) uses the figures
  already found, the estimate included, without the wait. Each plug-in
  format keeps its own, so a VST3 and an Audio Unit instance in one host
  do not share them. Every filter with a Clip-safe
  figure has an estimate too; one too loud for both plays silence, and
  the log and window say so. In LV2,
  without the host's worker thread, Estimated plays the Clip-safe figure
  until the host next starts the plug-in. An LV2 preset saved before this
  setting existed has no Gain mode, so loading it leaves the mode as it is.
- The host saves the settings in the project and in presets it saves itself.
  A preset made by `convolver-preset` holds the filter only, so loading it
  leaves the settings as they are. In VST3 and the Audio Unit, the
  [Convolver log](#status-and-the-convolver-log) lists the settings each
  time the plug-in starts, and again when it restores saved settings (some
  hosts, GarageBand among them, start the plug-in before restoring the
  project).
- **Projects from earlier versions** can open at another Latency than
  they were saved with ([projects from earlier versions](#projects-from-earlier-versions)).
- **Settings and other formats.** Each format saves its settings its own
  way. A `.vstpreset` opened in the Audio Unit's window applies its
  settings, as in the VST3 plug-in ([a preset in the window](#a-preset-in-the-window)).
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
  one. A new Latency plays at once, and Convolver tells the host the new
  delay. A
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

A new Latency plays at once (in LV2, a moment later, once the host's worker
thread has prepared it), and the host is told the new delay. Changing it during playback leaves a gap in the
sound, because Convolver starts again with the new size: the gap lasts the
new latency plus the filter's own delay, which is short for most room
correction filters but can be most of a second for a long linear-phase
one, and a filter's tail that was still sounding is cut. The
[Convolver log](#status-and-the-convolver-log) records each change. Hosts
differ in when they line the audio up again after a latency change: some do
it at once, others at the next playback.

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

When the filter's input and output counts differ, bypass fades every output
to silence instead: no output has an unfiltered counterpart, and bypassing a
crossover must not send full-range audio to a tweeter. What counts is the
filter, not the track: a 2→6 crossover on a six-channel REAPER track is
bypassed to silence, and a 2-in, 2-out filter given six inputs and two
outputs bypasses to inputs 1 and 2. Mix has no effect when the filter's
counts differ: the sound stays fully filtered at any Mix.

When no filter plays, bypass and Mix pass the input only where Convolver can
tell that is safe:

| Situation | Bypass and Mix |
| --- | --- |
| No filter loaded yet, on a track with as many inputs as outputs | Pass the input |
| A filter is kept but does not suit the track (Mismatch: for example another sample rate) | Silent, as after a failed load: you cannot miss the mismatch behind Mix, and a crossover never sends full-range audio. Use the host's own effect bypass to hear the track meanwhile |
| A load failed and no earlier filter is kept: a missing or unreadable file or preset, a configuration list with no entry for the track, a filter too large to save, an Ambisonic B-format file on a stereo track, a first filter whose rate or channel counts do not suit the track in LV2 (VST3 and Audio Unit keep that one, as in the row above), or a project saved after such a failure | Silent: Convolver cannot tell that the failed filter was not a crossover |
| The track's inputs and outputs differ | Silent |
| The filter could not be started when the host started the plug-in (out of memory) | Silent: nothing runs to pass the input |

The same applies to a mono instance (one input, one output). An instance
with no filter passes its input until a load fails; then it stays silent
until a filter loads, or until an empty state (the host's reset to
defaults) is restored. If a replacement fails, the previous filter keeps
playing with its own bypass and Mix. Status says which applies at Mix
below 100%: after a failure, `Silent: ...` means Mix passes nothing either.
At Mix 100%, and for bypass, the Convolver log's `Settings:` line and the
window's copied diagnostics say whether there is a dry signal, and why not,
such as `mix 100% wet (a load failed and no filter is kept, so there is no dry
signal)`. In the window, the tooltips of the status word and (VST3) the
Bypass checkbox say the same as Status: they say the input passes only where
bypass passes it, and otherwise that the outputs are silent, and why.

This is Convolver's own **Bypass** (the host's bypass button where it uses
it). A host that takes the effect out of the signal path altogether, such as
switching it off or offline, may route the track's audio around Convolver,
unfiltered, to its outputs; Convolver cannot prevent that. With a crossover,
check in the host which kind of bypass its button uses before relying on it.

VST3 saves bypass with the filter. Audio Unit and LV2 hosts save and restore
the bypass switch themselves (in LV2 it is the `enabled` control), so loading
a preset leaves the switch as it is.

## Replacing a filter

Loading a preset while audio plays prepares the new filter in the background,
lets it run for the latency (none by default), then crossfades to it
over 5.3 ms (256 samples at 48 kHz). The new
filter starts with no history, so it cannot filter audio that played before
it was loaded. When the host stops and restarts processing, a pending filter
is installed at once.

A preset, or an undo, that holds the filter already playing, with Latency
unchanged, and changes only Gain, Mix or the Gain mode keeps the filter and
what it is playing: the new settings ramp in over 1.3 ms and the reverb tail
rings on. A different Latency still rebuilds the processing and starts the
filter afresh. Choosing the playing filter's file again, in the VST3 or
Audio Unit window or through an LV2 host's file choice, keeps it the same
way, unless the file's contents have changed. Reopening a
project, or a host stopping and restarting the plug-in, starts the filter
afresh.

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

## Host notes

What sets particular hosts apart, gathered here from the rest of this
guide, which explains each point where it applies. The hosts the project
has tried, and with which version, are on the
[status page](../project/status.md).

### Audacity

- Audacity sets up the plug-in at 44.1 kHz until it first plays, and
  starts it briefly at 44.1 kHz after a parameter edit, whatever the
  project's rate. A filter chosen before playback waits until the host
  plays; a configuration list needs one playback first, and loads by
  itself then if Convolver's window is open
  ([loading a filter](#loading-a-filter)).
- Audacity 4 plays real-time effects at its *Audio setup › Audio settings ›
  Default sample rate* (44100 Hz unless changed), which can differ from the
  rate it exports at: set it to the filter's rate
  ([status and the Convolver log](#status-and-the-convolver-log)).
- Its real-time effects window shows a separate copy of the plug-in, which
  can read Waiting for host or Mismatch while the copy that plays is fine. Trust the
  log: the copy that plays logs `Started at` with its rate
  ([status and the Convolver log](#status-and-the-convolver-log)).
- Audacity 4.0.2 cannot be told that the project has changed, so Convolver
  shows it a change of Latency that keeps its value, and Audacity stores
  the new filter ([Convolver's window](plugin-window.md#what-the-window-shows)).

- Step by step: [use Convolver in Audacity](audacity.md).

### GarageBand

- GarageBand runs an effect on a mono track with one channel: put a stereo
  filter on a stereo track; the window's refusal note says so
  ([Convolver's window](plugin-window.md)).
- It runs plug-ins in Apple's separate plug-in process and in a sandbox,
  so the log file is inside its own container; the system log has the same
  lines ([status and the Convolver log](#status-and-the-convolver-log)).
- It starts the plug-in before restoring the project, so the log lists the
  settings when the plug-in starts and again when they are restored
  ([settings](#settings)).
- Its plug-in button opens Convolver's window, which replaces the generic
  controls.

### REAPER

- REAPER gives the VST3 plug-in as many inputs as the track has channels:
  a 2→6 crossover on a six-channel track reads inputs 1 and 2 and ignores
  the rest ([channels](#channels)).
- It starts the plug-in on stereo buses before giving it the track's
  channels, and offers every instance 64 channels each way first; the log
  lists that offer as declined, not as a problem
  ([status and the Convolver log](#status-and-the-convolver-log)).

### Ardour

Tried with Ardour 8.4 and 9.0. What Convolver gets in Ardour depends on the
track's **Pin Mode**. A track added in Ardour's window is **Strict-I/O**
by default (the preference **Use 'Strict-I/O' for new tracks or busses**)
unless you choose **Flexible-I/O** as its Pin Mode in the Add Track
dialog, or untick **Strict I/O** in the menu of the track's name button in
the mixer before adding Convolver. The Convolver log's `Started at` line
names the channels Ardour gave it
([Status and the Convolver log](#status-and-the-convolver-log)).

- **Strict-I/O track (Ardour's default).** Ardour keeps the track's channel
  count through its plug-ins, so Convolver gets as many outputs as the
  track has inputs. A mono filter on a mono track and a stereo filter on a
  stereo track play, in the VST3 and the LV2 plug-in, and so does a mono
  filter on a stereo track, on each channel. With the VST3 on a
  mono track, Ardour 9's log first says `The host offered 0 input and
  0 output channels; Convolver takes 1 to 8 of each, so it declined.`;
  the `Started at` line after it, ending `1 out`, is what plays. A filter with more
  outputs than inputs, such as a 2→6 crossover, cannot play on such a
  track: use a Flexible-I/O track and the LV2 plug-in.
- **Flexible-I/O track, LV2 plug-in.** Add the
  [layout](#lv2-channel-layouts) that matches the filter, such as 1→1 for
  mono or 2→6 for a crossover, and choose the filter with its
  [Filter parameter](#lv2-filter-files). The mono, stereo and 2→6 layouts
  play as they do elsewhere.
- **Flexible-I/O track, VST3 plug-in.** Ardour gives the VST3 plug-in 2
  inputs and 2 outputs whatever the track has, feeding a mono track's
  channel to both inputs. A mono filter plays on each of the two channels,
  so it filters a mono track's audio too. On a mono track,
  Ardour 9 first asks for one channel, but the request reaches Convolver as
  a layout with no channels and the log says `The host offered 0 input
  and 0 output channels; Convolver takes 1 to 8 of each, so it declined.`;
  the `Started at` line after it names the channels that play. A filter with other outputs, such
  as a 2→6 crossover, plays silence, because Convolver still gets only 2
  outputs: use the LV2 plug-in for it.
- **Settings.** Ardour leaves Gain mode and Latency out of its own controls
  for the VST3 plug-in, because they cannot be automated; Gain and Mix are
  there. On macOS and Windows, Convolver's window has all four. On Linux the VST3 plug-in has no window, so Ardour's
  controls cannot change those two: they keep what the plug-in's saved
  state or preset gives them, or their defaults. Ardour shows all four of
  the LV2 plug-in's settings by name.
- **Which to use.** On Linux, use the LV2 plug-in for a crossover or to
  reach every setting. Convolver's macOS and Windows packages have no LV2
  plug-in, and its VST3 plug-in cannot play a crossover in Ardour.

## LV2 channel layouts

An LV2 plug-in's inputs and outputs are fixed, so each layout is its own
plug-in: 1→1, 2→2, 1→2, 2→4, 2→6, 2→8, 6→6 and 8→8. Choose the one whose
counts match your filter; [`convolver-preset`](presets.md) says which. One with
the filter's outputs and more inputs also plays it, reading the first inputs
([channels](#channels)). Their
URIs are `https://github.com/jrp2014/convolver/lv2#discrete-N-M`.

## LV2 ports

| Index | Symbol | Kind | Meaning |
| --- | --- | --- | --- |
| 0 | `enabled` | Control input | 1 processes, 0 bypasses (a 1.3 ms fade) |
| 1 | `latency` | Control output | The latency that plays, in frames (the Latency setting); hosts show it as Reported latency |
| 2 | `status` | Control output | 0 Active, 1 No filter, 2 Load failed, 3 Loading, 4 Audio fault |
| 3… | `in_1` … `in_N` | Audio input | Input channels in order |
| then | `out_1` … `out_M` | Audio output | Output channels in order |
| then | `control` | Atom input | The host sets or asks for the filter file |
| then | `notify` | Atom output | Names the file that plays |
| then | `gain` | Control input | Gain, −100 to +24 dB (default 0) |
| then | `mix` | Control input | Mix, 0 to 100% (default 100) |
| then | `latency_frames` | Control input | Latency, one of 0, 64, 128, 256, 512, 1024, 2048 and 4096 frames (default 0); another value counts as the nearest |
| last | `gain_mode` | Control input | Gain mode: 0 Manual, 1 Auto (Estimated), 2 Clip-safe (Static) (default 0) |

Load failed stays shown until a filter loads successfully, also after the
host reactivates the plug-in. It also shows for a kept filter that does not
fit the session's rate or channels (Mismatch in the other formats), which
plays silence. Loading is shown while the newest file choice
is being loaded. While a new Latency is applied or the estimate is
found, the filter plays on and the port stays at Active; the host's log
says so (`Latency 256 frames chosen; the plug-in keeps 0 frames while a
processor for it is built.`, `Finding the filter's estimate for
Estimated; ...`) and then what happened.

The plug-in needs the host's `urid:map` feature, and the host's worker thread
to load files. It writes messages through the host's log, or to standard
error if the host has none. Hosts that cannot hand it a feature list (such as
lilv's `lv2apply`) cannot load it.

## LV2 filter files

The LV2 plug-in has one parameter, **Filter**
(`https://github.com/jrp2014/convolver/lv2#filter`, a path). Hosts that show
LV2 file parameters, such as Ardour and Jalv, give it a file chooser: choose
the IR file, `.cfg` or configuration list you would pass to the
[command-line tool](command-line.md). The file is read for the plug-in's
sample rate and channel counts, as a list's entry is chosen by the
command-line tool, except that a filter with fewer inputs than the plug-in
has also fits ([channels](#channels)); nothing is resampled.

The file is loaded on the host's worker thread, so audio carries on
meanwhile: the status port shows Loading, then Active once the new filter
plays (fading in, or starting at once if no audio has played yet). If you
choose several files quickly, only the newest is loaded; one that was still
being loaded when you chose another is never heard, and if it fails, its
failure is not reported either. The plug-in tells the host which file plays,
so the chooser shows the right file after a failed load and when the session
is reopened.

A file that cannot be used (missing, unreadable, another sample rate, other
channel counts, or a path longer than 4096 bytes) is refused like a preset
that does not fit ([when a filter does not fit](#when-a-filter-does-not-fit)):
the status shows Load failed, the log explains what is wrong and what to
change, and a working filter keeps playing and is still the one saved. A host
without a worker thread cannot load files: the status shows Load failed at
once and the log says why; presets and saved sessions still work there. If no
filter was playing, the plug-in falls silent at once, as for any first filter
that cannot be used.

**Resetting.** A host that restores a state or preset holding none of
Convolver's settings (only control values, or nothing at all) resets the
plug-in, as LV2 requires: the filter and its file are dropped, any failure is
cleared, a file still loading is abandoned, and the plug-in plays as if no
filter had been loaded.

**Saved sessions.** The session saves the whole filter, as for a preset, and
also the path of the file it came from (made relative to the session folder
when the host supports that, so the folder can move). Reopening uses the saved
filter, so the session sounds the same after the file changes or disappears;
only if the saved filter cannot be used does it load the file again.

**PipeWire.** PipeWire's `filter-chain` (1.6.2 or later) starts the plug-in
with a file path alone, which is how to filter everything a Linux computer
plays ([system-wide filtering with PipeWire](pipewire.md)).

<a id="projects-from-earlier-previews"></a>

## Projects from earlier versions

Nothing yet promises that a project or preset saved by one version opens
in another ([old and new versions](presets.md#old-and-new-versions)).
So far every published preview's projects open in this one, with the
differences and the one exception below:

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
  shortened ([size limit](#when-a-filter-does-not-fit)). Shorten its
  impulse responses and load it again, or keep the earlier version for
  that project: saving the project after the refusal keeps no filter.
- **LV2 sessions** saved before the controls existed open at the default
  settings.

A project saved by this version may not open in an earlier one:

- A project or preset that holds a preset's own name opens only in this
  version of Convolver or later: the previews up to 0.18.29 refuse it as
  saved by a newer version. Projects and presets without one still open in
  those previews.
- In VST3, every published preview from 0.13 on reads the saved settings.
  The first preview, 0.12.12, had no Latency 0, so it refuses a project
  saved at Latency 0 (the default) as damaged, plays silence and says so in
  the log; a build from before the settings existed refuses any such
  project as a newer state.
- A project saved with Gain mode Estimated or Clip-safe needs a build with
  the Gain mode: earlier VST3 builds refuse it as a newer state. The Audio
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
