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
- **The keyboard works in Response's legend.** Choosing a speaker there from
  the keyboard keeps the focus on it. On Windows, Tab now also reaches every
  speaker, every workspace beside **Show**, and both **Start** and
  **Whole**, and Space chooses the one it reached: before, it skipped all
  but the chosen one, and did nothing after a choice in the legend until a
  click. Choosing **Start** or **Whole** there no longer clears the mark on
  the chosen speaker ([Convolver's window]({docs}/plugin-window.md#what-the-window-shows)).
- **Gain takes `-6dB`, typed without a space, on macOS.** Before,
  the unit needed a space before it, as in `-6 dB`: without one the box beeped
  and put the old value back. Windows already took both.
- **Response is right in more cases.** Impulse draws no First arrival mark
  for an output that stays silent, where it showed 0.000 ms to the left of
  the plot. On macOS, the cursor follows a drag that leaves the plot to the
  plot's end. The first time a choice in Response cannot be saved, the
  Convolver log says so, and two hosts saving at the same moment can no
  longer put every choice back to its default. In the VST3 plug-in on macOS,
  closing the window stops an analysis that is still running ([Convolver's
  window]({docs}/plugin-window.md#what-the-window-shows)).
- **Four fixes in the Windows window.** Turning high contrast on or
  off while the window is open now changes its colours in every host: before,
  a refused filter's explanation could be close to unreadable until you
  reopened the window. Clicking text in Response applies a value you are
  typing in the Gain or Mix box, as clicking other words did. Routing's
  columns fit again after the window moves to a monitor with another scale,
  and from 150% scaling a mark's words in the plot no longer cover its ring.
- A folder chosen, dropped or named as a filter is now called a folder, in
  all three plug-in formats and the command-line tools: the message used to
  blame a failed read or, on Windows, permissions. And after a mono filter was
  refused for the track's channels, Status says when those have changed
  since, instead of giving counts that no longer conflict.
- `convolver-equalizer-apo` gives the column of a mistake in a `.cfg` file,
  as well as its line, and `convolver --validate FILTER --profile portable-paths`
  warns about a colon in a file's name, which Windows cannot store
  ([publishing filters]({docs}/publish-filters.md)).
- A configuration list is refused if one of its files is replaced by another
  kind while it loads. Before, putting a B-format file in place of a
  four-channel impulse response at that moment could make the plug-in play
  it as true stereo ([configuration
  lists]({docs}/plugin-filters.md#configuration-lists)).
- The LV2 plug-in no longer stays on Loading, or shows the wrong file, when
  the host has no room for its reply once a filter has loaded.
- Running out of memory while Response analyses a filter is reported in the
  window, and no longer can close the host.
- A silent Windows installation (`/S`) on a computer without the Visual C++
  runtime ends with exit code 1, instead of waiting for an answer nobody
  can give ([Windows]({docs}/install.md#windows)).
- A Windows upgrade, silent or not, also stops before it changes anything
  when Windows does not let it examine one of the installed files
  ([upgrading on Windows]({docs}/install.md#upgrading-on-windows)).
- Coming from the 1.4.82 preview, the changes from the keyboard in
  Response's legend onwards are new, and Convolver Doctor no longer
  mistakes a copy of the plug-in in a folder below the shared VST3 folder
  for the installed one.

## Known limitations

- On Linux the VST3 plug-in has no window yet. Load a filter from the host's
  preset menu (each example comes with a `.vstpreset`, and
  `convolver-preset` makes one from your own filter) and set Gain, Mix and
  Latency in the host's own controls ([load a
  preset]({docs}/first-sound-in-a-host.md#optional-load-a-preset)).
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
- <!-- previews --> This is a preview. Its own files were checked only
  automatically, on macOS, Windows and Linux test machines: nobody has used
  them in a host yet. Version 1.4.80, whose plug-ins differ from these only
  in how the Mac window handles Escape, was tried in REAPER and GarageBand
  on one Mac, where the checks read meters and recordings and nobody
  listened, and in x64 REAPER in a Windows 11 on Arm virtual machine, for
  the upgrade from 1.4.71, the window and Convolver Doctor ([what was
  checked on 1.4.80]({base}/blob/{tag}/docs/archive/reviews/2026-12-24-release-evidence-1.4.80.md)).
  The Escape fix was tried in both Mac hosts on a test build. What nobody
  has checked by hand on either version includes the whole window with
  VoiceOver, any of it with Narrator or the keyboard alone on Windows, the
  32-bit Windows package, Audacity, and the Linux packages in a desktop
  host.
- <!-- full releases --> Not verified on this release's files, and to follow
  it: an independent walkthrough of the guides by someone outside the
  project; listening in any host;
  VoiceOver on macOS and a screen reader on Windows; Audacity; the stereo and crossover journeys in a host;
  a 7.1.4 or 9.1.6 track in a host (12 or 16 channels, checked only by
  automated tests); the window's Processing time figures in a host;
  every place the keyboard reaches in the window, in a host, on macOS and on Windows;
  the window resized by dragging, in REAPER; the window near the bottom of the screen, on macOS;
  Routing's columns after a move to a monitor with another scale;
  closing the window while Response is still working out a filter; the 32-bit Windows plug-in in a host, by hand; the gain reduction meter in Studio One; foobar2000, Pedalboard and
  Qtractor with this release's packages, as their fixes were checked on
  test builds; and GarageBand's Latency changes and recent files ([checks
  left]({base}/blob/{tag}/docs/project/status.md#checks-left-before-publication)).
- On Windows, if Windows will not let setup list the folder of the earlier
  version, setup takes the folder for empty and installs without checking
  whether its files are in use. No report of this is known ([upgrading on
  Windows]({docs}/install.md#upgrading-on-windows)).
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
  1/6 octave; the log's session line naming the word size and file; the
  keyboard focus in Response's legend, in the Windows window and the Audio
  Unit's; a list's file changed between two readings; and an LV2 host that
  refuses the reply of a load.
- <!-- full releases --> The x64 Windows installer and its VST3 plug-in were
  also tried by hand, in 64-bit REAPER at 200% scaling on Windows 11 on Arm:
  setup stopping while REAPER held an earlier version, then upgrading it
  once REAPER was no longer running; a mark's words in the Response plot
  clear of its ring; the keyboard in Response's legend; a typed Gain applied
  by a click on Response's text; high contrast turned on and off with a
  refusal showing; and both copies of Convolver Doctor. These add to the
  automatic checks; they are not the full host test that the Mac installers
  had, so the known limitations still list Windows as without one.
- <!-- full releases --> On macOS, Response's cursor was also dragged past
  both ends of the plot in REAPER, in the VST3 plug-in and the Audio Unit.
- <!-- previews --> The packages also ran on test machines that had never
  built Convolver. The Windows and macOS ones were installed, run and
  removed on Windows Server 2025, on Windows 11 on Arm, where the x64
  package ran under the x64 emulation built into Windows (GitHub has no
  Windows 11 machine for x86-64), and on macOS 15 on Apple silicon and
  Intel. The Linux ZIP was unpacked and run on Ubuntu 22.04 and 24.04,
  Debian 12 and Fedora.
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
  versions, is in [1.4.82's notes]({base}/releases/tag/v1.4.82),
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
