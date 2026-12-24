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

1.4.71

## What changed

- **New on Windows: Convolver Doctor.** `convolver-doctor.exe`, in `bin`
  beside the command-line tools in both Windows packages, and on this page
  as its own download, which runs on every Windows computer even when
  Convolver will not install, describes Convolver on the computer for a
  problem report: Windows and its Visual C++ runtimes, the installers'
  entries, every copy of the plug-in in the folders hosts scan and which
  copy each kind of host finds, and the Convolver log's recent sessions.
  It lists first what needs attention, such as two copies the same kind of
  host can find, and changes nothing. **Copy Report** copies the report
  with your account's folders shown as `%USERPROFILE%` and
  `%LOCALAPPDATA%` ([Convolver
  Doctor]({docs}/report-a-problem.md#convolver-doctor)).
- **A Windows upgrade no longer removes the version you have while a
  host holds its files.** Before it changes anything, setup now checks that Windows
  will let it remove each file of the earlier version, and that each drive
  has room for the new files. If a plug-in host or another program still
  has one of them open, setup stops with a message naming the file, and
  the earlier version stays installed and works: close your hosts, or
  restart Windows, and run setup again. Before, an upgrade could start
  removing the earlier version and stop half-way, leaving no Convolver
  installed. These checks cannot foresee everything, such as a file opened
  just after them: run setup again once the cause is gone ([upgrading on
  Windows]({docs}/install.md#upgrading-on-windows)).
- **The window opens on the screen.** In GarageBand, where the window
  cannot be resized, it now always opens at 560 × 640 points, instead of
  at a size you gave it in another host, which could run off a laptop's
  screen. In every host, a window that remembers a large size leaves room
  for the host's own frame, so the host's title bar and the plug-in's
  header stay on the screen; on Windows it measures the monitor the
  host's window is on rather than the main one ([opening the
  window]({docs}/plugin-window.md#opening-the-window)).
- **Response's finding agrees with its plot.** The finding about the
  selected speaker now reads its levels at the smoothing the plot shows,
  and names it, so its figures are the ones on the curve: before, it
  always used 1/6-octave smoothing, and with Smoothing at None could say
  −9.2 dB where the plot's Largest cut said −12.9 dB. At another smoothing,
  More about this filter adds the 1/6-octave reading, which `convolver
  --inspect --response` keeps. Each curve's label at the end of the plot is
  now in the text colour, after a short sample of the curve's colour and
  line, and easy to read; before, faded labels could be as faint as 2.3:1
  against the plot on Windows ([Convolver's
  window]({docs}/plugin-window.md#what-the-window-shows)).
- **Escape cancels a value you are typing, on macOS too.** In the Gain or
  Mix box, Escape now puts the current setting back and sets nothing, in
  the VST3 plug-in and the Audio Unit, as on Windows. Before, the number
  stayed in the box, and closing the window or leaving the box could still
  set it and change the sound. With nothing typed, the VST3 plug-in leaves
  Escape to the host, so in REAPER a second Escape closes the FX window
  ([Convolver's window]({docs}/plugin-window.md#what-the-window-shows)).
- The status word at the top of the window keeps one place and width, so a
  change between Waiting for host, Active and Bypassed no longer moves the
  filter's name or the status, on macOS and Windows.
- On macOS, a problem's explanation, such as a refused file's, no longer
  runs onto the bottom border of its box. On Windows, Technical details
  end with their last line, without an empty line or two after it.
- The Convolver log, and the Software line of **Copy Diagnostics**, say
  whether the 32-bit or 64-bit plug-in is running and which installed file
  the host loaded, so a log shows which copy a host chose ([the Convolver
  log]({docs}/plugin-status.md#the-convolver-log)).
- On Windows, setup leaves alone a `Convolver.vst3` in your account's VST3
  folder that has no plug-in for the kind of host it installs for (32-bit
  or 64-bit), such
  as the other package's copied there by hand, and now says at the end
  that those hosts may not find the version it installed, since they look
  in that folder first ([upgrading on
  Windows]({docs}/install.md#upgrading-on-windows)). The 32-bit and 64-bit
  packages can be installed side by side, and neither changes the other's
  files.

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
  on Windows; Convolver Doctor on a Windows desktop; the gain reduction meter in Studio One; foobar2000, Pedalboard and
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
- GarageBand's Undo does not take back a change to a plug-in's settings, as
  with Apple's own AUPeakLimiter: straight after you insert Convolver, it removes it from
  the track, and Redo brings it back
  ([GarageBand]({docs}/plugin-hosts.md#garageband)).
- GarageBand never lets a plug-in read the Downloads or Desktop folder,
  even a file chosen in Convolver's window: copy the filter's folder, with
  its sound files, into your Music folder, for example `Music/Convolver`,
  and choose it there, as the window advises ([GarageBand]({docs}/plugin-hosts.md#garageband)).

## Checks and earlier versions

- Checks of the changes since 1.4.71 include automated tests, on GitHub's
  test machines for macOS, Windows and Linux: each Windows installer
  stopping, with every file left as it was, while the earlier version's
  uninstaller, plug-in or a tool is held open (on Windows Server 2022), and
  installing again over itself with its uninstaller or plug-in held open,
  on Windows Server 2022 and 2025 and Windows 11 on Arm; both Windows
  packages installed on one machine in both orders, each upgraded from the
  previous release and opened in the VSTHost of its own architecture; the
  64-bit VSTHost 1.58 starting the x64 plug-in in stereo; the window's
  opening size, with a large remembered size, in the Audio Unit opened out
  of process as GarageBand opens it; at sizes from 560 × 640 to
  3440 × 1440, through no filter, a filter, Bypass, a refusal and each
  workspace, Choose Filter, the whole status word, Bypass, the workspace
  bar and playback inside the window and each problem shown whole or
  scrolling, and on Windows a long refusal, Bypass and each workspace again
  at 125% to 250% scaling; the top line's controls staying put as the
  status changes; in both Mac windows, Escape cancelling a typed Gain or Mix
  value, with nothing set on closing the window afterwards, and in the VST3
  plug-in the next Escape left to the host; Convolver Doctor's report against made-up installations,
  and each installed copy run with both Windows packages installed,
  changing nothing; Response's finding read at the plot's smoothing and at
  1/6 octave; and the log's session line naming the word size and file.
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
  versions, is in [1.4.71's notes]({base}/releases/tag/v1.4.71),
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
