<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Plug-in presets

[Using Convolver](README.md) · [How the plug-ins behave](plugins.md) ·
[Configuration files](configuration.md)

For anyone who wants a preset of their own filter, for a plug-in without a
window or for a host's preset library. You will make a preset from an IR or
`.cfg` with `convolver-preset` and load it in your host.

**In short:**

- You do not need a preset to use a filter. The ordinary way is to choose
  the IR file, `.cfg` or configuration list itself, from any folder, with
  **Choose Filter** in [Convolver's window](plugin-window.md) (the
  Audio Unit and the VST® 3 plug-in) or the host's file chooser
  (LV2, in hosts that show it), then save the project
  ([your first sound in a host](first-sound-in-a-host.md)).
- A **preset** is the same filter in the host's preset format, loaded from
  the host's preset menu. You need one where the plug-in shows no window
  (the VST3 plug-in on a Linux computer with neither Qt 6 nor GTK 4), in
  an LV2 host with no file chooser,
  or to keep filters in the host's preset library. `convolver-preset` makes
  one from an impulse response (IR), a [`.cfg`](configuration.md) or a
  configuration list.
- The name you give the new file picks the format: `room.vstpreset` (VST3),
  `room.aupreset` (Audio Unit) or `room.preset.lv2` (an LV2 preset folder).
  Name several to make them all at once:
  `convolver-preset room.cfg room.vstpreset room.aupreset room.preset.lv2`.
- The filter itself is copied into the preset, so the preset keeps working when
  the original WAV and `.cfg` files move or are deleted. All three formats carry
  the same bytes, so the filter sounds the same in every format.
- A preset must match the host's sample rate. A **mono filter** (one input
  and one output, such as a mono reverb IR) plays separately on each channel
  of a track with as many outputs as inputs, so a stereo track needs no
  stereo copy of it. Any other filter must have the host's number of
  outputs and no more inputs than the host gives (extra inputs are ignored);
  [channels](plugins.md#channels) has the rules for crossovers and other
  layouts. A plug-in that
  cannot use a preset as its first filter plays **silence** rather than passing
  unfiltered audio to your speakers; [when a filter does not fit](plugin-filters.md#when-a-filter-does-not-fit)
  says how each format reports it.
- `convolver-vst3-preset`, the tool's older name, has been removed: use
  `convolver-preset` with the same arguments, naming the output `.vstpreset`
  (it chooses the format from the extension).

Contents: [make a preset](#make-a-preset) ·
[two or more filters in one preset](#two-or-more-filters-in-one-preset) · [convert a VST3 preset](#convert-a-vst3-preset) ·
[load it in a host](#load-it-in-a-host) · [save one in your host](#save-one-in-your-host) ·
[preset folders](#preset-folders) ·
[when a preset does not fit](#when-a-preset-does-not-fit) ·
[messages](#messages) · [old and new versions](#old-and-new-versions)

## Make a preset

Packages have `convolver-preset` in `bin/`. A source build makes it
beside `convolver` (`build/convolver-preset`, or in `build/Release/` with Visual
Studio).

```sh
convolver-preset room.cfg room.vstpreset
convolver-preset room.cfg room.vstpreset room.aupreset room.preset.lv2
convolver-preset --name "Living room" impulse.wav living.aupreset
```

- **Input:** anything `convolver --filter` accepts: an IR file used directly (as
  many outputs as inputs, input *c* to output *c*), a `.cfg`, or a configuration
  list. Relative paths in a `.cfg` are read from the `.cfg`'s folder, as always.
- **Lists:** `--sample-rate HZ`, `--input-channels N` and `--output-channels N`,
  before or after the file names, choose the first matching entry, as the CLI
  does.
  Without them the first entry is used. Choose the entry that matches your
  host's sample rate and channel counts. For a stereo room correction made
  at two rates and named in `room.txt`, make one preset for each rate:

  ```sh
  convolver-preset --sample-rate 44100 --input-channels 2 room.txt room-44100.vstpreset
  convolver-preset --sample-rate 48000 --input-channels 2 room.txt room-48000.vstpreset
  ```

  A preset made this way holds one filter, so it plays only at its own
  rate.
- **A whole list:** `--whole-list` keeps every entry a plug-in could play, as
  choosing the list in Convolver's window does, so that one preset plays the
  entry for the host's sample rate and channels
  ([configuration lists](plugin-filters.md#configuration-lists)):

  ```sh
  convolver-preset --whole-list room.txt room.vstpreset room.aupreset
  ```

  It is not for an LV2 preset, whose plug-in has fixed channel counts, nor
  together with the options that choose an entry. With an IR file or a `.cfg`
  it changes nothing. A `.vstpreset` a host saved from a list holds the whole
  list too, and converts to an `.aupreset` but not to an LV2 preset. Convolver
  1.0 and earlier refuse such a preset.
- **Name:** `--name` sets the preset's name. Hosts show it for AU and LV2
  presets, and every format stores it with the filter, so Convolver's window
  shows it as the heading once the preset is loaded (`Stereo echo`). Without
  it, the file name of the first AU or LV2 output is used (`room.preset.lv2`
  gives `room`, `Concert.preset.aupreset` gives `Concert.preset`), or, with
  only `.vstpreset` outputs, the first one's (`Stereo echo.vstpreset` gives
  `Stereo echo`). Hosts list a `.vstpreset`
  by its file name. A preset keeps at most 200 bytes of name (plain
  English letters, digits, spaces and punctuation take one byte each,
  letters of other scripts two to four), without control characters: a
  longer or unstorable `--name` is refused for every format, and nothing is
  written. A name taken from a `.vstpreset` file name, or a longer one taken
  from an AU or LV2 file name, is not saved with the filter,
  and the window shows the filter file's name. Presets with a name open only in
  this version of Convolver or later: the previews up to 0.18.29 refuse
  them as made by a newer version.
- **Filter name:** a `.vstpreset` and an `.aupreset` also keep the name of the file you made it
  from, with its extension but not its folder (`Living room 48k.cfg`), as
  a saved project does for a file chosen in the window. A host
  that gives the plug-in this part of the preset, as Steinberg's own preset
  code does, then shows the name in the VST3 window's file details after
  the preset is loaded and after the project is reopened, as REAPER does. Converting a `.vstpreset` keeps its name while the name still
  belongs to that filter. `--name` does not change it.
- **Help:** `convolver-preset --help` (or `-h`) lists these options and the
  preset formats; `convolver-preset --version` gives its version.
- **New files only:** every output must be a new path. If any output cannot be
  written (it exists, its format is unknown, or the filter does not fit that
  format), the tool writes nothing and explains why. Remove or rename the old
  file first. If writing stops part-way, on a full disk for example, it
  removes the presets it made in that run, including the unfinished one, so
  the same command works once the problem is fixed; it names any it could
  not remove.

Routing works as in any `.cfg`. For example, one input forked to two outputs
(a mono IR feeding both speakers) is a 1-input, 2-output filter:

```text
48000 1 2 0
0
0 0
mono-ir.wav
0
0
0 1
```

It makes a VST3 or AU preset for a plug-in with one input and two outputs, and
an LV2 preset for the `discrete-1-2` LV2 plug-in.

## <a id="two-filters-in-one-preset"></a>Two or more filters in one preset

One preset can hold two to eight filters to compare, such as a correction and
the one it replaces:

```sh
convolver-preset --bank --slot A=reference.cfg --slot B=corrected.cfg --name "Living room" comparison.vstpreset
```

The plug-in plays the first filter given and keeps the second ready beside
it, so both take processor time. More than two take only memory until you
switch to them. Switch with the host's **Filter Slot** control, in LV2 too, or
in Convolver's window, where you can also add filters without a preset
([compare two filters by ear](compare-two-filters.md)).

- **Level:** the louder filters are turned down until all are equally loud
  for pink noise, a test sound with the balance of music, so that neither
  seems better only because it is louder. A preset of one filter alone plays
  it at its own level.
- **Slots:** `--slot` takes a letter from A to H and a file, once for each
  filter, two to eight times. The file is anything [make a preset](#make-a-preset) accepts, or a
  `.vstpreset` that holds one filter, of which the filter and its name are
  used and not its settings. That includes a preset saved after removing
  all but one filter from a comparison. `--sample-rate`, `--input-channels` and
  `--output-channels` choose the entry of each list.
- **All must fit the same track:** the same sample rate and the same
  channels, except that a mono filter fits beside any with as many inputs as
  outputs. In an LV2 preset all must fit one LV2 plug-in.
- **Choose Filter** in the window replaces the filter that plays, and the
  others stay. To go back to one filter alone, remove the others in the window,
  or load a preset that holds one.
- **Older versions:** Convolver 1.5.0 and earlier refuse such a preset, and
  a project saved with one, as made by a newer version. Convolver 1.6 and
  earlier refuse one with more than two filters.

## Convert a VST3 preset

Give an existing `.vstpreset` as the input to make the other formats from it,
even after its original files are gone:

```sh
convolver-preset room.vstpreset room.aupreset room.preset.lv2
```

The conversion keeps a single filter, a [comparison of up to eight
filters](#two-or-more-filters-in-one-preset) or a whole configuration list.
A whole list can go into an `.aupreset`. For LV2,
[choose one entry](#make-a-preset) from the original list instead.
The new preset takes its name from `--name` or the output file name.

A host can save its own data alongside Convolver's in a `.vstpreset`.
Convolver reads its part and refuses presets for other plug-ins. If the host
saved [plug-in settings](plugin-settings.md#settings), a new `.vstpreset`
applies them. An Audio Unit or LV2 preset carries them too, but those
plug-ins keep their own settings. Check Gain and Match loudness before
playing at full volume.

## Load it in a host

- **VST3:** load the `.vstpreset` from the host's preset menu ("Load
  Preset…", or the preset browser; in REAPER, the **+** button beside the
  preset menu, then the item that imports a VST preset file). Hosts that
  keep a preset library also list presets saved in their
  [preset folder](#preset-folders).
  **Audacity 4** imports only its own preset files, not `.vstpreset`.
  Instead, copy the presets to the VST3 folder for all users in
  [preset folders](#preset-folders) (this needs an administrator) and
  restart Audacity. They appear in the effect's preset menu under their
  file names, so give each preset its own name,
  such as `room-48000.vstpreset`. This preset menu is checked in Audacity,
  as are Choose File… and the recent files in Convolver's window, which need no copying
  ([in Audacity](audacity.md)). Audacity always runs Convolver with two channels, even on a
  mono track, so use a stereo (2-in, 2-out) or mono filter, and set its playback
  rate to the filter's
  ([the rate a host plays at](plugin-status.md)).
- **VST3 or AU, from Convolver's window:** choose the `.vstpreset` with
  **Choose File…**, or drop it on the window, from any folder; no preset folder,
  import or administrator is needed, and the Audio Unit reads it too
  ([a preset in the window](plugin-filters.md#a-preset-in-the-window)). Its Gain,
  Gain mode, Mix and Latency load with the filter, as from the host's preset menu.
  In Audacity 4 this avoids the preset folder, but it is not yet checked
  in Audacity, so export a few seconds and compare as
  [in Audacity](audacity.md) says.
- **AU:** load the `.aupreset` from the host's preset menu. Logic and
  GarageBand list the user presets in their [preset folder](#preset-folders).
- **LV2:** copy the whole `room.preset.lv2` folder into a
  [folder LV2 hosts scan](#preset-folders), then choose the preset by its
  name in the host's preset list for that plug-in. The folder's name only
  has to end in `.lv2`. LV2 plug-ins have fixed channel counts, so the
  preset belongs to the plug-in whose counts match the filter; the tool
  prints that plug-in's URI. Hosts that show LV2 file parameters, such as
  Ardour and Jalv, can also choose the IR file or `.cfg` directly
  ([LV2 filter files](plugin-lv2.md#lv2-filter-files)).

The preset holds the whole filter, and the host saves the same data in your
project, so the project keeps working after the original WAV and `.cfg` files
are moved or deleted.

**Check it worked:** the tool prints `Created self-contained … preset` and the
path of each file it wrote, and the host plays the filtered sound once the preset is loaded. If the
plug-in plays silence, see [when a preset does not fit](#when-a-preset-does-not-fit).

## Save one in your host

Once a filter plays, the host's own preset menu can save it with
Convolver's Gain, Gain mode, Mix and Latency, as a project does. The saved
preset holds the whole filter, like one made by `convolver-preset`. Where
it goes depends on the host:

- **Logic and GarageBand** save an `.aupreset` from the plug-in window's
  preset menu, in the preset folder for your account
  ([preset folders](#preset-folders)).
- **REAPER** saves to its own preset library from the **+** button beside
  the preset menu. Those presets list in REAPER only.
- **Audacity** saves its own preset files, which only Audacity reads.

To take a filter to another host or computer, make the preset with
`convolver-preset` ([make a preset](#make-a-preset)), or give the other host
the IR file or `.cfg` itself. `convolver-preset` converts a `.vstpreset`,
including one a host saved ([convert a VST3 preset](#convert-a-vst3-preset)),
but not an `.aupreset` or a host's own library.

## Preset folders

A preset loads from any folder through the host's preset menu. These are
the folders where hosts look for presets on their own, to list them in a
preset library. None of them is needed for **Choose File…**.

The VST3 folders follow Steinberg's
[preset locations](https://steinbergmedia.github.io/vst3_dev_portal/pages/Technical+Documentation/Locations+Format/Preset+Locations.html);
hosts differ in which of them they read (Audacity 4 reads only the folder
for all users).

### macOS

| Format | Your account | All users (administrator) |
| --- | --- | --- |
| VST3 | `~/Library/Audio/Presets/Convolver/Convolver/` | `/Library/Audio/Presets/Convolver/Convolver/` |
| AU | `~/Library/Audio/Presets/Convolver/Convolver/` | `/Library/Audio/Presets/Convolver/Convolver/` |

### Windows

| Format | Your account | All users (administrator) |
| --- | --- | --- |
| VST3 | `%USERPROFILE%\Documents\VST3 Presets\Convolver\Convolver\` | `C:\ProgramData\VST3 Presets\Convolver\Convolver\` |

### Linux

| Format | Your account | All users (administrator) |
| --- | --- | --- |
| VST3 | `~/.vst3/presets/Convolver/Convolver/` | `/usr/local/share/vst3/presets/Convolver/Convolver/` or `/usr/share/vst3/presets/Convolver/Convolver/` |
| LV2 | `~/.lv2/` | `/usr/lib/lv2/` |

## When a preset does not fit

Each filter in a preset has a fixed rate and channel counts. For a whole
list, the host settings select the entry. The filter's rate and outputs
must match the host's, and the host must
give at least its inputs: a filter reads the first ones and ignores the rest
([channels](plugins.md#channels)). A preset that does not fit never plays
unfiltered audio in its place. In VST3 and the Audio Unit, a preset loaded
from the host's preset menu is kept even while another filter plays: it
replaces that filter and plays **silence** (Status reads Mismatch) until
the host's rate and channels suit it, so load one made for your project's
settings. [When a filter does not fit](plugin-filters.md#when-a-filter-does-not-fit)
gives every case and how each format reports it.

Presets record channel *counts*, not speaker positions, so a 2-input, 6-output
preset loads on any host arrangement with 2 inputs and 6 outputs.

## Messages

Each message gives the problem, then its cause and the fix on their own lines
([reading Convolver's messages](troubleshooting.md#reading-convolvers-messages)).
The problems, with what lies behind them:

| Problem | Behind it |
| --- | --- |
| `NAME: the preset format is not known from this name` | The format follows the name's ending: `.vstpreset`, `.aupreset` or `.preset.lv2` |
| `NAME already exists` | The tool never replaces a preset: choose a new name, or remove the old one |
| `no LV2 plug-in takes this filter's …` | LV2 has only the [listed layouts](plugin-lv2.md#lv2-channel-layouts). Use the VST3 or AU plug-in, or ask for the layout to be added |
| `the filter is too large to save …` | Projects and presets hold at most 64 MiB of Convolver's data, just under 16,776,192 samples counting every impulse response together ([size limit](plugin-filters.md#when-a-filter-does-not-fit)); a preset or project an earlier version (up to 0.19) saved within 960 samples of its own limit is refused too, and only then does the message say so. Shorten the impulse responses, or render with the CLI |
| `… presets support 1 to 16 input and output channels` | VST3 and AU take up to 16 channels per side. LV2 has [fixed layouts](plugin-lv2.md#lv2-channel-layouts). Use the CLI for wider filters |
| `this VST3 preset belongs to another plug-in` | Only Convolver's own presets can be converted |
| `NAME: … saved by a newer version of Convolver` | The `.vstpreset` came from a later Convolver than this tool. Update Convolver, then convert it again |
| `NAME: it is not a VST3 preset`, `… is damaged` | Only a `.vstpreset` that holds a Convolver filter can be converted: one saved from Convolver's VST3 plug-in, or made by this tool |
| `NAME: a VST3 preset, not a filter …`, `… an Audio Unit preset (.aupreset), not a filter …` | `convolver` and the plug-in windows take an IR file, `.cfg` or configuration list as the filter. Load a `.vstpreset` through the host's preset menu (or Convolver's window, for one whose name ends in `.vstpreset`), and an `.aupreset` through the host's Audio Unit preset menu |
| `--sample-rate, --input-channels and --output-channels cannot choose from a .vstpreset` | Leave out those options. Conversion keeps the filters already in the preset |
| `--whole-list cannot be used with --sample-rate, …` | Those options choose one entry; leave out either them or `--whole-list` |
| `no output preset given` | Add a new preset name after the filter or slots, for example `room.vstpreset` |
| `--bank needs two or more --slot options`, `two --slot options have the same letter` | [Two or more filters in one preset](#two-or-more-filters-in-one-preset) shows the command |
| `filters A and C cannot play on the same track`, `the filters to compare are not for the same sample rate and channels …` | No host plays them all. Choose filters made for the same rate and channels |
| `NAME holds filters to compare already` | Each `--slot` takes a file with one filter |
| `the preset name given with --name is N bytes long; a preset keeps at most 200` | Every preset stores its name with the filter, for Convolver's window. Give a shorter one with `--name` |
| `the preset name given with --name contains control characters`, `… cannot be stored` | Give a plain name, without tabs or line breaks, with `--name` |
| `the preset name (by default the file name) contains control characters`, `… cannot be stored` | AU and LV2 presets store a name, by default the first AU or LV2 file name. Give a plain one with `--name` |
| `cannot create output file NAME` or `cannot create folder NAME`, with a cause such as `The destination already exists.`, `Its folder does not exist.` or `The system denied write access.` | The output must be a new path in a folder that exists and that you can write to; the cause line says which of these failed, and `System detail` gives the system's reason. Nothing from the run is kept, so fix it and run the same command again |
| `cannot create output file NAME` or `cannot create folder NAME`, `Its full path is N characters long, and Windows allows 259 at most for a file.` (247 for a folder) | Windows refuses paths that long ([output safety](command-line.md#output-safety)): choose a shorter name, or a folder with a shorter path |

Problems with the filter itself (a missing IR, a list with no matching entry)
give the same explanations as `convolver`; see
[troubleshooting](troubleshooting.md#filters-and-configurations).

## Old and new versions

- Nothing yet promises that a preset keeps loading in later versions; a
  version that drops old presets says so in its release notes.
  So far, presets made by every published release keep loading in later
  versions of every plug-in, on any arrangement with matching sample rate
  and channel counts. The one exception: a preset or project an earlier
  version (up to 0.19) saved with a filter within 960 samples of the size
  limit is refused, as too large to save
  ([size limit](plugin-filters.md#when-a-filter-does-not-fit)). A recorded speaker
  layout only ever gives a note; it never makes a preset fail.
- A preset made by a newer version that records something an older plug-in
  cannot read is refused by that older plug-in: a filter already playing keeps
  playing, and otherwise the plug-in plays silence.
- Before opening a project in Convolver 1.6 or earlier, check
  [Match loudness, Width and Report filter delay](plugin-settings.md#settings).
  With any of these away from its default, older VST3 versions refuse
  the project or preset. Older Audio Unit and LV2 versions ignore those
  controls, so a reverb can play much louder. Turn down the volume first.
- Presets made by the older `convolver-vst3-preset` still load; they do not
  keep the filter's name.

What a preset file contains is described for developers in the
[plug-in state format](../develop/plugin-state-format.md#preset-files).

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
