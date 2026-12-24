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

1.4.53

## What changed

- **New: Response, what the filter does, in the window.** On macOS and
  Windows the window opens on **Show: Response**, which draws what the
  playing filter does from each input to each speaker: its impulse,
  frequency response, phase and group delay, decay, and a table of its
  routing, with the finding about the selected speaker in words, a
  suggestion where there is one, and that speaker's level. **Plot options**
  holds the smoothing, a cursor that reads each curve's value, and
  **Copy Data**, which copies the curves for a spreadsheet. With **Plot
  shows: Filter only** it draws the same numbers as `convolver --inspect
  --response` ([Convolver's window]({docs}/plugin-window.md#what-the-window-shows)).
- **The window keeps its size.** Nothing it shows makes it grow, shrink or
  move a control under the pointer: the filter's name, Bypass and the
  **Show** bar stay at the top, a problem appears under them, Gain, Mix
  and Latency stay at the bottom, and Response, Speakers or Details
  scrolls between them. On Windows, the mouse wheel over Gain, Mix, Gain
  mode or Latency now scrolls the window unless that control has the
  focus, so scrolling through the window no longer changes a setting.
  Where the host allows (GarageBand does not),
  drag its corner to make it
  larger (from 560 points wide): the plot and tables take the room while
  text stays easy to read, and it opens at the size you last gave it, or
  560 × 640 ([opening the
  window]({docs}/plugin-window.md#opening-the-window)).
- **Upgrading on Windows finishes.** Installing over an earlier version
  could stop half-way with "Cannot remove the previous uninstaller",
  after removing that version, leaving no Convolver installed; it did on
  Windows 11 on Arm. Every earlier Windows installer could do this. If
  Windows still holds the old uninstaller, setup now moves it aside for
  Windows to delete at the next restart and carries on. If Windows will
  not let it be moved either, setup stops before installing anything and
  asks you to restart Windows and run it again; the earlier version is
  already removed by then ([upgrading on
  Windows]({docs}/install.md#upgrading-on-windows)).
- On Windows, the status word beside the dot at the top of the window
  shows whole after it changes. After a longer word, such as "Bypassed",
  it could be cut short ("Acti") or missing until the window was drawn
  again.
- In REAPER, a key that the focused control in the VST3 window uses stays
  with it: Space presses a focused button on macOS instead of starting
  playback, and on Windows Return sets and Escape cancels what you typed
  in the Gain or Mix box without closing the window
  ([REAPER]({docs}/plugin-hosts.md#reaper)).
- On Windows, the window now gives screen readers the Gain and Mix
  sliders' settings, such as "−12 dB" and "100% wet", rather than a
  percentage of the slider's travel, and announces a file it refuses,
  once, as it appears. Windows' UI Automation reads them so in automated
  tests; whether Narrator speaks them so has not been checked yet
  ([on Windows]({docs}/plugin-window.md#on-windows)).
- In hosts that show a plug-in's gain reduction, such as Studio One, the
  VST3 plug-in now reports how far its Gain turns the filtered sound down.
  Nothing changes in other hosts; it has not been seen in Studio One yet
  ([plug-in settings]({docs}/plugin-settings.md)).
- On macOS, Technical details shows when there is more to read below.
  The Software line in Technical details and Copy Diagnostics now says
  that the commit it names is the plug-in SDK's, not Convolver's.
- The [Carla guide]({docs}/plugin-hosts.md#carla) warns that Carla 2.5.10
  can lose VST3 Latency and Gain mode edits made with the rack slot off,
  and [Troubleshooting]({docs}/troubleshooting.md#a-plug-in-plays-silence)
  shows how to read the Mismatch warning for a list.

## Known limitations

- On Linux the VST3 plug-in has no window yet. Load a filter from the host's
  preset menu (each example comes with a `.vstpreset`, and
  `convolver-preset` makes one from your own filter) and set Gain, Mix and
  Latency in the host's own controls ([load a
  preset]({docs}/first-sound-in-a-host.md#optional-load-a-preset)).
- <!-- previews --> The LV2 plug-in (Linux) has no window: choose a filter
  with the host's file chooser for its Filter parameter, where the host
  shows one, or load an LV2 preset made with `convolver-preset` ([plug-in
  presets]({docs}/presets.md)), and set Gain, Mix and Latency with the
  host's own controls. Each channel layout is its own plug-in. It was
  checked automatically, with lilv, lv2lint, pluginval and headless Ardour 9
  sessions, from a source build in PipeWire 1.6.8 on virtual devices, and
  in GitHub's overnight tests in headless Jalv and Carla. For this preview,
  nobody has used it in a desktop host yet. See the
  [tests of other builds]({base}/blob/{tag}/docs/project/host-compatibility.md#linux-hosts). In hosts built on JUCE,
  pluginval among them, closing the plug-in waits up to 100 ms for a queued
  Latency, Gain mode or fault report. Since 0.13.24 this mitigates a host
  crash rather than ruling it out: a file request the host works after
  closing, or a request delayed over 100 ms by another plug-in's work, can
  still reach the closed plug-in and crash the host.
- <!-- full releases --> The LV2 plug-in (Linux) has no window: choose a filter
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
- <!-- previews --> This preview’s Windows window has been checked only automatically,
  on GitHub's Windows test machines: it opens, and the plug-in validator's window tests
  pass. Nobody has tried it in a Windows host or with a screen reader yet.
- <!-- full releases --> Not verified on this release's files, and to follow
  it: an independent walkthrough of the guides by someone outside the
  project; listening in any host;
  VoiceOver on macOS and a screen reader on Windows; Audacity; the stereo and crossover journeys in a host;
  a 7.1.4 or 9.1.6 track in a host (12 or 16 channels, checked only by
  automated tests); the window's Processing time figures in a host;
  the window's Response view, resizing and keys in a host, on macOS and
  on Windows; the gain reduction meter in Studio One; foobar2000, Pedalboard and
  Qtractor with this release's packages, as their fixes were checked on
  test builds; and GarageBand's Latency changes and recent files ([checks
  left]({base}/blob/{tag}/docs/project/status.md#checks-left-before-publication)).
- <!-- generated -->
- <!-- previews --> A developer preview. The project has tried previews in
  REAPER, GarageBand and Audacity on one Mac and checks every package
  automatically on macOS, Windows and Linux; nobody has listened to a
  preview in a host or followed the guides from outside the project yet. What
  was checked, and on which version, is under "Checks and earlier versions"
  below and on the [status
  page]({base}/blob/{tag}/docs/project/status.md#checks-left-before-publication).
- <!-- previews --> In Ardour, the VST3 plug-in on a Flexible-I/O track gets 2 inputs and 2
  outputs whatever the track has; a mono filter plays on each of them
  (checked by automated tests, not yet in Ardour's window), but a crossover
  cannot play; nor can a crossover on a Strict-I/O track, Ardour's default,
  in either format. On Linux use the LV2 plug-in on a Flexible-I/O track for
  a crossover ([Ardour]({docs}/plugin-hosts.md#ardour)).
- <!-- full releases --> In Ardour, a crossover cannot play in the VST3
  plug-in; on Linux use the LV2 plug-in on a Flexible-I/O track
  ([Ardour]({docs}/plugin-hosts.md#ardour)).
- GarageBand never lets a plug-in read the Downloads or Desktop folder,
  even a file chosen in Convolver's window: copy the filter's folder, with
  its sound files, into your Music folder, for example `Music/Convolver`,
  and choose it there, as the window advises ([GarageBand]({docs}/plugin-hosts.md#garageband)).
- In GarageBand you cannot resize Convolver's window, and it opens at the
  size you last gave it in another host, so a window made large in REAPER
  can run off a smaller screen in GarageBand: drag it back by its title
  bar, or make it smaller in REAPER, and GarageBand opens it at that size
  too ([GarageBand]({docs}/plugin-hosts.md#garageband)).

## Checks and earlier versions

- Checks of the changes since 1.4.53 include automated tests, on GitHub's
  test machines for macOS, Windows and Linux: the Response view's curves,
  taken from the analysis `--inspect --response` gives, its views, legend,
  cursor and Plot options menu, with the keyboard, and the names and
  values the window gives VoiceOver and Windows' UI Automation;
  the window's frame, Show bar and settings staying put through loads,
  refusals, workspaces and Gain modes, every note whole at the smallest
  width, and resizing at laptop, desktop and ultrawide widths; the keys
  REAPER passes to the VST3 window; the slider values and the refusal
  notification that a UI Automation client reads, not Narrator itself; the gain reduction a host is told, with six deliberate
  faults that each fail that test; the status word's pixels on the
  screen after it changes; the Audio Unit window's opening size, opened
  out of process as GarageBand opens it; and each Windows installer run
  again over itself while the previous uninstaller is held, on Windows
  Server 2022 and 2025 and Windows 11 on Arm.
- Opening a project in an earlier version: a project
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
  versions, is in [1.4.53's notes]({base}/releases/tag/v1.4.53),
  [1.4.31's notes]({base}/releases/tag/v1.4.31),
  [1.4.14's notes]({base}/releases/tag/v1.4.14),
  [1.3.32's notes]({base}/releases/tag/v1.3.32),
  [1.3.22's notes]({base}/releases/tag/v1.3.22),
  [1.2.19's notes]({base}/releases/tag/v1.2.19), [1.2.7's
  notes]({base}/releases/tag/v1.2.7), [1.0.0's
  notes]({base}/releases/tag/v1.0.0), [0.23.2's
  notes]({base}/releases/tag/v0.23.2) and the
  [changelog]({base}/blob/{tag}/CHANGELOG.md).
- <!-- previews --> An early preview, published before its last checks. Its
  new audio engine, which adds no delay at Latency 0, has been checked
  automatically, against an exact reference and the command-line tool, on
  macOS, Windows and Linux, and in Audacity exports on macOS; nobody has
  listened to it in a host yet. With the previous engine (0.12.12), on one
  Mac, renders and exports from REAPER and Audacity (VST3) and GarageBand
  (Audio Unit) matched the command-line tool, and saved projects reopened
  with their filter. Not yet checked: listening in any host, VoiceOver, the
  latest Audio Unit changes in GarageBand, and anyone outside the project
  following the guides. Checked on 0.18.10, built from its tag on one Mac
  (macOS 27.2.1, 22 November 2026), and not yet repeated on this version: in
  REAPER 7.86, the render, save and reopen from one command, stereo and
  six-channel renders matching after reopening, the ring-out kept through
  Stop, a 30-second filter at Latency 0 without underruns, and a project
  saved with 0.14.0 rendering the same in VST3 and the Audio Unit; in
  Audacity 4.0.2, a filter chosen with Choose… before playing; in GarageBand
  10.4.15, exports aligned exactly at Latency 0 and within 1.2e-7 at 1024.
  On the signed 0.22.27 and 0.22.33 Apple silicon VST3s, REAPER 7.86 rendered the
  identity, echo and repeat presets in agreement with the packaged CLI,
  reopened a saved project, and kept playing the previous filter after
  refusing a 44.1 kHz preset at 48 kHz. To retest on this preview: in
  GarageBand, presets, bypass, settings, a Latency change stopped and while
  playing, and the recent files and Reload in the Choose Filter menu; in
  Audacity, a configuration list chosen before playing (failed on 0.18.10,
  fixed in 0.18.12), the recent files, and save and reopen. The Windows and
  Linux packages were checked only automatically, on GitHub's test machines that had
  never built Convolver: the tools and examples ran from them, the plug-in's
  library loaded and listed its classes, and the Windows installer installed
  and removed itself, on Windows Server 2025 and on Windows 11 on Arm, where
  the package ran under the x64 emulation built into Windows (GitHub has no
  Windows 11 machine for x86-64); the 32-bit package was checked the same
  way on Windows Server 2025, loaded by a 32-bit Python. Nobody has used
  them in a host yet. The
  macOS packages were also installed and removed on such machines with macOS 15, on Apple silicon and Intel.
  [Status]({base}/blob/{tag}/docs/project/status.md#checks-left-before-publication)
  lists what is open. Other hosts are untested.
- <!-- previews --> In Audacity, a filter chosen with Convolver's Choose File…, even before
  playing, is kept for exports and saved projects, and one chosen from its
  recent files for exports (checked in Audacity 4.0.2 on macOS on 21
  November 2026 with a 0.16.14 test build, whose window had separate
  Choose… and Recent buttons; Choose… before playing was checked again on
  0.18.10 on 22 November; not yet repeated on this version; Audacity's own
  preset menu was last checked on 7 November 2026, with a build before the
  first preview). Reload and reloading when the file changes are checked
  only by automated tests.
- <!-- previews --> Checks of 1.0.0's changes included automated tests, on GitHub's
  test machines for macOS, Windows and Linux, of each package's
  `VERSION.txt`, and, on Linux, of the release's notes. Those of 0.23.2's changes
  included automated tests of the examples folder in
  every package, the Mac installer's removal of unchanged examples from
  `presets/` (on a simulated earlier installation), the new messages, on
  macOS a focused Mix box after a preset, the licence files in every package
  and installer, the Mac packages on macOS 15, and the window's
  examples-folder hint. On an unsigned build of 0.23.0 (6 December 2026),
  REAPER 7.86 (VST3) rendered, saved and reopened the stereo example in
  agreement with the command-line tool, on Apple silicon and with the Intel
  package under Rosetta, reopened a project saved with 0.22.87 at its saved
  Gain, and showed a preset's value in a focused Mix box; GarageBand
  10.4.15 (Audio Unit) exported three echoes 0.3 s apart, and none when
  bypassed, and showed a preset's value in the Mix box; Apple's
  auval passed on both architectures. That build lacked the window's
  examples-folder hint, which 0.23.2 added; a local build of 0.23.2's
  source showed it in REAPER and GarageBand. On the signed 0.22.87 Apple silicon
  packages, REAPER 7.86 (VST3) reopened a project saved with 0.22.79 at its
  saved Gain with the stereo echo, refused a 44.1 kHz preset while the
  48 kHz echo played with no dropout in a recording, stayed silent after a
  failed first load was saved and reopened until a filter was chosen, and
  showed Mismatch when the project changed to 44.1 kHz during playback and
  Active again at 48 kHz; in GarageBand 10.4.15 (Audio Unit) the window
  responded after 33 seconds idle, Gain, Mix and Latency agreed both ways
  with GarageBand's own controls, and exports held the echo, and none when
  bypassed. Those results were measured in recordings and renders, not
  listened to. Nobody has used the 32-bit plug-in
  in a host yet. For 0.23.2, 0.22.87, 0.22.79, 0.22.68, 0.22.41, 0.22.33
  and 0.22.27, see
  [0.23.2's notes]({base}/releases/tag/v0.23.2),
  [0.22.87's notes]({base}/releases/tag/v0.22.87),
  [0.22.79's notes]({base}/releases/tag/v0.22.79),
  [0.22.68's notes]({base}/releases/tag/v0.22.68),
  [0.22.41's notes]({base}/releases/tag/v0.22.41),
  [0.22.33's notes]({base}/releases/tag/v0.22.33) and
  [0.22.27's notes]({base}/releases/tag/v0.22.27). Earlier automated checks covered: new in
  0.22.10, the changes [its notes]({base}/releases/tag/v0.22.10) list; new
  in 0.19.21, the changes [its notes]({base}/releases/tag/v0.19.21) list;
  new in 0.18.29, the changes [its
  notes]({base}/releases/tag/v0.18.29) list, including the new way the VST3
  plug-in's two halves keep in step;
  new in 0.18.12, the changes [its notes]({base}/releases/tag/v0.18.12)
  list; new in 0.18.10, the changes
  [its notes]({base}/releases/tag/v0.18.10) list, apart from those checked
  on 0.18.10 above and the Audacity routes checked on the 0.16.14 test build;
  new in 0.14, the quicker restore of the playing filter and the saving once
  the sound has stopped; new in 0.13.20, the Gain mode, a `.vstpreset`
  chosen in the window, choosing a file on a track with more inputs than the
  filter's, and a preset or undo that keeps the playing filter.
- <!-- previews --> Since 0.13, Latency starts at 0 frames. Some projects saved with 0.12.12
  at its default of 256 frames open at 0; choose 256 again if you want its
  delay back ([projects from earlier versions]({docs}/plugin-settings.md#settings)).
- <!-- previews --> Opening a project in an earlier preview: in VST3, a project or preset
  saved with this version at Latency 0, the default, is refused as damaged
  by the first preview, 0.12.12, which plays silence and says so in its log,
  and one saved with a Gain mode other than Manual is refused by every
  preview before 0.13.20. In the Audio Unit and LV2, previews before 0.13.20
  have no Gain mode, so they play such a project at its Gain setting, which
  can be louder. In every format, a project or preset that holds a preset's
  own name, which includes every preset `convolver-preset` now makes and any
  project whose filter came from one, is refused by every preview up to
  0.18.29 as saved by a newer version; a project whose filter was chosen
  straight from a file still opens there. Projects and presets saved with
  earlier previews open in this one, except one whose filter is within 960
  samples of the largest an earlier preview accepted (see [0.22.10's
  notes]({base}/releases/tag/v0.22.10)).
