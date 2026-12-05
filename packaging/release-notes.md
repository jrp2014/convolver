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

0.22.68

## What changed

- Installing for all users no longer leaves an older Convolver in your own
  account's plug-in folder, where hosts look first and would keep loading
  it. On macOS the installer lists every copy it finds and, with **Move
  older copies in your account to the Trash** (selected), moves each of your
  own plug-ins that is no newer than the all-users one to your Trash, named
  with its version, and then, if none of your plug-ins is left and your
  tools are no newer, removes them with their uninstaller. On Windows a copy in your
  account's VST3 folder that is no newer moves, whole, to
  `%LOCALAPPDATA%\Convolver\Older copies`, from a page that appears only
  when there is one; a newer copy, one whose version cannot be read, one
  that also holds the plug-in for the other kind of Windows host (32-bit
  or 64-bit), and one reached through a junction or link stay; the
  installer warns at the end about any that hosts may keep using
  ([installers]({docs}/install.md#installers)).
- The Windows installer replaces a `Convolver.vst3` already in the
  all-users VST3 folder only when it is Convolver's and holds no plug-in
  for the other kind of Windows host. Any other bundle of that name, such
  as another product's or one holding both architectures, now stays as it
  is: the installer stops before changing anything and names it. The
  macOS installer marks a plug-in with another identifier as "not
  Convolver" rather than listing it as a Convolver version, and, with
  **Only for me**, gives the command that removes the all-users copies
  ([Windows]({docs}/install.md#windows), [older copies on
  macOS]({docs}/install.md#older-copies-on-macos)).
- The command-line tool's `--speaker-map config` is now `--speaker-map
  cfg`; the old spelling is refused with the new one as its fix ([speaker
  labels]({docs}/command-line.md#speaker-labels)). Messages use the words
  the guides use: a file a `.cfg` names is an IR file
  (`room.cfg:4:1: IR file 'irs/left.wav' not found`), and the gain advice
  says "Check how the IR files are scaled" ([words Convolver
  uses]({docs}/concepts.md#words-convolver-uses)).
- When a host starts the LV2 plug-in in Gain mode Estimated, its log now
  names the estimate that plays from the first sample, rather than saying
  that the Clip-safe figure plays until the estimate is found, which never
  happened ([the Gain mode]({docs}/plugins.md#settings)).
- The guides are rewritten for newcomers. They start with the installer
  for each system and a short first sound in a host, explain up front what
  an impulse response, a `.cfg`, a configuration list, a preset and a
  project are and where each comes from, with diagrams of how they fit
  together and of a crossover, and give Audacity its own page ([using
  Convolver]({docs}/README.md)). Questions now go to Q&A in the project's
  GitHub Discussions ([report a problem]({docs}/report-a-problem.md)).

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
- Checks of the changes since 0.22.68 include automated tests: the macOS
  installer was run for one account and then for all users on GitHub's
  test machines, and the Trash, the tools folder and the receipts checked; the
  Windows installer, on GitHub's Windows test machines, moved older per-user copies
  and replaced a bundle copied by hand into the all-users folder, and kept
  newer ones, ones whose version it could not read, ones that also serve
  the other kind of Windows host and ones reached through a junction,
  reading each with the VST3 SDK's own reader of plug-in information; it
  stopped, changing nothing, at a foreign, mixed-architecture,
  version-less or unreadable bundle in the all-users folder. Nobody has
  run either installer
  over an older copy on their own computer yet. The new messages and the LV2
  log line are checked by automated tests. On the signed 0.22.68 Apple
  silicon VST3, installed from its installer, REAPER 7.86 rendered the
  stereo echo and repeat examples and the mono repeat example with exactly
  the expected echoes, rendered the echo identically after reopening the
  project, and kept playing it after refusing a 44.1 kHz preset at 48 kHz
  (measured, not listened to); an older copy in the account's own plug-in
  folder had hidden the new one until it was moved, which this preview's
  installers now do. Nobody has used the 32-bit plug-in in a host yet. For
  0.22.68, 0.22.41, 0.22.33 and 0.22.27, see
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
