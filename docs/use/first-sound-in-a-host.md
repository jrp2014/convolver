<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Your first sound in a host

[Using Convolver](README.md) · [Install](install.md)

For anyone who has [installed](install.md) the Convolver plug-in and wants to
hear it work. You will choose an example filter in Convolver's window, check
that it fits the track, play, and save the project.

**In short:** on macOS or Windows, on a stereo track at 48000 Hz, add
Convolver as an effect ([in your host](#add-convolver-to-a-track)), choose **Choose Filter** > **Choose File…** in its window and pick
`examples/identity-48000-stereo/filter.cfg` from the
[installed or extracted package](#where-the-examples-are). The
window shows 48000 Hz and `2 in → 2 out`, and you hear no change. Choose `echo-48000-stereo/filter.cfg` (each sound
three more times, fading) and `repeat-48000-stereo/filter.cfg` (each sound
once more, a quarter of a second later), then save, close and reopen the project: the filter is still
there. Your own IR file, `.cfg` or configuration list loads the same way,
from any folder. Presets are an [optional route](#optional-load-a-preset).
Audacity needs a few extra steps ([use Convolver in Audacity](audacity.md)).

You need a plug-in host that loads VST® 3, such as REAPER or Audacity
(version 4 or later), or one that loads Audio Units, such as GarageBand or
Logic. On macOS both formats have the same window, and the VST3 plug-in on
Windows has it too, so the steps are the same. On Linux, see
[on Linux](#on-linux). Set the host to the filter's sample rate first:
Convolver never resamples.

## 1. Choose a filter

The package's `examples/` folder holds 18 examples: `identity`, `echo` and
`repeat`, in mono and stereo, at 44100, 48000 and 96000 Hz. Each folder is
named `KIND-RATE-LAYOUT` (such as `echo-48000-stereo`) and holds the filter
as `filter.cfg` and `impulse.wav`, and the same filter as a preset.

### Where the examples are

| You installed | The `examples/` folder is in |
| --- | --- |
| With the Mac installer, for all users | `/Library/Application Support/Convolver/` |
| With the Mac installer, for you only | `~/Library/Application Support/Convolver/` (in your home folder) |
| With the Windows installer | `C:\Program Files\Convolver\`, or the folder you chose; `C:\Program Files (x86)\Convolver\` for the 32-bit package |
| From a ZIP archive | The folder you extracted it to |

A Mac file dialog hides the Library folders: press **Command-Shift-G**,
paste the folder's path and press Return.

### Steps

1. Set the host to 44100, 48000 or 96000 Hz, and select a mono or stereo
   track.
2. Add Convolver to the track as an effect
   ([in your host](#add-convolver-to-a-track)). Its window opens from the
   plug-in's slot: in GarageBand, from the plug-in's button in the track's
   Plug-ins area.

   <img src="images/garageband-plug-ins-area.jpg" alt="GarageBand's Smart Controls with the Track tab selected: the Plug-ins area at the bottom lists Compressor, Channel EQ and Convolver, and the Convolver button opens its window" width="325">

3. Choose **Choose Filter** > **Choose File…** under the filter's name, or drop
   the file on the window,
   and pick `examples/identity-RATE-LAYOUT/filter.cfg` for your track's rate
   and layout.

### Add Convolver to a track

Installing puts Convolver in your computer's plug-in folders, but a host
does nothing with it until you add it to a track. Convolver is an audio
effect, not an instrument, so hosts list it with their effects (some under
Reverb), from the maker **Convolver**: as a VST3 plug-in
(`Convolver.vst3`) everywhere, also as an Audio Unit on macOS, and as an LV2
plug-in on Linux. Put it in an effect (insert) slot of the track you want
to filter, or of a bus or the main output to filter everything that passes
through it.

1. **Let the host find it.** Close and reopen the host after installing:
   most hosts look for new plug-ins when they start. Some also need the
   plug-in format turned on, or a rescan.
2. **Add it to the track** from the track's effect slots or effects list.

Where those are in some common hosts:

- **REAPER:** *Settings* (*Preferences* in older versions) › *Plug-ins ›
  VST*, then **Re-scan** if Convolver is missing. Click the track's **FX**
  button and choose *VST3: Convolver (Convolver)*; on macOS
  *AU: Convolver (Convolver)* is the Audio Unit.
- **Audacity 4:** accept when Audacity offers to enable new plug-ins at
  start, or use *Effect › Plugin manager › Rescan plugins*. Open the
  track's real-time effects (its **Effects** button, or **E**) and add
  Convolver; *Preset options › Use vendor UI* shows Convolver's window.
  The rest is in [use Convolver in Audacity](audacity.md).
- **GarageBand** (Audio Unit only): turn on *GarageBand › Settings ›
  Audio/MIDI › Enable Audio Units*. Show Smart Controls (**B**), open the
  **Plug-ins** area, click an empty slot and choose *Audio Units ›
  Convolver › Convolver*; click the middle of the slot to open its window.
  GarageBand projects run at 44100 Hz, so use the `44100` examples, and
  give the track a stereo input for a stereo filter
  ([GarageBand notes](plugins.md#garageband)).
- **Logic Pro** (Audio Unit only): click an empty **Audio FX** slot on the
  track's channel strip and choose *Audio Units › Convolver › Convolver*.
  If it is not there, open *Logic Pro › Settings › Plug-in Manager*,
  select Convolver and click **Reset & Rescan Selection**.
- **Ableton Live:** in *Settings › Plug-Ins*, turn on *Use VST3 Plug-in
  System Folder* (or *Use Audio Units* on macOS), then **Rescan**. In the
  browser's **Plug-Ins** list, open VST3 (or Audio Units) and drag
  Convolver onto the audio track.
- **Cubase and Nuendo:** *Studio › VST Plug-in Manager* lists it; rescan
  there if it is missing. Click an empty slot in the track's **Inserts**,
  in the Inspector or the MixConsole, and choose Convolver.
- **FL Studio:** *Options › Manage plugins*, then **Find installed
  plugins** with *Verify plugins* on. In the Mixer, select the insert track
  your audio plays through, click an empty effect slot and choose
  Convolver.
- **Ardour:** LV2 plug-ins are found each time Ardour starts; Ardour's
  Plugin Manager rescans for VST3 plug-ins. In the Mixer, double-click the
  black processor box above the track's fader (or right-click it and
  choose *New Plugin › Plugin Selector…*), choose Convolver (for the LV2
  plug-in, the [layout](plugins.md#lv2-channel-layouts) that matches the
  filter, such as 2→2 for stereo) and click **Add**
  ([Ardour notes](plugins.md#ardour)).

Other hosts work the same way: a plug-in manager or scan setting that looks
in the [plug-in folders](install.md#where-each-plug-in-goes), and effect
slots on each track or mixer channel. Convolver has been tried in REAPER,
Audacity, GarageBand and Ardour ([status](../project/status.md)); the
steps for the other hosts follow their own manuals as of December 2026,
and menu names change between versions. If the host does not list
Convolver after a rescan,
[the host does not list Convolver](troubleshooting.md#the-host-does-not-list-convolver)
gives the usual causes, such as a package for another processor or an
older copy in your own account's plug-in folder.

**Choose File…** reads an IR file (a WAV, AIFF or other sound file; FLAC on
macOS only in the packages, [FLAC and Ogg](command-line.md#flac-and-ogg)), a
`.cfg` or a configuration list, from any folder: nothing needs installing or
converting first. It also opens a Convolver `.vstpreset`, in the VST3
plug-in and the Audio Unit alike
([a preset in the window](plugins.md#a-preset-in-the-window)); the host's
preset menu is the other route for presets
([optional route](#optional-load-a-preset)). Your own
filter loads the same way; it must be made for the rate and channels your
host runs at. [Loading a filter](plugins.md#loading-a-filter) lists what
each plug-in reads.

## 2. Check the rate and channels

A filter plays only at its own sample rate: Convolver never resamples. It
plays with its own channels, with two exceptions: a mono IR file, or a
`.cfg` with one input and one output, filters each channel of a stereo or
wider track on its own, and a four-channel IR file not marked as Ambisonics
B-format plays as true stereo on a stereo track
([mono and true-stereo IR files](configuration.md#reverb-responses)).

Under the filter's name the window shows **Sample rate** and **Channels**
(`2 in → 2 out`), and beside it the status: **Active**, with a green
symbol, when the filter fits and plays. The host's Status parameter reads
`Filter loaded: 48000 Hz, 2 in, 2 out.` **Waiting for host** means the host
has not sent its audio settings yet; hosts usually send them when you add
the plug-in or open the project. If it stays, start playback once.

<img src="images/window-reaper-stereo.jpg" alt="Convolver's window in REAPER on macOS playing the stereo echo example: echo-48000-stereo, Active, Sample rate 48000 Hz, Channels 2 in to 2 out, and Host audio settings 48000 Hz, 2 in to 2 out, matching the filter" width="560">

The window above plays `echo-48000-stereo/filter.cfg` in REAPER on macOS.

If the status reads **Mismatch** or **Load failed**, the message under the name says which value differs and
what to change: set the host to the filter's rate, use a track with the
filter's channels, or choose a filter made for the track. A first filter
that does not fit plays silence, never unfiltered audio; the VST3 plug-in
and the Audio Unit keep it, and it plays once the host runs at its rate
and with its channels. If
the message names a rate your host is not set to, the host had not started
audio when you chose the file: start playback, then choose it again.

## 3. Play

1. Play quiet audio and watch the meters. At the default settings (Gain
   0 dB, Mix 100%, Latency 0 frames) identity leaves the sound unchanged,
   with no added delay.
2. Choose the matching `echo` folder's `filter.cfg`. Its filter is half the
   input at once, then three repeats 0.3 s apart, each 6 dB quieter than the
   one before: each sound comes back three times, fading, and the meters
   show each repeat. The change fades over while audio plays.
3. Choose the matching `repeat` folder's `filter.cfg`: half the input at
   once and a quarter of it a quarter of a second later, so you hear each
   sound once more, quieter.
4. Switch the host's bypass on and off to compare.

At the default Gain mode, Manual, Convolver plays your Gain and does not
lower the level for you. With your own filters, leave headroom, turn down
**Gain**, or choose the Gain mode **Clip-safe** (room correction and
crossovers) or **Estimated** (reverbs), which set the level for each filter
([which Gain mode to choose](plugins.md#settings)).

## 4. Save the project

Save the project, close it and reopen it. The filter is back, and the window
names it (`filter.cfg`). The project holds a copy of the whole filter, so it
keeps working after the WAV and `.cfg` files move or are deleted. It keeps
the file's name but not its folder.

**Check it worked:** the status reads Active and you hear the filter after
reopening, and an export or render of a few seconds sounds as the track did
while playing. If the plug-in plays silence or the host does not list it,
see [troubleshooting](troubleshooting.md#a-plug-in-plays-silence); to
report a problem, see [report a problem](report-a-problem.md).

## Optional: load a preset

A preset is the filter saved in the host's preset format, loaded from the
host's preset menu instead of the window. You need one where the plug-in has
no window (the VST3 plug-in on Linux), to keep filters in the
host's preset library, or to pass one self-contained file to someone else.

Each example folder holds a VST3 preset named after it
(`examples/echo-48000-stereo/echo-48000-stereo.vstpreset`). Load it from the
host's preset menu ("Load Preset…" or its preset browser; in REAPER, the
**+** button beside the preset menu, then the item that imports a VST preset
file). In Audacity, see [In Audacity](#in-audacity). Audio Unit hosts
such as GarageBand and Logic take `.aupreset` files instead; make one as
below if GarageBand's sandbox refuses a chosen file. Without the window,
carry on with steps 2 to 4 above, loading the matching `echo` and `repeat`
presets in place of choosing their `filter.cfg`.

To make a preset from your own filter, run from the extracted package folder
(the output must not exist yet):

<!-- executable-example -->

```sh
./bin/convolver-preset examples/echo-48000-stereo/impulse.wav room.vstpreset
```

In PowerShell use `./bin/convolver-preset.exe` with the same two arguments.
[Plug-in presets](presets.md) explains the Audio Unit and LV2 formats,
choosing an entry from a list, and the folders where hosts look for presets.

## In Audacity

Audacity plays effects at its *Default sample rate*, which can differ from
the rate it exports at, and its own preset menu does not import
`.vstpreset` files. [Use Convolver in Audacity](audacity.md) gives
the steps.

## On Linux

The VST3 plug-in has no window on Linux yet: load the example's
[preset](#optional-load-a-preset) instead, and set Gain, Mix and Latency
in the host's own controls. The LV2 plug-in works in hosts such as Ardour:
add the Convolver layout that matches the track (2→2 for stereo,
[LV2 layouts](plugins.md#lv2-channel-layouts)) and pick the same
`filter.cfg` with the file chooser of its **Filter** parameter
([LV2 filter files](plugins.md#lv2-filter-files)); its **Status** shows
Active once the filter plays.

## What to expect

- Installing a plug-in does not filter an ordinary music player or
  everything the computer plays; for that, see the
  [Equalizer APO export](equalizer-apo.md) on Windows and
  [PipeWire](pipewire.md) on Linux.
- The project saves a copy of the filter, not a link to its file: after
  reopening, **Reload** in the **Choose Filter** menu stays dimmed until
  you choose the file again.
- Changing **Latency** during playback leaves a short gap and cuts off a
  tail that is still sounding; hosts differ in when they line the audio up
  again ([latency and tail](plugins.md#latency-and-tail)).
- A host's own switch that turns an effect off or offline can route audio
  around Convolver unfiltered, unlike Convolver's bypass. With a crossover
  that can send full-range audio to a tweeter ([bypass](plugins.md#bypass)).
- Each side of a filter can have 1 to 8 channels.
- Processing is single precision, including in hosts that use 64-bit buffers.
- After the input stops, the filter's tail still plays out.
- A new filter chosen while audio plays fades over from the old one, and
  starts fresh: it cannot filter audio that played before it was loaded. A
  new filter that does not fit is refused, and the old one keeps playing.

[How the plug-ins behave](plugins.md) has the details.

**Next:** to play your own filters, see
[configuration files](configuration.md) or
[free impulse responses to try](free-impulse-responses.md); to check a real
filter's output exactly, render it in the host and compare the result by
command: [check a stereo filter in a host](check-a-stereo-filter.md).

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
