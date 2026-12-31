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

1.5.0

## What changed

- **Compare two filters by ear.** **Compare With Another Filter…** in the
  Choose Filter menu puts a second filter beside the one that plays, and a
  click switches between them with no gap. **Match levels** turns the louder
  one down, so that neither seems better only because it is louder. On macOS
  and Windows, **Start Blind Test** hides which is which until you ask, and
  Response draws both filters and the difference between them. Both run while
  you compare, so they take the processor time of both. When you remove one,
  the other plays on as loud as it was. The window on Linux compares two
  filters too, without the blind test and Response ([compare two filters by
  ear]({docs}/compare-two-filters.md)).
- **Hear what an edit did, on macOS and Windows.** With **Auto-Reload While
  Window Is Open** ticked, save the filter again in the program that makes it:
  Convolver keeps the version before, and you switch between **Before** and
  **Now**, equally loud, until you keep one ([before and after an
  edit]({docs}/compare-two-filters.md#compare-a-file-before-and-after-an-edit)).
- **Projects this version saves that 1.5.0 and earlier cannot open.** They are
  a project or preset that holds two filters to compare; one saved after you
  removed A and kept B, even if you have chosen another file since; and one
  with a filter too large for earlier versions to save. The older version plays
  silence, and saving the project there loses its filter, so update every
  computer that opens it. While you compare Before and Now, the project saves
  only the one that plays, but 1.5.0 cannot open that either if **Match
  levels** is turning it down ([filters and
  projects]({docs}/compare-two-filters.md#names-other-filters-and-projects)).
- **Load filters without writing a list, on macOS and Windows.** Two arrows
  beside **Choose Filter** step through the filters in a folder, passing over
  those that do not suit the track. A left and a right IR file, dropped or
  chosen together, load as one filter. A folder that holds one filter at
  several sample rates loads as one list, and the right one plays at each rate
  ([stepping through a folder]({docs}/plugin-filters.md#stepping-through-a-folder),
  [a left and a right file]({docs}/plugin-filters.md#a-left-and-a-right-file),
  [a folder of sample rates]({docs}/plugin-filters.md#a-folder-of-sample-rates)).
  Dropping several files at once used to load the first and ignore the rest;
  now they are one pair, or are refused with the reason.
- **Take a speaker alignment to another program.** **Save Aligned Copy…**, on
  macOS and Windows, writes the trims, delays and polarities you set under
  **Speakers** into a new `.cfg` beside the original, and never replaces a
  file. It needs a `.cfg` filter, and a muted speaker plays in the copy, as a
  `.cfg` cannot hold a mute. **Use the Copy** goes on with it here at the same
  sound ([save an aligned
  copy]({docs}/line-up-speakers.md#4-take-the-alignment-to-another-program)).
- **Watch the curves while you adjust a speaker, on macOS and Windows.** In a
  window about 1,070 points wide or more, **Speakers beside Response** shows
  both at once. Speakers also shows the peak of the sound coming into
  Convolver, and warns when it is too loud before the filter touches it
  ([Speakers beside
  Response]({docs}/plugin-window.md#speakers-beside-response),
  [the input's peak]({docs}/plugin-window.md#input-peak)).
- **The Linux window says more.** It lists what the project does with each
  speaker, and has **Reset All Alignment…** and **Never play unfiltered
  sound**. The status has a symbol and a colour. When a filter is refused,
  Orca reads the whole explanation instead of only its first line ([the window
  on Linux]({docs}/plugin-window.md#on-linux)).
- **Make one filter of several.** `convolver --combine room.cfg crossover.cfg
  --output both.cfg` writes a new filter that does what the others do one
  after the other, such as a room correction and then a crossover ([combining
  filters]({docs}/command-line.md#combining-filters)). `convolver-preset
  --bank` puts two filters to compare in one preset ([two filters in one
  preset]({docs}/presets.md#two-filters-in-one-preset)).
- **Check for yourself that the output is right.** Every package now holds a
  recording, a reverb and the exact result, and a guide shows how to compare
  Convolver's output with it: the difference is about −130 dB ([test that the
  output is correct]({docs}/null-test.md)). Another new guide gives the
  processor time that twelve common filters take on four computers, and their
  memory
  ([what one plug-in can handle]({docs}/supported-workloads.md)).
- **Some larger filters fit in a project.** A filter that was refused as too
  large to save is now accepted if its impulse responses have 16-bit or 24-bit
  samples and fit in 64 MiB at that size ([when a filter does not
  fit]({docs}/plugin-filters.md#when-a-filter-does-not-fit)).
- **LV2's `status` has a sixth value, 5, Mismatch**, for a filter that is kept
  but silent because it does not fit the session's sample rate or channels. It
  showed 2, Load failed, before. If you automate or script on `status`, look
  for 5 as well as 2 ([LV2 ports]({docs}/plugin-lv2.md#lv2-ports)).
- **One preset for a whole list.** `convolver-preset --whole-list` keeps every
  entry of a configuration list in a VST3 or Audio Unit preset, which then
  plays the one that suits the track ([make a
  preset]({docs}/presets.md#make-a-preset)). The example
  `first-use-formats.vstpreset` is such a preset now. It held only the stereo
  filter for 96 kHz, and was refused at other rates; load the new one to have
  them all.
- On macOS and Windows, Response's plot is drawn whole in a low window, or the
  window says to scroll down for it. Long names beside the plot are no longer
  cut off in the middle of a letter, and "Reloads when … changes." shortens
  only the file's name. VoiceOver no longer reads out the names of the window's
  small pictures. On Windows, a file dialog closes with the window it came
  from, and Narrator says where the focus is after a menu closes.

## Known limitations

- On Linux the VST3 plug-in's window is a smaller one: Choose Filter…, two
  filters to compare, the status and any problem, Bypass, Gain, Gain mode, Mix
  and Latency, and what is set for each speaker, without Response, Details and
  the controls for one speaker. It needs Qt 6 or GTK 4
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
- LV2 plays two filters to compare as a project or preset holds them, but has
  no control to switch between them ([two filters in one
  preset]({docs}/presets.md#two-filters-in-one-preset)).
- <!-- previews --> This is a preview. Its own files were checked only
  automatically, on macOS, Windows and Linux test machines: nobody has used
  them in a host yet ([what was checked on 1.5.0, the last full
  release]({base}/blob/{tag}/docs/archive/reviews/2026-12-27-release-evidence-1.5.0.md)).
  What nobody has checked by hand on either version includes the whole
  window with VoiceOver, what is new in this version with Narrator, the 32-bit
  Windows package, and the Linux packages in a desktop host.
- <!-- full releases --> Not verified on this release's files, and to follow
  it: an independent walkthrough of the guides by someone outside the
  project; long listening in any host; this release's Windows and Linux
  packages in a host, by hand; in a host, by hand, stepping through a folder,
  a left and a right file, a folder of sample rates, **Before** and **Now**,
  **Save Aligned Copy…** and Speakers beside Response, which automated tests
  of the window cover;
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

- Checks of the changes since 1.5.0 include automated tests, on GitHub's
  test machines for macOS, Windows and Linux: two filters compared, switched,
  matched and removed from the window on each system, saved with the project
  and restored in all three plug-in formats, with every sample compared as the
  switch is made; on macOS and Windows, the blind test, a file saved again
  while it plays, stepping through a folder, a left and a right file, a folder
  of sample rates, **Save Aligned Copy…**, and Speakers beside Response with
  the input's peak; the Linux window's controls, keyboard and spoken results
  with Qt 6 and GTK 4, and the window opened by pluginval; filters written by `--combine`
  against an independent calculation in double precision; the null test from
  the installed package; and each Windows package upgraded from the previous
  release and run beside the other.
- <!-- full releases --> On macOS, a script worked this release's own signed
  packages in REAPER 7.86 on an Apple silicon Mac, the Intel one under
  Rosetta, and compared each result with the command-line tool's: the echo
  example, Gain, Auto (Estimated), Bypass, a project saved in 1.5.0 and
  reopened, and two filters to compare, saved and reopened. In a small host
  of the project's own it also dropped a filter on the window and one for
  another sample rate, typed a Gain, and played a list at three rates.
  And in the plug-ins' own windows on the same Mac, with the sound checked in
  a capture of it: in REAPER, a list at 48 kHz, comparing two filters, and a
  blind test; in GarageBand, the version, and the echo example at 44.1 kHz
  with and without bypass.
- What was used by hand on 1.5.0, its own files on macOS and on Windows 11 on
  Arm and a build of its source on an Ubuntu desktop, is in [its
  record]({base}/blob/{tag}/docs/archive/reviews/2026-12-27-release-evidence-1.5.0.md).
  This version changes the window on each of them.
- <!-- previews --> The packages also ran on test machines that had never
  built Convolver. The Windows and macOS ones were installed, run and
  removed on Windows Server 2025, on Windows 11 on Arm, where the x64
  package ran under the x64 emulation built into Windows (GitHub has no
  Windows 11 machine for x86-64), and on macOS 15 on Apple silicon and
  Intel. Each Linux ZIP was unpacked and run on Ubuntu 22.04 and 24.04,
  Debian 12 and Fedora.
- Opening a project in an earlier version: a project or preset that holds two
  filters to compare, was saved after A was removed and B kept, or holds a
  filter that fits only as 16-bit or 24-bit samples cannot be opened by 1.5.0 or earlier ([two filters in one
  preset]({docs}/presets.md#two-filters-in-one-preset)). One saved with a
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
  versions, is in [1.5.0's notes]({base}/releases/tag/v1.5.0),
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
