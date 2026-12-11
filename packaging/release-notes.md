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

1.0.0

## What changed

- A configuration list now follows the host's audio format. Convolver keeps
  the whole list, and each time the host starts the plug-in it plays the
  entry for the host's sample rate and channels, with that entry's own
  Estimated and Clip-safe figures. Switch a project between 44.1, 48 and 96 kHz, or give it other
  channels, and the matching filter plays without choosing the list again,
  also after reopening on a computer without the list's files. When no
  entry suits, the list is kept, plays silence and shows Mismatch, naming
  the rates or channels that would play one. A list is now refused when
  chosen if any file it names is missing or unreadable. Convolver 1.0.0
  cannot open a project or preset saved holding a whole list. Try it with
  `examples/first-use/formats/formats.txt` ([configuration
  lists]({docs}/plugin-filters.md#configuration-lists)).
- A project or preset the host restores is kept whatever the host's sample
  rate and channels, and plays once they suit it; before, one that did not
  suit was refused. A filter that does not suit (Mismatch) now plays silence
  at any Mix and with Convolver's own bypass on ([when a filter does not
  fit]({docs}/plugin-filters.md#when-a-filter-does-not-fit)).
- Auto (Estimated) works its figure out when the filter loads, in under a
  second even for a long reverb (it took seconds), and plays it from the
  start, with no moment at the Clip-safe level. The figure is now the typical peak of many runs of noise rather
  than one run's, so a filter in Estimated, or rendered with
  `--gain-db auto`, plays at another level than in 1.0.0: reverbs within
  about 0.4 dB, narrow filters by up to about 2.3 dB (from 1.6 dB
  quieter to 2.3 dB louder among those measured). Manual and Clip-safe
  are unchanged ([settings]({docs}/plugin-settings.md#settings)).
- Clip-safe says when it plays a filter far quieter than music needs, as it
  does a long reverb, and suggests Estimated.
- In every format, a host call that plays no filter, such as audio sent
  while the plug-in is not running, is now named in the Convolver log with
  how often it happened. In VST3 and the Audio Unit, a call that does not
  match the host's own setup shows Audio fault ([a plug-in plays
  silence]({docs}/troubleshooting.md#a-plug-in-plays-silence)).
- Faster and leaner: the audio path does each step once per callback,
  which cut the time per frame by 7 to 10% on a Linux machine and by
  about 7% in the Mac plug-ins, with bit-identical output. A mono filter
  on several channels is prepared once and shared, which loads a
  30-second mono reverb on a 7.1 track in about half the time with 43%
  less memory (on a Linux machine). A filter replaced while audio plays is
  freed within about 25 ms of its crossfade instead of at the next save
  (about 45 MiB for a 30-second stereo reverb). Many instances playing at
  small buffers spread their costliest moments apart, cutting the slowest
  callbacks by a third to a half.
- Fixes: a VST3 reset from another thread during playback, a VST3 crash
  when a host shut the plug-in down without stopping it and then sent
  audio, VST3's Status showing a generic word in hosts that keep
  parameters as 32-bit floats (such as Ardour), LV2 reading past a damaged host message, a Windows window's
  tooltip left behind, the same VST3 problem line repeated in the
  Convolver log when a host retried a preset, closing the Mac window during a slider drag breaking
  the host's undo, and the command line spoiling an existing output file,
  or leaving a new one behind, when libsndfile refused its speaker map.
- The guides say where the Windows installer puts each file, and how to
  play a filter at a sample rate it was not made for.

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
- <!-- full releases --> Not verified on this release's files, and to follow
  it: an independent walkthrough of the guides by someone outside the
  project; listening in any host; the loading-responsiveness qualification;
  VoiceOver on macOS and a screen reader on Windows; Audacity; the stereo and crossover journeys in a host;
  and GarageBand's Latency changes and recent files ([checks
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
- Once, after a REAPER project was reopened on Apple silicon with 1.0.0,
  the VST3 plug-in rendered silence although its window said the filter was
  loaded; three later tries rendered correctly, and so did three tries
  with 1.2.7, the first while Apple's `auval` checked the Audio Unit in
  another process, as in the silent one. If it happens to you,
  please report it with Copy Diagnostics.
- In GarageBand, a filter chosen in the window from the Downloads folder
  may not load: the window says Convolver cannot read the file, which is
  there. A copy of the filter's folder in another folder (`/private/tmp`
  in the test) loaded, and a preset carries the filter with it ([plug-in
  presets]({docs}/presets.md)).

## Checks and earlier versions

- Checks of the changes since 1.0.0 include automated tests, on GitHub's
  test machines for macOS, Windows and Linux: the configuration list
  example rendered at each of its formats by the command line, and at
  96 kHz from each package; a list playing the matching entry at each host start in
  VST3 and the Audio Unit, kept by LV2 when restored, and played at each
  rate after reopening without its files; Estimated's figure against the median
  of seven runs of noise through narrow filters and short rooms; the calls that
  play no filter in each plug-in format; damaged LV2 messages; and a new
  fuzzing harness for `.vstpreset` files. Each Windows package was also
  installed on the newest Windows image and on Windows Server 2022, where
  the VST3 SDK's validator played audio through the installed plug-in.
- <!-- full releases --> Opening a project in an earlier version: a project
  or preset that holds a configuration list of two or more entries, saved
  with this version, is refused by 1.0.0 and earlier as saved by a newer
  version; one holding a single filter opens there as before
  ([configuration lists]({docs}/plugin-filters.md#configuration-lists)). A project
  saved in Estimated plays in this version at the new figure ([projects
  from earlier versions]({docs}/plugins.md#projects-from-earlier-versions)).
- <!-- full releases --> Coming from a preview: what was checked on which
  version, and what changes for projects saved with earlier previews, is
  in [1.0.0's notes]({base}/releases/tag/v1.0.0), [0.23.2's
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
