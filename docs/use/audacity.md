<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Use Convolver in Audacity

[Using Convolver](README.md) · [Your first sound in a host](first-sound-in-a-host.md)

For anyone adding Convolver to Audacity 4 or later. You will set Audacity's
rate, choose a filter in Convolver's window or from Audacity's preset menu,
and check the export.

**In short:** set Audacity's *Default sample rate* to the filter's rate,
add Convolver as a real-time effect, choose the filter in its window
(*Use vendor UI*), and export a few seconds to check the filter is in it.
Audacity's own preset menu lists only presets in the VST® 3 folder for all
users.

**Status:** checked in Audacity 4.0.2 with the VST3 plug-in on macOS, on a build whose
window had separate **Choose…** and **Recent** buttons in place of the
**Choose Filter** menu
([status](../project/status.md#checks-left-before-publication)): a filter
chosen with Convolver's file chooser before playing is in the export
and, after saving and reopening the project, in the next export; one
chosen from the recent files is in the export; and, on an earlier build,
Audacity's own preset menu. Not yet checked in Audacity: **Reload**, reloading when the
file changes, a `.vstpreset` chosen in the window, a configuration list
chosen before the first playback, and Audacity on Windows. If you load a
filter in one of those ways, export a few seconds and check that the export
has the filter you chose (for example with `convolver --compare`, as in
[check a stereo filter in a host](check-a-stereo-filter.md)).

1. Set *Audio setup › Audio settings › Default sample rate*, and the
   project's rate, to the filter's rate. Use stereo or mono filters:
   Audacity runs the plug-in in stereo even on a mono track, and a mono
   filter plays on each channel.
2. Add Convolver as a real-time effect, open its window (*Preset options ›
   Use vendor UI*) and choose the filter with **Choose Filter** >
   **Choose File…**, as in [your first sound in a host](first-sound-in-a-host.md).
   A single IR file or `.cfg` chosen before Audacity first plays is kept
   and checked when it plays. A configuration list should load when
   Audacity first plays with the window open (checked by automated tests,
   not yet in Audacity), and otherwise needs choosing again after one
   playback.
3. Or use Audacity's preset menu. It does not import `.vstpreset` files; it
   lists those in the VST3 folder for all users,
   `/Library/Audio/Presets/Convolver/Convolver/` on macOS
   ([preset folders](presets.md#preset-folders)). Copy the presets there
   (this needs an administrator), then restart Audacity, which reads the
   folder once per session, and choose the preset by its file name. For
   your own filter, [make a preset](presets.md) first, named after its rate
   (`room-48000.vstpreset`):

   ```sh
   sudo mkdir -p /Library/Audio/Presets/Convolver/Convolver
   sudo cp presets/*-stereo/*-stereo.vstpreset /Library/Audio/Presets/Convolver/Convolver/
   ```

4. Play, export a few seconds and listen to the export; save the project,
   reopen it and play again.

A long filter delays the start of playback in Audacity on each Play: on an
M5 Max, about 0.12 s for a 30 s stereo filter and 0.40 s for a 120 s filter,
compared with no effect ([measurements](../develop/load-timing.md#a-hosts-playback-start-perf-22)).

**Check it worked:** the export has the filter you chose, and after
reopening the project the next export does too. If not, see
[troubleshooting](troubleshooting.md) and what sets Audacity apart in
[host notes](plugins.md#audacity).

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
