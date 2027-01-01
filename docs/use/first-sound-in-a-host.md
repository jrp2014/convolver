<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Your first sound in a host

[Using Convolver](README.md) · [Install](install.md)

1. [Add Convolver to a stereo track](add-to-a-track.md) in REAPER,
   GarageBand or another host that supports VST® 3, Audio Units or LV2.
2. On macOS or Windows, select **Choose Filter → Try an Example → Echo**.
   On [Linux](#on-linux), open `examples/try/echo.txt` in the VST3 window
   or the LV2 **Filter** chooser. The list picks the right rate for you.
3. Play a short sound. Listen for three fading repeats.
4. Save and reopen the project. The echo should still be there.

Echo works at 44.1, 48, 88.2 and 96 kHz. For your own filter, match the
project sample rate to the file first. Then use **Choose Filter → Choose
File…** in Convolver's window.

[Using Audacity](audacity.md) · [Loading a preset](#optional-load-a-preset)

## 1. Choose a filter

### Try an example

1. Add Convolver to a track as an effect
   ([in your host](add-to-a-track.md)). Its window opens from the
   plug-in's slot: in GarageBand, from the plug-in's button in the track's
   Plug-ins area.

   <img src="images/garageband-plug-ins-area.jpg" alt="GarageBand's Smart Controls with the Track tab selected: the Plug-ins area at the bottom lists Compressor, Channel EQ and Convolver, and the Convolver button opens its window" width="325">

2. Click **Try an Example** in the blue box. (Once a filter is loaded, the
   box has gone: use **Choose Filter** > **Try an Example** instead.) Then
   choose one of:

   | Example | What you hear |
   | --- | --- |
   | **Echo** | Each sound three more times, 0.3 s apart, each quieter |
   | **Ping-pong** | Repeats that bounce between left and right (on a stereo track) |
   | **Small room** | A short, close room |
   | **Concert hall** | A large hall with a 2.2-second decay |
   | **Cathedral** | A vast stone space with a 5.5-second decay |
   | **Reservoir** | A vast, dark wash that lasts 30 s, for drones and ambient music (on a stereo track) |
   | **Reverse swell** | A reverb that rises after each sound, then stops |
   | **Telephone** | The narrow sound of an old phone line |
   | **Identity** | No change: a check that audio passes |

When you save the project, each instance using Reservoir stores about
63 MiB of filter data, and each using Cathedral about 32 MiB. Your host
may compress this data.

Each example is a [configuration list](plugin-filters.md#configuration-lists)
of filters made for 44100, 48000, 88200 and 96000 Hz, mono and stereo.
Convolver plays the one for your track and plays
another if you change the host's rate. On a track with more than two
channels each channel gets the mono version, and a mono track with stereo
outputs gets a stereo one. Reservoir is stereo only, and no example plays
at 176400 or 192000 Hz: there, as a first filter, its status reads
Mismatch; while another filter plays, the window says why it cannot play
the example and the other filter keeps playing. Use your own filter at
those rates. Like any filter, an example is saved inside the project. The window names
the list (`echo.txt`), and **Technical details** names the entry that plays.
Choosing an example leaves **Recent Filters** as it was. The
[example files](#example-files) include the same lists.

### Example files

Alongside the [Try an Example lists](#where-the-examples-are), the package
has 18 more examples in `examples/`. They cover `identity`, `echo` and
`repeat`, in mono and stereo, at 44100, 48000 and 96000 Hz. Each
of those folders is named `KIND-RATE-LAYOUT` (such as `echo-48000-stereo`)
and holds the filter as `filter.cfg` and `impulse.wav`, and the same filter
as a preset. Choose one with **Choose Filter** > **Choose File…**, or use
them with the [command-line tool](command-line.md) or where the plug-in
shows no window ([on Linux](#on-linux)).

### Where the examples are

For a ZIP archive, look in the folder you extracted.

#### macOS

The installer puts `examples/` in `/Library/Application Support/Convolver/`
for all users or `~/Library/Application Support/Convolver/` for you alone.
In a file dialog, press **Command-Shift-G**, paste the path and press Return.
For a [manual installation](install.md#copy-a-plug-in-by-hand), copy
`examples/try/` too. It holds the **Try an Example** lists.

#### Windows

Look for `examples/` in the tools folder you chose or the
[default folder](install.md#where-the-windows-installer-puts-the-files).
The **Try an Example** lists are in
`Convolver.vst3/Contents/Resources/Examples/` under the shared VST3 folder
or the ZIP's `VST3/` folder. Copy the whole Examples folder elsewhere
before editing a filter.

#### Linux

Open the list in `examples/try/` for any of the four rates, including
88.2 kHz. For a single rate at 44.1, 48 or 96 kHz, you can also choose
the matching `filter.cfg` in [VST3 or LV2](#on-linux).

### Load an example file

1. Set the host to 44100, 48000 or 96000 Hz, and select a mono or stereo
   track.
2. Add Convolver to the track, as above.
3. Open `examples/identity-RATE-LAYOUT/filter.cfg` for your track's rate and
   layout. Use **Choose Filter** > **Choose File…** or drop the file on the
   window. [Linux hosts](#on-linux) have a different file chooser.

**Choose File…** reads an IR file (a WAV, AIFF or other sound file; FLAC on
macOS only in the packages, [FLAC and Ogg](command-line-formats.md#flac-and-ogg)), a
`.cfg` or a configuration list, from any folder (in GarageBand, not from
Downloads or the Desktop, which its
[sandbox](plugin-hosts.md#garageband) never lets a plug-in read; copy the
filter's folder into Music): nothing needs installing or converting first. It also opens a Convolver `.vstpreset`, in the VST3
plug-in and the Audio Unit alike
([a preset in the window](plugin-filters.md#a-preset-in-the-window)); the host's
preset menu is the other route for presets
([optional route](#optional-load-a-preset)). Your own
filter loads the same way; it must be made for the rate and channels your
host runs at. [Loading a filter](plugin-filters.md#loading-a-filter) lists what
each plug-in reads.

## 2. Check the rate and channels

A filter plays only at its own sample rate: Convolver never resamples. It
plays with its own channels, with two exceptions: a mono IR file, or a
`.cfg` with one input and one output, filters each channel of a stereo or
wider track on its own, and a four-channel IR file not marked as Ambisonics
B-format plays as true stereo on a stereo track
([mono and true-stereo IR files](configuration.md#reverb-responses)).

Beside the filter's name the window shows the status: **Active**, with a
green symbol, when the filter fits and plays; a line under them describes
the filter (`2 in → 2 out · 48000 Hz · …`). The host's Status parameter reads
`Filter loaded: 48000 Hz, 2 in, 2 out.` **Waiting for host** means the host
has not sent its audio settings yet; hosts usually send them when you add
the plug-in or open the project. If it stays, start playback once.

<img src="images/window-reaper-stereo.jpg" alt="Convolver 1.4.53's window in REAPER on macOS playing the configuration list echo-48k-repeat-96k.txt at 48000 Hz: on the top line Choose Filter, the list's name, Active with a green tick, and Bypass; under it 2 in to 2 out, 48000 Hz, 900.0 ms long; Show: Speakers selected, with Peak −24.1 dBFS on Out 1 in 11 s; no samples over full scale, and Clear Peaks; Out 1, Front left, fed by In 1, and Out 2, Front right, fed by In 2, each at −24.8 dBFS now, peak −24.1 dBFS; then Gain Manual at 0 dB, Mix at 100% wet, and Latency 0 frames with no added delay" width="560">

The picture shows 1.4.53's window on macOS. The window now also has **Response** and
**Reverb** in the bar under the name, and a tick box for the filter's delay
beside Latency. On Linux the window is [smaller](plugin-window.md#on-linux), with a
picture of its own. The one here plays a [configuration list](plugin-filters.md#configuration-lists),
`echo-48k-repeat-96k.txt`, in REAPER on macOS; at 48000 Hz it plays the
stereo echo; with `echo-48000-stereo/filter.cfg` chosen itself, the name
reads `filter.cfg`.

If the status reads **Mismatch** or **Load failed**, the box under the name says which value differs and
what to change: set the host to the filter's rate, use a track with the
filter's channels, or choose a filter made for the track. A first filter
that does not fit plays silence, never unfiltered audio; the VST3 plug-in
and the Audio Unit keep it, and it plays once the host runs at its rate
and with its channels. If
the box names a rate your host is not set to, the host had not started
audio when you chose the file: start playback, then choose it again.

## 3. Play

1. Play quiet audio and watch the meters. At the default settings (Gain
   0 dB, Mix 100%, Latency 0 frames) **Identity** leaves the sound
   unchanged, with no added delay.
2. Choose **Echo**. Its filter is half the input at once, then three
   repeats 0.3 s apart, each 6 dB quieter than the one before: each sound
   comes back three times, fading, and the meters show each repeat. The
   change fades over while audio plays.
3. Choose **Concert hall** or **Cathedral** to hear a space, and turn **Mix**
   down to hear less of it. Tick
   [Match loudness](plugin-settings.md#match-loudness) before you try reverb
   files of your own, so that each plays about as loud as your track. Turn
   [Width](plugin-settings.md#width) down to draw the reverb in, or up to
   spread it. On macOS and Windows both are under **Show: Reverb**.
4. Switch the host's bypass on and off to compare.

With the example files instead, choose the matching `echo` folder's
`filter.cfg`, then the `repeat` folder's: half the input at once and a
quarter of it a quarter of a second later, so you hear each sound once
more, quieter.

At the default Gain mode, Manual, Convolver plays your Gain and does not
lower the level for you, except that a file you choose in Convolver's window
that would play [far too loud](plugin-settings.md#a-file-that-would-play-far-too-loud)
starts in Auto (Estimated). With your own filters, leave headroom, turn down
**Gain**, or choose the Gain mode **Clip-safe (Static)** (room correction
and crossovers) or **Auto (Estimated)** (reverbs), which set the level for
each filter
([which Gain mode to choose](plugin-settings.md#settings)).

## 4. Save the project

Save the project, close it and reopen it. The filter is back, and the window
names it (`echo.txt`, or `filter.cfg` for an example file). The project
holds a copy of the whole filter, every rate of an example included, so it
keeps working after the WAV and `.cfg` files move or are deleted, and on a
computer without Convolver's examples. It keeps the file's name but not its
folder.

**Check it worked:** the status reads Active and you hear the filter after
reopening, and an export or render of a few seconds sounds as the track did
while playing. If the plug-in plays silence or the host does not list it,
see [troubleshooting](troubleshooting.md#a-plug-in-plays-silence); to
report a problem, see [report a problem](report-a-problem.md).

## Optional: load a preset

A preset is the filter saved in the host's preset format, loaded from the
host's preset menu instead of the window. You need one where the plug-in
shows no window (the VST3 plug-in on a Linux computer with neither Qt 6
nor GTK 4), to keep filters in the
host's preset library, or to pass one self-contained file to someone else.

Each example folder holds a VST3 preset named after it
(`examples/echo-48000-stereo/echo-48000-stereo.vstpreset`). Load it from the
host's preset menu ("Load Preset…" or its preset browser; in REAPER, the
**+** button beside the preset menu, then the item that imports a VST preset
file). In Audacity, see [In Audacity](#in-audacity). Audio Unit hosts
such as GarageBand and Logic take `.aupreset` files instead; make one as
below if you prefer a preset to choosing the file. Without the window,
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

The VST3 plug-in's window on Linux is a
[smaller one](plugin-window.md#on-linux): **Choose Filter…** opens the
file dialog at once, and Gain, Gain mode, Match loudness, Mix, Width and Latency
are under it. It has no **Try an Example**: choose the same lists from
`examples/try/`. It
needs Qt 6 or GTK 4 on the computer ([install](install.md#linux)). Where
it does not open, load the example's [preset](#optional-load-a-preset)
instead, and set Gain, Mix and Latency in the host's own controls. The
LV2 plug-in has no window. It works in hosts such as Ardour:
add the Convolver layout that matches the track (2→2 for stereo,
[LV2 layouts](plugin-lv2.md#lv2-channel-layouts)) and pick the list or
`filter.cfg` with the file chooser of its **Filter** parameter
([LV2 filter files](plugin-lv2.md#lv2-filter-files)); its **Status** shows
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
  again ([latency and tail](plugin-settings.md#latency-and-tail)).
- A host's own switch that turns an effect off or offline can route audio
  around Convolver unfiltered. With a crossover that can send full-range
  audio to a tweeter, and so can Convolver's own Bypass, Mix and Width with some
  crossovers ([crossovers, Bypass and Mix](crossovers-and-bypass.md)).
- VST3 and the Audio Unit take 1 to 16 channels per side. For LV2,
  choose a [fixed layout](plugin-lv2.md#lv2-channel-layouts).
- Processing is single precision, including in hosts that use 64-bit buffers.
- After the input stops, the filter's tail still plays out.
- A new filter chosen while audio plays takes over after as long as it lasts,
  at most 3 seconds, and the old one plays until then
  ([replacing a filter](plugin-filters.md#replacing-a-filter)). A
  file chosen in Convolver's window that does not fit is refused, and the
  old one keeps playing; a preset from the host's own menu that does not
  fit is kept, and plays silence until the host's settings suit it.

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
