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

1.6.19

## What changed

- **Compare up to eight filters.** **Add Filter to Compare…** in the Choose
  Filter menu puts another filter beside the one that plays, and
  **Compare with…** chooses which of the others to hear next (on Linux, both
  are in the menu). **Match levels** makes them all equally loud. Two filters
  run at a time, so once playback is steady a third and later ones take memory
  and no more processor time. Switching to a filter that was idle can take more
  for a moment, while it catches up. Two idle filters catch up one after the
  other, so the second is ready later. On macOS and Windows, **Before** and **Now** work while you compare
  several ([compare more than
  two]({docs}/compare-two-filters.md#compare-more-than-two)).
- **Switch filters from the host.** A new control, **Filter Slot**, chooses
  which of the filters plays. Automate it, or use it from the host's own
  controls, in LV2 too, which has no window ([switch from the
  host]({docs}/compare-two-filters.md#switch-from-the-host-or-among-more-than-two)).
  `convolver-preset --bank` makes a preset of two to eight filters
  ([presets]({docs}/presets.md#two-or-more-filters-in-one-preset)).
- **Try reverbs at one level.** With **Match loudness** ticked and Gain mode at
  Manual, a reverb file plays about as loud as the sound going in, whatever
  level it was recorded at, and Gain is added on top. A `.cfg` that routes the
  sound like a direct load also qualifies, except in a multi-entry list.
  On macOS and Windows it is in the window's new **Reverb** view, with Width
  ([Match loudness]({docs}/plugin-settings.md#match-loudness)).
- **Make a reverb narrower or wider.** **Width** goes from mono at 0% to 200%.
  It leaves the dry sound alone and can be automated. With any filter that
  protects a speaker driver, tick **Never play unfiltered sound**, which also
  turns Width off. Where you can't, as in LV2, leave Width and Mix at 100% and
  Bypass off: Width can otherwise send bass to a tweeter
  ([Width]({docs}/plugin-settings.md#width), [crossovers, Bypass and
  Mix]({docs}/crossovers-and-bypass.md#stay-safe)).
- **Line up other tracks with a linear-phase filter.** **Report filter
  delay**, beside Latency, tells the host how long the filter itself holds the sound back, so
  that the host can delay the other tracks to match. The window says why when
  a filter has no single delay to report. Leave it off when you play or
  monitor live ([Report filter
  delay]({docs}/plugin-settings.md#report-filter-delay)).
- **Projects this version saves that 1.6.19 and earlier cannot play as
  saved.** One that holds more than two filters is refused. So is a VST3
  project or preset saved with Match loudness, Width or Report filter delay
  away from its default; the older version then plays silence, and saving the
  project there loses its filter. The older Audio Unit and LV2 plug-ins open
  such a project but ignore the three settings, so that a reverb can play
  **much louder**: turn the volume down first, or update every computer that
  opens it. With the settings at their defaults, projects open there as before
  ([old and new versions]({docs}/presets.md#old-and-new-versions)).
- **A Linux package for 64-bit Arm.** `linux-aarch64` holds the same plug-ins,
  window, tools and guides as the x86-64 package. Both need glibc 2.35 or later
  and a 64-bit host for the same processor ([which file to
  take]({docs}/install.md#linux)).
- **The window on Linux.** A number you select in the box of Gain or Mix to
  type over stays selected when the host changes a setting at that moment.
  Before, what you typed could be added to the old number. After a click, or
  after you close the file chooser, **Space** now goes to Convolver even in a
  host that is slow to answer. Before, such a host could get it and start to
  play. The menu says why a filter you compare cannot play on this track.
- **Presets.** A preset saved after you removed all but one filter from a
  comparison can be used in a new one. When `convolver-preset` is given wrong
  options it says what is wrong and how to fix it, not the whole manual.
- **The blind test gives nothing away.** Started while a filter was still
  catching up, it could let one side begin sooner than the other, or play a
  moment of the previous filter. Now it stays silent until both filters are
  ready, also when you stop and restart playback meanwhile, so the pause is
  the same whichever is drawn first. It can last longer than half a second
  ([choose without knowing which is
  which]({docs}/compare-two-filters.md#3-choose-without-knowing-which-is-which)).
- **Less work for large matrices.** A filter that sends several inputs to the
  same speaker, such as a room-correction matrix, can use less processor time.
- **Clip-safe keeps its promise when paths nearly cancel.** With a filter whose
  paths from one input to one output almost cancel each other, **Clip-safe
  (Static)** and the command line's `no-clip` could make the output clip,
  because they also raised a tiny rounding error. None of the ordinary
  filters tried came near this. A few shared multichannel filters now play quieter in both
  automatic gain modes. A `no-clip` render to 16-bit or 24-bit samples stops
  with a message where it would still clip
  ([gain]({docs}/command-line.md#gain-and-attenuation)).
- Smaller faults put right: two files such as `Old.wav + Hall L.wav` and its
  right-hand partner are read as the pair they are; in Response, the decay
  times of a silent filter say that it is silent, the arrow keys move all the
  way along a very short filter's decay, and two filters are no longer called
  equally loud "at every frequency" where they differ only in quiet parts. On
  Windows, a screen reader reads a speaker's new name as soon as you change it.
- The [user-guide website](https://jrp2014.github.io/convolver/) remembers
  whether you use macOS, Windows or Linux, and shows the steps for that system.

## Known limitations

- On Linux the VST3 plug-in's window is a smaller one: Choose Filter…, up to
  eight filters to compare, the status and any problem, Bypass and the
  settings, and what is set for each speaker, without Response, Details, the
  blind test, **Before** and **Now**, the steps through a folder and the
  controls for one speaker. It needs Qt 6 or GTK 4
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
  and 1.10 can crash when a filter file is chosen after opening a preset that
  changes a setting, which starting Jalv with a preset of that filter avoids ([LV2]({docs}/plugin-lv2.md)). In
  hosts built on JUCE, pluginval among them, closing the plug-in waits up to
  100 ms for a queued Latency, Gain mode or fault report. Since 0.13.24 this
  mitigates a host crash rather than ruling it out: a file request the host
  works after closing, or a request delayed over 100 ms by another plug-in's
  work, can still reach the closed plug-in and crash the host.
- On Linux and in LV2 nothing in the plug-in changes one speaker's mute, trim,
  delay or polarity. Settings saved in a project or preset on macOS or Windows
  play as saved. The window on Linux can clear them all, and has **Never play
  unfiltered sound**; LV2 has neither ([line up speakers while
  listening]({docs}/line-up-speakers.md)).
- The host cannot switch between filters that together need more than 256 MiB
  once they are ready to play, which is about five stereo reverbs of 30
  seconds at 48 kHz. Filter Slot then changes nothing and Convolver says why.
  Convolver's window still switches between them; in LV2, which has none, use
  fewer or shorter filters ([switch from the
  host]({docs}/compare-two-filters.md#switch-from-the-host-or-among-more-than-two)).
- <!-- previews --> This is a preview. Its own files were checked only
  automatically, on macOS, Windows and Linux test machines: nobody has used
  them in a host yet ([what was checked on 1.6.19, the last
  full release]({base}/blob/{tag}/docs/archive/reviews/2026-12-29-release-evidence-1.6.19.md)).
  What nobody has checked by hand on either version includes the whole
  window with VoiceOver, what is new in this version with Narrator, the 32-bit
  Windows package, and the Linux packages in a desktop host.
- <!-- full releases --> Not verified on this release's files, and to follow
  it: an independent walkthrough of the guides by someone outside the
  project; long listening in any host; this release's Windows and Linux
  packages in a host, by hand, and the 64-bit Arm Linux one in any host at all; in a host, by hand, which automated tests cover:
  comparing more than two filters, **Filter Slot**, **Match loudness**,
  **Width**, **Report filter delay**, stepping through a folder, a left and a
  right file, a folder of sample rates, **Before** and **Now**, **Save Aligned
  Copy…** and Speakers beside Response;
  Undo in REAPER after a change of Gain or of its mode; the window's size after a host restarts;
  VoiceOver on macOS and a screen reader on Windows; Audacity; the stereo and crossover journeys in a host;
  a 7.1.4 or 9.1.6 track in a host (12 or 16 channels, checked only by
  automated tests); the window's Processing time figures in a host;
  every place the keyboard reaches in the window, in a host, on macOS;
  the window resized by dragging, in REAPER on macOS; the window near the bottom of the screen, on macOS;
  Routing's columns after a move to a monitor with another scale;
  closing the window while Response is still working out a filter; the gain reduction meter in Studio One; foobar2000, Pedalboard and
  Qtractor with this release's packages, as their fixes were checked on
  test builds; and GarageBand's Latency changes and recent files ([checks
  left]({base}/blob/{tag}/docs/project/status.md#checks-left-before-publication)).
- On Windows, Narrator does not say "Data copied" after **Copy Data** in
  Response's **Plot options**, though the data is copied and "Copied" shows
  beside the button.
- <!-- generated -->
- On Windows, REAPER lets you make its FX window smaller than Convolver needs.
  It then adds scroll bars of its own, and **Bypass** and Latency can be out of
  sight until you make the window larger ([REAPER]({docs}/plugin-hosts.md#reaper)).
- In hosts built on the JUCE framework, VST3's Gain can stay at an earlier
  value after automation, if a filter loads or Bypass changes just as the
  automation ends. The next change to Gain puts it right. Mix and Bypass can do
  the same ([hosts built on
  JUCE]({docs}/plugin-hosts.md#hosts-built-on-juce)).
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

- Checks of the changes since 1.6.19 include automated tests, on GitHub's
  test machines for macOS, Windows and Linux: three to eight filters compared,
  switched, matched and removed in the window on each system, switched by
  Filter Slot in all three plug-in formats, and saved and restored; what a person,
  the host and Auto-Reload may do to them, in random orders; and Match
  loudness, Width and Report filter delay in every format and window. The
  Linux window ran with Qt 6 and with GTK 4. Each Windows package was
  upgraded from the previous release and run beside the other.
- <!-- full releases --> On macOS, a script worked this release's own signed
  packages in REAPER 7.86 on an Apple silicon Mac, the Intel one under
  Rosetta. The echo example, Gain and Auto (Estimated) were compared with the
  command-line tool's output, as was a project saved in 1.6.19 and reopened;
  Bypass was compared with the sound going in; and two filters to compare
  played the same after saving and reopening. In a small host of the project's
  own it also dropped a filter on the window and one for another sample rate,
  typed a Gain, and played a list at three rates.
- What was used by hand on 1.5.0, its own files on macOS and on Windows 11 on
  Arm and a build of its source on an Ubuntu desktop, is in [its
  record]({base}/blob/{tag}/docs/archive/reviews/2026-12-27-release-evidence-1.5.0.md).
  The window has changed on each of them since.
- <!-- previews --> The packages also ran on test machines that had never
  built Convolver. The Windows and macOS ones were installed, run and
  removed on Windows Server 2025, on Windows 11 on Arm, where the x64
  package ran under the x64 emulation built into Windows (GitHub has no
  Windows 11 machine for x86-64), and on macOS 15 on Apple silicon and
  Intel. Each Linux ZIP was unpacked and run on Ubuntu 22.04 and 24.04,
  Debian 12 and Fedora.
- Opening a project in an earlier version: what 1.6.19 cannot open is under
  **What changed**. A project or preset that holds two filters to compare,
  was saved after A was removed and B kept, holds one filter that still plays
  at the lower level **Match levels** gave it, or holds a filter that fits only
  as 16-bit or 24-bit samples cannot be opened by 1.5.0 or earlier ([two filters in one
  preset]({docs}/presets.md#two-or-more-filters-in-one-preset)). One saved with a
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
  versions, is in [1.6.19's notes]({base}/releases/tag/v1.6.19),
  [1.5.0's notes]({base}/releases/tag/v1.5.0),
  [1.4.99's notes]({base}/releases/tag/v1.4.99),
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
