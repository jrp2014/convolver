<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Host testing

[Documentation index](../README.md) · [Testing](testing.md) · [Install](../use/install.md)

For anyone testing Convolver's plug-ins or exports in a real host: what to
record, the smoke test for a release, the steps in each first host, and the
fuller qualification a later release may need. For the results by version
see [host compatibility](../project/host-compatibility.md). Automated tests
are in [plug-in tests](plugin-testing.md).

**In short:** every release's host test is the
[smoke test for a release](#smoke-test-for-a-release): one guided script on
an Apple silicon Mac that covers the VST3 in REAPER, the
Audio Unit in GarageBand and the Intel package under Rosetta, each from its
installer. The [steps in each first host](#smoke-test-in-each-first-host)
(REAPER, Audacity and GarageBand) go further, one host at a time, for the
[checks left](../project/status.md#checks-left-before-publication) and for
tracking down a problem. Every report records the exact package, host,
system and settings. No named DAW is qualified yet.

Contents: [walkthrough across hosts](#walkthrough-across-hosts) ·
[first hosts](#first-hosts) · [hosts in CI](#hosts-in-ci) ·
[Steinberg's SDK hosts](#steinbergs-sdk-hosts) · [every report](#every-report) ·
[smoke test for a release](#smoke-test-for-a-release) ·
[steps in each first host](#smoke-test-in-each-first-host) ·
[unresolved host findings](#unresolved-host-findings) ·
[production qualification](#production-qualification) ·
[the window in a host](#the-window-in-a-host) ·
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

[Plug-in tests](plugin-testing.md#plug-in-format-tests) describes what
each validator and headless host checks, including Pedalboard, AVAudioEngine,
Ardour, Jalv and Carla. The [compatibility tables](../project/host-compatibility.md)
distinguish their results from checks with windows, devices and saved
projects in a user's session.

REAPER runs in CI too, by script: on a Mac in the
[rehearsal of the release smoke test](#rehearsal-on-a-ci-mac), and on
Linux and Windows for [each package's upgrade](#the-linux-and-windows-packages-in-reaper)
when that is started by hand.

The Win32 VST3 job also checks that x86 VSTHost loads the current module
and starts it in stereo, skipping the check with a warning when no verified
copy of VSTHost can be had ([VST3 tests](plugin-testing.md#vst3-tests)).

### VSTHost 1.58 on Windows, 32-bit

The [comparison with 1.57](../archive/test-results/2026-12-18-vsthost-parameters/README.md)
shows how VSTHost delivered Bypass and Mix changes with the engine
running. It includes the recorded waveforms and parameter traces.

In a separate [stereo run](https://github.com/jrp2014/convolver/actions/runs/49929545851)
on 16 December 2026, the Wave Player fed Convolver at 44.1 kHz with
**Add to Input** checked. A 440 Hz note played for half a second each
second. The filter had taps of 12/32, 4/32, 2/32 and 1/32 at 0, 100,
200 and 300 ms. Gain was 0 dB and latency was zero.

The Wave Recorder gave these peak magnitudes on both channels in 16-bit
PCM units. Each window lasted 50 ms, starting 350 ms into the note and
25, 125, 225 and 325 ms after release.

| Setting | Held | +25 ms | +125 ms | +225 ms | +325 ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| 100% wet, active | 9728 | 3584 | 1536 | 512 | 0 |
| 100% wet, checkbox ticked | 16384 | 0 | 0 | 0 | 0 |
| 0% wet, checkbox clear or ticked | 16384 | 0 | 0 | 0 | 0 |
| 100% wet, host bypass | 16384 | 0 | 0 | 0 | 0 |
| 100% wet, active again | 9728 | 3584 | 1536 | 512 | 0 |

The host menu stayed clear when the editor set Bypass. The host's
Bypass command ticked both controls. With and without an input signal,
the processor received the edits in both directions. See the
[VSTHost guide](../use/plugin-hosts.md#vsthost).

In the [stopped-engine test](https://github.com/jrp2014/convolver/actions/runs/50026455853)
on 17 December 2026, VSTHost accepted 1,000 edits with **Engine › Run**
off and refused the next one. Bypass in position 1,000 took effect on
restart. With Mix at 100% in position 1,000, VSTHost rejected Bypass on
and Mix 0%. Before the fix the window showed both refused values while
the recording contained six complete wet notes. Host bypass and retrying
the edits during playback both restored dry output. This limit was
observed with the engine stopped in this version. Ordinary queued edits
also arrived after restart in the
[dedicated 32-bit bridge](https://github.com/jrp2014/convolver/actions/runs/50025843791).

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
    parameters while it is open, run in CI instead (`vst3.pluginval` on macOS
    and Windows, `vst3.pluginval.qt6` and `.gtk4` on Linux).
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

The [Linux host matrix](../project/host-compatibility.md#linux-hosts)
covers Ardour, Qtractor, Carla, Jalv and PipeWire by version and format.
The session details below give the builds, devices and measurements
behind the [PipeWire](#pipewire-filter-chain) and [Jalv and Carla](#jalv-and-carla)
results.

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

### Jalv and Carla

The runs on 12 December 2026 used Ubuntu 24.04 x86-64 in a cloud session,
with no sound card: `jackd` 1.9.21 with its dummy driver at 48 kHz and 1024
frames, and Xvfb for the window. The console runs of Jalv 1.6.8 used the
published 1.2.19 Linux package; the window and the other hosts used Release
source builds of the LV2 bundle (FFTW backend) from `main` at `e4be6ce` and,
for Carla and PipeWire 1.6.11, from `f2d5e4f` and `b67f7f4` on the branch
that added these results (PR #641). Jalv 1.8.2 and
1.10.0 were built from their GitLab sources. A small JACK client played each
first-use example's `input.wav` into the plug-in's inputs and recorded its
outputs from the same cycle, and the recording was compared with
`expected.wav` after finding the offset by cross-correlation.

- **Audio:** stereo (`discrete-2-2`) worst error 1.4e-7 and crossover
  (`discrete-2-6`) 3.3e-7 or less, relative to the output peak, at offset
  0, in every host that played. Through PipeWire 1.6.11's JACK layer, Jalv
  1.6.8 gave the same.
- **Settings:** Gain −6 gave −6.000 dB; Enabled off passed the input
  through exactly; Latency 256 moved the output 256 frames later and the
  `latency` port said 256.
- **Latency in JACK:** Jalv 1.6.8 reports the plug-in's latency on its
  inputs' capture range and outputs' playback range, the reverse of what
  JACK expects, so a JACK graph does not compensate; Jalv 1.10.0's source
  has the same callback and reports nothing. Jalv users should keep Latency
  at 0. Carla's report to JACK was not checked.
- **Status and meters:** Jalv 1.6.8 showed Active, No filter and Load
  failed as they happened, and with Gain +24 the over count (6263) matched
  the samples over full scale in the recording. The window showed every
  port and the Filter chooser. A refused file left the chooser on the
  refused name until this branch's fix; with the fix it returns to the file
  that plays.
- **A filter that does not fit** (the crossover in `discrete-2-2`) gave
  status Load failed, silence, and the reason in Jalv's output.
- **Control index** (found on 15 December 2026 by the headless Jalv job,
  HOST-23, in 1.8.0 and 1.10.0): Jalv looks a control port's value up by
  its port index in its list of controls, which holds only the control
  ports and then the properties, so its console and window show one
  control's value as another's. In `discrete-1-2` it stores Mix's default
  (100) as the Filter path, and the next path it is given crashes it
  (`realloc` of the float's bits as a pointer in `any_value_set`): typing
  `set filter` at its prompt crashed both versions. Its window's Filter
  chooser sets the path through the same function, so it presumably
  crashes too (not tried). A preset plays. On 30 December 2026
  Jalv 1.8.0's window did crash so, in `discrete-2-2` at main's feed762,
  given a path through the function its chooser calls. Adding control ports
  moves the clash: [Jalv, headless](plugin-testing.md#jalv-headless) says
  where it is now.
- **Carla** saves a project's file paths as links in its own project
  folder, so a `.cfg` restored from a project is opened through a link.
  Before a linked `.cfg` resolved its IR names beside the real file, the
  project reopened with "IR file 'room.wav' not found"; afterwards both
  examples matched. Setting the path with Carla's `set_custom_data` alone
  did not reach the plug-in; loading a project did.
- **Carla in CI** (HOST-23, 15 December 2026, Carla 2.5.10): Carla reads
  Status, and reopens its own saved projects through its
  links. It tells JACK no latency for the plug-in, and it runs a VST3
  plug-in with 2 inputs and 2 outputs whatever JACK ports it shows (16 for
  Convolver), after first offering a 63-channel input arrangement, so a
  crossover needs the LV2 plug-in there.
- **Outside these runs** were a person using the Jalv or Carla window,
  a real sound card and a desktop PipeWire session. See the separate
  [Qtractor checks](../project/host-compatibility.md#ardour-and-qtractor).

## Walkthrough across hosts

Use this pass to review a change across the [hosts already tried](../project/host-compatibility.md).
No release needs it: a release gets the [short walk](#choose-the-run) and the
[deeper checks](#the-deeper-checks) its look list names. Use this pass when a
change reaches several hosts or systems, and only the rows it touches. Reuse
results already recorded for the same build and steps. A row below is a test
plan, not a result.

Choose the package for the host application's architecture, including
when the host runs under emulation. If no matching package is available,
[build the plug-ins from source](build.md#plug-ins).

### One project to follow

1. **Start from the guide.** At desktop width and at 320 CSS pixels, find
   [installation](../use/install.md), choose the system with the arrow keys
   and follow a link into another system's section. Check that its heading
   is visible. From the [A to Z](../use/index-of-terms.md), find Filter Slot,
   Match loudness and the log. Can you read each message beside its remedy?
2. **Establish the reference.** In a disposable project at low volume, use
   [the stereo example](../use/check-a-stereo-filter.md) at 48 kHz, or the
   44.1 kHz echo in GarageBand. Check the build actually loaded in the log.
   Keep the dry input and the first render with its tail. Use headphones or
   an offline render for routing checks. Never bypass into individual drivers.
3. **Read a failure.** Load a single-rate echo for the project, then try
   the other rate's `filter.cfg` in the window. Check that you can tell which file failed, why, what still
   plays and what to do next. Compare the message with the log. Try a valid
   file and check the stale error clears. Separately reopen a saved filter
   at the wrong rate and check [Mismatch](../use/plugin-status.md).
4. **Choose, then listen.** In a build with Filter Slot, load a
   [three-filter preset](../use/presets.md#two-or-more-filters-in-one-preset)
   into an open window. Use distinguishable filters, with C quietest.
   Check the count and the hint. Choose C beside A, then play C. Only the
   second action should change the sound. Switch back from the host, save,
   move the source copies away and reopen. Check the letter, level and tail.
   In LV2 use the host's Filter Slot control to switch directly. On Mac and Windows also try
   [a blind round](../use/compare-two-filters.md#3-choose-without-knowing-which-is-which).
5. **Stress the window.** Repeat the refusal at minimum size, then with
   the window wide. Follow focus through the settings and back, cancel a
   typed edit and check that the host did not act on the same key. Choose
   a long filter then a short one, and close the window during another load.
   Reopen and check the latest choice, log and audio agree.
6. **Check the new settings** where present. Use the
   [look list](../project/host-look.md#to-look-at) for Match loudness,
   Width and Report filter delay. Try a stereo reverb and a configuration
   that cannot use the setting. Check the reason, Undo and project recall.
   Use the [deeper checks](#the-deeper-checks) for folder stepping, a pair of
   files, rates, Before and Now, an aligned copy and Speakers beside Response.

### Where to repeat it

Use the rows that apply to each machine. With no window, check the host's
controls, saved project and render. Record unavailable steps as skipped.

| System and app | What to check there |
| --- | --- |
| Mac, REAPER VST3 and AU, GarageBand AU | Follow the [manual steps](#steps-in-each-first-host) for your host or reuse [short walk](#choose-the-run) results where available. Check keyboard navigation and [VoiceOver](#the-macos-window-with-voiceover). A large REAPER window must leave GarageBand at its normal size. In GarageBand try a refused file in Downloads and the same copy in Music. |
| Mac, Audacity VST3 | [Export](#audacity-vst3) before and after playback. Check the actual rate and exported samples even when Status says Active. |
| Mac, REAPER under Rosetta | Repeat the echo and bypass with [Intel VST3 and Audio Unit](#intel-mac-host-under-rosetta). Confirm both architectures in the record. |
| Windows, REAPER and Audacity | Check the installed copies with [Convolver Doctor](../use/report-a-problem.md#convolver-doctor). In REAPER at 200% and 250% scaling, check the full Status word, scrolling and Narrator or NVDA. In Audacity repeat the [second-host check](#the-windows-window-in-a-host). |
| Windows, foobar2000 and 32-bit VSTHost | In [foobar2000](../use/plugin-hosts.md#foobar2000) export at 44.1, 48 and 96 kHz and measure the 300 ms echo. In [VSTHost 1.58](../use/plugin-hosts.md#vsthost) record Mix at 0% and each bypass separately. |
| Windows, Equalizer APO | Compare the [export](testing.md#equalizer-apo-export-tests) with the reference in Benchmark before any [device check](#equalizer-apo-on-a-real-device). |
| Linux, REAPER and Ardour | Try VST3 with Qt 6 and GTK 4 separately, then scan without a display. After a file dialog check Space, Escape and focus with Orca. Repeat [Ardour's exports](plugin-testing.md#ardour-headless) in LV2. |
| Linux, Qtractor and Carla | Insert VST3, check keys after a click, then save and reopen in each format. Check [Carla's](../use/plugin-hosts.md#carla) actual output count and Latency. Verify the LV2 project still finds the IRs. |
| Linux, Jalv and PipeWire | Follow the [LV2 host checks](#lv2-hosts). Start Jalv with a preset. Check [version and layout limits](plugin-testing.md#jalv-headless) before using its file chooser or interpreting Status and latency. Switch rates on a virtual PipeWire device and capture the tail before stopping. |
| Windows and Linux, Pedalboard | [Render in growing blocks](plugin-testing.md#pedalboard) with reset off, keep the tail and reopen the saved state in a fresh process on the other system. |

For a plug-in failure, repeat the smallest failing step in the relevant
[harness or validator](../project/host-compatibility.md#harnesses-and-validators).
For VST3 include the [SDK hosts](#steinbergs-sdk-hosts) where applicable.

Use [every report](#every-report) for each run. Record pass, fail or skip
per step, with expected and observed behaviour, the first failing action,
and a screenshot or spoken words for a display or focus problem. Keep
scripted measurements separate from what someone heard or saw. Leave a
missing machine, host or permission explicit. Restore the original files,
audio routing and plug-in installations afterwards.

## Every report

When adding a report, update [host compatibility](../project/host-compatibility.md)
in the same change. Link the dated evidence. Keep the failing version and
symptom alongside the workaround and the first verified retest. Distinguish
a source fix from a test of the published package, and a successful load
from measured playback. Update the [user notes](../use/plugin-hosts.md)
if the advice changes.

Record host version, OS version/build, CPU architecture, package SHA-256, FFT
backend, sample rate, input/output channel layout, buffer size and exact steps/results.
Attach the [Convolver log](../use/plugin-status.md#the-convolver-log)
from the session (on macOS, `pbcopy < ~/Library/Logs/Convolver/Convolver.log`
copies it): each line names the version, format, instance and host, and says
what was loaded, how the host started the plug-in and why anything failed.
Keep private audio out of reports. Use the supplied synthetic examples.

Commands for jrp go in blocks he can paste into an interactive zsh: no `#`
comments and no unbalanced quotes, because zsh treats a `#` as text and an
apostrophe in a comment leaves it waiting for the closing quote. Put the
explanation in the prose around the block. Where a command-line run or an
automated test shows the same thing as a step in a host's window, give that
instead ([while working](workflow.md#while-working)).

<a id="smoke-test-for-an-unsigned-preview"></a>
<a id="smoke-test-for-a-preview"></a>

## Smoke test for a release

**Summary:** once the tag's "Plug-in distribution candidates" run has passed
and its macOS files are signed, run
[`scripts/mac_smoke.sh`](../../scripts/mac_smoke.sh) on an Apple silicon Mac
that has REAPER, GarageBand and Rosetta. It does the automatic checks
itself and has scripts work REAPER and Convolver's window where a script
can answer. That leaves you [eight steps](#choose-the-run) in the
installer, REAPER and GarageBand, and the look list of what the release
changed: it pauses at each, asks what you saw, and takes an ok only where
the Convolver log shows that the host ran the plug-in. It leaves
`smoke-results.tsv`, `smoke-log.txt` and the session's Convolver log to send
back. The script writes each message directly to the terminal and log.
If either write fails, it withholds the completion record and still
runs the restoration steps (HOST-30). It is the host test that the
[production gates](releasing.md#production-gates) ask of each installer. The
rest of this section says what it needs, what it covers and how to do the
same by hand.

Give it a new folder, the candidate run's ID (the number in the run's
address) and, if the previous release is not the latest one published, that
release's version as a third argument:

```sh
mkdir -p ~/convolver-smoke-X.Y.Z
cd ~/convolver-smoke-X.Y.Z
curl -fsSLO https://raw.githubusercontent.com/jrp2014/convolver/vX.Y.Z/scripts/mac_smoke.sh
bash mac_smoke.sh . RUN_ID
```

To run it again, use the same folder, where the candidates already are.
What an earlier run left there is first moved, unchanged, into a folder
named `earlier-` and the date and time, and the script says so and names
it: `smoke-results.tsv`, `smoke-log.txt`, `convolver-log.txt`, your own
Convolver log as that run kept it (`convolver-log-before.txt` and
`convolver-log-before.old.txt`), `window-look.zip`, `screenshots/` and
`work/`, which holds the project saved with the previous release. All of
it moves or none does: if a file cannot be moved, the script puts back
what it had moved and stops, and says so if it could not put something
back. A start that recorded nothing, for want of the candidates, leaves
only a short log, which the next start writes over. Delete an `earlier-`
folder once what you need from it is sent; each holds that run's unzipped
packages.

If you supply the downloads yourself, keep each Mac receipt beside every
file it lists, including the installer, ZIP, source archive and manifest.
Put them in the test folder or one level below. Use one receipt per
architecture with the same version and source commit. The script ignores the
previous installer under `work/` and stops before opening a package if a
receipt or file check fails.

It needs `gh` signed in (to download the candidates and find the previous
release) and quiet audio at a low volume. Every installer installs for you
only, in `~/Library`, which needs no password. Your password is asked for
only if Convolver is also installed for all users (HOST-19). Without Rosetta (`softwareupdate --install-rosetta`) it skips
the Intel part, which a release needs.

What it takes care of, and what you do:

- **Old copies.** A host may load an older Convolver than the candidate:
  on 2 December 2026 REAPER loaded a per-user 0.22.27 rather than the
  0.22.68 candidate installed for all users. So before part B, and again
  before part H, the script looks in both `~/Library/Audio/Plug-Ins/` and
  `/Library/Audio/Plug-Ins/`. It parks your own copies until the end; then
  each one newer than the session's, or of unknown version, goes back in
  its place, and an older one stays in the parking folder the script names
  (a candidate left by an earlier run is such a copy). Your own tools in
  `~/Library/Application Support/Convolver` are updated, not parked. It
  removes copies for all users with the uninstaller installed with them:
  it first lists them, then `sudo` asks once for your Mac login password,
  its prompt saying what it is for. Files you added to
  `/Library/Application Support/Convolver` stay. The
  [host doctor](#prepare-the-mac) lists every copy, if in doubt.
- **First questions.** After an update or on a first launch, macOS may ask
  whether a host may use the microphone (either answer works), REAPER may
  ask which audio device to use or show its evaluation screen, and
  GarageBand may show What's New or offer its sound library. Dismiss each
  one, choose the output you listen on, and say in the next answer what was
  asked.
- **The test filters.** The packaged echo brings each sound back three
  times, 0.3 s apart and fading, a falling staircase on the meter; the
  repeat brings it back once, a quarter of a second later, a double hit. A
  switch between them is plain by ear and on the meters, so a noisy room
  does not matter.
- **Where to read Status.** The questions are answered from Convolver's
  window: the badge beside the filter's name (Active in VST3, Loaded in
  the Audio Unit, Mismatch, Load failed), the facts under it (Sample rate, Channels) and **Technical
  details**. The host's Status parameter line is the `Status:` line of
  **Copy Diagnostics**. A host can bypass the Audio Unit without sending
  `kAudioUnitProperty_BypassEffect`. In that case expect Loaded and check
  bypass by ear and at the host's power button.
- **What a script answers.** In parts B, E, F and H REAPER starts by itself,
  works for about a minute and quits: leave it alone, and have REAPER
  closed before each of them. It runs with settings of its own, so yours
  are not touched, and the script sends it no key and presses nothing in
  it, so macOS is asked for no permission
  ([`scripts/smoke/reaper_part.py`](../../scripts/smoke/reaper_part.py),
  HOST-31). It saves a project with the previous release (B1), opens it
  in the new one and reads the version, the echo and the gain (E1), plays
  Auto (Estimated) and bypasses it (E2), and under Rosetta loads the
  Intel VST3 and Audio Unit (H1, H2). Before part F it also saves the
  project you open for the steps by hand, `work/by-hand.rpp`: the
  listening clip on a track with Convolver on it and no filter chosen, so
  that your first step is choosing one. Sound is compared with the
  command-line tool's render of the same clip, and bypassed sound with the
  clip itself; the version, the sample rate and the processor are read
  from what the plug-in wrote in the Convolver log for that REAPER. Each
  finding is a check in `smoke-results.tsv` under the question's key.
  - **Its answers stand** for a person's (jrp, 29 December 2026, after
    the scripts passed on his Mac in the smoke test of 1.6.19): a
    question whose finding passed is not asked. One whose finding failed,
    or that the script could not try (REAPER was open, a script could not
    be fetched, REAPER would not do a step by script), is asked as
    before, and a failed finding then leaves its host test out of the
    evidence whatever you answer.
  - **Beside a person.** `CONVOLVER_SMOKE_SCRIPT_STANDS=no` asks every
    question the script answered as well, and the script keeps a project
    of its own beside the one you save. The results then hold both, and
    the release evidence lists them side by side
    ([the script beside the tester](releasing.md#drafting-the-release-evidence)).
    Use it for a release that changed what the script itself does in
    REAPER.
  - **A failed finding is a failed check** either way, so the smoke test
    ends with a failure and the difference is looked at. Two findings are
    about the run and not the candidate, and fail all the same:
    `script.PART.stopped`, when REAPER gave no answer part-way and was
    stopped, and `script.PART.sound-restored`, when a sound device's
    sample rate could not be put back (set it in Audio MIDI Setup).
- **What the Convolver log shows of a step.** The plug-in writes a line in
  the Convolver log when a host loads it, with its version, and when the
  host starts it, with the sample rate. An ok for a step in REAPER or
  GarageBand is taken only where the log has gained a line from the
  release that part tests, in that host, since the part began or a script
  last used REAPER. GarageBand runs the Audio Unit in a process of
  Apple's, which the log names in GarageBand's place. Without such a line
  the script says so and asks once more; a second ok is then recorded as a
  skip whose note starts "not observed", so its host test is left out of
  the evidence. In the smoke test of 1.6.19 every question was answered ok
  though GarageBand had not been opened, and nothing noticed. A fail or a
  skip is always taken. The version GarageBand loaded (G1.version) and the
  sample rates (F1.rate, G2.rate, and F2.rate where the lists at other
  rates are asked) are read from the same lines once their step is
  answered ok: they are checks in `smoke-results.tsv`, no longer
  questions.
- **The window by script (part W).** After the new release is installed,
  a small window named Convolver trial host opens by itself, changes for
  about a minute and closes: leave it in sight and do not click in it.
  Convolver stops refreshing a window nobody can see, so the script reads
  nothing from one that is covered by a full-screen Terminal, on another
  desktop or behind a locked screen: it then says so and tries once more
  when you press Return. It
  is a host of the smoke test's own
  ([`scripts/smoke/trial_host.m`](../../scripts/smoke/trial_host.m), run
  by [`scripts/smoke/window_part.py`](../../scripts/smoke/window_part.py);
  HOST-31), which loads the installed Audio Unit into its own process and
  works Convolver's window from inside, so macOS is asked for no
  permission. It plays the listening clip through the plug-in without
  opening a sound device, so nothing is heard and the window shows what it
  shows while music plays. The plug-in there is given a Convolver log of
  its own in the smoke test's work folder (`CONVOLVER_LOG`), and Convolver
  keeps its Recent Filters list and the Response view's choices and size
  beside its log: so the window opens as a new installation's does, none
  of your lists or settings is read or written, and the Convolver log that
  part J collects holds no line of this host. What it checks:
  - the version the plug-in gives, and that it was loaded from the
    installed component;
  - the echo dropped on the window loads, plays, and renders as the
    command-line tool does;
  - Gain typed in its box: Return sets it, Escape puts the old value back,
    and the render at the gain typed is the command-line tool's at the
    same;
  - a filter for another sample rate dropped on the window is refused in
    words, and the echo plays on, by its render;
  - a list of filters with the host at 48 and 96 kHz, which it has an
    entry for; what the window says at 44.1 kHz, for which it has none,
    is recorded and pictured, not judged;
  - no Audio fault in the log the plug-in wrote there.

  Each finding judges what the window then was: the view the Show bar
  has chosen, Light or Dark as the window reports it, Technical details
  open with its text there, the size it was set to.

  It draws a picture of each state itself: no filter, each view of the
  Show bar and Technical details in Light and in Dark, the refusal, the
  window small and large, and the list at each rate. Every picture but the
  two of the sizes is drawn at 560 by 580 points, whatever size the
  window opened at, so that pictures compare from release to release.
  The pictures, what accessibility says of each state, the findings and
  that log go into `window-look.zip`, which is
  [reviewed](releasing.md#the-window-by-script) with the release
  evidence. A finding that failed is a failed check under its own key
  (`window.…`); the rest are counted in one check, `window.look`, which
  passes only when the script reached its end: one that stopped part-way
  is a failed check, and one that could not read the window is a skip. It
  takes no question's place: what a person sees and does in the window in
  REAPER and GarageBand is asked as before.
- **The look list (part L).** After the steps in REAPER, with REAPER as
  it stands, the script asks each entry of
  [what to look at in a host](../project/host-look.md) as the commit under
  test has it: what merged since the last release and alters what a host
  shows, each entry one journey that ends with its question. The entries
  come from the **Host look** sections of
  [change fragments](workflow.md#change-fragments), and the answers are
  recorded as L1, L2 and so on with the entry's own words. An empty list
  says so and asks nothing; a page that cannot be fetched or read is a
  skipped check (`L.list`) that says to read it and look by hand.
- **The deeper checks.** What takes longer in a host, and found nothing
  in the releases that changed nothing there, is asked only where an entry
  of the look list [names the check](#the-deeper-checks). The script then
  works that check's own steps in place of putting the entry as one
  question, in REAPER, in GarageBand or in both, and records the entry's
  answer from theirs: ok only when every one was ok.
- **Audio fault.** If the window or Status ever shows Audio fault (orange),
  fail the step you are on and say so. At the end the script checks the
  hosts' lines in the Convolver log for it in every walk, leaving out
  `auval`'s, which come from calls it makes on purpose; only the extended
  walk also asks (J1).

### Choose the run

The command above runs the **short** walk, which every release gets (jrp,
29 December 2026): the scripts, eight steps by hand and the look list.
Until then a release asked 78 questions in one sitting; the earlier
records show that those asked at every release had found nothing since
the scripted REAPER check arrived, and that the faults came from a window
seen in a real host for the first time, GarageBand hosting the Audio Unit
in a process of its own, keys passing through REAPER and the installer's
pages. The eight steps are those places:

| Step | Where | What you do | Recorded as |
| --- | --- | --- | --- |
| 1 | The installer | Click through the new release's installer with **Install for me only** | C1 |
| 2 | REAPER | Open the project the script left ready, choose the list of filters and play: three echoes after each click, the window whole and easy to read | F1, F1.window; F1.rate from the log |
| 3 | REAPER | In the Gain box type −12 and Return, −3 and Escape, Escape again, then Undo, and close and reopen | REAPER.Q4 by action |
| 4 | REAPER | Make the window as large as the screen allows and reopen it (PLUG-120); set Gain to −6, save the project, close it and open it again | REAPER.large, REAPER.reopen |
| 5 | GarageBand | New project, add Convolver to a track: the window whole, at its first size and not REAPER's large one (AU-28) | G1.window, G1.size; G1.version from the log |
| 6 | GarageBand | Load the installed echo, play, bypass and play again | G2, G2.window; G2.rate from the log |
| 7 | GarageBand | In the Gain box type −12 and Return, −3 and Escape, and close and reopen | GarageBand.Q4 by action |
| 8 | GarageBand | Choose the copy of the filter in Downloads: refused in words, with the advice to use Music/Convolver, and the echo plays on (AU-22) | G3 |

`CONVOLVER_SMOKE=extended bash mac_smoke.sh . RUN_ID` is the **extended**
walk: the short walk, every [deeper check](#the-deeper-checks) whether or
not the look list names it, two more plain REAPER runs in part D, the
five pictures for the guides and the question about Audio fault at the
end (J1). Use it when you want the whole list, or for a suspect reopened
render. It asks what no script or log answers; add
`CONVOLVER_SMOKE_SCRIPT_STANDS=no` to be asked what the script answers
as well. Any other value of
`CONVOLVER_SMOKE` is refused before anything is installed: the earlier
core and window walks are gone, since the short walk holds what the
[production gates](releasing.md#production-gates) ask for.

### The deeper checks

Each has a name, the questions it asks and the release in which a person
last answered all of them ok in a host. A change that alters what one of
them covers names it in its fragment's
[Host look](../../changes/README.md#the-form) entry, as
`ID: Deeper check NAME: what changed. Question?`; the smoke test of the
next release then works that check, and the entry leaves the look list
once the check is answered ok, as any entry does. `fold_changes.py
--check` refuses an entry that names a check the smoke test does not have.
One skip does not hold an entry: GarageBand does not let its window be
resized, so Q6/Q7 there says to skip, and `window-layout` is ok when the
rest is. The pull request that records a published release brings the
last column up to date.

| Name | In a real host it shows | Questions | Last all ok |
| --- | --- | --- | --- |
| `manual-undo` | Manual after Auto (Estimated) keeps the level, and Undo steps back (PLUG-119) | E3, E3.undo | 1.5.0 |
| `list-rates` | A list follows the host to 96 kHz and back, plays without its files, refuses a rate it has no entry for, and the shipped formats list follows two rates | F2, F2.window, F3, I1 to I3, F4; F2.rate from the log | 1.5.0 |
| `crossover` | The shipped crossover on six outputs, with six meters | F5 | 1.5.0 |
| `reservoir` | Reservoir (about 63 MiB of saved state) saved and reopened in both hosts | F6, G4 | 1.5.0 |
| `window-layout` | The window small, at a screen edge and resized: nothing clipped, it stays on screen, and a new instance has the size after the host restarts; Dark | Q1/Q2, Q3, Q6/Q7 and Q7.restart in each host, REAPER.M2 | Never whole: the dragging and scrolling steps were skipped in 1.5.0 |
| `keyboard` | Keyboard-only use: focus visible, never stuck, and the plot's menu takes its keys | Q5, Q8 in each host | Never |
| `speakers` | The Speakers panel: Mute, Solo and trims heard on the right channel, and kept in the project | Q9 with its sound, protection and reopening in REAPER; Q9 and its sound in GarageBand | 1.5.0 |
| `voiceover` | VoiceOver names and speaks every control | M1 in each host | Never |
| `folder-steps` | Next and Previous step through a folder's filters (EDGE-19) | N1 | Never |
| `left-right-pair` | A left and a right file chosen together load as one stereo filter (EDGE-19) | N2 | Never |
| `folder-of-rates` | A folder of one filter at several rates loads as a list (EDGE-19) | N3 | Never |
| `compare` | Two filters compared, A against B at equal loudness (EDGE-4) | N4 | 1.6.19, by hand outside the smoke test |
| `blind-test` | The blind test hides which is which until Reveal (EDGE-4) | N5 | 1.6.19, by hand outside the smoke test |
| `before-now` | A filter saved again keeps the version before beside it (EDGE-4) | N6 | Never |
| `aligned-copy` | Save Aligned Copy writes the trims into a copy that plays the same (EDGE-20) | N7 | Never |
| `speakers-beside` | Speakers beside Response in a wide window (EDGE-2) | N8 | Never |

The scripts already cover part of several: the window by script compares
what accessibility says of each state with the last release's, pictures
the window small and large, and loads a list at three rates and a refused
file; `reaper_part.py` plays Auto (Estimated) and bypass in REAPER. None
of that is a person's hands on a keyboard, VoiceOver speaking, or sound
through a host's own outputs, which is why the checks stay.

[Adapter and editor tests](plugin-testing.md#plug-in-format-tests) cover
the repeatable parts, including Reservoir state, refusal and recovery,
plot data and window preferences. They cannot tell us whether a host
saves a large project promptly or honours the plug-in's requested size.

[Candidate CI](testing.md#plug-in-candidate-checks) checks the downloads,
renders the examples, compares the audible list to each filter and runs
strict Audio Unit validation. The script still checks the files this Mac
received and what its hosts actually load. The REAPER checker needs the
local device at 48 kHz and someone to answer startup dialogs. The Intel
Audio Unit check here runs under Rosetta, unlike the native Intel CI job.

| Part | What to do |
| --- | --- |
| A | Check the local receipts and Gatekeeper assessment and prepare the listening clips and list. |
| B–C | By script: the previous release saves its echo at −3 dB. Then step 1: upgrade using **Install for me only**. |
| D | Run [REAPER from one command](#reaper-from-one-command) once with `auval` running alongside it ([repeat runs](#repeat-runs-for-a-silent-reopened-render)). |
| E | By script: the previous project reopened, Auto (Estimated) and bypass. Where `manual-undo` is due, choose Manual and follow Undo back to −3 dB (E3, PLUG-119). |
| F | Steps 2 to 4 in REAPER, from the project the script left ready. Then the deeper checks that are due there, and the look list. |
| G | Steps 5 to 8 in GarageBand, then the deeper checks that are due there. |
| H | By script, under Rosetta: REAPER's Kind, the Intel VST3's version and echo, then the Intel Audio Unit. Apple silicon is put back. |
| J | Restore newer personal copies and collect and check the session log for Audio fault. |

E3's Undo is worth repeating by hand in Logic Pro where it is installed, as
GarageBand has no Undo for a plug-in's settings and the script leaves it out:
set Gain to −3 dB, choose Auto (Estimated), then Manual, and use *Edit ›
Undo* until Gain is back at −3 dB.

The questions keep their old keys (F1, Q4, G2, I1 to I3 and so on) so
earlier reports are easy to compare. What you hear has an answer of its
own, and the version and the sample rate are
[read from the Convolver log](#smoke-test-for-a-release). The
[Gain check](#steps-in-every-host) (Q4) also separates
Return, Escape, closing and the REAPER-only steps. Other observations
in a window step share one answer. Type
`ok`, `fail` or `skip`, or `o`, `f` or `s`, then any details after a space,
for example `f Details showed the previous version`. When one of several
things in a question is wrong, answer `fail` and name it. Say why you
skipped a check. A blank answer asks again. Pressing Return for a guide
capture or a pause records no result. Lost input stops the session and
runs the same restoration as Ctrl-C.

A successful echo cannot confirm which build played: the script reads
the version each host loaded from the Convolver log, and asks you to
compare the number in the plug-in window with the candidate only where a
question of the script's in REAPER falls to you.

Part J fails if it cannot collect the log or finds no host lines for the candidate. A log
with only auval probes gives no evidence about the host. The script exits
with a nonzero status if an automatic check or restoration fails.

Send back `smoke-results.tsv`, `smoke-log.txt`, `convolver-log.txt`,
`window-look.zip` and the project
saved in part B (`work/saved-with-PREVIOUS.rpp`, kept by the
[upgrade tests](../../tests/upgrade/README.md)). The results file has one
line for the system, each host, installer hash, automatic check and answer,
written as it happens, and ends with `finished` only when the session does.
The [evidence generator](releasing.md#drafting-the-release-evidence) reads
that file. Keep the transcript for diagnosis.

In the extended walk five steps in C, E and F capture the installer's Destination
Select and Convolver's window on Response, on Speakers, showing Mismatch and refusing a
file into `screenshots/`. The REAPER captures of Response and Speakers correspond to
`window-response.png` and `window-outputs.png` in the guide, which currently
show the Audio Unit. Check the captions and alternative text against the
new host and filter before replacing them. A skipped or refused capture
does not fail the test.

An automatic pass alone does not sign off a host. Send the Dark captures
from M2 as well when checking the window.

### Trial of an unattended run

HOST-31 is replacing the smoke test's questions with scripts
([plan](../project/plans/2026-12-28-unattended-smoke-test.md)). Its first
steps are in the smoke test above: what a script answers in REAPER, and
the window by script. Before them,
[`scripts/smoke_trial.sh`](../../scripts/smoke_trial.sh) tried the method
once on a Mac that has REAPER and a release of Convolver installed
([what it showed](../project/plans/2026-12-28-unattended-smoke-test.md#what-the-trial-showed)
on 28 December 2026). It asks
you nothing, asks macOS for no permission, installs nothing, and takes
a few minutes. REAPER opens and closes by itself, then a window of the
trial's own, which floats above the others for about a minute and takes
no keys: leave it where it is, and carry on with other work if you like.
Run it from an ordinary Terminal window, not a full-screen one, over
which that window may not show.
It plays three seconds of quiet clicks through the Mac's sound output.
Quit REAPER first, and any other program that has Convolver open, then,
with COMMIT the commit the tools come from:

```sh
D=$(mktemp -d) && curl -fsSL https://raw.githubusercontent.com/jrp2014/convolver/COMMIT/scripts/smoke_trial.sh -o "$D/smoke_trial.sh" && bash "$D/smoke_trial.sh" COMMIT
```

It needs no permission to control other programs. macOS asks for one
before a program may press keys or buttons in another program's window
(Accessibility; from macOS 27.3 System & App Protection Override, which
overrides the system's protections for the program that holds it, here
Terminal and everything run in it). The trial sends no key to another
program and presses nothing in one. What a person does in Convolver's
window it does in a host of its own
([`scripts/smoke/trial_host.m`](../../scripts/smoke/trial_host.m)), which
loads the installed Audio Unit into its own process and works the window
from inside: a program may read and work its own windows. What that leaves
out is a click on the window while REAPER or GarageBand hosts it, which
stays with the person's [smoke test](#smoke-test-for-a-release).

What it leaves alone:

- **Your files.** Everything the trial writes goes into a folder the
  script makes itself, dated, in the home folder; it stops if that folder
  exists. The home folder is the default because macOS asks before a
  program in Terminal may use Desktop, Documents or Downloads. The
  programs it runs write what they always write, named below: Convolver
  its log and lists, and macOS its preference file for REAPER.
- **Convolver's own lists.** A filter given to the window joins Recent
  Filters, and a view or a size chosen there is remembered, for every
  host. The trial reads those two files before it starts and puts them
  back as they were once its hosts have stopped, also when it is
  interrupted. What another host with Convolver open changes in them
  meanwhile is lost with the trial's changes, which is why those are quit
  first. The Convolver log gains the trial's lines, as it does from any
  host.
- **REAPER's settings.** REAPER runs with settings of its own inside that
  folder (`-cfgfile`), where the installed `Convolver.vst3` is the one VST
  plug-in it is shown, through a link. Your REAPER settings and recent
  projects are neither read nor changed, and REAPER scans no other VST
  plug-in: the trial fails its `reaper.profile` check if REAPER lists one,
  or makes its list of another format, which it does only when its effects
  browser is opened. With new settings REAPER runs as an evaluation copy
  (your licence is among your own settings). On a Mac those settings name
  the default sound output and no input, so that REAPER does not ask, as
  on a first start, which sound device to use: it would run no script
  until someone answered. They also put REAPER's folder for recordings
  inside the trial's folder: REAPER otherwise makes an empty
  `REAPER Media` in Documents, for which macOS can ask. What macOS keeps
  outside those settings is shared with your REAPER: its preference file
  for REAPER, which holds such things as the folder a file dialog last
  showed.
- **The Mac's sound.** REAPER sets its sound device to the sample rate of
  what it renders or plays (48 and 96 kHz in turn), and macOS keeps that
  rate for every program, so other sound may click meanwhile. The trial
  reads the rates of the default output and input before it starts and
  puts back any that changed once its hosts have stopped, also when it is
  interrupted; `sound.before` and `sound.restored` in the results say what
  it found and did.
- **Other programs.** Nothing is sent to one. REAPER takes its commands
  from files its own script reads, and the trial's host takes them on its
  standard input. When either gives no answer in time, the trial sends it
  nothing more, stops it (REAPER without asking it to save), keeps what it
  had found, and runs no further part in it; the parts in the other still
  run. Interrupted (Control-C once, or the Terminal window closed), it
  stops the hosts it started and puts back what it keeps, the lists and
  the sample rates, before it reports anything, and no second interrupt
  cuts that short.
- **The ZIP.** `trial-results.zip` in that folder holds only files the
  script names: the transcript, `trial-results.tsv`, REAPER's projects and
  output, the hosts' output, the Convolver log's new lines, and the
  pictures and accessibility text of the window that shows Convolver. No
  sound and none of REAPER's settings. The folder itself (the package, the
  renders and the tools) is left for you to delete.

It needs Xcode's command-line tools, to compile its two small tools. It
downloads the release whose plug-in is installed, for its examples and
`bin/convolver`, and leaves a ZIP of the results in its folder to send
back: `results/trial-results.tsv` (one line a finding), `pictures/` and
`trees/` (the window as drawn and as accessibility describes it), the
Convolver log's new lines and the transcript. The parts:

- **REAPER by script** ([`scripts/smoke/trial.py`](../../scripts/smoke/trial.py)
  with [`scripts/reaper/serve.lua`](../../scripts/reaper/serve.lua)): the
  48 kHz echo rendered and compared with `bin/convolver`'s render, silent
  in a 96 kHz render and the same again at 48 kHz; the 96 kHz repeat
  against REAPER's own resampling of the clip; the project saved and
  reopened; the crossover on a six-channel track; and what REAPER's Undo
  offers after a parameter set by a script. This part also runs on Linux
  (`python3 scripts/smoke/trial.py --package FOLDER --folder NEW --reaper PROGRAM`;
  on a machine without a sound device add
  `--reaper-setting linux_audio_mode=2 --reaper-setting linux_audio_srate=48000`
  for REAPER's dummy device).
- **Convolver's window in REAPER**
  ([`scripts/smoke/window_tool.swift`](../../scripts/smoke/window_tool.swift)):
  opened and closed by REAPER's script, and pictured by its window number
  with a filter loaded and with one for another sample rate. A picture of
  another program's window needs Screen & System Audio Recording for
  Terminal: where Terminal already has it the pictures are taken, and
  where it has not they are left out, recorded as skipped, and the trial
  asks for nothing. macOS itself asks from time to time whether a program
  that has that permission may keep it; either answer will do, and a
  picture that is not taken within 20 seconds is the last one tried. None
  is taken while REAPER has another window open besides Convolver's, since
  a dialog can show other folders.
- **Convolver's window in the trial's own host**
  ([`scripts/smoke/trial_host.m`](../../scripts/smoke/trial_host.m)): the
  installed Audio Unit made through Apple's hosting in the host's own
  process, and its window worked from inside it: each view of the Show
  bar, a filter dropped on the window as from Finder, the Gain box with
  key presses through the application's own event queue (Return, then
  Escape), Gain mode chosen, the filter with the host at another sample
  rate, a configuration list dropped on the window with the host at 48,
  96 and 44.1 kHz, and the window resized, each with a picture the host
  draws itself and the window's accessibility text. Then the same unit
  out of process, as GarageBand hosts it: its window comes up and is
  pictured where pictures are allowed. Two things about this host are its
  own. Its window floats above the others, because Convolver stops
  refreshing a window that nobody can see: one that is wholly covered, on
  another desktop or behind a locked screen would show old text, so the
  host refuses to read such a window and the trial records the rest of the
  part as skipped. And a key goes to the Gain box a second way, straight
  to the box as a plug-in's host hands keys on, when the first way changes
  nothing: macOS 27 acts on some keys only in the program in front, which
  this host never is. The results say which way was used.

`CONVOLVER_TRIAL_REAPER` before the command names REAPER's program when
it is not in `/Applications`, and `CONVOLVER_TRIAL_VERSION` the release to
download when it is not the installed plug-in's. `CONVOLVER_TRIAL_ALL_PICTURES=1`
is for a test machine: it adds pictures of REAPER's window while it has
another open, and of the whole screen when REAPER does not answer.
`tests/smoke_trial_tests.py` runs the script and the whole trial against
stand-ins for REAPER and the Mac tools, with a case for each of the rules
above that a stand-in can show; what only a Mac shows (that macOS asks
nothing, the floating window, the keys) was rehearsed on a Mac runner
whose permission to control other programs had been taken away, and then
run on jrp's Mac, where the host was the front program while the keys
were typed.

### Rehearsal on a CI Mac

**Summary:** every night that tests `main`, and whenever the candidates
workflow is started by hand with **rehearse_smoke** (not on a release
tag, and not together with signing), a GitHub Mac runner
runs `scripts/mac_smoke.sh` itself on that run's own Mac packages, with
stand-ins for the person and for signing
([`scripts/smoke/rehearsal.py`](../../scripts/smoke/rehearsal.py),
HOST-31). A fault in the smoke test, or in what it installs, fetches and
checks, then shows the night it is merged and not in the tester's hour on
a release. It is a rehearsal and no host test: every question is skipped,
and nothing it records is release evidence.

To rehearse a branch that changes the smoke test or its scripts, start
"Plug-in distribution candidates" on the branch
([how](ci.md#ci-triggers)) with **rehearse_smoke** set, and read the
`smoke-rehearsal` job:

| rehearse_smoke | What runs |
| --- | --- |
| `window` (also each night) | The installers of parts B, C and H, with their version, architecture and signature checks and `auval` under Rosetta; the window by script (part W) with its findings and pictures; the look list fetched; every question asked and skipped; the restoration and the end of the session |
| `reaper` (by hand only, and not together with **overnight**) | The same with REAPER installed on the runner, so also part D's renders, what a script answers in REAPER in parts B, E and H and the project it leaves ready for part F; and [the Linux and Windows packages in REAPER](#the-linux-and-windows-packages-in-reaper) |

The night's rehearsal is the one without REAPER. REAPER's evaluation
copy is installed only in a run started by hand, on the Mac as on the
Linux and Windows machines: jrp first chose REAPER every night for the
Mac and then, the same day, kept the night to the window alone
(29 December 2026,
[decisions](../project/decisions.md#licences-and-dependencies)). So the
night does not rehearse what a script plays in REAPER: start a rehearsal
by hand with `reaper` for a branch that changes those parts or the
scripts in `scripts/reaper/`. A run that sets **overnight** as well
never installs REAPER: it rehearses the window alone and says so in a
warning.

What stands in for what a runner lacks, each made in the run's own folder:

- **Signing.** The night's packages are unsigned. They are copied under
  the names signed ones have, with a receipt that says signed, so that the
  smoke test goes past part A; Gatekeeper still refuses them, and the
  verdict allows that one failure for unsigned packages.
- **The tester.** Every question and pause of the short walk is answered
  "skip" from a file, so what the smoke test reads in the Convolver log
  for a step answered ok (the version and the sample rates) is skipped
  with its step.
  `open` of a package installs it for the runner's user with `installer`,
  as the installer's window does when told Install for me only, and
  `screencapture` takes nothing.

The smoke test itself is not changed for it and does not know it is
rehearsed: it runs the lines the tester's run does, but for one argument.
Left to itself it installs the latest published release in part B and
stops when that is the version under test, as it is on the night after a
release until a merge moves the version on; the rehearsal gives it the
newest published release older than the packages, which also suits a
branch that is behind `main`. The job
first takes away the runner's permission to control other programs, so
each rehearsal also shows that the smoke test needs none.

The verdict is the rehearsal's own: the results must be readable by
[`evidence.py`](../../scripts/release/evidence.py), the session must have
reached its end, and every automatic check must have passed. A check may
fail or be skipped only for a reason listed in `ALLOWED` in the script
(Gatekeeper on unsigned packages; what is read from the Convolver log for
a step answered ok; without REAPER, its renders and the Convolver log's
host lines), and the job's log names each one it allowed.
A check skipped for any other reason fails the rehearsal, since a part
that did not run rehearses nothing; so does a part that recorded no check
at all. With `reaper`, the parts that use REAPER must have run. A fault
the smoke test only prints, and records no check for, is not seen: read
`smoke-log.txt` when in doubt. What a runner cannot show stays with the
tester: sound heard, the
window in REAPER and GarageBand, GarageBand itself, which a runner lacks,
the installer's own window, and signed packages.

The rehearsal leans on downloads the project does not serve: Rosetta
from Apple, which the runner's image lacks, REAPER through Homebrew when
it is started by hand with `reaper`, the previous release's installer,
and the smoke test's scripts and look list from GitHub. One that fails
is a failed step of the project's, so the night reports its own like any
failure ([overnight full CI](ci.md#overnight-full-ci)); start the job
again before looking further.

The job keeps `smoke-results.tsv`, `smoke-log.txt`, the script's own
`output.txt`, the Convolver log, `window-look.zip` and the note that
marks the folder as a rehearsal as its `smoke-rehearsal` artifact for
14 days, and
writes into its summary how the window's accessibility text differs from
[the text kept from the last release](releasing.md#the-window-by-script).
That comparison is not part of the verdict: between releases the window
is meant to change, and the list shows early what the next release's
review will find. The script refuses to run outside GitHub Actions, since
it installs Convolver, answers for the person and stops REAPER; on your
own Mac, run the smoke test itself. `tests/smoke_trial_tests.py` runs it
against a stand-in smoke test.

### The Linux and Windows packages in REAPER

**Summary:** no person smoke-tests the Linux and Windows packages, so a
script plays in REAPER what the Mac smoke test's tester and scripts do
for an upgrade
([`scripts/smoke/package_upgrade.py`](../../scripts/smoke/package_upgrade.py),
HOST-31). The candidates workflow runs it on that run's own Linux x86-64
and Windows x64 packages only when the workflow is started by hand with
**rehearse_smoke** set to `reaper`, which also runs the
[rehearsal](#rehearsal-on-a-ci-mac) on a Mac: not at night, and not on a
release tag. jrp chose by hand only for REAPER on these machines, and
then for the Mac too (29 December 2026), to be looked at again once the
runs have shown themselves reliable and REAPER's licence for them is
settled. It is a
check by script and not a test in a named host as
[status](../project/status.md) counts one, which a person runs, so what
the release notes list as not verified for Linux and Windows stays as it
is.

The script does what the [install guide](../use/install.md) tells a user
of each system to do, and has REAPER play each step with the scenarios
the Mac smoke test uses
([`scripts/smoke/reaper_part.py`](../../scripts/smoke/reaper_part.py)):

1. The newest published release older than the package is installed. On
   Linux its ZIP is unpacked and its `Convolver.vst3` copied into
   `~/.vst3`, in a home folder of the script's own; on Windows its x64
   installer is run without questions (`/S`), which puts the plug-in in
   `C:\Program Files\Common Files\VST3`. REAPER loads the echo preset,
   takes Gain at -3 dB, renders and saves a project.
2. The package takes its place: on Linux the bundle is removed and the
   package's own copied in, on Windows the package's installer is run
   over the published one. REAPER opens the project; the version, the
   sound and Gain must be the saved ones. It then plays the plug-in's own
   estimate of the gain, plays bypassed, and keeps a preset of two
   filters through a save and a reopening.
3. On Linux, REAPER shows Convolver's window. A program inside the
   bundle draws it there, so that program must run from the installed
   bundle and end when the window is closed. A picture of the screen is
   kept for a person to look at. On Windows the plug-in draws its window
   itself and the build's own window test covers what it shows, so
   there is no such step.

| Finding | Passes when |
| --- | --- |
| `B1`, `B1.window`, `script.previous-version` | The published release plays the echo as the command-line tool renders it, Gain reads -3 dB, the project is saved, and the plug-in's own log gives that release's version from the installed bundle |
| `E1.version`, `E1`, `E1.window` | The package's plug-in gives its own version from the installed bundle, plays the reopened project as the command-line tool renders it, and Gain still reads -3 dB |
| `E2` | Auto (Estimated) plays as the command-line tool's `--gain-db auto`, and bypassed the clip comes back as it went in |
| `N.pair` | A preset of two filters to compare loads, plays, and plays the same after a save and a reopening, with both filters named in the log each time |
| `script.window.shown`, `script.window.closed` (Linux) | REAPER says the window is shown, one `convolver-window-` program runs from the installed bundle under that REAPER and is still there two seconds later, and it ends within 20 seconds of the window closing |

Sound is compared with the render of the package's own command-line
tool. A finding that fails, a needed one that is skipped or missing, and
a part that ends with a status of its own all fail the run; when the
published release's own part does not pass, the package is not played.
Each system's job writes the findings into its summary and keeps
`results.tsv`, each part's output, the Convolver log, the saved project,
REAPER's own logs and, on Linux, `window/window.png` as its
`linux-in-reaper` or `windows-in-reaper` artifact for 14 days.

What it cannot show stays untested here: sound heard, what the window
shows beyond the picture, the window on GTK 4 (the runner has Qt 6, the
first the plug-in looks for) and on Wayland, and the LV2 plug-in in
REAPER, which Jalv, Carla and Ardour play in CI
([plug-in tests](plugin-testing.md#plug-in-format-tests)); on Windows,
the window in REAPER, the Win32 package, Windows on Arm, and the
choices the installer offers when a person runs it (the candidates'
[own checks of each Windows package](releasing.md#what-a-package-holds)
install and remove it). It leans on two downloads the project does not serve:
the newest REAPER for each system from REAPER's own download page, as an
evaluation copy, and the published release from GitHub. REAPER is
unpacked into the run's folder and not installed, and is given settings
of its own with no sound device.

To run it on an x86-64 Linux desktop, give it the package's ZIP, a folder that
does not exist yet and the REAPER program. It installs nothing in your
account: the plug-in, the Convolver log and REAPER's settings are all in
that folder, and REAPER runs without a sound device. The picture it
keeps is of the whole screen, with whatever else is on it. It needs
`unzip`, `curl` and, to choose the published release itself, `gh`;
`--previous` names the release instead. On Windows the script runs only in GitHub
Actions, because there it installs Convolver for every user of the
machine, over whatever version is installed.

```sh
python3 scripts/smoke/package_upgrade.py Convolver-VERSION-linux-x86_64.zip ~/convolver-upgrade --reaper ~/reaper_linux_x86_64/REAPER/reaper --previous PREVIOUS
```

`tests/smoke_trial_tests.py` runs the script against a stand-in for the
part REAPER plays, and the window's finding against a stand-in REAPER
that starts a program as the plug-in does.

### The same smoke test by hand

For a host, system or package the script does not cover, such as Windows,
Linux or an unsigned build:

1. Download the package the way a user would and check its SHA-256 against
   the release notes, or for an unpublished candidate against its receipt
   (for example `macos-arm64-candidate.json`, whose `assets` list each
   file's SHA-256, and whose `platform` says whether the files are signed
   and notarized). Install it as the [install guide](../use/install.md)
   says; for an unsigned package, follow its
   [unsigned download instructions](../use/install.md#unsigned-downloads).
   Record the route, the system version, the exact text of each warning
   (before changing anything), and on macOS whether the installed bundles
   still carry a quarantine flag
   (`xattr -l /Library/Audio/Plug-Ins/VST3/Convolver.vst3` lists
   `com.apple.quarantine` if they do).
2. Make sure the host can find only the copy under test, and deal with the
   host's first questions, as above.
3. Insert Convolver on a stereo track at 48 kHz holding the package's
   [listening clip](../../examples/host-audio/README.md)
   (`examples/host-audio/transients-48000-stereo.wav`, or the 44.1 kHz copy
   in a 44.1 kHz project). Load the echo and then the repeat example and
   check that each sounds and meters as above; then bypass, and the echo
   goes.
4. Save the project, close and reopen it: the echo is still there. For a
   release, reopen a project saved with the previous release too.
5. Where the host can change its rate, choose the package's
   `examples/first-use/formats/formats.txt`: at 48 kHz the window's
   **Technical details** name `stereo/filter.cfg` as the List entry, at
   96 kHz `stereo-96000.cfg`, with no new choice.
6. Corner cases last. With the echo playing, set the host to a rate the
   filter lacks: silence, the window's badge reads Mismatch (orange), and
   Status `Silent, waiting for 48000 Hz: the host runs at 44100 Hz. Details
   in the Convolver log.`; set it back and the echo returns. Then choose a
   filter for another rate in Convolver's window: the echo keeps playing,
   the badge stays Active, a note says `Could not load …` and a red box
   gives the reason (`filter.cfg cannot be used with this host: its sample
   rate is 44100 Hz, not 48000 Hz.`); the host's Status parameter reads `Load failed, previous filter
   kept: the filter is for 44100 Hz, the host runs at 48000 Hz. Details in
   the Convolver log.` until a filter loads. Record what the host itself
   displays, and copy the Convolver log into the report.

<a id="smoke-test-in-each-first-host"></a>

## Steps in each first host

These go further than the [smoke test](#smoke-test-for-a-release), one
host at a time, with the menus of each host: for the
[checks left](../project/status.md#checks-left-before-publication), a
finding to track down, or a host the script does not drive. In each host
the common journey comes first and the corner cases last. Menu names can change between host versions; record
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
   Audacity step 8's preset route needs this folder.
4. Have a stereo test file at 44.1 kHz and one at 48 kHz, with clear
   transients (a click track or spoken word). The package's
   `examples/host-audio/` folder holds a
   [quiet stereo listening clip](../../examples/host-audio/README.md) at
   each rate, with clicks and sustained tones.
5. Start each host's test with an empty
   [Convolver log](../use/plugin-status.md#the-convolver-log), and copy it
   into the report afterwards:

   ```sh
   mkdir -p ~/Library/Logs/Convolver && : > ~/Library/Logs/Convolver/Convolver.log
   ```

   Run the host's steps, then copy the log:

   ```sh
   pbcopy < ~/Library/Logs/Convolver/Convolver.log
   ```

   GarageBand is sandboxed, so its copy of the log may be inside its
   container (with GarageBand 10.4.15 on macOS 27.2 it was in the usual
   file, written by Apple's plug-in process); the system log has the same lines either way:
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

Steps 1 to 7 are the common journey, 8 a list that follows the host's
format, 9 to 11 the window, the settings and the two guides, and 12 and 13
the corner cases. If Status ever reads Audio fault, click **Copy
Diagnostics** and paste it into the report with the log.

1. Open REAPER's *Settings* (*Preferences* in older versions) › *Plug-ins ›
   VST*, check that the VST3 path includes
   `~/Library/Audio/Plug-Ins/VST3`, and rescan. Convolver should be listed as a
   VST3 effect from the vendor Convolver.
2. Set *File › Project settings* to 48000 Hz and the audio device to 48 kHz.
   Import the 48 kHz test file onto a track.
3. Open the track's FX window and add Convolver. With no preset loaded it
   passes stereo audio unchanged. On macOS, Windows and Linux (with Qt 6 or
   GTK 4) REAPER shows [Convolver's window](../use/plugin-window.md)
   (VST3-11, VST3-12, VST3-13), with the status **No filter**; without a
   window, or with the FX window's **UI** button off, it shows its generic
   controls: Gain, Mix, Latency, Bypass and a read-only **Status**, which
   should read `No filter: audio passes unchanged. Choose a filter or load a
   Convolver preset.` (or `… Load a Convolver preset.` where no window is
   built). Record what REAPER shows.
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
   still there. Render again: a silent render while Status reads Filter
   loaded is what ROBUST-16 saw once; record it with the log.
8. A list that follows the host's format (EDGE-1). From the package folder,
   make a list of the echo at 48 kHz and the repeat at 96 kHz, in a folder
   of its own:

   ```sh
   mkdir -p ~/convolver-list
   cp -R examples/echo-48000-stereo examples/repeat-96000-stereo ~/convolver-list/
   printf '%s\n' echo-48000-stereo/filter.cfg repeat-96000-stereo/filter.cfg > ~/convolver-list/echo-48k-repeat-96k.txt
   ```

   In a new 48 kHz project with the 48 kHz test file, add Convolver and
   choose `~/convolver-list/echo-48k-repeat-96k.txt` with **Choose
   Filter** > **Choose File…**. Play: the echo's staircase; open
   **Technical details**: the List entry is `echo-48000-stereo`. Close the
   window, set the project and the device to 96000 Hz and play: each sound
   now comes back once (REAPER resamples the clip); open the window:
   96000 Hz and `repeat-96000-stereo`. Save, quit, move the folder away
   (`mv ~/convolver-list ~/convolver-list-away`), reopen the project at
   96 kHz and play: still the double hit; set 48 kHz: the staircase, with no
   message about missing files. Move the folder back. Then choose the
   package's `examples/first-use/formats/formats.txt`: at 48 kHz the List
   entry is `stereo/filter.cfg`, at 96 kHz `stereo-96000.cfg` (a short
   room, so read the window rather than listen). Last, at 48 kHz, give a
   new track six channels (its **Route** button, *Track channels: 6*), put
   the test file on it, add Convolver and choose `formats.txt` there:
   Status reads `Filter loaded: 48000 Hz, 2 in, 6 out; plug-in inputs 3-6
   ignored.`, the List entry is `crossover/filter.cfg`, and the button reads
   **Outputs**. Check that the six rows have no 5.1 speaker names. Six meter bars
   move, bars 3 and 6 (the tweeters) clearly lower (about 19 dB on the
   listening clip).
9. The window and settings (macOS, VST3-11). Use a source checkout's
   `examples/first-use/stereo/filter.cfg` (48 kHz). In Convolver's window
   choose **Choose Filter** > **Choose File…**, pick that file: the status reads Active, the heading
   reads `filter.cfg`, and REAPER marks the project changed (an
   asterisk in the title bar). Open *Edit* and record what *Undo* names:
   the choice should add no undo entry (VST3-17). Drag Gain to about −12 dB while playing:
   the level drops without a click, and *Edit › Undo* undoes the whole drag
   in one step. Set Mix to 0%: you hear the dry track. Option-click both
   sliders to reset them. Choose Auto (Estimated) from the menu at the
   start of the Gain row: the Gain box shows Estimated's figure at once,
   and the level follows it; choose Manual again. Choose 1024 frames in
   the Latency menu while playing, and record what the window's Latency
   row and the log say, what REAPER shows as the plug-in's latency (its
   delay compensation), and when the new latency comes into use: since
   VST3-16 at once (the log says `Latency changed from 0 to 1024 frames`,
   as the default is 0), with REAPER's delay compensation following. Open
   **Details** and its disclosure triangle: REAPER's FX window keeps its
   size and the Gain row does not move; the details scroll in the
   workspace (PLUG-110).
   Click **Copy Diagnostics** and paste into the report. Save, quit and
   reopen: Gain, Mix and Latency come back.
10. Follow sections 3 to 5 of
    [check a stereo filter in a host](../use/check-a-stereo-filter.md#3-render-the-example-in-the-host)
    in a new project: render the stereo example through its preset, save and
    reopen, and load the presets that do not fit. Record the output of each
    `convolver --compare` and every place the guide's menu names or results
    differ from REAPER's.
11. The 2→6 crossover. Follow sections 3 to 5 of
    [check a crossover in a host](../use/check-a-crossover-in-a-host.md#3-render-the-example-in-the-host)
    in a new project, from the same package as the steps above:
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
12. The wrong host rate (a corner case). With the echo preset playing at
    48 kHz, set *File › Project settings* and the device to 44100 Hz and
    play: silence, Status reads Mismatch, `Silent, waiting for 48000 Hz: the
    host runs at 44100 Hz. Details in the Convolver log.`, in orange in the
    window, and the log has a `Started at 44100 Hz, ...` line explaining
    it. With step 8's list instead, the window says no entry in the list
    fits 44100 Hz, names the entries and the rate that plays one. Set both
    back to 48000 Hz: the filter plays again without being chosen again.
13. A file that does not fit (a corner case). While the echo plays at
    48 kHz, choose `examples/identity-44100-stereo/identity-44100-stereo.vstpreset`
    with **Choose Filter** > **Choose File…**. The echo keeps playing. The
    window's badge stays Active, a note says `Could not load …` and a red
    box gives the reason (`The filter is for 44100 Hz, and the host runs at
    48000 Hz.`). The Status parameter (with the FX window's **UI** button
    off, or the `Status:` line of **Copy Diagnostics**) reads `Load failed,
    previous filter kept: the filter is for 44100 Hz, the host runs at
    48000 Hz. Details in the Convolver log.`, and the log has a line `Request N: Not loaded; the previous filter
    keeps playing: …` whose `Fix:` says to load a 48000 Hz filter or set
    the host to 44100 Hz. Importing the same preset with REAPER's **+**
    menu instead is a preset the host restores, which is always kept
    (PLUG-84): the echo stops and Status reads Mismatch, as in step 12,
    until the echo preset is imported again (on Linux without Qt 6 or GTK 4,
    that is the only route). Copy the log into the report.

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
The checker wakes when that process exits and reads the final record.
While REAPER is running, it checks for completion every half second
(HOST-29).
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
cover them, one addition per run (HOST-13 in [deferred items](../project/deferred.md)). jrp's first run, on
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
after reopening (as ROBUST-16 saw once) shows whether REAPER
played anything live and what else could have silenced it; `result.md`
lists them with the rest of what each ReaScript recorded. Without REAPER,
`tests/reaper_check_tests.py` checks the script in pre-commit against a
stand-in REAPER.

### Repeat runs for a silent reopened render

In the 1.0.0 smoke test, one of four runs of
[REAPER from one command](#reaper-from-one-command) rendered the reopened
project as exact zeros while Status read Filter loaded; that run overlapped
`auval` in another process (ROBUST-16, closed on 11 December 2026 after
five runs under that load and two without passed:
[record](../archive/reviews/2026-12-11-mac-todo-session.md#robust-16-reaper-from-one-command-under-load)). The
[smoke test](#smoke-test-for-a-release) runs once under that load. Extended mode adds two plain runs. To repeat it on its own, with REAPER closed and its
device at 48 kHz, run this from the unzipped package folder, giving the
path of `reaper_check.py` (the smoke test leaves a copy, with the
ReaScripts in `reaper/` beside it that the script needs, in the `work`
folder inside its results folder):

```sh
for run in 1 2 3 4; do auval -v aufx Conv CONV > /dev/null & python3 /path/to/reaper_check.py; wait; done
```

Each run starts one `auval` beside it, a lighter load than the smoke
test's, which keeps `auval` running for the whole of its first run.

Each run leaves its own `reaper-check-DATE-TIME/result.md`; send all four.
A silent run's `result.md` records the meters while playing, whether
Convolver was enabled and whether the track or item was muted, which shows
whether REAPER played anything.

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
preparation and steps 2, 3 and 7 below include what it found.
Steps 1 to 9 are the journeys; 10 and 11 are the corner cases.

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
7. The window (macOS, VST3-11). Open the real-time effect's window: it is
   [Convolver's window](../use/plugin-window.md) (with **Use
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
   export or a saved project (VST3-17); step 9 checks the fix, which
   passed on 0.16.14.
   Step 8 checks the preset route.
8. Your own filter through the preset menu, the route the first preview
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
9. A filter chosen in the window (VST3-17, fixed in 0.13.12; passed on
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
   be accepted, not refused. Turn on looping and play for at least two
   seconds, then stop. The example lasts 85 ms and the window checks the
   host's settings every half second, so a single play can end before the
   window sees them. The window must show Active, 48000 Hz, and its List
   entry line the 48000 Hz entry, without choosing the list again
   (EDGE-1). Leave the list selected, then export and compare as above:
   the list's 48000 Hz entry must play.

10. A preset at another rate (a corner case). Add the effect again with the
    echo preset, play, and choose `identity-44100-stereo` from Audacity's
    preset menu. A preset the host restores is kept whatever its rate
    (PLUG-84), so the playing copy goes silent rather than playing
    unfiltered sound, and the playing copy's Status reads Mismatch: `Silent, waiting for
    44100 Hz: the host runs at 48000 Hz. Details in the Convolver log.`. Stop
    and start playback: still silence. Choose `echo-48000-stereo` again: the
    echo returns. Record what Audacity shows, and copy the log into the
    report: its `VST3 #n` lines say what each copy did, and this step is
    where the window's copy and the playing copy can disagree.
11. Record what a mono track does with a stereo preset; Audacity asks the
    plug-in for two channels even there, so no particular result is expected.

### GarageBand (Audio Unit)

Steps 1 to 9 are the journeys; step 10 holds the corner cases.

1. Turn on *GarageBand › Settings › Audio/MIDI › Enable Audio Units* and
   restart GarageBand if it asks.
2. Create an empty project with an audio track, and drag the 44.1 kHz stereo
   file onto it (GarageBand projects always run at 44.1 kHz). In Smart
   Controls › Track › Recording Settings, set the track's input to stereo
   (the button beside *Input* shows two circles): on a mono input GarageBand
   runs the plug-in in mono, and the stereo presets then play silence.
3. Show Smart Controls (**B**) and open the **Plug-ins** area. Click an empty
   plug-in slot and choose *Audio Units › Convolver › Convolver*. Click the
   middle of the slot to open its window: Convolver's window names the
   version and reads No filter loaded, and the audio passes unchanged. If
   GarageBand shows Apple's generic controls instead, record what its
   Status line reads.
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
8. The [settings](../use/plugin-settings.md#settings). Choose `repeat-44100-stereo`,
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
9. Latency (PLUG-10). In the window, choose 1024 frames while the project
   plays: a gap, then the sound carries on, the window's Latency menu
   shows 1024 frames, and the log has `Latency changed from 256 to
   1024 frames`. Record whether the track stays in time with the other
   tracks (GarageBand compensating for the new latency) at once or only
   after stopping and starting playback. Save, quit and reopen: the window's
   Latency menu shows 1024 frames again (the log's `Latency changed`
   line after `Restored settings` shows it was applied after GarageBand
   started the plug-in).

10. Filters at another rate (corner cases). Build a 48 kHz preset, deleting
    any old copy first as in [preparation](#prepare-the-mac):

    ```sh
    out=~/Library/Audio/Presets/Convolver/Convolver/echo-48000-stereo.aupreset
    rm -f "$out"
    ./bin/convolver-preset examples/echo-48000-stereo/echo-48000-stereo.vstpreset "$out"
    ```

    While the 44.1 kHz echo plays, choose `examples/echo-48000-stereo/filter.cfg`
    with **Choose Filter** > **Choose File…** in Convolver's window: the
    echo keeps playing, the badge stays Loaded, and a red box gives the
    reason (`The filter is for 48000 Hz, and the host runs at 44100 Hz.`);
    Status, where it is shown (Apple's generic view, or the `Status:` line
    of **Copy Diagnostics**), reads `Load failed, previous filter kept: the
    filter is for 48000 Hz, the host runs at 44100 Hz. …`. Then choose `echo-48000-stereo` from GarageBand's preset
    menu: a preset the host restores is kept whatever its rate (PLUG-84),
    so the track goes silent and the badge reads Mismatch (`Silent, waiting for
    48000 Hz: the host runs at 44100 Hz. …`). Choose `echo-44100-stereo`
    again: the echo returns. Record what GarageBand shows; the full reasons
    are in the system log (the `log show` command in
    [preparation](#prepare-the-mac), or the Console application, searching
    for "Convolver").

## Unresolved host findings

Results from a host that differ from what the guides describe and are not yet
explained or fixed. Each names the host and build it was seen in; it is not a
claim about other hosts or versions. Do not add host steps to work around one
until its cause is known: record what was observed, with the host and
build, what is not yet known, and the evidence.

None is open. The last two were closed by HOST-10 (Ardour's Flexible-I/O
tracks; what Ardour users need is in the
[plug-in guide](../use/plugin-hosts.md#ardour)) and VST3-16 (REAPER and a new
Latency); see the [finished items](../archive/todo/README.md) and the
[archived host records](../archive/reviews/README.md).

## Production qualification

Releases since 1.0 do not need this list: their host evidence is the short
[smoke test](#smoke-test-for-a-release) on the exact files in each macOS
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
   levels and nonfinite output. A replacement leaves no gap: the old filter plays
   on for the new one's length, at most 3 seconds.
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
   [smoke test](#smoke-test-for-a-release) for each format (VST3 and Audio
   Unit), or, once jrp requires it, the [production qualification](#production-qualification),
   and record the rates and channel counts covered, failures and any
   untested case in the report. REAPER can also be started under Rosetta
   from Terminal (`arch -x86_64 /Applications/REAPER.app/Contents/MacOS/REAPER`).
   The first time REAPER's Intel build starts on a Mac it asks for an
   administrator's password, to link its ReWire device into `/Library`,
   and runs no script until that is answered (REAPER 7.86 on a CI Mac,
   29 December 2026).
4. Attach the [host evidence](releasing.md#production-gates) for each tested
   file and format, giving `host_execution` as `rosetta`. A run on an Intel Mac
   instead records `native-intel`. Native Intel CI continues to check AVX2
   kernels; record the kernels actually observed if measuring DSP under Rosetta.
   Quit the test host and restore its original **Open using Rosetta** setting.

## The window in a host

One pass over Convolver's window in real hosts, for what the tests cannot
show: where the host sends keys and the focus, what VoiceOver and Narrator
say, how the window looks on real screens, and whether it feels right to
use. The Mac script asks the Gain check (Q4) at every release and the rest
of this pass as its [deeper checks](#the-deeper-checks) `window-layout`,
`keyboard`, `speakers` and `voiceover`. It replaces the
separate steps for the rearranged window (PLUG-76, PLUG-102) and the stable
frame (PLUG-110). A [newcomer's walkthrough](#a-newcomers-walkthrough-of-the-window)
needs another person and is separate.

It leaves out what is settled:

- The editor tests (`vst3.editor` on macOS, Windows and Linux, `window.*` on
  Linux, and `au.editor`) check
  each control's action and name, that the frame, the **Show** bar and
  playback stay put, every note at the smallest width, and the bypass
  messages: none for stereo, and silent outputs for a crossover.
- The [smoke test](#smoke-test-for-a-release) checks the
  Audio Unit's bypass, a list's rates, Auto (Estimated), and
  the window near the bottom of the screen, and takes the Light pictures.
- The [1.4.53 checks](../archive/reviews/2026-12-21-window-check-1.4.53.md)
  covered the first-use message, one undo entry for a Gain drag, clicks on
  the Windows sliders and most tooltips. Their numbers (W1 to W9, N1 to N8)
  belong to the steps of that date; the smoke test uses N1 to N8 for the
  steps of its eight newest deeper checks.

Use the same candidate on both systems. **On Mac follow the script
once.** The steps below give the detail behind its questions and can also
be used for a standalone retest. In F and G, use the playing stereo track
for Q1–Q9 and M1. In REAPER the list and its refusal supply Q1–Q2.
In GarageBand the wrong-rate file for Q2 is separate from the Downloads
check. Where `reservoir` is due, on Response in each host, switch Echo →
Reservoir → Echo → Reservoir during playback. Reopen the editor during
analysis if possible. Note stale curves, interruptions or a switch too
fast to assess. For `window-layout`, quit the host and insert Convolver in
a new project for the second half of Q7, and restart REAPER for M2.

**On Windows use one REAPER project.** Take the two P2 pictures during
Q1 and Q2, check scrolling (P1) during Q3, then scaling (P2) during Q6.
Check the keys with Narrator off first. Reopen the editor in the same
project for Q7. Do Q8, Q9 and P3, then P4 in the second host.
Answer each question in a line for each
host, such as "Q3 GarageBand: yes", and send the answers and pictures to
Claude, who writes the dated record with the details in
[every report](#every-report) and updates TODO and the guides.

| Host | Audio | File to refuse in step 2, in the installed `examples` folder | Steps |
| --- | --- | --- | --- |
| REAPER on macOS (VST3) | `transients-48000-stereo.wav`, project and device at 48000 Hz | `echo-44100-stereo/filter.cfg` | [Every host](#steps-in-every-host), then [macOS](#the-macos-window-with-voiceover) |
| GarageBand (Audio Unit) | `transients-44100-stereo.wav`; GarageBand runs at 44100 Hz | `echo-48000-stereo/filter.cfg` | [Every host](#steps-in-every-host), then [macOS](#the-macos-window-with-voiceover) |
| REAPER (x64) on Windows (VST3) | `transients-48000-stereo.wav`, project and device at 48000 Hz | `echo-44100-stereo\filter.cfg` | [Every host](#steps-in-every-host), then [Windows](#the-windows-window-in-a-host) |
| A second Windows host, such as Audacity | The same | None | [Windows](#the-windows-window-in-a-host), step 4 only |

The audio is in `examples/host-audio/`. The guide says
[where the `examples` folder is](../use/first-sound-in-a-host.md#where-the-examples-are);
in a Mac file dialog, press Command-Shift-G and paste its path.

### Steps in every host

1. Put the audio on a stereo track, turn on repeat, add Convolver and
   choose **Try an Example › Echo** where the empty window offers it. Play: each click comes
   back three times, 0.3 s apart and fading. From the top the window shows
   the filter's name with its status and, in VST3, **Bypass** (GarageBand
   switches the Audio Unit off itself), the filter's description, the
   **Show** bar, the workspace, and Gain, Mix and Latency. Note the
   window's size and where the status, the **Show** bar and the Gain row
   are.
   **Q1.** Is that order easy to follow, and does anything look out of line
   or cut off?
2. With the echo playing, choose **Choose Filter › Choose File…** and open
   the file to refuse. Then load Echo again using only the keyboard, on
   macOS with *System Settings › Keyboard › Keyboard navigation* on: Tab to
   Choose Filter, open its menu and choose it.
   **Q2.** Did the refusal appear under the **Show** bar with a line below
   it, naming the refused file, what still plays and the fix, while the
   echo played on? Did the window, the status, the bar and the Gain row
   stay where they were as it came and went? Could you recover without the mouse,
   and did the focus stay on Choose Filter?
3. Choose **Details** and open **Technical details** (on Windows, tick
   **Show technical details**). With the window near the bottom of the
   screen, scroll to the end.
   **Q3.** Could you tell there was more to scroll? Did the window stay
   on screen with Log reachable and the last line fully visible?
4. **Q4. Gain and Escape.** Leave *Send all keyboard input to plug-in*
   off in REAPER. Record each answer separately.

   - **Return.** With Echo playing, type `-12` in Gain and press Return.
     Before moving focus, did the slider move to −12 and the echo get
     quieter immediately? Then Clear Peaks on **Speakers** or **Outputs**.
   - **Escape.** Replace the number with `-3` and press Escape once. Did
     the box return to −12 with the slider still at −12 and the window open?
   - **Second Escape (REAPER VST3).** Before moving focus or answering,
     press Escape again. Did the FX chain close? Is Gain still −12 on
     reopening?
   - **Undo (REAPER).** Keep the FX chain open. Confirm Gain is −12,
     setting it with Return if necessary. Note the latest entry and its
     time in REAPER's Undo history. Type `-3` in Gain and press Return.
     Undo once only if the slider moved to −3 and the latest entry is a
     new *Edit FX parameter* for this Convolver. Otherwise skip Undo.
     Record the entry name.
     Did Undo restore both the box and slider to −12?
     A *Close FX chain* entry can undo the closure without restoring Gain.
   - **Close and reopen.** Set −12 with Return again if necessary. Type
     `-3` and click the window's close button without pressing Return.
     Reopen it. Do the box and slider agree? Record the value. A host
     that moves focus first commits −3. Removing the view first leaves −12.
     Leave GarageBand's project Undo alone. It can remove the entire insert.

5. Click in the Gain box and press Tab until the focus is back there, then
   Shift-Tab. On macOS do it with Keyboard navigation on, as step 2 left
   it, then off (Tab then reaches only the plot and the text), then turn it
   on again. On macOS 27 this step is the check of Tab: that system acts
   on it only in the active window, which the editor test's is not, so the
   test moves the focus on itself. Then press Space on **Technical details**, on **Copy
   Diagnostics**, on **Bypass** (VST3; press it again to undo), on
   **Choose Filter** (press Escape to close its menu) and on the Gain
   slider.
   **Q5.** Did each control come into view as the focus reached it, in an
   order that made sense? Did the focus stick anywhere, and where did it
   leave the window? Say so for Keyboard navigation on and off. Did Space
   work each button with the host still stopped, and did Space on the
   slider start the host playing, as a key no control uses should? (On 1.4.53 REAPER took
   Space on macOS, and Return and Escape on Windows: VST3-47.)
6. On **Response**, drag the window's corner wider and taller, then as
   narrow and as short as the host allows (in GarageBand, if it lets you).
   **Q6.** Wide, did the plot take the room while text and the settings'
   rows stayed easy to read? Small, was Bypass (VST3) still at the top right
   and everything else within reach by scrolling? Is the workspace at the
   opening size (560 × 640) comfortable to use, with and without a refusal
   showing?
7. Drag the window to a size you will recognise, then close and open it.
   For `window-layout` also quit the host and try a new project.
   **Q7.** Did the host reopen the window at your size?
8. On **Response** with the echo playing, choose **View › Frequency**.
   Tab to **Plot options**, open with Space, toggle **Show Cursor** with
   the arrows and Return, reopen with Return and dismiss with Escape.
   **Q8.** Did the menu get the keys while playback and layout stayed steady?
9. Each output's controls (EDGE-20). Choose **Show: Speakers** (**Outputs**
   while none has a name) with the echo playing. Tick **Solo** on the second
   row, then press **Clear Solo**. Click the first row and set **Trim** to
   −12 and **Delay** to 20 ms, each with Return. In REAPER tick **Never play
   unfiltered sound**, then Convolver's **Bypass** on and off; save the project,
   close it and open it again. At the end untick the box and press **Reset All
   Alignment…**.
   **Q9.** Is every row, level bar and box whole, lined up and easy to read?
   With Solo, does only the second channel sound? Does the trim lower the first
   channel at once, by 12 dB, without a click or gap? In REAPER, is Bypass
   silent, and do the settings come back with the project?

### The macOS window with VoiceOver

In each Mac host. Step 2 is in REAPER only.

1. Turn on VoiceOver (Command-F5). Click the filter's name, then move from
   the top to the Latency menu with Control-Option-Right Arrow, once on
   **Response** and once on **Speakers**. On **Response**, on the
   Frequency view, open **Plot options** with Control-Option-Space and
   move through its items and the Smoothing submenu with the arrow keys;
   press Escape, choose **View › Routing**, open Plot options and move
   through its items again, then press Escape and choose **View ›
   Frequency**. Open Plot options once more and choose **Copy Data** with
   Control-Option-Space. Then open the file to refuse
   again, and press **Copy Diagnostics** in Details. Turn VoiceOver off.
   **M1.** Was anything read with no name of its own, such as just "text"?
   On Speakers, did it name each row's Mute and Solo and the Adjust box
   (EDGE-20)? On Response, what did it say for the View menu, the legend, the plot,
   Plot options and the finding under the plot, and did it reach
   the plot at all (EDGE-2)? Did it announce the refusal once, as it
   appeared, without moving the focus, and did it say "Diagnostics copied"?
   Was Plot options read as a menu button, each of its items with its tick
   or as dimmed, and did Copy Data say "Data copied" (PLUG-111)?
2. Turn on *System Settings › Appearance › Dark* and REAPER's own *Allow
   10.14+ dark mode* preference, and restart REAPER. Load Echo and take a
   picture on Response, on Speakers, and in Details with Technical details
   open, then one with the refusal showing. Paste one line at a time, with
   the window as its name says, and click Convolver's window:

   ```sh
   mkdir -p ~/convolver-window-check
   screencapture -i -W -o ~/convolver-window-check/dark-response.png
   screencapture -i -W -o ~/convolver-window-check/dark-speakers.png
   screencapture -i -W -o ~/convolver-window-check/dark-details.png
   screencapture -i -W -o ~/convolver-window-check/dark-refused.png
   ```

   **M2.** Is any text hard to read, or anything drawn in a colour meant
   for Light? Put the appearance, Keyboard navigation and REAPER's
   preference back as you had them, and quit without saving.

### The Windows window in a host

A Windows 11 on Arm virtual machine will do: it runs the x64 REAPER and
plug-in under emulation. Install the release with its x64 setup as the
[install guide](../use/install.md) says. Pair P1–P3 with the [REAPER steps](#steps-in-every-host)
as above. Only P4 needs a second host, and P5 opens Convolver Doctor.

1. In **Details**, tick **Show technical details** and scroll to its end.
   Click a line near the bottom: nothing should scroll under the pointer.
   **P1.** Did the text stay put when you clicked? Hover over **Copy
   Diagnostics**. Did the tooltip appear whole and disappear as you left?

2. Record the display scaling (*Settings › System › Display › Scale*) and
   take two pictures with Windows logo key + Shift + S: Response with the
   echo playing, and the refusal. If a second screen has another scale,
   drag the FX window onto it and back.
   **P2.** Did the window keep its proportions and lay itself out again?
3. Turn on Narrator (Windows logo key + Ctrl + Enter). Tab through
   **Response**. Set Gain to −12 dB and Mix to 50%, so that both can move,
   then on each slider press the Right arrow twice. Load Echo, so that the next refusal is new, open the
   file to refuse, load Echo and open it again, then press **Copy
   Diagnostics**. Choose **Response** and, on the Frequency view, Tab to
   **Plot options**, open it with Space and move through its items and the
   Smoothing submenu with the arrow keys; press Escape, choose **View ›
   Routing**, open Plot options and move through its items again, then
   press Escape and choose **View › Frequency**. Open Plot options once
   more and choose **Copy Data** with the arrow keys and Return. With
   Narrator still on, close the FX window and open it again, then remove
   Convolver from the track. Turn Narrator off. With NVDA installed,
   repeat with NVDA.
   **P3.** What were the exact words for each slider on focus and after
   each key (the setting, such as "-12 dB" and "50% wet", or a percentage
   of its travel: VST3-33), for Response's controls and the plot (EDGE-2),
   and for Copy Diagnostics? Was each refusal announced once, without the
   focus moving (VST3-48)? Was Plot options a menu button, collapsed until
   opened, each item read with its tick or as unavailable, and was
   it read again after Copy Data (PLUG-111; Narrator drops "Data copied"
   there: VST3-53)? Did REAPER keep running as the
   window closed and reopened and Convolver was removed (VST3-51)?
4. In a second host, such as Audacity (**Realtime Effects › Add effect ›
   VST3 › Convolver**), open the window, choose **Try an Example › Echo**
   and play.
   **P4.** Which host and version? Did the window open whole, and did the
   echo play with Speakers' lines moving?
5. Close the hosts. Open `bin\convolver-doctor.exe` in the folder the x64
   setup installed to (`C:\Program Files\Convolver`), then the release
   page's `Convolver-Doctor-X.Y.Z-windows-x86-unsigned.exe` from Downloads,
   confirming Windows' warning about an unsigned program if it shows one. In each, press
   **Copy Report** and paste the report into the results.
   **P5.** Did each window open readable at your scaling, with Refresh,
   Copy Report, Save As and Close working? Does the report name the
   installed version, the copy each kind of host finds and the log's
   recent sessions, list nothing under what needs attention that you
   cannot explain, and show `%USERPROFILE%` and `%LOCALAPPDATA%` rather
   than your user name (DIAG-51)?

### A newcomer's walkthrough of the window

This shows whether someone who has never used Convolver can find their
way round its window without help, which no test and no regular tester
can. The tester should listen to music or make it, and must not have seen
Convolver before; once they have, they are no longer new, so it runs on
the first release with the simpler first use of
[PLUG-119](../../TODO.md#editor-stabilisation-of-23-december-2026)
(jrp, 23 December 2026). About 30 minutes, on macOS in REAPER or
GarageBand, in Light.

Set up a track playing music (any of the tester's own, or the 48 kHz
transients file on repeat), with Convolver inserted, no filter loaded and
its window open. Tell the tester only that Convolver applies a filter to
the sound, such as a room's reverb, and ask them to say what they are
thinking as they go. Give the tasks one at a time, as written. Do not
explain or point at the window; if asked, reply "What would you try?". Stop
a task after three minutes without progress and note where they were.

1. Make this track sound as if it were played in a large hall.
2. Is the effect working? How can you tell?
3. What does this filter do to the sound, and for how long does the hall
   ring on?
4. Keep some of the original sound, so the hall is about half as strong.
5. Is any of the sound too loud for the output? If so, make it safe.
6. Load this file (give them `examples/echo-44100-stereo/filter.cfg`,
   with the project at 48000 Hz). What happened, and what do you hear now?
7. Which file is playing, and where is it on the computer?
8. You want to report a problem to the developer. Collect what they would
   need.

For each task, record whether they finished it unaided, about how long it
took, where they looked first, where they hesitated, any word they misread
and anything they said that shows what they expected. Task 3 shows whether
the Response view they meet first answers it, and task 7 whether they can
tell they can scroll to Technical details. Afterwards, ask what
was confusing and what they expected to find that was missing. Record the
tester's experience in a line (no name), with the host and version.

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
