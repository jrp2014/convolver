<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Add Convolver to a track

[Using Convolver](README.md) · [Install](install.md) · [Your first sound in a host](first-sound-in-a-host.md)

For anyone who has [installed](install.md) the Convolver plug-in and cannot
see it, or does not know where to add it, in their plug-in host. You will
let the host find Convolver and put it on a track as an effect.

**In short:** reopen the host or rescan its plug-ins, then add
**Convolver** (maker: Convolver) to an effect slot of the track, bus or main
output you want to filter. It is an audio effect, not an instrument; some
hosts file it under Reverb. Which formats your system has (VST® 3, Audio
Unit, LV2) is in [formats](plugins.md#formats). If you know your host, that is all; the
list below is for anyone who does not.

## In some common hosts

Convolver's own host checks cover the REAPER (VST3), VSTHost, Audacity
and GarageBand steps. The others follow each host's own manual as of
December 2026, and menu names change between versions.

- **REAPER:** *Settings* (*Preferences* in older versions) › *Plug-ins ›
  VST*, then **Re-scan** if Convolver is missing. Click the track's **FX**
  button and choose *VST3: Convolver (Convolver)*. On macOS the Audio Unit
  is listed as *AU: Convolver (Convolver)*.
- **VSTHost 1.58 (32-bit):** choose *File › New PlugIn…* (**Ctrl+N**).
  In **File name**, enter the full path to the plug-in file and click **Open**.
  For a default installation on 32-bit Windows the path is
  `C:\Program Files\Common Files\VST3\Convolver.vst3\Contents\x86-win\Convolver.vst3`.
  On 64-bit Windows substitute `Program Files (x86)` for `Program Files`.
  The [VSTHost check on 64-bit Windows Server 2025](https://github.com/jrp2014/convolver/actions/runs/47656971102)
  opened the released 32-bit plug-in this way and loaded a stereo filter.
  Use **Choose Filter** in Convolver's editor to load a matching-rate WAV.
- **Audacity 4:** accept when Audacity offers to validate new plug-ins at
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
  ([GarageBand notes](plugin-hosts.md#garageband)).
- **Logic Pro** (Audio Unit only): click an empty **Audio FX** slot on the
  track's channel strip and choose *Audio Units › Convolver › Convolver*.
  If it is not there, open *Logic Pro › Settings › Plug-in Manager*,
  select Convolver and click **Reset & Rescan Selection**.
- **Ableton Live:** in *Settings › Plug-Ins*, turn on the VST3 system
  folder option (or *Use Audio Units* on macOS), then click **Rescan**. In
  the browser's **Plug-Ins** list, open VST3 (or Audio Units) and drag
  Convolver onto the audio track.
- **Cubase and Nuendo:** *Studio › VST Plug-in Manager* lists it; rescan
  there if it is missing. Click an empty slot in the track's **Inserts**,
  in the Inspector or the MixConsole, and choose Convolver.
- **FL Studio:** *Options › Manage plugins*, then **Find installed
  plugins** with *Verify plugins* on. In the Mixer, select the insert track
  your audio plays through, click an empty effect slot and choose
  Convolver, from the slot's full plug-in list if it is not in the short
  one.
- **Ardour:** LV2 plug-ins are found each time Ardour starts; Ardour's
  Plugin Manager rescans for VST3 plug-ins. In the Mixer, double-click the
  black processor box above the track's fader (or right-click it and
  choose *New Plugin › Plugin Selector…*). Double-click Convolver, or
  select it and click **Add**, then click **Insert Plugin(s)**. The LV2
  plug-in is listed once per [layout](plugin-lv2.md#lv2-channel-layouts):
  choose the one that matches the filter, such as *Convolver (2 in, 2 out)*
  for stereo ([Ardour notes](plugin-hosts.md#ardour)).

Other hosts work the same way: a plug-in manager or scan setting that looks
in the [plug-in folders](install.md#where-each-plug-in-goes), and effect
slots on each track or mixer channel. On macOS and Windows, Convolver's
window opens from its slot; then
[choose a filter](first-sound-in-a-host.md#1-choose-a-filter). On Linux
the plug-ins have no window: choose the filter with the LV2 plug-in's
**Filter** parameter, or load a preset in the VST3 plug-in
([on Linux](first-sound-in-a-host.md#on-linux)).

**Check it worked:** Convolver's window, or the host's generic controls
with a **Status** parameter, opens from the track's slot, and its status
reads **No filter** until you choose one. If the host does not list
Convolver after a rescan,
[the host does not list Convolver](troubleshooting.md#the-host-does-not-list-convolver)
gives the usual causes, such as a folder the host does not scan, macOS
quarantine, or a package for another processor.

**Next:** [your first sound in a host](first-sound-in-a-host.md).

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
