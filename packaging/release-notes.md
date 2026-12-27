<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Release notes text

The words of the next release's notes that change from one release to the
next. [`prepare_release.py`](../scripts/release/prepare_release.py)
reads this file and adds the rest: the download table, the guides, the
signing, the host tests from the evidence and how the release was built.
Each preview's release-notes pull request updates it
([releasing](../docs/develop/releasing.md#publishing-an-unsigned-preview)).

The script reads three sections by their headings, and a fourth if it
is there. Each item is a list
entry, wrapped as you like: GitHub shows every line break in a release's
notes, so the script joins an item's lines into one. In an item, `{docs}`
stands for the tag's user guides (`https://github.com/OWNER/NAME/blob/TAG/docs/use`),
`{base}` for the repository's address and `{tag}` for the tag. A known
limitation that starts with `<!-- previews -->` is only in a preview's
notes, and one that starts with `<!-- full releases -->` only in a full
release's. The entry `<!-- generated -->` is where the script lists
signing limitations and, for a full release, outstanding verification.
Keep **Known limitations** to what a new user needs; the optional
**Checks and earlier versions** takes entries in the same form, with the
same markers but no `<!-- generated -->`, for what was checked on which
version and what matters only to someone coming from an earlier preview,
and the notes fold it away under its heading.
The script refuses any other comment or placeholder, and a section that
appears twice, rather than publish words nobody reviewed.
`python3 tests/release/prepare_release_tests.py` checks this file, and
pre-commit runs it whenever the file changes.

## Previous preview

1.4.99

## What changed

- **Line up speakers while you listen, on macOS and Windows.** **Show:
  Speakers** in Convolver's window (**Show: Outputs** while no output has a
  name) now has **Mute** and **Solo** for each
  output, a level bar, and one box to set the selected output's trim (−24 to
  0 dB), delay (up to 50 ms), polarity and name. You hear a change at once,
  without editing the `.cfg` or loading it again. The settings never make a
  speaker louder than the filter does, stay when you load another filter,
  and are saved with the project. **Convolver 1.4.99 and earlier cannot open
  a project saved with any of them**: they play silence, and saving the
  project there loses its filter, so update every computer that opens it
  ([line up speakers while listening]({docs}/line-up-speakers.md)).
- **More crossovers keep their tweeters safe under Bypass and Mix.** Bypass,
  or a Mix below 100%, could send full-range sound to a tweeter when a
  crossover has as many inputs as outputs, such as a stereo two-way laid out
  as 4 in, 4 out. With these, Bypass is now silent and Mix adds nothing
  unfiltered, in every plug-in format. A filter that swaps channels, copies
  one input to several outputs or leaves an output unfed is treated the same
  way, as Convolver cannot tell it from a crossover. **A project you already
  have with such a filter** opens silent if it was saved with Bypass on, and
  plays only the filtered sound if it was saved with Mix below 100%, which can
  change its level and tone ([projects saved with an earlier
  version]({docs}/crossovers-and-bypass.md#projects-saved-with-an-earlier-version)).
  Some crossovers still cannot be recognised: for those, and for any driver
  connected directly, tick the new **Never play unfiltered sound** in the same
  view as **Mute** and **Solo** ([crossovers, Bypass and
  Mix]({docs}/crossovers-and-bypass.md)).
- **Changing filters no longer leaves a hole in the sound.** The old filter
  plays on until the new one has heard as much music as it needs, for as long
  as the new filter lasts and at most 3 seconds, and then they crossfade.
  Before, a linear-phase filter of 65,536 taps was silent for about 740 ms
  after a change. This holds for Choose Filter, Reload, Auto-Reload and
  presets, in every format ([replacing a
  filter]({docs}/plugin-filters.md#replacing-a-filter)).
- **A simpler window to start with.** With no filter loaded, it says "Choose a
  filter to start." and offers **Choose File…** and **Try an Example** side by
  side. Response gives the plot much more room, with **Plot shows** now under
  **Plot options**, and says in one sentence how long a reverb takes to fade,
  such as "Fades by 60 dB in 1.9 s." Latency is one small line at the foot of
  the window. Text that scrolls fades out at the edge with more beyond it.
  When Convolver keeps running late, so that the sound may click, a notice
  says so and suggests a larger Latency ([Convolver's
  window]({docs}/plugin-window.md#what-the-window-shows)).
- **The VST3 plug-in has a window on Linux.** **Choose Filter…** opens the
  desktop's file dialog, and the window names the filter, says what is wrong
  with one that will not load and what still plays, and holds **Bypass**,
  Gain, Gain mode, Mix and Latency. Orca says the result of a load. It is
  smaller than the window on macOS and Windows, and uses the Qt 6 or GTK 4
  already on the computer ([the window on
  Linux]({docs}/plugin-window.md#on-linux)).
- **Choosing Manual keeps the level you hear.** In Convolver's window, Gain
  now takes over the gain that Auto (Estimated) or Clip-safe (Static) worked
  out, and a note gives your earlier Manual gain. Before, the level jumped to
  the Gain set earlier. The host's own controls still change only what you
  set ([Gain mode]({docs}/plugin-settings.md#gain-mode)).
- **A filter that is far too loud starts turned down.** A file you choose in
  the window that would play more than 12 dB too loud, with Gain at 0 dB and
  Gain mode Manual, now starts in Auto (Estimated), and the window says so.
  Projects, presets that hold settings and Reload keep the level they had
  ([Gain mode]({docs}/plugin-settings.md#gain-mode)).
- **Closing a host is safer.** A line written to the Convolver log, or a VST3
  plug-in released, only while the host was quitting could read memory
  already freed, which could crash the host as it closed. Tests found both;
  no host was seen to meet either.
- **Copy Diagnostics**, **Plot options** and the copy button beside a problem
  keep their names after a copy. "Copied" now appears beside the button, and
  VoiceOver and Narrator say it, though Narrator not yet after **Copy Data**.
- On Windows, the window opens at the right size on a monitor scaled
  differently from the main one; Recent Filters and Response's choices are
  saved even when another program holds their file for a moment; and **Copy
  Diagnostics** and **Copy Data** wait a moment for another program that holds
  the clipboard, instead of failing at once.
- The Windows installer stops before it changes anything when Windows will
  not list the folder that holds the installed version. It could install over
  that version and leave some of its files behind ([upgrading on
  Windows]({docs}/install.md#upgrading-on-windows)).
- Mistakes on the command line are explained the same way in every mode of
  `convolver`: the problem, its cause where that helps, and a fix, instead of
  the whole list of options. `convolver --fft-wisdom` says what is wrong with
  a file it cannot use, and a sound file that cannot be opened is explained in
  the plug-ins' words ([exit
  status]({docs}/command-line.md#exit-status)).
- Status and the diagnostics are right in more cases: every entry of a
  configuration list that does not suit the host is described, not only the
  first; the Audio Unit's Status follows Mix to and from 0% at once; an LV2
  host is told when a project's saved filter path cannot be used; and after a
  refused file Status no longer says "no filter plays" where the plug-in is
  silent.

## Known limitations

- On Linux the VST3 plug-in's window is a smaller one: Choose Filter…,
  the status and any problem, Bypass, and Gain, Gain mode, Mix and
  Latency, without Response, Speakers and Details. It needs Qt 6 or GTK 4
  on the computer, which the package does not hold
  ([the window on Linux]({docs}/plugin-window.md#on-linux)); without them,
  load a filter from the host's preset menu and use the host's own
  controls ([load a
  preset]({docs}/first-sound-in-a-host.md#optional-load-a-preset)). To render
  a REAPER project on a machine with no screen, leave `DISPLAY` unset: REAPER
  7.86 can crash when it names a display that is not running
  ([REAPER]({docs}/plugin-hosts.md#reaper)).
- The LV2 plug-in (Linux) has no window: choose a filter
  with the host's file chooser for its Filter parameter, where the host
  shows one, or load an LV2 preset made with `convolver-preset` ([plug-in
  presets]({docs}/presets.md)), and set Gain, Mix and Latency with the
  host's own controls. Each channel layout is its own plug-in. It was
  checked automatically, with lilv, lv2lint, pluginval and headless Ardour 9
  sessions, on a test machine with no sound card in Jalv 1.6.8 and
  1.10.0, Carla 2.5.8 and PipeWire 1.6.11, and in GitHub's overnight tests,
  every layout in headless Jalv and the first-use examples in headless
  Carla 2.5.10. A source build of 1.4.14 played and reopened a stereo
  filter in [Qtractor 1.5.11]({base}/blob/{tag}/docs/project/host-compatibility.md#ardour-and-qtractor)
  in a virtual machine (a test in a desktop host, when the release has one, is named above). In Jalv keep
  Latency at 0, as Jalv 1.6 and 1.8 report a plug-in's latency to JACK on
  the wrong ports and 1.10 reports none; Jalv 1.8.2 crashes as it starts Convolver, and Jalv 1.8
  and 1.10 crash when given a filter file for the 1-in, 2-out layout,
  which starting Jalv with a preset avoids ([LV2]({docs}/plugin-lv2.md)). In
  hosts built on JUCE, pluginval among them, closing the plug-in waits up to
  100 ms for a queued Latency, Gain mode or fault report. Since 0.13.24 this
  mitigates a host crash rather than ruling it out: a file request the host
  works after closing, or a request delayed over 100 ms by another plug-in's
  work, can still reach the closed plug-in and crash the host.
- On Linux and in LV2 nothing in the plug-in changes a speaker's mute, trim,
  delay, polarity or **Never play unfiltered sound**. Settings saved in a
  project or preset on macOS or Windows play as saved ([line up speakers while
  listening]({docs}/line-up-speakers.md)).
- <!-- previews --> This is a preview. Its own files were checked only
  automatically, on macOS, Windows and Linux test machines: nobody has used
  them in a host yet ([what was checked on 1.4.99, the last full
  release]({base}/blob/{tag}/docs/archive/reviews/2026-12-26-release-evidence-1.4.99.md)).
  What nobody has checked by hand on either version includes the whole
  window with VoiceOver, any of it with Narrator, the 32-bit Windows package,
  Audacity, and the Linux packages in a desktop host.
- <!-- full releases --> Not verified on this release's files, and to follow
  it: an independent walkthrough of the guides by someone outside the
  project; long listening in any host;
  VoiceOver on macOS and a screen reader on Windows other than Narrator; Audacity on macOS; the stereo and crossover journeys in a host;
  a 7.1.4 or 9.1.6 track in a host (12 or 16 channels, checked only by
  automated tests); the window's Processing time figures in a host;
  every place the keyboard reaches in the window, in a host, on macOS;
  the window resized by dragging, in REAPER on macOS; the window near the bottom of the screen, on macOS;
  Routing's columns after a move to a monitor with another scale;
  closing the window while Response is still working out a filter; the 32-bit Windows plug-in in a host, by hand; the gain reduction meter in Studio One; foobar2000, Pedalboard and
  Qtractor with this release's packages, as their fixes were checked on
  test builds; and GarageBand's Latency changes and recent files ([checks
  left]({base}/blob/{tag}/docs/project/status.md#checks-left-before-publication)).
- On Windows, Narrator does not say "Data copied" after **Copy Data** in
  Response's **Plot options**, though the data is copied and "Copied" shows
  beside the button.
- <!-- generated -->
- In Ardour, a crossover cannot play in the VST3
  plug-in; on Linux use the LV2 plug-in on a Flexible-I/O track
  ([Ardour]({docs}/plugin-hosts.md#ardour)).
- GarageBand's Undo does not take back a change to a plug-in's settings, as
  with Apple's own AUPeakLimiter: straight after you insert Convolver, it removes it from
  the track, and Redo brings it back
  ([GarageBand]({docs}/plugin-hosts.md#garageband)).
- GarageBand never lets a plug-in read the Downloads or Desktop folder,
  even a file chosen in Convolver's window: copy the filter's folder, with
  its sound files, into your Music folder, for example `Music/Convolver`,
  and choose it there, as the window advises ([GarageBand]({docs}/plugin-hosts.md#garageband)).

## Checks and earlier versions

- Checks of the changes since 1.4.99 include automated tests, on GitHub's
  test machines for macOS, Windows and Linux: each speaker's mute, solo,
  trim, delay, polarity and name set from the window on macOS and Windows,
  and saved settings restored in all three plug-in formats, and a project with
  none of them keeping its earlier saved form; Bypass, Mix and **Never play
  unfiltered sound** with crossovers that have as many inputs as outputs;
  filters replaced during playback, sample by sample against playback that
  was never interrupted, with a mute or lower trim holding until the old
  crossover has gone; Manual taking over a calculated gain, with host
  replies in each order; the empty window, the plot's height and the late
  notice at 560 × 640; the plug-in unloaded, and its log written, as a
  process ends; the installer stopping at a folder it cannot list; and each
  Windows package upgraded from the previous release and run beside the other;
  and the Linux window's controls, keyboard and spoken results with Qt 6 and
  GTK 4, and the Linux plug-in scanned and played with no display.
- <!-- full releases --> On macOS, on this release's own packages, by the
  host's meters and the Mac's recorded output: **Solo** and a trim in REAPER
  and GarageBand; in REAPER, Bypass silent with **Never play unfiltered
  sound** ticked, and the trim, delay and that tick back with a saved project;
  and Undo after choosing Manual going back to the earlier Gain in REAPER. In
  Logic Pro that Undo was not tried.
- <!-- full releases --> The x64 Windows installer and its VST3 plug-in were
  also tried by hand, on Windows 11 on Arm at 200% scaling: an upgrade from
  1.4.99; in 64-bit REAPER 7.86 the window's keys, Undo, a refused filter,
  **Solo**, a trim and a delay, silent Bypass with **Never play unfiltered
  sound** ticked, those settings back with a saved project, and Narrator; an
  example played in 64-bit Audacity 3.7.9; and the installed Convolver Doctor.
  These add to the automatic checks; they are not the full host test that the
  Mac installers had, so the known limitations still list Windows as without
  one.
- The Linux window was used on an Ubuntu 26.04 desktop in a virtual machine, in REAPER 7.86 and
  Ardour 9.0, with Qt 6 and with GTK 4, in a build of this release's source
  for 64-bit Arm rather than the x86-64 package: the keyboard, Undo in REAPER,
  125% and 200% scaling, and Orca, which names a refused file but does not go
  on to read out the cause. Before the packages were made, builds of the
  source were also used in Carla 2.5.10 there, and driven by a script in
  REAPER 7.86 and Ardour 8.4 on an x86-64 test machine with no screen ([Linux
  hosts]({base}/blob/{tag}/docs/project/host-compatibility.md#linux-hosts)).
- To build the Linux window from this release's source with GCC 16, use an
  earlier GCC, such as 15: GCC 16.2 stops at `::_exit` in its Qt 6 program.
  The package is not affected.
- <!-- previews --> The packages also ran on test machines that had never
  built Convolver. The Windows and macOS ones were installed, run and
  removed on Windows Server 2025, on Windows 11 on Arm, where the x64
  package ran under the x64 emulation built into Windows (GitHub has no
  Windows 11 machine for x86-64), and on macOS 15 on Apple silicon and
  Intel. The Linux ZIP was unpacked and run on Ubuntu 22.04 and 24.04,
  Debian 12 and Fedora.
- Opening a project in an earlier version: a project or preset saved with a
  speaker's mute, trim, delay, polarity or name, or with **Never play
  unfiltered sound**, cannot be opened by 1.4.99 or earlier ([an older
  Convolver]({docs}/line-up-speakers.md#when-the-filter-changes)); one with
  none of these opens there as before. A project
  or preset that holds a configuration list of two or more entries, saved
  with this version, is refused by 1.0.0 and earlier as saved by a newer
  version; one holding a single filter opens there as before
  ([configuration lists]({docs}/plugin-filters.md#configuration-lists));
  1.2.7 and later open it too. VST3 and the Audio Unit before 1.3.32, and
  LV2 before 1.4.14, do not open a project whose filter, or any
  entry of whose list, has more than eight inputs or outputs, which this
  version can save in every format even on a stereo track. An LV2 session that uses one of
  1.4.14's new layouts (4→4, 9→9, 12→12, 16→16 or an Ambisonic one)
  needs 1.4.14 or later, as earlier versions do not have that
  plug-in. A project saved in Estimated with 1.0.0 or earlier plays at the
  figure 1.2.7 introduced ([projects from earlier
  versions]({docs}/plugins.md#projects-from-earlier-versions)).
- Coming from an earlier version: what was checked
  on which version, and what changes for projects saved with earlier
  versions, is in [1.4.99's notes]({base}/releases/tag/v1.4.99),
  [1.4.82's notes]({base}/releases/tag/v1.4.82),
  [1.4.71's notes]({base}/releases/tag/v1.4.71),
  [1.4.53's notes]({base}/releases/tag/v1.4.53),
  [1.4.31's notes]({base}/releases/tag/v1.4.31),
  [1.4.14's notes]({base}/releases/tag/v1.4.14),
  [1.3.32's notes]({base}/releases/tag/v1.3.32),
  [1.3.22's notes]({base}/releases/tag/v1.3.22),
  [1.2.19's notes]({base}/releases/tag/v1.2.19), [1.2.7's
  notes]({base}/releases/tag/v1.2.7), [1.0.0's
  notes]({base}/releases/tag/v1.0.0), [0.23.2's
  notes]({base}/releases/tag/v0.23.2) and the
  [changelog]({base}/blob/{tag}/CHANGELOG.md).
