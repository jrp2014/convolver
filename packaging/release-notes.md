<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Release notes text

The words of the next release's notes that change from one release to the
next (REL-13). [`prepare_release.py`](../scripts/release/prepare_release.py)
reads this file and adds the rest: the download table, the guides, the
signing, the host tests from the evidence and how the release was built.
Each preview's release-notes pull request updates it
([releasing](../docs/develop/releasing.md#publishing-an-unsigned-preview)).

The script reads three sections by their headings. Each item is a list
entry, wrapped as you like: GitHub shows every line break in a release's
notes, so the script joins an item's lines into one. In an item, `{docs}`
stands for the tag's user guides (`https://github.com/OWNER/NAME/blob/TAG/docs/use`),
`{base}` for the repository's address and `{tag}` for the tag. A known
limitation that starts with `<!-- previews -->` is only in a preview's
notes, and one that starts with `<!-- full releases -->` only in a full
release's. The entry `<!-- generated -->` is where the script lists
signing limitations and, for a full release, outstanding verification.
The script refuses any other comment or placeholder, and a section that
appears twice, rather than publish words nobody reviewed.
`python3 tests/release/prepare_release_tests.py` checks this file, and
pre-commit runs it whenever the file changes.

## Previous preview

0.22.10

## What changed

- On a Mac, download the signed and notarized `.pkg` for your processor:
  `macos-arm64` for Apple silicon or `macos-x86_64` for Intel, and open it
  normally in Installer. macOS no longer asks you to allow it in Privacy &
  Security, and the plug-ins and tools in the Mac ZIP archives are signed
  and notarized too. Windows downloads remain unsigned.
- On Linux and Windows the plug-ins now use PFFFT for their FFT instead of
  Ooura: each instance needs 19–38% less CPU on a Linux x86-64 machine (a
  stereo room-correction filter at 48 kHz falls from about 0.85% to 0.54%
  of a core), the slowest audio callbacks take about half as long, and
  filters load faster (about 40% less preparation for a 30-second stereo
  filter). The output changes only by float rounding, under 7e-7. The
  command-line tools in the Linux and Windows downloads use PFFFT too; the
  Mac downloads keep Apple's Accelerate. `convolver --version` names it
  (`PFFFT / 1.3.1, SSE1`), as does the plug-ins' log, and the packages hold
  its licence as `licenses/PFFFT.txt`.
- In Gain mode Estimated, the plug-ins find the filter's noise estimate
  (seconds for a long reverb) in the background. Choosing Estimated in the
  VST3 window no longer freezes the host (a 30-second reverb held it for
  1.5 s), a project opens without waiting for each estimate in turn (four
  30-second instances: 5.8 s down to 1.7 s on a 4-core machine), and
  instances of the same filter share one search. Until the estimate is
  ready, Estimated plays at the Clip-safe level, never louder, then fades
  to its own. An export plays Estimated's own level from its first
  sample.
- The plug-ins keep the gain figures of the last eight filters loaded while
  the host runs, so another instance of the same filter, a reopened
  project, or Audacity's next Play uses them at once: restoring a
  30-second stereo filter in Estimated took 1.8 s every time on a Linux
  cloud machine and now takes 49 ms after the first. Every figure is the same as before.
- The window's clipping advice is now safe to follow. Worst-case peak
  rounds the peak up and the recommended Manual gain down, each to a tenth
  of a decibel: a filter that doubles the input shows "up to +6.1 dB" and
  "set Manual gain to −6.1 dB or lower", where −6.0 dB still let
  full-scale input clip. When Manual cannot go low enough, the window
  offers Clip-safe instead.
- The plug-ins use less memory and prepare filters sooner: FFT tables and
  working buffers are shared between instances and stages. On an Apple M5
  Max, eight stereo room-correction instances need 22% less memory and a
  65,536-tap stereo filter prepares in less than half the time. The audio
  is the same, bit for bit. One long impulse response in a filter no longer
  makes the gain analysis of its unrelated short paths allocate a buffer as
  long (46 MB in one test, now 2 KB).
- Bypass explanations now match Status. When a filter could not start and a
  later preset or file is refused, the window and Copy Diagnostics name the
  filter still selected and say the output is silent, even in bypass. The
  status word's tooltip (VST3 and Audio Unit) and the VST3 window's Bypass
  tooltip no longer say bypass lets the audio through when the outputs are
  silent: with a crossover, after a failed first load, or with a filter
  the plug-in could not start.
- The guides are plainer for a first-time user: the README starts with a
  table of what each system gets and a picture of Convolver's window in
  REAPER, the stereo check refuses the crossover it should, the plug-in
  guide gives which Gain mode suits which filter, and troubleshooting
  adds three causes of silence.
- Before 1.0, nothing promises that presets and saved projects keep
  loading in later versions; a preview that drops old ones will say so in
  its notes. So far, those saved with every published preview still open,
  apart from a filter within 960 samples of the largest an earlier preview
  accepted, as 0.22.10's notes say.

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
  on Windows CI machines: it opens, and the plug-in validator's window tests
  pass. Nobody has tried it in a Windows host or with a screen reader yet.
- <!-- full releases --> The Windows window has not been tried with a screen
  reader yet.
- <!-- generated -->
- Windows needs the Microsoft Visual C++ 2015-2022 x64 runtime, which most
  computers already have.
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
  To retest on this preview, with what 0.18.10 showed where it was tried: in
  REAPER, a refused preset while playing (0.18.10 refused it correctly but
  showed the wrong settings, fixed in 0.18.12) and the wrong host rate; in
  GarageBand, presets, bypass, settings, a Latency change stopped and while
  playing, and the recent files and Reload in the Choose Filter menu; in
  Audacity, a configuration list chosen before playing (failed on 0.18.10,
  fixed in 0.18.12), the recent files, and save and reopen. The Windows and
  Linux packages were checked only automatically, on CI machines that had
  never built Convolver: the tools and examples ran from them, the plug-in's
  library loaded and listed its classes, and the Windows installer installed
  and removed itself, on Windows Server 2025 and on Windows 11 on Arm, where
  the package ran under the x64 emulation built into Windows (GitHub has no
  Windows 11 machine for x86-64). Nobody has used them in a host yet. The
  macOS packages were also installed and removed on such machines with macOS
  15, the oldest GitHub has; nothing has run on macOS 14 itself.
  [Status]({base}/blob/{tag}/docs/project/status.md#checks-left-before-publication)
  lists what is open. Other hosts are untested.
- In Audacity, a filter chosen with Convolver's Choose File…, even before
  playing, is kept for exports and saved projects, and one chosen from its
  recent files for exports (checked in Audacity 4.0.2 on macOS on 21
  November 2026 with the 0.16.14 candidate, whose window had separate
  Choose… and Recent buttons; Choose… before playing was checked again on
  0.18.10 on 22 November; not yet repeated on this version; Audacity's own
  preset menu was last checked on 7 November 2026, with a build before the
  first preview). Reload and reloading when the file changes are checked
  only by automated tests.
- In Ardour, the VST3 plug-in on a Flexible-I/O track gets 2 inputs and 2
  outputs whatever the track has; a mono filter plays on each of them
  (checked by automated tests, not yet in Ardour's window), but a crossover
  cannot play; nor can a crossover on a Strict-I/O track, Ardour's default,
  in either format. On Linux use the LV2 plug-in on a Flexible-I/O track for
  a crossover ([Ardour]({docs}/plugins.md#ardour)).
- Checked only by automated tests: new since 0.22.10, everything under What
  changed, apart from the Mac signing, which was also checked by hand on a
  Mac for a candidate built from `main` at 0.22.15; new in
  0.22.10, the changes [its notes]({base}/releases/tag/v0.22.10) list; new
  in 0.19.21, the changes [its notes]({base}/releases/tag/v0.19.21) list;
  new in 0.18.29, the changes [its
  notes]({base}/releases/tag/v0.18.29) list, including the new way the VST3
  plug-in's two halves keep in step, which every VST3 check above predates;
  new in 0.18.12, the changes [its notes]({base}/releases/tag/v0.18.12)
  list; new in 0.18.10, the changes
  [its notes]({base}/releases/tag/v0.18.10) list, apart from those checked
  on 0.18.10 above and the Audacity routes checked on the 0.16.14 candidate;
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
