<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Host testing

[Documentation index](../README.md) · [Testing](testing.md) · [Install](../use/install.md)

For anyone testing Convolver's plug-ins or exports in a real host: what to
record, the smoke test for a preview, and the full qualification for a
production release. Automated tests are in [testing](testing.md).

**In short:** no named DAW is qualified yet. jrp's first hosts, on his Mac,
are REAPER and Audacity for the VST3 plug-in and GarageBand for the Audio
Unit; each has a [step-by-step smoke test](#smoke-test-in-each-first-host)
below. Every preview needs the smoke test. A production release
needs the full qualification. Every report records the exact package, host,
system and settings.

Contents: [first hosts](#first-hosts) · [hosts in CI](#hosts-in-ci) ·
[Steinberg's SDK hosts](#steinbergs-sdk-hosts) · [every report](#every-report) ·
[smoke test](#smoke-test-for-a-preview) ·
[smoke test in each first host](#smoke-test-in-each-first-host) ·
[unresolved host findings](#unresolved-host-findings) ·
[production qualification](#production-qualification) ·
[Equalizer APO on a real device](#equalizer-apo-on-a-real-device)

No named DAW is currently qualified for portable Convolver. Automated SDK
validation, standalone adapter tests and manual DAW tests are different evidence.
Ableton Live, Cubase and Logic need available licences/testers; no
compatibility claim is inferred.

The [production gates](releasing.md#production-gates) list the additional evidence
required for a full release.

## First hosts

jrp tests on his Mac with these three, in place of REAPER and Carla, which were
suggested first. Together they cover a full
DAW, the audio editor many users already have, and Apple's own Audio Unit host.
Host facts were checked on 23 October 2026.

| Host | Format tested | Cost | What it adds | Limits for this test |
| --- | --- | --- | --- | --- |
| [REAPER](https://www.reaper.fm/download.php) 7 (Cockos) | VST3 | Free 60-day evaluation, fully functional; it keeps running afterwards with a reminder, though the licence then expects a purchase | Projects that save plug-in state, offline rendering, latency compensation, CPU meter. Also loads AU on macOS, for AU-4 later | Tracks have at least two channels, so mono presets are not part of its smoke test |
| [Audacity](https://www.audacityteam.org/download/) 4.0 or later (GPL) | VST3 | Free | An audio editor: real-time effects on a track, and effects applied to a selection. Version 4.0 (3 September 2026) loads VST3 and, on macOS, AU | Its preset menu imports only Audacity's own text files, not `.vstpreset`; presets come from the system VST3 preset folder instead ([preparation](#prepare-the-mac)). It asks Convolver for stereo on every track. Real-time effects play at the rate of *Audio setup › Audio settings › Default sample rate*, which in 4.0.2 can differ from the rate an export uses (seen 7 November 2026) |
| GarageBand 10.4 (Apple) | Audio Unit only | Free with macOS | Apple's own host, with the same Audio Unit check as Logic | Projects run at 44.1 kHz only, so only the `44100` presets apply. GarageBand runs an effect in mono (1 in, 1 out) on a track whose input is mono and in stereo on a stereo track (seen 25 October 2026), and Convolver plays silence when the preset does not match. It offers no other layouts. Install the Audio Unit from the macOS preview package (`Components/Convolver.component`) |

Record each result under HOST-1 (VST3 hosts) or AU-4 (GarageBand) in
[TODO](../../TODO.md), with the details in [every report](#every-report).

### Apple silicon and macOS 26

A host loads only plug-ins built for the architecture it is running as. For the Apple silicon
package run the host natively (arm64). Use the [Intel host steps](#intel-mac-host-under-rosetta)
to test the Intel package on Apple silicon. Both packages require macOS 15
or later. These host versions were checked on 23 October 2026:

- **REAPER:** use the **macOS Universal** download (`reaper782_universal.dmg`
  for version 7.82): one app with arm64 and x86_64 code, which runs natively on
  Apple silicon. The sources disagree about macOS 26: the download page says
  REAPER supports macOS 10.5 to macOS 26, but the 7.82 disk image's own text
  says "macOS 10.15 to macOS 15". Treat REAPER on macOS 26 as unconfirmed by
  Cockos: if a step fails, repeat it with another VST3 plug-in before blaming
  Convolver. Do not tick *Open using Rosetta* in the app's Finder *Get Info*
  window: under Rosetta REAPER runs as x86_64 and cannot load the arm64
  plug-in.

  This download is notarized and uses the hardened runtime; Cockos also
  offers a non-notarized build, saying some plug-ins work better with it. The
  hardened runtime refuses plug-ins signed by another developer unless the app
  has the `com.apple.security.cs.disable-library-validation` entitlement.
  This applies to Convolver even when its own Developer ID signature is valid.
  Check the REAPER build you are testing:

  ```sh
  codesign -d --entitlements - /Applications/REAPER.app
  ```

  If the output lists `com.apple.security.cs.disable-library-validation` as
  true, use the notarized build. If not, or if REAPER lists Convolver but will
  not load it, use the non-notarized build from the same page, and record which
  build you used.
- **Audacity:** the **ARM64 DMG** and the **Universal DMG** (4.0.1) run the
  same arm64 code on Apple silicon, built with the same options; either will
  do. The universal one can also be switched to Rosetta (*Get Info › Open
  using Rosetta*) to try the `macos-x86_64` Convolver on the same Mac. The
  download page shows "No plugin support" under the ARM64 DMG, but that note
  was written for Windows on ARM, and Audacity 4.0.1 builds plug-in support
  for every Mac architecture
  ([sources checked on 23 October 2026](../archive/reviews/2026-10-23-audacity-arm64-note.md)).

  Audacity says it is tested on macOS 14 and 15. If something fails on
  macOS 26, repeat the step with another VST3 plug-in before blaming
  Convolver.
- **GarageBand:** the version from the App Store for your macOS is native on
  both architectures. Install the Audio Unit from the package for that Mac's
  processor (`macos-arm64` or `macos-x86_64`).

## Hosts in CI

Three independent hosts play the plug-ins unattended in CI: pluginval
(JUCE) validates all three formats, AVAudioEngine (Apple's own hosting
stack) renders the Audio Unit, and a headless Ardour session records,
reopens and exports the LV2 and VST3 plug-ins, a session saved at a larger
Latency included. Each checks its audio against the
oracle where it renders
([plug-in tests](plugin-testing.md#pluginval), [AVAudioEngine](plugin-testing.md#avaudioengine-render),
[Ardour](plugin-testing.md#ardour-headless)). They make the named-host tests below
less likely to find a defect, but do not replace them: none of them is a
host that users run as they would, with windows, devices and saved
projects of their own.

The Win32 VST3 job also checks that x86 VSTHost loads the current module
and starts it in stereo, skipping the check with a warning when no verified
copy of VSTHost can be had ([VST3 tests](plugin-testing.md#vst3-tests)).

## Steinberg's SDK hosts

These are tools for developers, not evidence that a DAW works.

- The SDK **validator** loads the built plug-in in every CI run, in default and
  extensive modes ([VST3 tests](plugin-testing.md#vst3-tests)). pluginval, an independent host, also runs in CI and renders real
  filters.
- **VST3PluginTestHost** (Steinberg, free, Windows and macOS) is a convenient
  manual check without a DAW: it can load presets, change buses and run audio.
- The SDK's sample hosts `audiohost` and `editorhost` were evaluated on
  22 October 2026 and are **not** added to CI, because they would catch nothing
  that the validator and pluginval do not already catch. (The SDK's third
  sample, the VST3 Inspector, only lists a plug-in's class information.)
  - `editorhost` only opens a plug-in's own editor window. Before VST3-11 it
    stopped at once with "EditController does not provide its own editor".
    With the macOS window it opens it, but then runs until someone closes the
    window (SDK 3.8.1's `editorhost.cpp` quits only then), so it cannot run
    unattended. pluginval's editor tests, which open the window and change
    parameters while it is open, run on macOS CI instead (`vst3.pluginval`;
    other systems keep `--skip-gui-tests` until their windows exist).
  - `audiohost` (cross-platform, but tested by Steinberg only on Linux; needs a
    running JACK server) loads the plug-in and activates it with its default
    stereo layout, but never activates its buses, so Convolver receives and
    writes no audio. It cannot load a preset or state and never checks the
    output. It also exits with status 0 even when the plug-in fails to load,
    so a CI step could not tell success from failure.

  Both build and run headless on Linux (`audiohost` against `jackd -d dummy`,
  `editorhost` under `xvfb-run`). To build them, configure the SDK on its own,
  with `SMTG_ENABLE_VST3_HOSTING_EXAMPLES` left on (its default); `audiohost`
  needs the JACK development package, and `editorhost` on Linux needs GTK 3 and
  gtkmm 3.

## LV2 hosts

LV2-4's host matrix. A result counts only for the host version named.

| Host | How it was run | Result |
| --- | --- | --- |
| Ardour 9.0 | Headless, in CI on every LV2 change ([Ardour](plugin-testing.md#ardour-headless)) | Records, reopens and exports the three first-use examples within 1e-5 of the oracle, at Latency 0 and in sessions saved at 256 and 1024, which reopen at that latency and in time |
| PipeWire 1.6.8 `filter-chain` | By hand in a cloud session, 12 November 2026, on virtual devices ([below](#pipewire-filter-chain)) | Works: the first-use stereo and crossover examples match `expected.wav`; a list switches entries when the rate changes; a filter that does not fit is silent and explained in the log |
| PipeWire 1.0.5 (Ubuntu 24.04) | Same session | Does not work: Ubuntu builds it without LV2 support. With the LV2 module built from the same source, the plug-in starts but receives no filter (it plays as with no filter), because PipeWire before 1.6 ignores `config` for LV2 |
| PipeWire 1.6.0 and 1.6.1 | Not tried | Not recommended: 1.6.2 fixed the default and range values PipeWire gives LV2 controls |
| Jalv, Carla, REAPER (Linux), Qtractor | Not yet tried | |

### PipeWire filter-chain

The run used a Debug source build of Convolver's LV2 bundle from `main` at
`ef7803f` (FFT backend chosen automatically, `build-lv2/lv2`), on Ubuntu
24.04.5 x86-64, not a preview package. PipeWire 1.6.8 was built from
Ubuntu's source package (`pipewire_1.6.8.orig.tar.gz`, with `-Dlv2=enabled`)
and run under `meson devenv`, with WirePlumber 0.4.17, a
`support.null-audio-sink` as the output device, and the configuration in the
[user guide](../use/pipewire.md#add-the-room-correction-device) in a
`pipewire.conf.d` folder. `pw-cat` played the input to the Room correction
device and recorded the null sink's monitor.

- **First-use examples:** stereo (`discrete-2-2`) worst error 1.4e-7 and
  crossover (`discrete-2-6`, six positions) 2.4e-7, relative to the output
  peak, with the whole tail and silence elsewhere, at a quantum of 1024.
- **Rate switching:** with a list holding a 44.1 kHz and a 48 kHz `.cfg`
  that route differently, `clock.force-rate` 48000 then 44100 played each
  rate's entry; PipeWire re-instantiates the plug-in at a new rate and passes
  the path again.
- **Pauses:** PipeWire also re-instantiates the plug-in, and the file is
  read again, when sound starts after the device was suspended (about 5 s
  idle; two plays 25 s apart gave two `lv2: restore` lines). The time to
  prepare a long filter at each such start was not measured.
- **Settings:** `control = { gain = -6.0 }` in the node gave −6.000 dB.
- **A filter that does not fit** (the 2→6 crossover in `discrete-2-2`) played
  silence; the explanation reached PipeWire's log only at log level 3,
  because PipeWire 1.6 logs every LV2 log message at its info level.
- **`flags = [ nofail ]`** let PipeWire 1.6.8 start, without the device,
  when the plug-in URI did not exist. Without it, PipeWire 1.0.5 refused to
  start when the module could not load (seen on 1.0.5; 1.6.8's `conf.c`
  treats a failing module the same way).
- **A stream that stops** before the filter's tail is out loses one quantum
  of the tail (seen with the stereo example played without trailing
  silence: frames 1024 to 2047 after the input's end were missing and the
  rest of the tail arrived one quantum early). With trailing silence the
  tail matched, so this is in PipeWire or `pw-cat` when a stream stops, not
  in the plug-in's output; the run did not tell those two apart.

## Every report

Record host version, OS version/build, CPU architecture, package SHA-256, FFT
backend, sample rate, input/output channel layout, buffer size and exact steps/results.
Attach the [Convolver log](../use/plugins.md#status-and-the-convolver-log)
from the session (on macOS, `pbcopy < ~/Library/Logs/Convolver/Convolver.log`
copies it): each line names the version, format, instance and host, and says
what was loaded, how the host started the plug-in and why anything failed.
Keep private audio out of reports. Use the supplied synthetic examples.

<a id="smoke-test-for-an-unsigned-preview"></a>

## Smoke test for a preview

1. Download the preview the way a user would and check its SHA-256 against the
   release notes. For an unpublished Mac candidate, use the receipt alongside
   the ZIP or installer (for example, `macos-arm64-candidate.json`). Check
   the download’s SHA-256 in `assets`. For a signed run, the ZIP’s `signed`
   and `notarized` flags are in `platform` and the installer’s are under its
   filename in `platform.installer_evidence`. Open a signed and notarized
   installer normally or copy the signed ZIP’s bundles with quarantine intact;
   for a full release use the installer, whose test also counts for the ZIP
   ([production gates](releasing.md#production-gates)). If Gatekeeper blocks either, record the warning before
   changing anything. For an unsigned package, use the
   [unsigned download instructions](../use/install.md#unsigned-downloads).
   Record the installation route, the macOS version, the exact text of each warning, and
   whether the installed bundles still carry a quarantine flag
   (`xattr -l /Library/Audio/Plug-Ins/VST3/Convolver.vst3` lists
   `com.apple.quarantine` if they do).
2. Make sure the host can find only the copy under test. A Convolver from an
   earlier preview or a source build in the other Library folder (your own
   `~/Library/Audio/Plug-Ins/` or the all-users `/Library/Audio/Plug-Ins/`)
   can be loaded instead: on 2 December 2026 REAPER loaded a per-user
   0.22.27 rather than the 0.22.68 candidate installed for all users. Move
   any such copy to a folder outside both before the host scans, and back
   after the test. The [host doctor](#prepare-the-mac) lists every copy.
3. Open the host and deal with its first questions before the test. After an
   update or on a first launch, macOS may ask whether the host may use the
   microphone, and the host may ask which audio input and output to use or
   show its own start-up, update, evaluation or download screens. Answer or
   dismiss each one (the microphone answer does not affect Convolver),
   choose the output you will listen on, and record what was asked.
4. Scan, insert Convolver, and load one example preset at 48 kHz in mono and
   stereo, where the host offers both ([first hosts](#first-hosts)), on the
   [listening clip](../../examples/host-audio/README.md), from the package's
   `examples/host-audio/` folder: `transients-48000-stereo.wav`, or
   `transients-44100-stereo.wav` in a 44.1 kHz project such as GarageBand's.
   Use the echo and repeat
   examples, which are clearly audible and show on a level meter, and check
   that they sound and meter as the clip's page describes.
5. Save the project, close and reopen it, and check that the filter is restored.
   For a full release, also reopen a project saved with the previous release
   before installing this one, and check that its filter and settings are
   restored.
6. Try a preset with the wrong rate or channel count while a working filter is
   running. The working filter must keep running, the plug-in's Status
   parameter must say why (`Load failed, previous filter kept: ...`), and the
   Convolver log must explain it in full. Record what the host itself
   displays, and where it shows the Status parameter, if it does.

## Smoke test in each first host

These follow the [smoke test](#smoke-test-for-a-preview) above with
the menus of each host. Menu names can change between host versions; record
what you actually chose. Play quiet audio and keep the volume low.

### Prepare the Mac

Do this once. Run the commands in the extracted preview package folder.

1. Get the package for your Mac's processor (`macos-arm64` on Apple silicon,
   `macos-x86_64` on Intel). Until a preview is published, download the
   `candidate-macos-arm64` (or `candidate-macos-x86_64`) artifact from the
   successful "Plug-in distribution candidates" run for the commit under test,
   and unzip the package inside it. Record the run ID. To test a pull request before it merges, use
   a run on its branch; most pull requests do not start one, so start it by
   hand ([when pull requests build the candidates](ci.md#when-pull-requests-build-the-candidates)). Check its SHA-256, install `Convolver.vst3` as
   the [install guide](../use/install.md) describes for that download.
2. For GarageBand, install the package's Audio Unit,
   `Components/Convolver.component`, as the [install guide](../use/install.md)
   describes for that download. The smoke test checks the candidate's own
   component (AU-5), so first move aside any copy built from source, in
   either Components folder. Then check it:

   ```sh
   killall -9 AudioComponentRegistrar 2>/dev/null || true
   auval -v aufx Conv CONV
   ```

   The output must end with `AU VALIDATION SUCCEEDED`. Then make the
   GarageBand presets, mono and stereo, from the package's VST3 examples, so they appear in the
   unit's preset menu. The loop deletes each old copy first: the tool
   refuses to overwrite, and a preset left from an earlier preview keeps
   its name in the menu but may hold a different filter (before REL-10 the
   echo was a single copy 5 ms later):

   ```sh
   mkdir -p ~/Library/Audio/Presets/Convolver/Convolver
   for kind in identity echo repeat; do
     for layout in mono stereo; do
       out=~/Library/Audio/Presets/Convolver/Convolver/$kind-44100-$layout.aupreset
       rm -f "$out"
       ./bin/convolver-preset "examples/$kind-44100-$layout/$kind-44100-$layout.vstpreset" "$out"
     done
   done
   ```

3. For Audacity, copy the stereo VST3 examples into the system VST3 preset
   folder (Audacity names a preset after its file):

   ```sh
   sudo mkdir -p /Library/Audio/Presets/Convolver/Convolver
   sudo cp examples/*-stereo/*-stereo.vstpreset /Library/Audio/Presets/Convolver/Convolver/
   ```

   Audacity reads this folder once per session, so restart it if it was
   open. After testing, remove only the files copied there (the folder may
   hold other presets):

   ```sh
   for d in examples/*-stereo; do
     sudo rm -f "/Library/Audio/Presets/Convolver/Convolver/$(basename "$d").vstpreset"
   done
   sudo rmdir /Library/Audio/Presets/Convolver/Convolver /Library/Audio/Presets/Convolver 2>/dev/null || true
   ```

   In jrp's Audacity 4.0.2 session (7 November 2026) the administrator
   prompt was cancelled, so this folder is not yet confirmed in a test;
   copies in the user's `~/Library/Audio/Presets` folder were not how
   Audacity found presets. Up to 0.13.2 a filter loaded with Convolver's
   **Choose…** played but was not exported or saved; the fix (VST3-17)
   passed on 0.16.14
   ([record](../archive/reviews/2026-11-21-vst3-17-audacity-pass.md)). Only
   step 10's preset route needs this folder.
4. Have a stereo test file at 44.1 kHz and one at 48 kHz, with clear
   transients (a click track or spoken word). The package's
   `examples/host-audio/` folder holds a
   [quiet stereo listening clip](../../examples/host-audio/README.md) at
   each rate, with clicks and sustained tones.
5. Start each host's test with an empty
   [Convolver log](../use/plugins.md#status-and-the-convolver-log), and copy it
   into the report afterwards:

   ```sh
   mkdir -p ~/Library/Logs/Convolver && : > ~/Library/Logs/Convolver/Convolver.log
   # ... run the host's steps, then:
   pbcopy < ~/Library/Logs/Convolver/Convolver.log
   ```

   GarageBand is sandboxed, so its copy of the log may be inside its
   container; the system log has the same lines either way:
   `log show --last 1h --info --predicate 'eventMessage CONTAINS "Convolver"' --style compact | pbcopy`.

Before each host's test, check what is installed with the
[host doctor](../../scripts/maintenance/README.md#installed-plug-ins-before-a-host-test)
(HOST-14). It reads `plugins/identities.json`, so run it from a checkout of
the repository, not from the package folder:
`python3 scripts/maintenance/host_doctor.py --expect VERSION`. Run it again
with the host open and Convolver added, to see which copy the host has
loaded; an Audio Unit in GarageBand or Logic may show as loaded by
`AUHostingService…` rather than by the host.

### REAPER (VST3)

1. Open REAPER's *Settings* (*Preferences* in older versions) › *Plug-ins ›
   VST*, check that the VST3 path includes
   `~/Library/Audio/Plug-Ins/VST3`, and rescan. Convolver should be listed as a
   VST3 effect from the vendor Convolver.
2. Set *File › Project settings* to 48000 Hz and the audio device to 48 kHz.
   Import the 48 kHz test file onto a track.
3. Open the track's FX window and add Convolver. With no preset loaded it
   passes stereo audio unchanged. On macOS REAPER shows
   [Convolver's window](../use/plugins.md#convolvers-window) (VST3-11), with
   the status **No filter**; elsewhere, or with the FX window's **UI** button
   off, it shows its generic controls: Gain, Mix, Latency, Bypass and a
   read-only **Status**, which should read `No filter: audio passes
   unchanged. Choose a filter or load a Convolver preset.` (on Linux, with
   no window, `… Load a Convolver preset.`). Record what REAPER shows.
4. From the **+** button beside the FX window's preset menu, import
   `examples/identity-48000-stereo/identity-48000-stereo.vstpreset` (the import item for VST
   preset files). Play: the sound is unchanged. Import
   `examples/echo-48000-stereo/echo-48000-stereo.vstpreset`: each sound comes
   back three times, 0.3 s apart and fading, and the meters show each
   repeat. Status reads
   `Filter loaded: 48000 Hz, 2 in, 2 out.` Import
   `examples/repeat-48000-stereo/repeat-48000-stereo.vstpreset`: each sound comes again,
   quieter, a quarter of a second later. Import the echo preset again for the
   next steps.
5. Toggle the plug-in's bypass (the checkbox beside its name) while playing.
   The sound switches between filtered and unfiltered; note any click.
6. Render the project (*File › Render*, offline) to a WAV and check that it
   holds the echo, starting in time with the source (at a Latency above 0,
   rather than that many samples late).
7. Save the project, quit REAPER, reopen the project and play: the echo is
   still there.
8. While the echo plays, choose `examples/identity-44100-stereo/identity-44100-stereo.vstpreset`
   with **Choose Filter** in Convolver's window.
   The echo keeps playing. Status reads `Load failed, previous filter kept:
   the filter is for 44100 Hz, the host runs at 48000 Hz. Details in the
   Convolver log.`, and the log has a line `Request N: Not loaded; the
   previous filter keeps playing: …` whose `Fix:` says to load a 48000 Hz
   filter or set the host to 44100 Hz. Without the window (Linux), import
   it as in step 4 instead: a preset the host restores is kept whatever its
   rate (PLUG-84), so the echo stops and Status reads `Silent, waiting for
   44100 Hz: the host runs at 48000 Hz. …`; import the echo preset again
   before step 9, which then shows Mismatch rather than Load failed.
9. Set *File › Project settings* and the device to 44100 Hz and play: silence,
   with Status `Silent: the filter is for 48000 Hz, the host runs at 44100 Hz.`
   (Load failed, not Mismatch, because step 8 refused a file; that stays
   until a load is accepted)
   and a log line `Started at 44100 Hz, ...` explaining it. Set both back to
   48000 Hz: the echo returns. Copy the log into the report.
10. Follow sections 3 to 5 of
    [check a stereo filter in a host](../use/check-a-stereo-filter.md#3-render-the-example-in-the-host)
    in a new project: render the stereo example through its preset, save and
    reopen, and load the presets that do not fit. Record the output of each
    `convolver --compare` and every place the guide's menu names or results
    differ from REAPER's.
11. The window and settings (macOS, VST3-11). Use a source checkout's
    `examples/first-use/stereo/filter.cfg` (48 kHz). In Convolver's window
    choose **Choose Filter** > **Choose File…**, pick that file: the status reads Active, the heading
    reads `filter.cfg`, and REAPER marks the project changed (an
    asterisk in the title bar). Open *Edit* and record what *Undo* names:
    the choice should add no undo entry (VST3-17). Drag Gain to about −12 dB while playing:
    the level drops without a click, and *Edit › Undo* undoes the whole drag
    in one step. Set Mix to 0%: you hear the dry track. Option-click both
    sliders to reset them. Choose 1024 frames in the Latency menu while
    playing, and record what the window's Latency row and the log say,
    what REAPER shows as the plug-in's latency (its delay compensation),
    and when the new latency comes into use: since VST3-16 at once (the log
    says `Latency changed from 0 to 1024 frames`, as the default is 0),
    with REAPER's delay
    compensation following. Open the
    disclosure triangle: REAPER's FX window grows to fit.
    Click **Copy Diagnostics** and paste into the report. Save, quit and
    reopen: Gain, Mix and Latency come back.
12. The 2→6 crossover. Follow sections 3 to 5 of
    [check a crossover in a host](../use/check-a-crossover-in-a-host.md#3-render-the-example-in-the-host)
    in a new project, from the same candidate package as the steps above:
    a six-channel track, the crossover preset, a six-channel render
    compared with `convolver --compare`, save and reopen, and the presets
    that do not fit. REAPER gives the VST3 plug-in as many inputs as
    outputs, six here; since PLUG-23 the filter reads the first two
    ([retest](../archive/reviews/2026-11-07-reaper-crossover-retest.md)):
    record the layout REAPER offered (the track's channels, the plug-in's
    routing, and what Status and the log said). If the preset is refused,
    stop there and record it; otherwise record the render settings, each
    `--compare` result and the save-and-reopen result, and every place the
    guide differs from REAPER.
    This is the guide's first run in a host; REL-3 reuses the record where
    it applies.

### REAPER from one command

`scripts/reaper_check.py` (HOST-11) runs part of the REAPER steps above with
no clicks, through REAPER's [ReaScript](https://www.reaper.fm/sdk/reascript/reascripthelp.html),
as the 7 November 2026 [retest](../archive/reviews/2026-11-07-reaper-crossover-retest.md)
did by hand. It was step 3 of the [host-test automation plan](../archive/plans/2026-11-21-host-test-automation.md#steps),
which it carried out in its first version, the plan's smallest run: one
render, and one save and reopen. Install the package's `Convolver.vst3` as in
[prepare the Mac](#prepare-the-mac), set the audio device to 48 kHz (the
script sets the project's rate but not the device's, and at another device
rate Status reports the mismatch while REAPER plays), quit REAPER, and run
from the unzipped package folder (the one with `bin/` and `examples/`):

```sh
python3 /path/to/convolver/scripts/reaper_check.py
```

It starts REAPER twice. The first time, a new project at 48000 Hz gets the
stereo example's `input.wav` on a track, with Convolver's VST3 loaded from
`examples/first-use/stereo/first-use-stereo.vstpreset`; REAPER plays for a
moment, repeating the project's first seconds so that Status is read while
the transport runs, then renders, saves the project and quits. The second time, REAPER
reopens that project in a new process, plays, renders again and quits.
`bin/convolver --compare` checks both renders against the example's
`expected.wav`. REAPER must accept the preset (`TrackFX_SetPreset`
succeeds), the second REAPER must report the project the first one saved,
and each Status must read exactly `Filter loaded: 48000 Hz, 2 in, 2 out.`,
after loading or reopening and again while REAPER reports its transport
running. Texts that start the same way but go on (waiting for the host's
settings, Mix 0%, speaker labels, ignored inputs) fail the check.
Track and master pan laws are set to 0 dB, whatever REAPER's preferences
say. Everything goes into a new `reaper-check-DATE-TIME` folder in the
package folder; its `result.md` lists the eight checks with their evidence,
what [every report](#every-report) needs (the package's SHA-256 when its ZIP
sits beside the folder, or from `--zip`) and the Convolver log lines written
during the run. Paste `result.md` back (`pbcopy < result.md`). If REAPER
stops at a dialog, answer it and note what it asked; the script waits up to
`--timeout` seconds (300) for each run. Because Terminal starts REAPER,
macOS may ask once whether Terminal may use the microphone; either answer
works, as the script records nothing.

It covers steps 2 (apart from the device rate, which you set), 3, 4 (load
and Status only), 6 and 7 of [REAPER](#reaper-vst3), in the guide's
[render and reopen](../use/check-a-stereo-filter.md#3-render-the-example-in-the-host)
form. Listening, bypass, the refused presets, the wrong host rate, the
window, Latency and the crossover stay manual until the script grows to
cover them, one addition per run (HOST-13 in [TODO](../../TODO.md)). jrp's first run, on
21 November 2026 with the 0.16.14 candidate, passed all eight checks
([record](../archive/reviews/2026-11-21-host11-reaper.md)) but read Status
"while playing" after the transport had stopped. His second, on 22 November
2026 with 0.18.10 built from the published tag, passed all eight with both
readings taken while the transport ran
([record](../archive/reviews/2026-11-22-host11-reaper-run2.md)). The
script reads Status after playing for 1.5 s (`--play-seconds`); the play
position it records is REAPER's `GetPlayPosition`, which allows for the
device's output latency, so it can read a little under that. While REAPER
plays, both runs also record the largest reading of the track's and the
master's peak meters and the device's block size, and the reopening run
records the device, whether Convolver is enabled or offline, whether the
track or item is muted and the item's source file, so that a silent render
after reopening (ROBUST-16 in [TODO](../../TODO.md)) shows whether REAPER
played anything live and what else could have silenced it; `result.md`
lists them with the rest of what each ReaScript recorded. Without REAPER,
`tests/reaper_check_tests.py` checks the script in pre-commit against a
stand-in REAPER.

### Compare the published plug-in with ReaVerb

On an Apple-silicon Mac, download the macOS arm64 ZIP from the published
preview and copy its SHA-256 from the release asset. From the checkout, run:

```sh
python3 scripts/benchmarks/compare_reaverb.py \
  --archive "$archive" --sha256 "$digest" --out "$new_results" \
  --profile "$benchmark_profile" --seconds 20 --copies 8
```

Use a new results directory each time. Keep the same dedicated benchmark
profile between runs. The first run creates it and selects the default CoreAudio
devices at 48 kHz and 64 frames. REAPER may request initial device selection or ask on a later launch
whether the user is still evaluating. The benchmark batches all jobs in one private
instance. Add `--cold-recall` for one additional fresh process for the handoff.
An unresponsive host ends the run and leaves the completed results on disk.
The runner never drives an evaluation dialog.

The stereo, six-output routing and IR-editing jobs render signed impulses.
Their outputs must have the expected length and differ from the reference by
at most 0.00001 per sample. For the revised crossover the second output drops
by 6.02 dB and the fifth is delayed by 48 samples. The monitoring job brackets
each filter with two sample counters on the same live track; bypass and a
137-sample delay check their readings. Each monitored copy must return the
known wet markers. The underrun observation compares REAPER's last-underrun
timestamps over the measured playback interval.

The handoff moves a saved session with its dry input and checks a collected
copy. It withholds Convolver's source IR and preset. For ReaVerb it then puts a
different, signed IR at the collected path and checks which impulse actually
plays. This distinguishes an external file reference from embedded audio
without triggering a missing-file chooser.

`results.json` records the release digest, host observations and numerical
comparisons. `measurements.csv` summarises the cases. Saved projects, WAV
files and per-stage logs stay beside them. Retain the private profile locally.
The host-reported Convolver bundle must match the files in the supplied ZIP,
including when REAPER selects a system-wide installation with the same ID.

### A long REAPER soak

`scripts/reaper_check.py --soak` (HOST-12) plays a reverb session in REAPER
for 30 minutes and reports whether REAPER saw a new underrun. The short
[engine measurements](fft-measurements.md#supported-workloads) cannot show
a host's dropouts over a long session. Prepare as for
[REAPER from one command](#reaper-from-one-command), set the audio device
to 48 kHz and its block size to 1 to 128 frames (REAPER's Settings >
Audio > Device), quit REAPER, and run from the unzipped package folder:

```sh
python3 /path/to/convolver/scripts/reaper_check.py --soak
```

The script first makes, with Python's standard library, four decaying-noise
reverbs at 48 kHz: 10 s stereo, 10 s true stereo, 30 s stereo and 30 s true
stereo, plus a 20 s true-stereo replacement, and turns each into a
self-contained `.vstpreset` with the package's `bin/convolver-preset`. It then
starts REAPER once with a new project: four source tracks, each repeating a
2-second sound (noise hits, a chord, clicks from side to side, a rising tone)
with 3 to 20 s of silence between. Each source's fader is at -6 dB; it plays
to the master and, through a send at 0 dB after the fader, to its own return
track, which holds Convolver's VST3 with one of the reverbs. All four sources are silent for 60 s twice (from 25% and 65% of the
way through), longer than the longest tail, so each return goes quiet and
wakes again. Once no return is waiting any more, REAPER plays from the
start. A return is Active when its Status reads exactly
`Filter loaded: 48000 Hz, 2 in, 2 out.` for a stereo reverb, or
`Filter loaded: 48000 Hz, 2 in, 2 out; true stereo.` for a true-stereo one
(since EDGE-3). Each
second the ReaScript reads REAPER's underrun times and the transport, every
10 s each return's Status, and halfway it loads the replacement into the
first return while the others play. At the end it stops, saves the project
and quits; `caffeinate` keeps the Mac from idle sleep meanwhile. Leave the Mac
alone while it plays: other work on it counts towards what is being tested.

REAPER's `GetUnderrunTime` gives the time of the most recent audio and media
underrun, not a count, so one dropout and ten look the same. The script
compares those times just before playing and after the soak, and `result.md`
opens with one of three results: **no new underrun**, **at least one new
underrun** (with the times it saw one, from the readings each second, or a
note when the only change came as playback started), or **underrun reporting
unavailable** (no `GetUnderrunTime`, or a clock that did not advance). A
soak that did not run as specified (checks 1 to 4 below: REAPER quit or the
ReaScript stopped, a return did not load, the device ran at another rate or
a larger block, or the transport stopped) has **no result**, and
`result.md` says which check failed and what the times showed anyway. REAPER reports the audio
underrun time only where the driver does, so when it is 0 before and after
the report says that none happened or the device does not report them. An
underrun while the filters load, before playing, is named but not counted.

Six checks follow: the ReaScript ran to the end; all four returns loaded;
the device ran at 48 kHz with a block of 1 to 128 frames (a whole number,
read before and while playing; a 0 or an unreported block fails); the transport
ran the whole time; every Status reading while playing, and at the end, was
its return's Active text (any other is listed with its time; once the
replacement is tried, its return may read either filter's); and the
replacement was accepted, read the true-stereo Active text afterwards, which
the stereo filter it replaced does not, and left a saved state within 10% of
the replacement preset's size, which the replaced filter's preset is far
from (the state holds the filter's samples). The steps in `result.md` say the replacement loaded only when
that check passed, and otherwise that it was tried. The exit status is 0 only for no new
underrun with all six checks passing. The rest of `result.md` is what
[every report](#every-report) needs, as for the eight checks. REAPER's own
preferences stay as they are. With anticipative FX processing, REAPER's
default, effects on tracks that are not monitored run ahead of the device,
so the device's block size is not their deadline; the report records
REAPER's `workrender` and `renderaheadlen` settings as REAPER gives them.
`--soak-minutes` sets a shorter trial. The run folder,
`reaper-soak-DATE-TIME` in the package folder, holds the presets and the
saved project, which holds every return's filter again, about 150 MB in all;
delete it afterwards. `tests/reaper_check_tests.py` checks the option in
pre-commit against a stand-in REAPER, as for the eight checks.

jrp's first run, on 25 November 2026 with the 0.18.23 candidate in REAPER
7.86 on macOS 27.2.1 (CoreAudio's default device, 48 kHz, block 128), had
**no new underrun** and passed all six checks: 724 Status readings while
playing were all Active, and the replacement loaded at 900 s
([record](../archive/reviews/2026-11-25-host12-reaper-soak.md)). REAPER's
audio and media underrun times stayed 0 for the whole session, so that run
cannot tell no dropout from a device that does not report them; no run yet
shows REAPER reporting an audio underrun through that device.

### Audacity (VST3)

jrp ran these steps in Audacity 4.0.2 on 7 November 2026, from PR #131's
candidate, with exports compared with `convolver --compare`
([record](../archive/reviews/2026-11-07-host1-audacity.md)); what that left
unverified is listed under HOST-1 in [TODO](../../TODO.md). Step 3 of the
preparation and steps 2, 3 and 9 below include what it found.

1. Use the Audacity build for your Mac's processor. On start, Audacity offers
   to validate new plug-ins: accept. Otherwise use *Effect › Plugin manager ›
   Rescan plugins*. Convolver should be listed with the VST3 effects.
2. Open *Audio setup › Audio settings* and set **Default sample rate** to
   48000 Hz: real-time effects play at that rate, which can differ from
   the rate an export uses (Audacity's own default
   is 44100 Hz; restore it after testing if you want it). In a new project,
   import the 48 kHz stereo file and check that the project rate is
   48000 Hz. When you first play, check the log's `Started at` line: it is
   the rate the playing copy runs at.
3. Open the track's real-time effects (the track's **Effects** button, or
   **E**) and add Convolver. If the window shows only Audacity's own Gain,
   Mix, Latency and Bypass controls, turn on *Preset options › Use vendor
   UI* to see Convolver's window; the choice changes the view, not the
   filter or the settings. In its preset menu choose `identity-48000-stereo`
   (listed with the plug-in's own presets after [preparation](#prepare-the-mac);
   *Preset options › Import* reads only Audacity's own preset files, not
   `.vstpreset`).
   Play: unchanged. Choose `echo-48000-stereo`: three fading repeats, as in
   REAPER. Choose `repeat-48000-stereo`: each sound comes again a quarter of a
   second later; then choose `echo-48000-stereo` again. Record whether a preset chosen during playback is heard at once or
   only after stopping and starting playback again. The effect's window lists
   a read-only Status. Audacity's window has its own copy of the plug-in,
   which normally is not started, so Status should read `Filter loaded: 48000
   Hz, 2 in, 2 out; waiting for audio settings from the host.` Audacity may start that
   copy briefly at 44100 Hz, and then Status reads `Silent, waiting for
   48000 Hz: the host runs at 44100 Hz. ...` although the playing copy is
   fine. Record what it shows, and which `VST3 #n` lines the log has.
4. Switch the effect off and on with its power button while playing; note
   any click.
5. Save the project, quit, reopen and play: the echo is still there.
6. Remove the real-time effect. Select a few seconds, choose Convolver from the
   **Effect** menu with the `echo-48000-stereo` preset, and apply it. Zoom in on
   a transient: the result starts where the original did (Audacity removes the
   reported delay by default; at the default Latency of 0 there is none). Undo.
7. Add the effect again with the echo preset, play, and choose
   `identity-44100-stereo`. The echo keeps playing. Stop and start playback:
   the echo must still play, not silence or unfiltered sound. Record what
   Audacity shows. Status should name the 44100 Hz filter, and the log should
   say what each playing copy did: a `Not loaded; the previous filter keeps
   playing:` line (`is kept:` for a copy the host had not started), or, if
   playback went silent, a `Started at 48000 Hz, ...`
   line saying the filter does not suit the host. Copy the log into the
   report; this step is where the window's copy and the playing copy can
   disagree.
8. Record what a mono track does with a stereo preset; Audacity asks the
   plug-in for two channels even there, so no particular result is expected.
9. The window (macOS, VST3-11). Open the real-time effect's window: it is
   [Convolver's window](../use/plugins.md#convolvers-window) (with **Use
   vendor UI** on, as in step 3). With playback at 48000 Hz (step 2), choose
   `examples/first-use/stereo/filter.cfg` with **Choose Filter** > **Choose File…** and play (in
   the 7 November run a 48000 Hz `.cfg` chosen this way was refused while
   playback ran at 44100 Hz, as it should be, and was not tried again at
   48000 Hz). Record
   whether the playing copy plays it (Audacity copies the window's copy's
   state to it; the log's `VST3 #n` lines show which copy loaded what), and
   what the window's own copy reads. Move Gain and Mix and listen.
   Choose 1024 frames for Latency and record whether Audacity restarts the
   effect at once or at the next playback, and whether the track stays in
   time. Record anything the window does differently from REAPER.
   Up to 0.13.2, Audacity 4.0.2 did not keep the filter chosen here for an
   export or a saved project (VST3-17); step 11 checks the fix, which
   passed on 0.16.14.
   Step 10 checks the preset route.
10. Your own filter through the preset menu, the route the first preview
    supports in Audacity. Make a preset from the stereo example and put it
    in the system folder, then restart Audacity:

    ```sh
    ./bin/convolver-preset examples/first-use/stereo/filter.cfg own-filter.vstpreset
    sudo cp own-filter.vstpreset /Library/Audio/Presets/Convolver/Convolver/
    ```

    Import `examples/first-use/stereo/input.wav` into a new 48000 Hz
    project, add Convolver as a real-time effect and choose `own-filter`
    from Audacity's preset menu without touching Gain, Mix or Latency.
    Export the whole project (stereo, 48000 Hz, 32-bit float WAV) and run `./bin/convolver --compare
    export.wav examples/first-use/stereo/expected.wav`. Save the project,
    quit, reopen it, export again and compare again. Both comparisons must
    pass. Remove `own-filter.vstpreset` from the folder afterwards.
11. A filter chosen in the window (VST3-17, fixed in 0.13.12; passed on
    0.16.14,
    [record](../archive/reviews/2026-11-21-vst3-17-audacity-pass.md)). In
    Audacity 4.0.2, Undo right after a choice removes the whole effect, so
    it cannot show whether undo brings back an earlier filter. Import `examples/first-use/stereo/input.wav` into
    a new 48000 Hz project and add Convolver as a real-time effect with
    *Use vendor UI* on. With **Choose Filter** > **Choose File…**, pick
    `examples/first-use/stereo/filter.cfg` and touch no setting. Without
    playing, and with the window still open (Audacity also stores the state
    when playback stops or the window closes, which would hide the defect),
    export the whole project (stereo, 48000 Hz, 32-bit float WAV) and run
    `./bin/convolver --compare export.wav examples/first-use/stereo/expected.wav`.
    Save the project, quit, reopen it, export again and compare again. Both
    comparisons must pass. Right after choosing, Status in the window must
    read "Filter selected. Waiting for the host's audio settings.", not
    Silent. Up to 0.14.0 the choice itself was refused here,
    against the 44.1 kHz Audacity sets up before it first plays (PLUG-27,
    [record](../archive/reviews/2026-11-20-vst3-17-audacity.md)). Then
    check a configuration list: in a new project, choose a list (a text
    file in the package folder naming `examples/echo-44100-stereo/filter.cfg`
    and then `examples/first-use/stereo/filter.cfg`) before playing; it must
    be refused with "Play audio once…". With the window still open, turn
    on looping and play for at least two seconds, then stop. The example
    lasts 85 ms and the window checks the host's settings every half
    second, so a single play can end before the window sees them and fail
    the check falsely. The window must show the list loaded
    (Active, 48000 Hz) without choosing it again (PLUG-40). Leave the list
    selected, then export and compare as above: the list's 48000 Hz entry
    must play.

### GarageBand (Audio Unit)

1. Turn on *GarageBand › Settings › Audio/MIDI › Enable Audio Units* and
   restart GarageBand if it asks.
2. Create an empty project with an audio track, and drag the 44.1 kHz stereo
   file onto it (GarageBand projects always run at 44.1 kHz). In Smart
   Controls › Track › Recording Settings, set the track's input to stereo
   (the button beside *Input* shows two circles): on a mono input GarageBand
   runs the plug-in in mono, and the stereo presets then play silence.
3. Show Smart Controls (**B**) and open the **Plug-ins** area. Click an empty
   plug-in slot and choose *Audio Units › Convolver › Convolver*. Click the
   middle of the slot to open its window. With no preset loaded it passes the
   audio unchanged. Record whether the window lists a read-only Status and
   what it reads: the full line (`No filter: audio passes unchanged. ...`), or
   only its name (`No filter`), as Apple's generic window may show.
4. From the window's preset menu choose `identity-44100-stereo`, then
   `echo-44100-stereo`, and listen as in REAPER. Then choose
   `repeat-44100-stereo`: each sound comes again, quieter, a quarter of a
   second later. Go back to `echo-44100-stereo` for the next steps.
5. Switch the plug-in off and on with the slot's power button while playing;
   note any click. GarageBand, not Convolver, saves whether the plug-in is off.
6. Save the project, quit, reopen and play: the echo is still there.
7. Turn the metronome off (its button in the control bar, or **K**):
   GarageBand can put its clicks in the export (jrp's live session, 22
   November 2026). Export the song (*Share › Export Song to Disk*) and check
   that the file holds the echo.
8. Build a 48 kHz preset, deleting any old copy first as in
   [preparation](#prepare-the-mac):

   ```sh
   out=~/Library/Audio/Presets/Convolver/Convolver/echo-48000-stereo.aupreset
   rm -f "$out"
   ./bin/convolver-preset examples/echo-48000-stereo/echo-48000-stereo.vstpreset "$out"
   ```

   Choose it while the 44.1 kHz echo plays. The echo keeps playing. Record
   what GarageBand shows. Status, where it is shown, reads `Load failed,
   previous filter kept: the filter is for 48000 Hz, the host runs at 44100
   Hz. ...` (or only `Load failed`); the full reason is in the system log (the `log show` command in
   [preparation](#prepare-the-mac), or the Console application, searching
   for "Convolver").
9. The [settings](../use/plugins.md#settings). Choose `repeat-44100-stereo`,
   where the changes are easiest to hear, and play. Latency starts at 0
   frames, the default; choose 256 frames while playing and check that it
   is in use before going on: the window's Latency menu shows 256 frames,
   the detail beside it does not say "pending", and the log has
   `Latency changed from 0 to 256 frames`. Record where the window shows
   Gain and Mix and how it shows their values. Set Gain to −12 dB: the
   level drops smoothly, without a click. Set Mix to 0%: you hear the dry
   track, without the repeat; 50% mixes the two. Save, quit and reopen the
   project: both values come back, and the log's `Loaded a filter ...` line
   after the reopening ends with
   `Restored settings: gain -12 dB, mix 50% wet, latency 256 frames.`
   (GarageBand starts the plug-in with the defaults before restoring the
   project, so the `Started at ...` line just before it shows 0 dB and 100%).
10. Latency (PLUG-10). In the window, choose 1024 frames while the project
    plays: a gap, then the sound carries on, the window's Latency menu
    shows 1024 frames, and the log has `Latency changed from 256 to
    1024 frames`. Record whether the track stays in time with the other
    tracks (GarageBand compensating for the new latency) at once or only
    after stopping and starting playback. Save, quit and reopen: the window's
    Latency menu shows 1024 frames again (the log's `Latency changed`
    line after `Restored settings` shows it was applied after GarageBand
    started the plug-in).

## Unresolved host findings

Results from a host that differ from what the guides describe and are not yet
explained or fixed. Each names the host and build it was seen in; it is not a
claim about other hosts or versions. Do not add host steps to work around one
until its cause is known: record what was observed, with the host and
build, what is not yet known, and the evidence.

None is open. The last two were closed by HOST-10 (Ardour's Flexible-I/O
tracks; what Ardour users need is in the
[plug-in guide](../use/plugins.md#ardour)) and VST3-16 (REAPER and a new
Latency); see the [finished items](../archive/todo/README.md) and the
[archived host records](../archive/reviews/README.md).

## Production qualification

1.0 does not need this list: its host evidence is the short
[smoke test](#smoke-test-for-a-preview) on the exact files in each macOS
format, with the Intel package [under Rosetta](#intel-mac-host-under-rosetta)
(jrp, 5 December 2026: 1.0 is treated as a beta;
[production gates](releasing.md#production-gates)). The list is the fuller
qualification for a later release.

1. Download through the actual user-facing route, retaining quarantine metadata.
   Install the signed package and scan without disabling security. Check
   `convolver-preset` operation too.
2. Check identity, echo and repeat output at 44.1/48/96 kHz, mono/stereo, variable blocks,
   long-tail silence, stop/start/seek and offline/bounce rendering. Align numerical
   comparison by the reported latency (0 frames by default); use an independent time-domain convolution reference.
3. Exercise bypass automation, multiple instances and filter replacements. Check
   levels and nonfinite output. The filter transition starts with fresh history.
4. Save a project, remove its original IRs, close/reopen, and transfer the project
   to another supported architecture. Check a prior release's state after upgrading.
5. Try incorrect rate/layout and malformed presets. Confirm the last valid state
   survives a rejected load. Record the host's actual error display.
6. Install over the previous version, then uninstall. Check that unrelated plug-ins,
   host projects and custom user presets survive. Follow the guide without assistance.
7. Measure callback-time distributions and allocations with short and long IRs.
   Record CPU, host buffer and workload. An average is not a hard-real-time bound.

Nonfinite samples, wrong tails, state corruption or policy-bypass requirements
block qualification. Log each failure and add a deterministic regression when
possible. The current automated tests cover allocation guards and finite numerical
cases; no measured DAW deadline envelope is advertised.

### Intel Mac host under Rosetta

1. On an Apple silicon Mac with Rosetta installed, use a separate test account
   or machine for the signed `macos-x86_64` candidate. Record the downloaded
   ZIP or installer name and SHA-256, macOS version and build (`sw_vers`),
   Apple silicon model and host version. A test of the installer counts for
   the ZIP too ([production gates](releasing.md#production-gates)).
2. Quit the host. In Finder, select a universal host such as REAPER, open
   **Get Info**, select **Open using Rosetta** and reopen it. In Activity
   Monitor's CPU view, confirm the host process shows **Intel** in the **Kind**
   column. Record that observation. If the host bridges effects, confirm the
   process actually loading the plug-in runs as Intel too.
3. Rescan, load the candidate and record the installed bundle path and version.
   Check its executable with `lipo -archs` and record `x86_64`. Run the
   [smoke test](#smoke-test-for-a-preview) for each format (VST3 and Audio
   Unit), or after 1.0 the [production qualification](#production-qualification),
   and record the rates and channel counts covered, failures and any
   untested case in the report. REAPER can also be started under Rosetta
   from Terminal (`arch -x86_64 /Applications/REAPER.app/Contents/MacOS/REAPER`).
4. Attach the [host evidence](releasing.md#production-gates) for each tested
   file and format, giving `host_execution` as `rosetta`. A run on an Intel Mac
   instead records `native-intel`. Native Intel CI continues to check AVX2
   kernels; record the kernels actually observed if measuring DSP under Rosetta.
   Quit the test host and restore its original **Open using Rosetta** setting.

## The Windows window in a host

CI opens the Windows window in a test host and works its controls with
window messages (`vst3.editor`), which shows that they are wired up but not
that a person meets them as intended: where the keyboard focus goes, whether
tooltips appear, what a real mouse click on a trackbar does to typing not
yet set (PLUG-68), and what Narrator and NVDA say for the trackbars
(VST3-33). These steps check those in REAPER 7 for Windows, with the
echo example, which is easy to hear and shows on the meters. They take about
fifteen minutes; record the result under VST3-12, and anything that differs from
macOS under VST3-33, in [TODO](../../TODO.md), with the details in
[every report](#every-report).

1. Install the Windows preview as the [install guide](../use/install.md)
   says, set REAPER's project and audio device to 48000 Hz, put any 48 kHz
   stereo file on a track and add Convolver to it. Its window shows **No
   filter** in black beside a grey ring.
2. Click **Choose Filter** (the main part, not the arrow) and load
   `examples/echo-48000-stereo/echo-48000-stereo.vstpreset`. Play: each sound
   comes back three times, 0.3 s apart and fading. The status reads
   **Active**, the word in black beside a filled green dot.
3. Hold the pointer still for a second over each of these, and record any
   that shows no tooltip, cuts its text off or stays after the pointer
   leaves: the filter's name, its **Length** (the taps), each **Host and signal**
   label and value, the status word, **Bypass**, **Choose Filter**, **Copy
   Diagnostics**, **Show Log in Explorer**, the Gain and Mix trackbars and boxes, and the
   Gain mode and Latency lists.
4. Click the Gain box, type `-12` and press Return: the echo is clearly
   quieter, and REAPER's *Edit › Undo history* gains one entry. Type `-3` and
   press Escape: the box shows −12 again and nothing changes. While the box
   has the focus, record whether REAPER's own keys (Space to play) reach
   REAPER or the box.
5. Press Tab repeatedly, then Shift+Tab: the focus moves through every
   control in reading order and back, without leaving the window. Record
   where it stops or jumps.
6. Type `-24` in the Gain box without pressing Return, then click the Gain
   trackbar away from its thumb: Gain moves by the click alone, never to
   −24, the undo history gains one entry, and the box shows the new value.
   Type `-24` again and Ctrl-click the trackbar: Gain goes back to 0 dB,
   again as one entry.
7. Tick **Bypass**: the echo stops, and the status reads **Bypassed** beside
   a grey ring. Untick it.
8. Load `examples/identity-44100-stereo/identity-44100-stereo.vstpreset`
   with Choose Filter: the echo keeps playing, the status reads **Load
   failed** in black beside a filled red dot, and the message sits in a
   faintly red box.
9. Turn on Narrator (Windows logo key + Ctrl + Enter) and Tab to the Gain
   trackbar. Record what Narrator says when the trackbar takes the focus
   (CI checks that UI Automation gives its value as the setting, such as
   "-12 dB"), and after each of two presses of the Right arrow key. Do the
   same for the Mix trackbar ("100% wet" at first), then turn Narrator off.
   With NVDA installed, repeat this step with NVDA. Record the exact words,
   and anything said instead of the setting, such as a bare number or a
   percentage of the trackbar's travel.

## Equalizer APO on a real device

CI runs the Equalizer APO export in Equalizer APO's own filter code
([Equalizer APO export tests](testing.md#equalizer-apo-export-tests)), but not
through the Windows audio service. To check that on a Windows computer with
Equalizer APO installed on a stereo device:

1. Export the first-use stereo example:
   `convolver-equalizer-apo examples/first-use/stereo/filter.cfg first-use`,
   copy the `first-use` folder into `C:\Program Files\EqualizerAPO\config`,
   and add `Include: first-use\convolver.txt` to `config.txt`.
2. Set the device to the filter's rate (48000 Hz) on its *Advanced* tab and turn
   on `EnableTrace`
   ([Equalizer APO troubleshooting](../use/equalizer-apo.md#troubleshooting)).
   Play any sound in an ordinary player. The log should show
   `outputChannelCount == 2` evaluated to true and list the stereo filter's
   `Convolution:` lines; the sound should change.
3. Set the device to 44100 Hz and play again: it should be silent, and the log
   should show `sampleRate == 48000` evaluated to false.
4. Leave the device at 44100 Hz and play a 44.1 kHz file through a player in
   WASAPI exclusive mode (for example foobar2000 with its WASAPI output): the
   sound is heard, although the configuration silences 44.1 kHz, which shows
   that exclusive mode bypasses Equalizer APO.
5. Remove the `Include:` line, set `EnableTrace` back to `false` and restore the
   device's rate.

Record the result under HOST-4 in [TODO](../../TODO.md).
