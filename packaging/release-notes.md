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

1.3.32

## What changed

- **More LV2 layouts, up to 16 channels**: on Linux, the LV2 plug-in now
  also comes as 4→4, 9→9, 12→12 and 16→16, and as Ambisonic 4→4, 9→9 and
  16→16 for a stream of order 1 to 3 in ACN order, so a 7.1.4 or 9.1.6
  filter plays in LV2 too. `convolver-preset` and `convolver
  --pipewire-config` accept filters with those counts and choose the
  discrete plug-in. Every layout now groups its inputs and its outputs, so
  a host can tell a stereo pair from separate channels; the plug-ins' names,
  ports and addresses are unchanged, so saved sessions open as before
  ([LV2 channel layouts]({docs}/plugin-lv2.md#lv2-channel-layouts)).
- **Processing time** in the VST3 and Audio Unit windows: Technical details,
  and Copy Diagnostics, show Convolver's average and longest time per
  block, the longest as a share of the time of the largest block the host
  sends, and how many blocks took longer, with a suggestion of a larger
  Latency when the longest takes more than half. They measure Convolver's
  own processing only, not the host's or other plug-ins'
  ([the window]({docs}/plugin-window.md#what-the-window-shows)).
- In VST3, when the host refuses a change to Bypass, Mix or Gain, the
  window goes back to the setting that plays: in VSTHost a full queue
  could leave Bypass ticked and Mix at 0% while the filter still played.
  Copy Diagnostics now traces those three controls from the window to the
  last audio and says when they differ
  ([VSTHost]({docs}/plugin-hosts.md#vsthost),
  [report a problem]({docs}/report-a-problem.md)).
- A project or preset whose Latency differs from the one playing now
  prepares its filter once, for the new Latency, rather than twice; in the
  Audio Unit the new Latency plays, and the host is told it, as soon as
  the project has loaded ([Latency and
  tail]({docs}/plugin-settings.md#latency-and-tail)).
- **Less processor time, with the same output bit for bit.** The start of
  a filter, which Convolver sums directly so that Latency 0 adds no delay,
  takes less time for each full 64-frame block: 67–68% less on Apple
  silicon Macs; on Linux x86-64, 29–47% less with AVX2, where the median
  64-frame callback at Latency 0 took 3.6–7.7% less, and 36–45% less
  without it; and 1–7% less in the 32-bit Windows package. The 64-bit
  Windows package showed no clear change, and Intel Macs were not
  measured. On Linux and Windows a transform pair takes 2–9% less,
  measured on Linux x86-64. In host calls of up to 64 frames, Convolver
  can now start a transform one block early when that makes the slowest
  calls quicker: across 12 workloads on an Apple M5 Max, the time of the
  recurring slowest call fell by a median 7.29% with Accelerate, the Mac's
  FFT, and 10.95% with PFFFT, the one Linux and Windows use, measured on
  the same Mac. The average changed little, and with Accelerate the 2-in,
  6-out crossover's slowest call took 167 ns (1.27%) longer.
- **One shared copy of the Try an Example filters**: the Mac and Windows
  downloads now carry one copy of the nine Try an Example filters rather
  than one beside each plug-in, so a Mac download shrinks from about 92 MB
  to 34 MB and a Windows one from 62 MB to 33 MB. On macOS the VST3 and Audio Unit plug-ins
  share it, and the installer adds it whenever you install or update
  either plug-in, even without the tools. If you install a Mac plug-in by
  hand from the ZIP, copy the ZIP's `examples/try` folder once to
  Application Support/Convolver in the same Library ([copy a plug-in by
  hand]({docs}/install.md#copy-a-plug-in-by-hand)). On Windows the filters
  are only inside the VST3 plug-in, and the tools' `examples/try` holds a
  note that points there. When a Mac plug-in finds no examples, **Try an
  Example** is dimmed and shows the folder it checked, when it knows it.
- The host notes gain Carla (its VST3 host gives Convolver two channels,
  so use the LV2 plug-in for a crossover) and ZestBay (version 1.5.2
  cannot give Convolver a filter); they warn that 32-bit VSTHost 1.57 passes on edits from
  Convolver's window under each control's position in a list rather than
  its parameter number, so the filter can stay audible while Convolver
  shows Bypassed or Mix at 0% (use VSTHost's own PlugIn › Bypass, which
  sends the right number, or 32-bit VSTHost 1.58, where both work); and they
  say that Jalv 1.8 and 1.10 crash when given a filter file for the 1-in,
  2-out layout, a fault in Jalv that starting Jalv with a preset avoids
  ([Carla]({docs}/plugin-hosts.md#carla),
  [ZestBay]({docs}/plugin-hosts.md#zestbay),
  [VSTHost]({docs}/plugin-hosts.md#vsthost), [LV2]({docs}/plugin-lv2.md)).
- Built from source on Windows on Arm with Microsoft's compiler, short
  transforms are now right, and closing the last instance after a filter
  change no longer ends the host; the published Windows packages, which
  run under emulation there, were not affected.
- **Also new since the last full release, 1.3.22**, from the 1.3.32
  preview: up to 16 inputs and outputs in VST3 and the Audio Unit, for a
  7.1.4 or 9.1.6 filter on one track; a refused filter's red box that
  follows the host's current settings; command-line renders without
  `--block-size` 1.2 to 3.1 times faster; and quicker preparation of large
  matrix filters ([1.3.32's notes]({base}/releases/tag/v1.3.32)).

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
  in GitHub's overnight tests in headless Jalv and Carla; nobody has used
  it in a desktop host yet. In hosts built on JUCE,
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
  Carla 2.5.10; nobody has used it on a Linux desktop yet (a test in a
  desktop host, when the release has one, is named above). In Jalv keep
  Latency at 0, as Jalv 1.6 and 1.8 report a plug-in's latency to JACK on
  the wrong ports and 1.10 reports none; Jalv 1.8.2 crashes as it starts Convolver, and Jalv 1.8
  and 1.10 crash when given a filter file for the 1-in, 2-out layout,
  which starting Jalv with a preset avoids ([LV2]({docs}/plugin-lv2.md)). In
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
  project; listening in any host;
  VoiceOver on macOS and a screen reader on Windows; Audacity; the stereo and crossover journeys in a host;
  a 7.1.4 or 9.1.6 track in a host (12 or 16 channels, checked only by
  automated tests); the window's Processing time figures in a host;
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
- GarageBand never lets a plug-in read the Downloads or Desktop folder,
  even a file chosen in Convolver's window: copy the filter's folder, with
  its sound files, into your Music folder, for example `Music/Convolver`,
  and choose it there, as the window advises ([GarageBand]({docs}/plugin-hosts.md#garageband)).

## Checks and earlier versions

- Checks of the changes since 1.3.32 include automated tests, on GitHub's
  test machines for macOS, Windows and Linux: each LV2 plug-in's groups
  read through lilv, and, in the overnight tests, every LV2 layout played
  in headless Jalv, by file or by preset, and the first-use examples in
  headless Carla, saved and reopened, against their expected output; a
  VST3 host that delays, leaves out or refuses a Bypass, Mix or Gain edit;
  the Processing time figures for split blocks, calls with no audio and
  offline renders; a restore that changes Latency preparing its filter
  once; the faster direct sum and the transforms started a block early giving the same
  output bit for bit as before, with the engine against an exact
  reference; and the Mac installers' shared examples, in upgrades of
  either plug-in alone, with and without earlier shared examples, on Apple
  silicon and Intel, and each Windows installer's upgrade from the earlier
  file lists. Before this release's packages were built, a test build
  played Try an Example's Reservoir in GarageBand 10.4.15 from the shared
  examples installed for one user, and saved and reopened the project.
- Opening a project in an earlier version: a project
  or preset that holds a configuration list of two or more entries, saved
  with this version, is refused by 1.0.0 and earlier as saved by a newer
  version; one holding a single filter opens there as before
  ([configuration lists]({docs}/plugin-filters.md#configuration-lists));
  1.2.7 and later open it too. VST3 and the Audio Unit before 1.3.32, and
  LV2 before this version, do not open a project whose filter, or any
  entry of whose list, has more than eight inputs or outputs, which this
  version can save in every format even on a stereo track. An LV2 session that uses one of this
  version's new layouts (4→4, 9→9, 12→12, 16→16 or an Ambisonic one)
  needs this version or later, as earlier versions do not have that
  plug-in. A project saved in Estimated with 1.0.0 or earlier plays at the
  figure 1.2.7 introduced ([projects from earlier
  versions]({docs}/plugins.md#projects-from-earlier-versions)).
- Coming from an earlier version: what was checked
  on which version, and what changes for projects saved with earlier
  versions, is in [1.3.32's notes]({base}/releases/tag/v1.3.32),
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
