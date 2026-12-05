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

0.22.79

## What changed

- The C++ library: the installed package now holds only
  `Convolver::core` (`engine.hpp`) and `Convolver::io` (`io.hpp`,
  `inspection.hpp`). Preview users of the library lose what the previews up
  to 0.19 also installed: the plug-ins' host layer, `convolver/host.hpp`
  with the `Convolver::host` target (`find_package(Convolver COMPONENTS
  host)` now fails and says why), and `convolver/advice.hpp` with
  `convolver::Advice`. The [changelog]({base}/blob/{tag}/CHANGELOG.md)
  lists every name they declared and how to move off them; the [package
  guide]({base}/blob/{tag}/docs/develop/library.md#installed-package) gives
  the replacements. From 1.0, `find_package(Convolver 1.x)` accepts any
  later 1.x version, and diagnostic codes from `inspection.hpp` keep their
  meaning.
- Convolver's window and its Status parameter use plainer words. Status
  tells two kinds of waiting apart: **Waiting for host** until the host
  sends its audio settings, and **Mismatch** once it has and the filter
  does not suit them, which plays silence (or Mix's dry share) until they
  change; **Fault** is now **Audio fault**. The Gain mode menu reads
  Manual, Auto (Estimated) and Clip-safe (Static) in every format. When a
  file is refused, the window gives the reason first, then what plays and
  the quickest fix, with the whole explanation under **Failed load
  details**, and a project saved after a failed load says that no filter
  is playing and to choose one. The window has no Silent badge of its own
  any more: a refusal that leaves nothing playing reads Load failed, as
  Status does. Rows and buttons are renamed, among them
  **Host audio settings**, **Tail**, **Theoretical peak**, **Recent
  Filters**, **Show Log in Finder** (**in Explorer** on Windows) and
  **Technical details** ([Convolver's window]({docs}/plugin-window.md),
  [status and the Convolver log]({docs}/plugins.md#status-and-the-convolver-log)).
- Messages give advice that works where you read them. Inside a host they
  no longer name command-line options or pages in the source repository:
  a raw (`.pcm` or `.raw`) filter that cannot be read gets the advice to
  convert it to WAV. A file that cannot be opened is called a sound file,
  not an audio input. The advice for a filter whose estimate cannot be found
  now says to choose another Gain mode and then Auto (Estimated), or load
  the filter again; choosing it again did nothing. An IR file name that
  leads to a folder, or a file Convolver may not read, says so rather than
  "not found", and a file beneath a folder Convolver may not search says
  that it cannot tell whether the file is there and to give it access (on
  macOS, in System Settings), on the command line and in the plug-ins.
  LV2 lines in the host's log name the instance (`Convolver LV2 #2:`), so
  two instances can be told apart ([IR file
  formats]({docs}/configuration.md#ir-file-formats), [the Gain
  mode]({docs}/plugins.md#settings)).
- Screen readers get clearer names in the window on macOS and Windows: the
  filter's facts ("Filter sample rate"), the typed values with their unit
  ("Gain (dB)") and the status box; on macOS VoiceOver no longer reads
  some labels twice, and says "Diagnostics copied" when you press Copy Diagnostics.
- Fixes: the VST3 plug-in saves the filter's name with a project in hosts
  that take a project's data a part at a time, as the VST3 rules allow,
  where that part of the save failed before, and a save the host reports
  as failed now fails. When two
  loads overlap, the Audio Unit's log names the refusal it made. The LV2
  plug-in no longer assumes the host aligned its block length in memory.
  A fault while a chosen filter waits for the host to play it, as in
  Audacity before playback, is logged as a fault, not as a failed load.
- The guides' diagrams read at a normal size on GitHub, and a new one
  shows the order in which the filter, Gain, Mix and Bypass act on the
  sound ([how the plug-ins behave]({docs}/plugins.md#settings)).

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
  sessions, and from a source build in PipeWire 1.6.8 on virtual devices;
  nobody has used it in a desktop host yet. In hosts built on JUCE,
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
  sessions, and from a source build in PipeWire 1.6.8 on virtual devices
  (a test in a desktop host, when the release has one, is named above). In
  hosts built on JUCE, pluginval among them, closing the plug-in waits up to
  100 ms for a queued Latency, Gain mode or fault report. Since 0.13.24 this
  mitigates a host crash rather than ruling it out: a file request the host
  works after closing, or a request delayed over 100 ms by another plug-in's
  work, can still reach the closed plug-in and crash the host.
- <!-- previews --> The Windows window has been checked only automatically,
  on GitHub's Windows test machines: it opens, and the plug-in validator's window tests
  pass. Nobody has tried it in a Windows host or with a screen reader yet.
- <!-- full releases --> The Windows window has not been tried with a screen
  reader yet.
- <!-- generated -->
- <!-- previews --> A developer preview. The project has tried previews in
  REAPER, GarageBand and Audacity on one Mac and checks every package
  automatically on macOS, Windows and Linux; nobody has listened to a
  preview in a host or followed the guides from outside the project yet. What
  was checked, and on which version, is under "Checks and earlier versions"
  below and on the [status
  page]({base}/blob/{tag}/docs/project/status.md#checks-left-before-publication).
- In Ardour, the VST3 plug-in on a Flexible-I/O track gets 2 inputs and 2
  outputs whatever the track has; a mono filter plays on each of them
  (checked by automated tests, not yet in Ardour's window), but a crossover
  cannot play; nor can a crossover on a Strict-I/O track, Ardour's default,
  in either format. On Linux use the LV2 plug-in on a Flexible-I/O track for
  a crossover ([Ardour]({docs}/plugins.md#ardour)).

## Checks and earlier versions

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
  macOS packages were also installed and removed on such machines with macOS
  15, the oldest GitHub has; nothing has run on macOS 14 itself.
  [Status]({base}/blob/{tag}/docs/project/status.md#checks-left-before-publication)
  lists what is open. Other hosts are untested.
- In Audacity, a filter chosen with Convolver's Choose File…, even before
  playing, is kept for exports and saved projects, and one chosen from its
  recent files for exports (checked in Audacity 4.0.2 on macOS on 21
  November 2026 with a 0.16.14 test build, whose window had separate
  Choose… and Recent buttons; Choose… before playing was checked again on
  0.18.10 on 22 November; not yet repeated on this version; Audacity's own
  preset menu was last checked on 7 November 2026, with a build before the
  first preview). Reload and reloading when the file changes are checked
  only by automated tests.
- Checks of the changes since 0.22.79 include automated tests, on GitHub's
  test machines for macOS, Windows and Linux, of the window's and Status's
  new words, the unit in the typed values' screen-reader names, the
  messages and a VST3 save through a host stream that takes a few bytes at
  a time. Nobody has seen the new
  words in a host or used a screen reader with them yet. On the signed 0.22.79 Apple silicon packages, installed
  over 0.22.68 from the installer, REAPER 7.86 (VST3) rendered the stereo
  repeat and echo examples and the mono repeat example with the expected
  echoes, Gain, Mix and bypass changed the measured levels, and every
  rendered frame matched after reopening the project and after refusing a
  44.1 kHz preset during playback, with the refusal explained in the log;
  in GarageBand 10.4.15 (Audio Unit) the window responded after 31 seconds
  idle, Gain, Mix and Latency matched GarageBand's own controls both ways,
  and exports held the echo, and none when bypassed (measured, not
  listened to). Nobody has used the 32-bit plug-in in a host yet. For
  0.22.79, 0.22.68, 0.22.41, 0.22.33 and 0.22.27, see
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
- Since 0.13, Latency starts at 0 frames. Some projects saved with 0.12.12
  at its default of 256 frames open at 0; choose 256 again if you want its
  delay back ([projects from earlier versions]({docs}/plugins.md#settings)).
- Opening a project in an earlier preview: in VST3, a project or preset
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
