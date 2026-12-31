<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Files from released builds (COMPAT-1)

Round-trip tests with today's writer and reader can agree with each other
while both break yesterday's files. Each folder here, named by version, keeps
files made by one published release and the audio that release rendered from
them. Every later build must load them and reproduce that audio. The `.cfg`
corpus in [`tests/compatibility/`](../compatibility/README.md) is separate:
its expectations are written by hand, while these come from a release.

```sh
python3 tests/upgrade/run_upgrade.py --cli build/convolver
python3 tests/upgrade/run_upgrade.py --vst3-render build-vst3/plugins/vst3/convolver_vst3_render \
  --vst3-bundle build-vst3/VST3/Release/Convolver.vst3
```

CTest runs them as `upgrade.cli` (whenever the CLI is built),
`vst3.upgrade` (in VST3 builds that load the bundle, the same condition as
`vst3.validator`; it checks the REAPER projects too) and `lv2.upgrade` (in
LV2 builds with tests, which build the CLI too). By hand, the LV2 check is:

```sh
python3 tests/upgrade/run_upgrade.py --lv2-render build/.../convolver_lv2_render \
  --lv2-bundle build/.../convolver.lv2
```

The Audio Unit check is a step of the Audio Unit workflow's Release job, not
a CTest test: it needs the unit installed for the user, as the workflow
installs it. On a Mac with this build's unit installed:

```sh
xcrun swiftc -O -o avaudioengine_render <the Audio Unit tests' avaudioengine_render.swift>
python3 tests/upgrade/run_upgrade.py --au-render ./avaudioengine_render
```

## What each folder holds

Each version folder (`tests/upgrade/X.Y.Z/`) keeps that release's JSON records
(`manifest.json`, and where captured `lv2.json`, `au.json`, `reaper.json` and
`reaper-speakers.json`).
Because published releases share many byte-identical filters, presets, inputs,
saved states and renders, every unique payload is stored once by its SHA-256
under `objects/<aa>/<sha256>` (TEST-27, managed by [`store.py`](store.py)),
without symlinks so Windows, macOS and Linux check out identically. Each record
still lists every logical path below with its SHA-256, and `run_upgrade.py`
resolves single files directly from `objects/` and stages multi-file filter or
LV2 state trees into a temporary directory on demand:

- `package/`: the release's examples, copied byte for byte from its Linux
  ZIP: `examples/`, or before REL-32 the example presets in `presets/` and
  the first-use examples in `examples/first-use/`. The host's audio clips,
  the examples to try and the null test's files are left out: no check here
  uses them.
  The macOS ZIPs hold the same bytes; the Windows ZIP differs only in the
  `.cfg` and `examples.json` files' line endings (CRLF).
- `inputs/`: the input for each preset rate and channel count, 1,024 frames of
  the [fixtures' noise](../plugins/fixtures.py). The first-use examples use
  their own `input.wav`.
- `expected/`: the audio the release rendered. `NAME.wav` is the release's
  `convolver` CLI at its default block size (0, no latency) and, when the two
  agree sample for sample, also its VST3 plug-in restoring the preset; a
  `NAME.vst3.wav` would hold the plug-in's render if they differed.
  `NAME.block256.wav` is the CLI with `--block-size 256` (first-use examples).
- `reaper/` and `reaper.json` (0.22.87, 1.2.7, 1.2.19, 1.4.14, 1.4.31 and 1.4.71 so far): a REAPER project a person
  saved with the release's VST3 plug-in, kept as saved apart from each media
  file's path, cut to its file name. `reaper.json` records who saved it and
  how, the original file's SHA-256, each kept file's SHA-256 and, for each
  project, the filter and settings its Convolver state holds, the input,
  and `expected/reaper-NAME.wav`: the release's own Linux VST3 plug-in,
  restoring that state, rendering the input. 0.22.87's project was saved by
  jrp in REAPER 7.86 on macOS (the published 0.22.87 at Gain −3.03 dB with
  the packaged 48 kHz echo) during the 0.23.2 smoke test, on 6 December
  2026; its render falls 8.6e-9 from the folder's echo render at that gain.
  1.2.7's was saved the same way by jrp with the published 1.2.7 (Gain
  −3.03 dB) in part B of the 1.2.19 smoke test, on 12 December 2026, and
  falls 8.6e-9 from 1.2.7's echo render at that gain. 1.2.19's was saved
  in part B of the 1.3.22 smoke test, on 13 December 2026, by a ReaScript
  in jrp's REAPER 7.86 session (the packaged 48 kHz echo preset at Gain
  −3 dB, the published 1.2.19 installed for him only), and falls 1.1e-8
  from 1.2.19's echo render at that gain. 1.4.14's was saved in part B of
  the 1.4.31 smoke test, on 20 December 2026, in jrp's REAPER 7.86 session
  (the packaged 48 kHz echo `.vstpreset` imported, Gain −3 dB, the
  published 1.4.14 installed for him only), and falls 1.2e-8 from 1.4.14's
  echo render at that gain. 1.4.31's was saved the same way in part B of
  the 1.4.53 smoke test, on 21 December 2026, the preset loaded by a
  ReaScript, and falls 1.2e-8 from 1.4.31's echo render at that gain.
  1.4.71's was saved in part B of the 1.4.99 smoke test, on 26 December
  2026, the preset loaded through REAPER's API, and falls 1.1e-8 from
  1.4.71's echo render at that gain.
- `reaper-speakers.json` (1.5.0): the same for a project saved with settings
  for the speakers (EDGE-20), which 1.5.0 was the first release to save, as
  version 7 of the [state](../../docs/develop/plugin-state-format.md#version-7).
  It has a record of its own so that a project from a smoke test can still
  join 1.5.0's folder. The project holds the packaged crossover example at
  Gain −3.05 dB, with a name for each of its six outputs, two trimmed and
  delayed, two inverted, one trimmed and delayed by less and one muted, and
  **Never play unfiltered sound** ticked. No person saved it: on 28 December
  2026 a script drove REAPER 7.86 for Linux with the published 1.5.0 Linux
  package's plug-in, which read the settings from a `.vstpreset` made for
  this from the package's own preset, as that plug-in's window on Linux
  cannot set them, and wrote the state the project holds. The release's
  render falls 1.1e-8 from 1.5.0's crossover render with the gain and those
  settings applied to it by calculation.
- `manifest.json`: how each file was made. The packages' names and SHA-256,
  the tag, source commit and candidate run; the capture's date, machine, the
  release CLI's `--version` lines and build; every retained file's SHA-256;
  and each case: the preset, the filter the CLI is given, the input, rate and
  channel counts, and each check with its expected file.
- `lv2-state/` and `lv2.json`, for a release that shipped the LV2 plug-in
  (0.14.0, 0.18.29, 0.19.21, 0.22.10, 0.22.27, 0.22.33, 0.22.41, 0.22.68,
  0.22.79, 0.22.87, 0.23.2, 1.0.0, 1.2.7, 1.2.19, 1.3.22, 1.4.14, 1.4.31, 1.4.53, 1.4.71, 1.4.99, 1.5.0 and 1.6.19 so far):
  one folder per case, each a session the release's own LV2 plug-in saved
  through lilv (`state.ttl` and `manifest.ttl`, as Jalv and other lilv hosts
  save one), with a copy of the case's filter files, which
  the plug-in chose through its filter parameter as a host's file chooser
  does, so the state holds the filter's path relative to the folder. Each
  case at the default settings, and the first-use stereo and crossover
  examples again with settings away from their defaults (`NAME-settings`:
  Gain −6 dB, Mix 50 % and Latency 256; Latency 1024 and Gain mode Estimated),
  so that a renamed port or a setting no longer restored shows. `lv2.json`
  records how they were made, each file's SHA-256 and, for each case, its
  settings, the latency the release reported and the expected render: the
  CLI's file where the release's plug-in, restoring the state, rendered the
  same samples (every case at the default settings did), otherwise
  `expected/NAME.lv2.wav`.
- `au-state/` and `au.json` (0.14.0, 0.18.29, 0.19.21, 0.22.10, 0.22.27,
  0.22.33, 0.22.41, 0.22.68, 0.22.79, 0.22.87, 0.23.2, 1.0.0, 1.2.7, 1.2.19, 1.3.22, 1.4.14, 1.4.31, 1.4.53, 1.4.71, 1.4.99, 1.5.0 and 1.6.19 so far): for each LV2 case, the same settings included, the ClassInfo the release's macOS arm64 Audio Unit
  gave once it had restored an `.aupreset` the release's `convolver-preset`
  made from the case's filter and taken the case's settings through its
  parameters, as a host saves a project (`NAME.plist`, an XML property list
  written by Python's `plistlib`). `au.json` records how they were made,
  each file's SHA-256 and, for each case, its settings, latency, the
  expected file (the same as the LV2 case's) and how far the release's own
  unit, restoring that ClassInfo through AVAudioEngine, fell from it.
  0.14.0's were made by `capture_au.py` on a macOS CI runner (Apple
  silicon) from the release ZIP, in a temporary job of the pull request
  that added them (#249, run 44910834415). The job could not hand back
  files, so it printed each ClassInfo with its large `convolver-state`
  values replaced by their SHA-256, and the files were rebuilt from that
  printout with the state bytes the release's Linux `convolver-preset`
  makes from the same filters; every value and every file matched the
  SHA-256 the runner recorded, and `au.json` is the one it printed.
  0.18.29's were made the same way on macOS 26 (#312, run 45910659240),
  but the job printed `au.json` and `au-state/` whole, as a base64 `tar.xz`
  archive, and every file decoded from it matched the SHA-256 the runner
  printed; its unit fell at most 1.5% of the bound from the expected
  audio. 0.19.21's and 0.22.10's were made on macOS 26 too (#404, run
  46191353189), by a temporary job that pushed `au.json` and `au-state/` to
  a scratch branch, from which they were fetched; every file matched the
  SHA-256 the runner printed and the ones `au.json` records, each unit fell
  at most 1.5% of the bound from the expected audio, and 0.22.10's state
  matches 0.19.21's byte for byte. 0.22.27's, 0.22.33's and 0.22.41's were
  made the same way on macOS 26 (run 46613911730); every file matched the
  SHA-256 `au.json` records, each unit fell at most 1.34e-7 (1.3% of the
  bound) from the expected audio, and their state matches 0.22.10's byte
  for byte. 0.22.68's were made the same way (run 47224824832, commit
  ca977d06, #506); its unit fell at most 1.34e-7 from the expected audio, and its
  state matches 0.22.41's byte for byte. 0.22.79's too (run 47429736385,
  commit aed67550, #515), with the same largest difference and state
  matching 0.22.68's byte for byte, and 0.22.87's (run 47553061810, commit
  89aa2016, #539) likewise, matching 0.22.79's, and 0.23.2's (run
  47640702187, commit 7efc11b4, #564) likewise, matching 0.22.87's.
  1.0.0's were made the same way (run 47693191048, commit 51713259, #571),
  with the same largest difference and state matching 0.23.2's byte for
  byte. 1.2.7's were made by a similar temporary job (run 48661645320,
  commit b8814a00, #600), which printed `au.json` and `au-state/` as a
  base64 `tar.xz` archive in its log instead of pushing them to a scratch
  branch; every decoded file matched the SHA-256 the runner printed, its
  unit fell at most 1.49e-7 (1.5% of the bound) from the expected audio,
  and its state matches 1.0.0's byte for byte. 1.2.19's were made the same
  way (run 49007051135, commit d263126e, #623), with the same largest
  difference and state matching 1.2.7's byte for byte, and 1.3.22's
  (run 49155586999, commit f5f7a428, #664) likewise, matching 1.2.19's,
  and 1.4.14's (run 50423102626, commit 941a105d, #711) likewise,
  matching 1.3.22's, and 1.4.31's (run 50661388049, commit a5c28220,
  #734) likewise, matching 1.4.14's, 1.4.53's (run 50910179652,
  commit 314766b4, #774) likewise, matching 1.4.31's, 1.4.71's (run
  51484547727, commit dd1e057b, #796) likewise, matching 1.4.53's,
  1.4.99's (run 52004484690, commit 6ea16a73, #870) likewise, matching
  1.4.71's, 1.5.0's (run 52192062622, commit 3fffb149, #917) likewise,
  matching 1.4.99's, and 1.6.19's (run 52629736992, commit aa79c605, #968) likewise,
  matching 1.5.0's.

## The checks

For each case, `run_upgrade.py`:

- checks every retained file against its SHA-256 in the manifest,
  `reaper.json`, `lv2.json` or `au.json`;
- renders the input with this build's CLI, at each recorded block size, from
  the case's filter;
- restores the case's `.vstpreset` in this build's VST3 bundle, loaded from
  its file by [`vst3_render.cpp`](vst3_render.cpp) as a host loads it (an
  offline host, host blocks of 1, 73, 137, 3, 129, 512, 64 and 137 frames,
  repeated), and renders the input, dropping the latency the plug-in
  reports, which must be the latency the release reported (a host delays
  the other tracks by it);
- takes the Convolver state out of each REAPER project, as
  REAPER stores it (base64 inside the plug-in's `<VST` block, after REAPER's
  own header), wraps it in a `.vstpreset` and restores and renders that as
  it does a case's preset, against the release's render of the same state;
- restores each LV2 state in this build's LV2 bundle with
  [`lv2_render.cpp`](lv2_render.cpp): lilv reads `state.ttl` and restores it,
  ports included, into a new instance of the layout for the case's channel
  counts, as a host reopening a session does; the instance plays the input
  in the same irregular host blocks, and the latency its port reports, which
  must be the release's, is dropped;
- on macOS, with `--au-render`, restores each Audio Unit state in this
  build's installed unit through AVAudioEngine, renders the input in blocks
  of the size `au.json` records and drops the latency the unit reports,
  which must be the release's; every sample before it must be finite and
  within the bound, and the audio within the bound after it;
- requires the same rate, channel count and frame count, and samples within
  the bound: 1e-5 (the PLUG-2 oracle tolerance), times the expected file's
  peak when it is louder than full scale, since float rounding grows with the
  level. A newer compiler may change the samples within it (jrp's
  [decision](../../docs/project/decisions.md#releases)), and so may a later
  version's engine, as PERF-52 did between 0.22.27 and 0.22.33;
- prints, for each check that is not identical, the first differing sample,
  the largest difference as a share of the bound and in float epsilons of the
  peak, and at the end the largest share of any check, so a drift towards
  the bound shows before it fails.

How far builds fall from the bound, on Linux x86-64 against the 0.13.2
files, which 0.13.12's, 0.13.20's, 0.13.24's and 0.14.0's match byte for byte (peaks 0.25 to 0.53): a Clang 18
Release build and a GCC 13.3 Release build with Ooura reproduced the capture's
renders (made by GCC 11.4 Release builds) sample for sample; CI's GCC 15 Release build
with Ooura differed by up to 1.3e-7, and a Clang 18 build with FFTW by up to
2.1e-7 (2% of the bound). The capture renders and the double-precision
references in `examples/first-use/` agree within 1.3e-7. 0.18.29's package
was built with GCC 12.3, and its renders and LV2 state match 0.14.0's byte
for byte, except the echo presets, whose filter changed in 0.18.x (three
repeats 0.3 s apart instead of one tap at sample 257); a GCC 13.3 Release
build with Ooura reproduced every 0.18.29 render sample for sample.
0.19.21's and 0.22.10's renders and LV2 state match 0.18.29's byte for byte;
their `.vstpreset` files and Audio Unit state differ, since from 0.19.21 a
preset carries its own name (state version 5, and a `convolver-filter-name`
key in the ClassInfo). 0.22.10's files match 0.19.21's byte for byte.
0.22.27's, 0.22.33's and 0.22.41's presets and LV2 state match 0.22.10's
byte for byte. Their Linux packages use PFFFT instead of Ooura (FFT-2), so
20 of 26 renders differ from 0.22.10's in the last bits, within the bound;
0.22.33's first-use stereo render differs from 0.22.27's too, since 0.22.33
trims a filter's trailing silent partitions (PERF-52), and 0.22.41's renders
match 0.22.33's byte for byte. Every file of 0.22.68's, renders and LV2 and
Audio Unit state, matches 0.22.41's byte for byte, apart from the records
of the release and its build (0.22.68's `au.json` also lists the packaged
targets and compile options), and so does every file of 0.22.79's,
0.22.87's and 0.23.2's, their records apart; 0.23.2 keeps its examples in
`package/examples/`, not `package/presets/`, and its examples README gains
a paragraph on the package's layout. Every file of 1.0.0's matches 0.23.2's
byte for byte, its records apart. A GCC 13.3 Release build of `main` with Ooura
reproduced them within 1.8% of the bound. 1.2.7's renders and LV2 state
match 1.0.0's byte for byte, their records apart, except the crossover
example's LV2 render with settings (`first-use-crossover-settings.lv2.wav`),
which is saved in Gain mode Estimated: PLUG-87 changed that figure on
purpose, so the render is 0.02 dB louder, and within 0.3% of the bound once
scaled to 1.0.0's level. Its package adds the first-use `formats/` example.
A GCC 13.3 Release build of `main` at 2f71e366 (1.2.8) with FFTW
reproduced every version's renders and LV2 state within 2.1% of the bound.
Every file of 1.2.19's, its Audio Unit state included, matches 1.2.7's
byte for byte, its records apart; a Clang 18.1.3 Release build of `main`
at 74c0e61c (1.2.24) with FFTW passed `upgrade.cli`, `vst3.upgrade` (the REAPER projects included)
and `lv2.upgrade` on them. Every file of 1.3.22's, its Audio Unit state
included, matches 1.2.19's byte for byte, its records and the examples'
README apart; from 1.3.22 the package's Try an Example filters
(`examples/try/`, about 60 MiB) are not kept, as no case plays them. A
Clang 23.1 Release build of `main` at 92bb984f (1.3.24) with FFTW passed
`upgrade.cli`, `vst3.upgrade` (the REAPER projects included) and
`lv2.upgrade` on them. Every file of 1.4.14's, its Audio Unit state
included, matches 1.3.22's byte for byte, its records and the examples'
README apart; a GCC 13.3 Release build with Ooura of `main` at 62d01979
(1.4.14 and its release evidence) passed `upgrade.cli`, `vst3.upgrade`
(the REAPER projects included) and `lv2.upgrade` on them. Every file of 1.4.31's,
its Audio Unit state and the examples' README included, matches 1.4.14's
byte for byte, its records apart; a GCC 13.3 Release build with Ooura of
`main` at 694abc46 (after 1.4.31's release evidence) passed
`upgrade.cli`, `vst3.upgrade` (the REAPER projects, 1.4.14's included)
and `lv2.upgrade` on them, the largest difference 1.8% of the bound
(0.22.27's and 1.4.31's first-use stereo CLI render in blocks of 256).
Every file of 1.4.53's, its Audio Unit state and the examples' README
included, matches 1.4.31's byte for byte, its records apart; a GCC 13.3
Release build with Ooura of `main` at 2820299c (1.4.56, after 1.4.53's
release evidence) passed `upgrade.cli`, `vst3.upgrade` (the REAPER
projects, 1.4.31's included) and `lv2.upgrade` on them, the largest
difference again 1.8% of the bound (0.22.27's first-use stereo CLI render
in blocks of 256).
Every file of 1.4.71's, its Audio Unit state and the examples' README
included, matches 1.4.53's byte for byte, its records apart; a GCC 13.3
Release build with Ooura of `main` at 8151d958 (1.4.72, after 1.4.71's
release evidence) passed `upgrade.cli`, `vst3.upgrade` (the REAPER
projects included) and `lv2.upgrade` on them, the largest difference
again 1.8% of the bound (0.22.27's first-use stereo CLI render in blocks
of 256).
Every file of 1.4.99's, its Audio Unit state and the examples' README
included, matches 1.4.71's byte for byte, its records and the kept REAPER
project apart; a GCC 13.3 Release build with Ooura of `main` at a9298a36
(1.4.105) passed `upgrade.cli`, `vst3.upgrade` (the REAPER projects,
1.4.71's included) and `lv2.upgrade` on them, the largest difference again
1.8% of the bound (the same render).
Every file of 1.5.0's, its Audio Unit state and the examples' README
included, matches 1.4.99's byte for byte, its records and its REAPER project
apart: only that project sets anything for the speakers, so only it is saved
as version 7. A
GCC 13.3 Release build with Ooura of `main` at 5ef4f399 (1.5.3) passed
`upgrade.cli`, `vst3.upgrade` and `lv2.upgrade` on them, the largest
difference again 1.8% of the bound (the same render).
Every file of 1.6.19's, its Audio Unit state included, matches 1.5.0's byte
for byte, its records and 1.5.0's REAPER project apart, but for the examples
that changed: their README describes the null test, and
`first-use-formats.vstpreset` holds its whole list since PLUG-135. A GCC 13.3
Release build with PFFFT of `main` at f07de146 (1.6.20) passed
`upgrade.cli`, `vst3.upgrade` and `lv2.upgrade` on them, the largest
difference again 1.8% of the bound (0.13.12's first-use stereo CLI render in
blocks of 256).

## Rules

- Never regenerate or edit a retained file; the runner fails if one changes.
  The version folders and `objects/` are checked out byte for byte
  (`.gitattributes`), left alone by the formatters and markdownlint, and any
  change in this folder runs the native, VST3, LV2 and Audio Unit workflows,
  the four whose tests read it
  ([CI triggers](../../docs/develop/ci.md#pull-requests-for-one-plug-in-format)).
  A deliberate incompatibility is jrp's decision, recorded in the
  [decisions log](../../docs/project/decisions.md), and the check it breaks is
  changed in the same pull request, not the file. A numerical change that
  stays within the bound (an optimisation, say) needs neither: later versions
  are held to the bound.
- From 1.0, capture each formal release, and each preview that changes the
  saved state, once, after publication; every folder stays (jrp, 4 December 2026,
  [decision](../../docs/project/decisions.md#releases)). Capture with
  [`capture.py`](capture.py) on Linux x86-64 from that release's x86-64 Linux ZIP
  ([publication steps](../../docs/develop/releasing.md#publishing-an-unsigned-preview)),
  then its LV2 state with [`capture_lv2.py`](capture_lv2.py) from the same
  ZIP, then its Audio Unit state with [`capture_au.py`](capture_au.py) on an
  Apple silicon Mac from its macOS arm64 ZIP, with the release's unit
  installed, or on a macOS CI runner as 0.14.0's, 0.18.29's, 0.19.21's,
  0.22.10's, 0.22.27's, 0.22.33's, 0.22.41's, 0.22.68's, 0.22.79's, 0.22.87's, 0.23.2's, 1.0.0's, 1.2.7's, 1.2.19's, 1.3.22's, 1.4.14's, 1.4.31's, 1.4.53's, 1.4.71's, 1.4.99's, 1.5.0's and 1.6.19's were
  ([publication steps](../../docs/develop/releasing.md#publishing-an-unsigned-preview)).
  A REAPER project saved with the release, such as the one the next
  release's smoke test saves in part B, is kept with
  [`capture_reaper.py`](capture_reaper.py) from the same x86-64 Linux ZIP.
  Their docstrings give the commands; each refuses to write files it would
  replace.

## Not yet kept

- REAPER projects from releases other than 0.22.87, 1.2.7, 1.2.19, 1.4.14, 1.4.31 and 1.4.71. jrp's Mac
  kept a project saved with 0.23.2 (reopened in 1.0.0's smoke test) and one
  saved with 1.0.0 (reopened in 1.2.7's): either can be kept with
  `capture_reaper.py` once he sends it. The project saved with the 1.3.32
  preview in part B of 1.4.14's smoke test has no folder to join: 1.3.32
  changed no saved state, so none was kept for it. The project saved with
  the published 1.4.53 in part B of 1.4.71's smoke test
  (`saved-with-1.4.53.rpp`) stayed on jrp's Mac, as did the one saved with
  the published 1.4.99 in 1.5.0's (`saved-with-1.4.99.rpp`), and the one a
  script saved with the published 1.5.0 in 1.6.19's
  (`script-saved-with-1.5.0.rpp`); each can be kept
  the same way once he sends it.
- LV2 and Audio Unit state from the releases before 0.14.0 (0.13.2 to
  0.13.24 shipped the Audio Unit, and 0.13.12 to 0.13.24 the LV2 plug-in);
  only those of 0.14.0, 0.18.29, 0.19.21, 0.22.10, 0.22.27, 0.22.33,
  0.22.41, 0.22.68, 0.22.79, 0.22.87, 0.23.2, 1.0.0, 1.2.7, 1.2.19, 1.3.22, 1.4.14, 1.4.31, 1.4.53, 1.4.71, 1.4.99, 1.5.0 and 1.6.19 are kept.
