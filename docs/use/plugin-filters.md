<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Loading a filter in the plug-ins

[Using Convolver](README.md) · [How the plug-ins behave](plugins.md)

For anyone loading a filter into Convolver in a plug-in host: what each way
of loading reads, how a configuration list chooses its entry, what plays
when a filter does not fit the host, and how a new filter replaces the one
playing.

**In short:**

- Choose the filter file itself (an IR file, a `.cfg` or a configuration
  list) in Convolver's window (the Audio Unit and the VST® 3 plug-in) or,
  for LV2, in the host's file chooser; or
  load a Convolver preset from the host's preset menu. The project keeps a
  copy of the whole filter, so moving or deleting the file afterwards
  changes nothing.
- A configuration list is kept whole: each time the host starts the
  plug-in, it plays the entry for the host's sample rate and channels.
- A filter that does not fit the host never plays unfiltered audio in its
  place. A first filter that fails to load plays silence; a file chosen in
  the window that does not fit is refused while another filter plays; and
  a kept filter that does not fit plays silence until the host's settings
  suit it.
- In the window on macOS and Windows, a left and a right IR file load
  together as one filter, a folder with a file for each sample rate loads as
  one list, and **Previous** and **Next** go through the filters in a folder.
- A project holds at most 64 MiB of filter, about 2.9 minutes of a stereo
  filter at 48 kHz; a larger filter is refused when it is loaded.
- A filter loaded during playback takes over without a gap, after at most
  3 seconds; the old one plays until then.

Contents: [loading a filter](#loading-a-filter) ·
[a preset in the window](#a-preset-in-the-window) ·
[configuration lists](#configuration-lists) ·
[a folder of sample rates](#a-folder-of-sample-rates) ·
[a left and a right file](#a-left-and-a-right-file) ·
[stepping through a folder](#stepping-through-a-folder) ·
[when a filter does not fit](#when-a-filter-does-not-fit) ·
[replacing a filter](#replacing-a-filter)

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
| **Choose Filter**, or dropping the file, in [Convolver's window](plugin-window.md) | The Audio Unit and the VST3 plug-in (in the [window on Linux](plugin-window.md#on-linux), **Choose Filter…** only) | An IR file, a `.cfg` or a configuration list, or a Convolver `.vstpreset` ([a preset in the window](#a-preset-in-the-window)); on macOS and Windows also [a left and a right file](#a-left-and-a-right-file) together, or [a folder of sample rates](#a-folder-of-sample-rates); with at least its inputs ([channels](plugins.md#channels)); not an `.aupreset` or LV2 preset |
| The host's file chooser for the **Filter** parameter | LV2, in hosts that show it ([LV2 filter files](plugin-lv2.md#lv2-filter-files)) | An IR file, a `.cfg` or a configuration list, with at least its inputs ([channels](plugins.md#channels)) |
| The host's preset menu ("Load Preset…" or its preset browser) | Every format | Convolver's preset in that format: `.vstpreset` (VST3), `.aupreset` (Audio Unit) or a `NAME.preset.lv2` folder (LV2), with at least its inputs ([channels](plugins.md#channels)) |
| A saved project | Every format | The filter and settings saved in it |

### A preset in the window

**Choose File…** and dropping a file in Convolver's window also open a Convolver
`.vstpreset`, in the Audio Unit as well as the VST3 plug-in, from any
folder: nothing has to be installed or imported first. It loads as the
host's preset menu loads it. Its filter must suit the host's rate and
channels as any preset's must, and the Gain, Gain mode, Mix and Latency
saved in it apply too; the host is told, so its controls and the saved project show
them. A preset made by `convolver-preset` holds only a filter and leaves
the settings as they are, except that one far too loud for the default Gain
is turned down as a file is
([details](plugin-settings.md#a-file-that-would-play-far-too-loud)). A preset a host saved at the default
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
presets. A preset is needed where the plug-in shows no window (the VST3
plug-in on a Linux computer with neither Qt 6 nor GTK 4), and in an LV2
host with no file chooser. In
Audacity 4.0.2 (VST3, on macOS) both routes are checked: its preset menu,
and the window, where a filter chosen with Choose File… was kept for exports and
saved projects and one chosen from the recent files for an export
([in Audacity](audacity.md)).

The filter is prepared away from the audio, then installed. A filter loaded
before any audio plays starts at once; one loaded during playback takes over
a moment later, without a gap
([replacing a filter](#replacing-a-filter)).

**When a chosen file is checked.** In the Audio Unit and the VST3 plug-in:

- **While the host plays audio through the plug-in,** a chosen file is
  checked at once against the host's sample rate and channels; one that
  does not fit is refused and the working filter keeps playing.
- **Before the host has played, or while it has stopped the plug-in**
  (some hosts keep it running after the transport stops), the host may not
  have given its real rate yet: Audacity sets up the plug-in at 44.1 kHz
  until it first plays, whatever the project's rate. An IR file, `.cfg` or
  configuration list is then kept, saved with the project, and checked
  when the host plays audio through the plug-in; a list then plays its
  entry for the host's rate and channels. (A four-channel file marked as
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

When you choose a list from disk, Convolver checks each sample rate it names
and each input and output count from 1 to 16. For each combination it keeps the
entry the [command-line tool](command-line.md) would choose, with the plug-in's
own [channels](plugins.md#channels) rule (fewer inputs than the host gives) and
the default routings (a mono IR file on each channel, a four-channel IR file as
true stereo unless marked as Ambisonics B-format). When several entries fit
equally well, the first wins. Every file the list names must be there, but
an unused `.cfg` can name missing IR files. Each time the host starts the plug-in,
it plays the entry for the host's rate and channels. The Convolver log (for
LV2, the host's log) and the window's **Technical details** (List entry) say
which entry plays. It does not matter whether the host has played yet when you
choose the list: the entry is chosen when it starts.

**Reopening a project and reloading a list.** A saved project keeps the entries
it already holds. In every format, choosing the source list again, or
using Auto-Reload in VST3 and the Audio Unit, can now include entries
with 9 to 16 channels, even on a stereo track. Supply the IR files those entries need.
If the whole list exceeds the 64 MiB
[limit](#when-a-filter-does-not-fit), make a shorter list or choose just
the filter you need.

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
Technical details as the List entry. Where the plug-in shows no window, load
`first-use-formats.vstpreset` beside it, the same list as a preset
([a whole list](presets.md#make-a-preset)). The folder's `input.wav` and `expected.wav`
are at 96 kHz; the stereo and crossover folders hold the 48 kHz ones.

With Auto-Reload on, an edit to any file the list names, or to an IR of an
entry it keeps, reloads the whole list
([Auto-Reload](plugin-window.md#what-the-window-shows)).

If no entry suits the host, the plug-in plays silence and Status reads
Mismatch; the message lists the entries and says which host setting would
play one ([when a filter does not fit](#when-a-filter-does-not-fit)). A list
is refused when it is chosen if a file it names is missing or unreadable, if
an entry that could play has a missing or unreadable IR file, if no entry
fits the plug-in's channel limits, or if the list keeps more than 256
entries. If Convolver reports that the list changed while it was read, wait
for edits to the list and its files to finish, then choose it again. A list
that keeps a single entry is saved as that filter. Convolver 1.0 and earlier
refuse a project or preset holding a whole list, as saved by a newer version.

### A folder of sample rates

**In short:** a folder that holds one filter at several sample rates loads as
one configuration list, with no list to write.

In the window on macOS or Windows, drop the folder on the window, or choose
**Choose Filter** > **Choose Folder of Rates…**. From then on it is a
[configuration list](#configuration-lists) of the files in it: the entry for
the host's sample rate plays, and the project keeps them all. The line under
the name says which plays (`48000 Hz, 1 of 4 rates`), and **Rates in this
list**, in Details, has a line for each file with its rate, channels and
length. Convolver writes nothing in the folder.

Convolver takes the folder's configuration list if it has one, otherwise its
`.cfg` files, otherwise its IR files, a left and a right file as one. It does
not look in the folders inside it. The files' names may differ only in the
sample rate, written in any usual way (`Hall 44k.wav`, `Hall 48000 Hz.wav`):

- A folder with **several filters** is refused, and what plays plays on. The
  message names them and offers **Step Through Them**, which loads the first
  that suits the track ([stepping through a folder](#stepping-through-a-folder)).
- A folder with **two files for the same rate and channels**, a file that
  cannot be read, or one side of a pair without the other is refused, naming
  the files.

**Reload** reads the folder again, so it finds a file you have added.
Auto-Reload watches the files already loaded.

### A left and a right file

**In short:** a reverb that comes as two files, one for each side, loads as
one filter without a `.cfg`.

In the window on macOS or Windows, drop both files together, or select both in
**Choose File…**. The name then shows both sides: `Hall (L + R).wav`.

- **Two mono files** play as a stereo IR file: the left one on the left
  channel, the right one on the right.
- **Two stereo files** play as true stereo: the left one holds what the left
  input sends to both outputs, the right one what the right input sends
  ([mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files)).

The two must have the same sample rate and channel count; the shorter one is
followed by silence. The names say which side is which: a name that ends in `L`
or `R`, or `left` or `right` (`Hall L.wav`, `hall_right.wav`), with or without
a sample rate after it. Convolver asks when something is left open:

| Question | When | Answers |
| --- | --- | --- |
| **Which file is the left side?** | The two names do not say | Either file. Neither is suggested |
| **Use both files of this pair?** | You chose one side, the other is beside it and the track is stereo | **Use Both**, or **Only This File** |
| **Play one side on both channels?** | You chose a mono file whose name says it is one side, and the matching other side is not beside it, or the track is not stereo | **Play on Both Channels** (**Every Channel** on a track with more than two) |

**Cancel** loads nothing, and what plays plays on. A mono file whose name says
no side plays on every channel without a question. More than two files, or a
folder with a file, are refused together: choose one filter at a time. Four
separate mono files of a true-stereo reverb still need a
[`.cfg`](configuration.md#mono-and-true-stereo-ir-files).

### Stepping through a folder

**In short:** **Previous** and **Next**, the two arrows beside **Choose
Filter**, load the other filters in the folder of the one that plays, one by
one.

They are in the window on macOS and Windows, and in its **Choose Filter** menu
as **Previous Filter File** and **Next Filter File**. They go through the
files of the same kind (IR files, `.cfg` files, configuration lists or
presets) in the order of their names, and round again at the end. A left and a
right file count as one. After a step, the end of the line under the name says
where you are: `5 of 24 in Reverbs · 2 skipped`.

- **Skipped** files do not suit the track: another sample rate, or too many
  channels, or one mono side without the other. Hold the pointer over the
  note to see which and why.
- **A damaged file is not skipped.** The window says what is wrong with it, the
  filter before it plays on, and the next press goes past it.
- **Recent Filters** keeps one entry for a run of steps: the last one.
- **The arrows are dimmed**, and say why, with no filter loaded, with a folder of
  sample rates (its files are one filter), and after reopening a project,
  which keeps the filter but not the folder it came from: choose a file again.
  A program that keeps plug-ins in a sandbox may not let Convolver read the
  other files in a folder; the window then says so.

Each step loads a file as **Choose File…** does, so it takes over
[without a gap](#replacing-a-filter), and a reverb that is
[far too loud](plugin-settings.md#a-file-that-would-play-far-too-loud) sets
Gain mode to Auto in the same way.

## When a filter does not fit

**To make a filter that does not fit play** (Status reads Mismatch, or the
window says why it refused the file), do one of these:

- Set the project or host to the filter's sample rate, and give the track
  the filter's channels.
- Choose a filter made for the host's rate and the track's channels; make
  one with your design program, since Convolver never resamples.
- Choose a [configuration list](#configuration-lists) with a filter for
  each rate you use, so the right one plays whatever the host's settings.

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
| No filter loaded yet, equal input and output counts | The input, after the latency, at the level Gain and Mix give it: unchanged at their defaults or with bypass on ([settings](plugin-settings.md#settings)) |
| No filter loaded yet, different counts | Silence |
| The host gives more inputs than the filter needs, and the outputs match | The filter, from a preset, a saved project or a chosen file, reading the first inputs; the rest are ignored ([channels](plugins.md#channels)) |
| The first filter does not fit, or its preset is damaged | Silence, in bypass and at any Mix too ([bypass](plugin-settings.md#bypass)). A filter that does not fit is kept and saved with the project: it plays when the host next starts the plug-in at its rate and with its channels. A configuration list with no entry for the host is kept whole the same way, and plays its entry for the host's settings when one fits |
| A file chosen in Convolver's window does not fit while another filter is playing | The working filter, unchanged; the project keeps saving it, and keeps it when the host restarts the plug-in, even with settings that fit the refused filter |
| A preset or project from the host does not fit while another filter is playing | The new filter is kept and saved, and plays silence until the host's settings suit it, as for a first filter (in LV2, until the session is opened at its rate and with its channels) |
| The filter is too large to save with the project | Refused in every format: silence for a first filter, with no dry signal ([bypass](plugin-settings.md#bypass)), otherwise the working filter |

**Size limit.** The host saves the whole filter in the project, and
Convolver can save at most 64 MiB in it, of which 4 KiB is kept for its
settings and a preset name: just under 16,776,192 samples counting every
impulse response in the filter together: a stereo filter with one impulse
response per channel can be about 2.9 minutes long at 48 kHz (for a
project saved by a preview up to 0.19 near its own limit, see
[projects from earlier versions](plugins.md#projects-from-earlier-versions)). A larger filter is refused when it is loaded,
with the reason in Status and the log, so a project never plays a filter it
could not save. Impulse responses with 16-bit samples
take half the room and with 24-bit samples three quarters, so more of them
fit; a project that needs this opens in this version of Convolver or later.
Filters [in one preset](presets.md#two-or-more-filters-in-one-preset) share the
64 MiB. Shorten the impulse responses (the end of a long one is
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
  with no entry for the host's rate and channels is treated the same way
  as a single filter that does not fit: refused in the one case above,
  otherwise kept whole until the host's settings suit one of its entries.
- **LV2** keeps the filter too, and `status` shows Mismatch, with the
  reason in the host's log. An LV2 plug-in's rate and channels are fixed
  for the session, so it plays silence until you choose a filter that fits or
  open the session at the kept filter's rate; for other channels, use the
  Convolver plug-in with the filter's counts. Saving in between keeps the
  filter.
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
  line what is wrong, and the [Convolver log](plugin-status.md#the-convolver-log)
  explains it in full.
- **LV2:** a Filter parameter choice that does not fit is refused (the
  `status` output shows Load failed when no earlier filter is kept); a
  restored session or preset whose filter does not fit is kept as Mismatch,
  and the host's log explains what differs and what to change.

## Replacing a filter

When you load a filter or preset while audio plays, the old filter plays on
until the new one is ready, and then the two crossfade over 5.3 ms, with no
gap or drop in the sound.

**How long it takes.** The new filter first has to hear the music, silently,
for as long as the filter itself lasts, and at most 3 seconds. A room
correction of 65,536 taps at 44.1 kHz takes over after 1.5 seconds. A reverb
longer than 3 seconds starts then, and the rest of its tail fills in. The
[Convolver log](plugin-status.md#the-convolver-log) says how long the wait is
("The new filter plays in 1.5 s"). Meanwhile:

- The window already names the new filter, and saving the project saves it.
- Loading another filter replaces the one waiting, and the wait starts again.
  So while you save a design several times in quick succession, the old filter
  plays until you pause.
- Gain, Mix and Bypass act on what you hear at once. Settings that come with
  a preset start with its filter. In LV2 the host sets them itself: a lower
  Gain is heard at once, and a higher one or a new Mix only with the new
  filter.
- Changing Gain mode never makes the old filter louder.
- Both filters run, so Convolver takes more processor time.

Silence in the track just before counts as heard, so after a long enough
pause there is no wait. Nor is there one when no filter is heard (the first
one failed to load), when the host stops and starts processing, or when it
opens a project.

A preset, or an undo, that holds the filter already playing, with Latency
unchanged, and changes only Gain, Mix or the Gain mode keeps the filter and
what it is playing: the new settings ramp in over 1.3 ms and the reverb tail
rings on. A different Latency still rebuilds the processing and starts the
filter afresh. Choosing the playing filter's file again, in the VST3 or
Audio Unit window or through an LV2 host's file choice, keeps it the same
way, unless the file's contents have changed. Reopening a
project, or a host stopping and restarting the plug-in, starts the filter
afresh.

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
