<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Your first sound in a host

[Using Convolver](README.md) · [Install](install.md)

For anyone who has [installed](install.md) the Convolver plug-in and wants to
hear it work. You will choose an example filter in Convolver's window, check
that it fits the track, play, and save the project.

**In short:** on macOS or Windows, on a stereo track at 48000 Hz, add
Convolver, choose **Choose Filter** > **Choose File…** in its window and pick
`presets/identity-48000-stereo/filter.cfg` from the
[installed or extracted package](#where-the-examples-are). The
window shows 48000 Hz and `2 in → 2 out`, and you hear no change. Choose `echo-48000-stereo/filter.cfg` (each sound
three more times, fading) and `repeat-48000-stereo/filter.cfg` (each sound
once more, a quarter of a second later), then save, close and reopen the project: the filter is still
there. Your own IR file, `.cfg` or configuration list loads the same way,
from any folder. Presets are an [optional route](#optional-load-a-preset).
Audacity needs a few extra steps ([In Audacity](#in-audacity)).

You need a plug-in host that loads VST® 3, such as REAPER or Audacity
(version 4 or later), or one that loads Audio Units, such as GarageBand or
Logic. On macOS both formats have the same window, and the VST3 plug-in on
Windows has it too, so the steps are the same. On Linux the VST3 plug-in
has no window yet: use a [preset](#optional-load-a-preset) instead. On Linux the LV2 plug-in also
works, in hosts such as Ardour: add the Convolver layout that matches the
track (2→2 for stereo, [LV2 layouts](plugins.md#lv2-channel-layouts)) and
pick the same `filter.cfg` with the file chooser of its **Filter**
parameter ([LV2 filter files](plugins.md#lv2-filter-files)); its
**Status** shows Active once the filter plays. Installing a plug-in does not
filter an ordinary music player or everything the computer plays; for that,
see the [Equalizer APO export](equalizer-apo.md) on Windows and
[PipeWire](pipewire.md) on Linux.

**Before you start:**

- The filter's sample rate must match the host's: Convolver does not
  resample. Audacity plays effects at its Default sample rate, which can
  differ from the rate it exports at.
- Changing **Latency** during playback leaves a short gap and cuts off a
  tail that is still sounding; hosts differ in when they line the audio up
  again ([latency and tail](plugins.md#latency-and-tail)).
- A host's own switch that turns an effect off or offline can route audio
  around Convolver unfiltered, unlike Convolver's bypass. With a crossover
  that can send full-range audio to a tweeter ([bypass](plugins.md#bypass)).
- The project saves a copy of the filter, not a link to its file: after
  reopening, **Reload** in the **Choose Filter** menu stays dimmed until
  you choose the file again.

## 1. Choose a filter

The package's `presets/` folder holds 18 examples: `identity`, `echo` and
`repeat`, in mono and stereo, at 44100, 48000 and 96000 Hz. Each folder is
named `KIND-RATE-LAYOUT` (such as `echo-48000-stereo`) and holds the filter
as `filter.cfg` and `impulse.wav`, and the same filter as a preset.

### Where the examples are

| You installed | The `presets/` folder is in |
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
2. Add Convolver to the track as an effect. Its window opens from the
   plug-in's slot: in GarageBand, from the plug-in's button in the track's
   Plug-ins area.
3. Choose **Choose Filter** > **Choose File…** under the filter's name, or drop
   the file on the window,
   and pick `presets/identity-RATE-LAYOUT/filter.cfg` for your track's rate
   and layout.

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
`Filter loaded: 48000 Hz, 2 in, 2 out.` **Waiting** means the host has not
started audio yet: press play.

<img src="images/convolver-reaper-stereo.jpg" alt="Convolver's window in REAPER on macOS with the stereo example active: Sample rate 48000 Hz, Channels 2 in to 2 out, and the Audio section saying the host suits the filter" width="560">

The window above plays the first-use stereo example in REAPER on macOS.

If the status still reads **Waiting** while the host plays, or reads
**Load failed**, the message under the name says which value differs and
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
(`presets/echo-48000-stereo/echo-48000-stereo.vstpreset`). Load it from the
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
./bin/convolver-preset presets/echo-48000-stereo/impulse.wav room.vstpreset
```

In PowerShell use `./bin/convolver-preset.exe` with the same two arguments.
[Plug-in presets](presets.md) explains the Audio Unit and LV2 formats,
choosing an entry from a list, and the folders where hosts look for presets.

## In Audacity

Audacity's own preset menu and Convolver's **Choose File…** and recent files
are the routes checked in Audacity 4.0.2 (VST3, on macOS;
[status](../project/status.md#checks-left-before-publication)), on a build
that had separate **Choose…** and **Recent** buttons in place of the
**Choose Filter** menu: a filter chosen before playing was in the export
and, after saving and reopening the project, in the next export; one chosen
from **Recent** was in the export. **Reload**, reloading when the file
changes, a `.vstpreset` chosen in the window, and Audacity on Windows are
not yet checked. Audacity sets up the plug-in at 44.1 kHz until it first
plays, so a single IR file or `.cfg` chosen before then is kept and checked
when Audacity plays. A configuration list chosen before then should load
when Audacity first plays with Convolver's window open, and otherwise needs
choosing again after one playback
([when a chosen file is checked](plugins.md#loading-a-filter)); automated
tests check this, but not yet Audacity itself, where 0.18.10 left such a
list silent.
If you load a filter in an unchecked way, export a few seconds and check that
the export has the filter you chose (for example by comparing it with
`convolver --compare`, as in [check a stereo filter in a host](check-a-stereo-filter.md)).

1. Set *Audio setup › Audio settings › Default sample rate*, and the
   project's rate, to the filter's rate. Audacity plays effects at the
   Default sample rate, which can differ from the rate it exports at. Use
   stereo or mono filters: Audacity runs the plug-in in stereo even on a
   mono track, and a mono filter plays on each channel.
2. Audacity's preset menu does not import `.vstpreset` files; it lists the
   ones in the VST3 folder for all users,
   `/Library/Audio/Presets/Convolver/Convolver/` on macOS
   ([preset folders](presets.md#preset-folders)). Copy the presets there
   (this needs an administrator), then restart Audacity, which reads the
   folder once per session. For your own filter, make a preset first, as
   in [optional: load a preset](#optional-load-a-preset), named after its
   rate (`room-48000.vstpreset`):

   ```sh
   sudo mkdir -p /Library/Audio/Presets/Convolver/Convolver
   sudo cp presets/*-stereo/*-stereo.vstpreset /Library/Audio/Presets/Convolver/Convolver/
   ```

   Or skip the copying: in step 3, instead of the preset menu, open
   Convolver's window (*Use vendor UI*) and choose the `.vstpreset` from
   any folder with **Choose File…**
   ([a preset in the window](plugins.md#a-preset-in-the-window)). A
   `.vstpreset` chosen this way is not yet checked in Audacity, so the
   export check above applies.
3. Add Convolver as a real-time effect and choose the preset by its file
   name from Audacity's preset menu. To see Convolver's window and status,
   turn on *Preset options › Use vendor UI*.
4. Play, export a few seconds and listen to the export; save the project,
   reopen it and play again.

A long filter delays the start of playback in Audacity. On an M5 Max with
Audacity 4.0.2 and Convolver 0.19.21, a 30 s stereo filter added about
0.12 s from Play to first sound and a 120 s filter added about 0.40 s,
compared with no effect. The delay recurred on each Play
([measurements](../develop/load-timing.md#a-hosts-playback-start-perf-22)).

## What to expect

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
