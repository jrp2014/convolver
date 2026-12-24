<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Release evidence for 1.4.80, 24 December 2026

**1.4.80 was not published.** On this evidence jrp decided on 24 December
2026 to have the Mac's Escape key fixed first (PLUG-115), so the next tag
is the release and needs evidence of its own: 1.4.80 has no file in
`packaging/evidence/`, and nothing here counts for another version's files.

Drafted by `scripts/release/evidence.py` from the candidate [run 51636109924](https://github.com/jrp2014/convolver/actions/runs/51636109924)
on `v1.4.80` (commit `325b02ef`), its tag CI and the smoke log, with jrp's
own investigation and Windows checks of the same evening added.

## Host smoke test

macOS 27.3.1 (26C91), arm64, Apple M5 Max;
REAPER 7.86.0_f6d0464u, GarageBand 10.4.15.
Walkthrough: window (finished).
29 automatic checks passed and 0 failed.

> **Dated record.** The first real run of the reworked guided smoke test,
> [`scripts/mac_smoke.sh`](../../../scripts/mac_smoke.sh) (REL-57,
> REL-58) as tagged, in window mode, on the signed 1.4.80 Mac candidates
> of that run, on jrp's Mac from 20:24 to about 21:30 UTC on 24 December
> 2026. jrp sent its results, transcript, Convolver log and the project
> 1.4.71 saved. The hosts were driven by automation (REAPER's API and
> Computer Use, as the notes in the answers say), levels were read from
> meters and recorded output, and nobody listened. Each check and answer
> that the [production gate](../../develop/releasing.md#production-gates)
> requires for its four host rows was `ok`.

All 29 automatic checks passed. Of the 45 answers 36 were `ok`, 7 were
skipped or partial and 2 failed.

- **Upgrade from 1.4.71.** The published 1.4.71 saved a REAPER project
  with the echo at −3 dB (B1); the 1.4.80 Apple silicon installer upgraded
  it for this account without a warning (C1), and the project reopened
  with its echo and Gain (E1).
- **Renders.** REAPER rendered, saved and reopened the first-use example
  natively and under Rosetta; the largest difference from `expected.wav`
  was 8.94e-08 (−135.52 dB relative to its peak).
- **Lists and rates.** The list followed the device to 96 kHz with the
  window closed (F1, F2).
- **Opening size.** After the window filled the screen in REAPER,
  GarageBand opened it at its first size (G1.size): 1128 × 1512 pixels on
  a 2x screen with GarageBand's frame, which is 564 × 756 points, the size
  measured for the 560 × 640 window on 1.4.71. All of it was on the screen,
  which is the check AU-28 waited for. In REAPER the large window reopened
  with REAPER's title bar and Convolver's top line on the screen (PLUG-120).
- **GarageBand and Rosetta.** The Audio Unit played the echo and none
  when bypassed, and refused a copy in Downloads while the installed
  example kept playing (G2, G3). The Intel VST3 and Audio Unit both
  played in REAPER under Rosetta (H1, H2).

**The two failures (Q4), each seen twice.** Neither is in a row the gate
requires. jrp then reproduced each on its own, on the signed 1.4.80
installation: one is a fault of Convolver's, the other a wrong expectation
in the smoke test.

- **REAPER: Escape, a fault.** The first Escape left −3 in the Gain box with
  the setting at −12 dB, and closing the window then set −3. The second did
  not close the FX window. jrp found that both presses are swallowed in the
  Gain box, whether or not its text was changed, while Escape closes the
  window from REAPER's own FX list and passes through the Gain slider (in an
  isolated editor test). A box with the focus handles every Escape itself,
  and `takeHostKey:` then tells REAPER that the key was used. That code came
  with VST3-47 and is the same in the published 1.4.71. PLUG-115 covers both
  presses, in the Gain and Mix boxes.
- **GarageBand: Undo, the host's behaviour.** Escape left −3 in the box in
  the same way, and closing the window set it. GarageBand's Undo then
  removed the whole insert, and Redo put it back at −3 dB. jrp repeated it
  with Apple's own AUPeakLimiter, its Pre-Gain at −3 dB and again at −6 dB,
  and GarageBand did the same; with a Convolver inserted earlier it offered
  only *Can't Undo*. He also traced the installed Audio Unit: each committed
  Gain change sends its begin, value and end events. So GarageBand keeps no
  undo for a plug-in's settings, and Q4 should not have expected one.

**Skipped or partial, so not verified by this run:** a small window near the
bottom of the screen and the end of its scrolling in REAPER (Q3); resizing
by dragging an edge in REAPER, which automation could not do (Q6/Q7;
GarageBand's window has a fixed size); every focus ring in GarageBand (Q5);
VoiceOver's full wording in both hosts (M1); and every colour in Dark, with
its captures (M2). The accessibility tree also held some unnamed focus
stops of the host's in REAPER (Q5).

### Windows by hand

jrp's five checks on the same evening, in x64 REAPER in a Windows 11 on Arm
virtual machine, on the nine files he downloaded, each of which matched its
candidate receipt. All five passed:

- **Upgrade.** With 1.4.71's VST3 held open, setup named the locked file and
  left 1.4.71 working; the retry then installed 1.4.80, silently (REL-55).
- **Status.** The filter's name and the status word stayed whole and in
  place through bypass changes.
- **Response.** Both marks matched the finding and his own calculations
  (PLUG-122).
- **Size.** The window reopened at about 3315 × 2000 pixels with its title
  bar and top line on the screen (PLUG-120).
- **Convolver Doctor.** It read both versions, both copies of its report
  reached the clipboard, and the account's name was absent (DIAG-51).

Narrator, the keyboard and a second Windows host were left out, as agreed.

### What the smoke test recorded

Candidate 1.4.80 (`325b02efafe5`), upgrade from 1.4.71.

### Installed versions

- B.vst3: 1.4.71 (pass)
- C.vst3: 1.4.80 (pass)
- C.au: 1.4.80 (pass)
- H.vst3: 1.4.80 (pass)
- H.au: 1.4.80 (pass)

Outside this host walkthrough: F3-F6 G4 I1-I3 Q7-restart.
Guide pictures and automated tests do not count as host answers.

<details><summary>Guided answers</summary>

- B1. Echo on the meter (each click back 3 times, 0.3 s apart)? **ok** REAPER 7.86 private profile, built-in microphone and speakers, 48 kHz 512 frames. Host meter 0.04425/0.02212/0.01106/0.005531 at 0.30 s spacing. Packaged preset via REAPER preset API.
- B1.window. Gain -3 dB, and the project saved? **ok** Manual -3 on Gain field and slider, saved 48 kHz VST3 RPP checked on disk.
- C1. Installed without a warning? If not, fail with its exact words. **ok** Only for me. Existing Convolver installations notice correctly listed three 1.4.71 items. Installer confirmed success without further warning.
- E1.version. Details says Convolver 1.4.80? **ok** Details Convolver 1.4.80 VST3 in REAPER
- E1. Echo still there (falling staircase on the meter)? **ok** Same -27.1 dBFS first peak as B1 and three fading repeats at 0.30 s
- E1.window. Gain still -3 dB? **ok** Manual -3 dB restored
- E2. Did the Gain box show Estimated's figure at once, and the level on the meter follow it? Did bypass remove the echo and bring it back? **ok** Immediate +0.8 dB Estimated, meter -27.1 to -23.3 dBFS. Active to Bypassed to Active, dry clicks then three returns again.
- F1. Each click back 3 times, a falling staircase on the meter? **ok** Meter 0.0625/0.03125/0.01562/0.007812 at 0.30 s spacing
- F1.rate. Sample rate 48000 Hz? **ok** Details 48000 Hz
- F1.window. Badge Active, Channels 2 in -> 2 out, List entry names echo-48000-stereo? **ok** Active 2 in to 2 out, echo-48000-stereo/filter.cfg entry 1
- F2. With the window closed, each click back only ONCE, a quarter of a second later (a double hit on the meter)? **ok** Single repeat at about 0.25 s with editor closed. Project rate alone retained 48 kHz until device request applied as instructed.
- F2.rate. Sample rate 96000 Hz? **ok** Details 96000 Hz
- F2.window. Badge Active, List entry names repeat-96000-stereo? **ok** Active repeat-96000-stereo/filter.cfg entry 2. At 44100 observed Mismatch, silent meters and both supported rates.
- REAPER.Q1/Q2. Nothing clipped or confusing? Refused file, still playing and remedy clear? Echo uninterrupted, frame, Show and Gain steady, focus still on Choose Filter? **ok** Wrong and playing folders, list and remedy clear. Status Active with live output. Keyboard Echo recovery returned focus to Choose Filter; no obvious movement, continuity judged by meters.
- REAPER.Q3. Stayed on screen? Obvious there was more to scroll? Log reachable and About these figures complete? **skip** At near-full size all text including About these figures and Log was accessible. Could not reproduce a small bottom-edge viewport using automated edge drag.
- REAPER.Q4. Quieter on Return? In REAPER, did the second Escape close the window? Gain -3 after close and -12 after Undo? Note any host shortcuts, and what the first Escape did: it does not yet put -12 back on macOS (PLUG-115), so that alone is not a fail. **fail** Twice, Escape left field -3, slider -12 and second Escape did not close the chain. Send all keyboard input off. Return lowered peak 12 dB; Cmd-W committed -3, project Undo restored -12.
- REAPER.Q5. Focus visible, scrolled into view and never stuck, on and off? With navigation off, text and plot reachable? Buttons worked without starting playback, slider passed Space to host? **ok** Tab and reverse reached controls, navigation off reached text and Frequency plot. Space operated details, Copy (Copied), bypass twice, Choose Filter with transport stopped. Slider Space played. Some host focus stops unnamed in accessibility.
- REAPER.Q6/Q7. Text readable, controls reachable, plot used the room? Reopened at your size? **skip** Edge drags did not change the chain size via Computer Use. Host zoom and reopen worked at near-full size.
- REAPER.Q8. Did the menu get the keys, with playback and layout undisturbed? **ok** Shift-Tab to Plot options, Space and arrows to Show Cursor, Return, Return and Escape. Kept focus and transport playing. No obvious layout change.
- REAPER.M1. Every control named, with View, legend, plot, finding and Speaker? Menu button, ticks and disabled items spoken? Data copied? Refusal announced once without moving focus? Diagnostics copied? Note any omission. **skip** VoiceOver menu button, four items and Smoothing audible; navigation speech truncated under automation. Cannot attest all labels, disabled items or announcements. Preferences restored.
- REAPER.M2. All text easy to read and every colour right? **skip** Dark Details and Speakers legible, About these figures and Log complete. Could not verify every colour or save all four guide captures.
- REAPER.large. Reopened at about that large size, with the FX window's title bar and Convolver's top line (Choose Filter, the status, Bypass) still on the screen? **ok** Host title-bar zoom 3456x2168 reopened 3456x2140 pixels with FX title, Choose Filter, status and Bypass present. Used zoom because edge drag had no effect via automation.
- G1.version. Details says Convolver 1.4.80? **ok** Details 1.4.80 Audio Unit 1 stereo 44100 Hz
- G1.window. Window says No filter loaded? **ok** No filter loaded fully visible
- G1.size. Window at its first size (560 by 640 points, the size it had when first opened in REAPER), not the large size from REAPER, and whole on the screen? **ok** Compact default even after huge REAPER window, 1128x1512 Retina pixels including GarageBand chrome, entire panel visible down to Latency. Explicit MacBook Pro inputs and outputs selected, monitoring off.
- G2. Each click back 3 times, a falling staircase on the meter? **ok** Loopback 2039 1020 511 255, 300 ms apart. Rechecked after bypass.
- G2.rate. Sample rate 44100 Hz? **ok** 44100 Hz in Details
- G2.window. Badge Loaded, and no echo when bypassed? **ok** Loaded in both states. Bypass dry hits only, then 3 repeats again. Name and badge steady.
- GarageBand.Q1/Q2. Nothing clipped or confusing? Refused file, still playing and remedy clear? Echo uninterrupted, frame, Show and Gain steady, focus still on Choose Filter? **ok** Wrong rate refusal, remedy, folder labels and Show/Gain clear and steady. Recorded 3 repeats after refusal, no gap noticed but not continuously monitored. Shift-Tab from Gain inside editor worked and focus stayed on Choose Filter after keyboard Echo. Host header Tab cycled separately.
- GarageBand.Q3. Stayed on screen? Obvious there was more to scroll? Log reachable and About these figures complete? **ok** When scrolling, clear fixed scrollbar. Page down to 1.0 revealed full About these figures and Log with margin. Panel stayed intact. Absolute distance from screen bottom not measured.
- GarageBand.Q4. Quieter on Return? In REAPER, did the second Escape close the window? Gain -3 after close and -12 after Undo? Note any host shortcuts, and what the first Escape did: it does not yet put -12 back on macOS (PLUG-115), so that alone is not a fail. **fail** 0 to -12 dB via Return dropped peak from -24.1 to -36.1 after Clear Peaks on Outputs. Escape twice left field -3 vs slider -12. Closing applied -3. GarageBand Undo removed entire insert twice (playing via menu and stopped via Cmd-Z), Redo restored it at -3 both times.
- GarageBand.Q5. Focus visible, scrolled into view and never stuck, on and off? With navigation off, text and plot reachable? Buttons worked without starting playback, slider passed Space to host? **skip** Inside editor Tab both ways on and off (plot and fields reachable), Space on Technical details and Copy Diagnostics (Copied), Choose Filter Escape, slider started audio. Could not verify every focus ring or transport state. Header Tab cycled separately.
- GarageBand.Q6/Q7. Text readable, controls reachable, plot used the room? Reopened at your size? **skip** GarageBand fixed size.
- GarageBand.Q8. Did the menu get the keys, with playback and layout undisturbed? **ok** Space, arrows, Return toggled Show Cursor in Frequency. With separate keystrokes confirmed Return reopened it, Escape dismissed, playback still on with repeats and focus retained.
- GarageBand.M1. Every control named, with View, legend, plot, finding and Speaker? Menu button, ticks and disabled items spoken? Data copied? Refusal announced once without moving focus? Diagnostics copied? Note any omission. **skip** VoiceOver spoke Smoothing 1/3 octave submenu four items None. VO cursor also read another app while targeting GarageBand. Full traversal, ticks, disabled items, data and refusal announcement unverified. Preferences restored.
- G3. Does Could not load identify the copy in Downloads and Still playing the installed example? Does the red box say macOS prevents this Audio Unit from reading Downloads and suggest copying the folder to Music/Convolver? Badge still Loaded and each click back 3 times on the meter? **ok** Loaded, could not load Downloads/... vs Still playing Convolver/examples/. macOS prevents AU reading Downloads and copy whole folder to Music/Convolver. Failed load details: Operation not permitted. System audio 1386 691 345 172 at 300 ms intervals.
- H.intel. REAPER's Kind is Intel? **ok** vmmap on REAPER 7.86 PID 8279 reported X86-64 (translated). Relaunched Intel with private profile for meter sampling on built-in devices.
- H2.version. Details says Convolver 1.4.80? **ok** Details 1.4.80 VST3 x86 REAPER 8539, same work filter.cfg
- H2.rate. Sample rate 48000 Hz? **ok** 48000 stereo
- H2. Echo staircase on the meter through the VST3? **ok** Seven-second track meter -24.1 dBFS, staircase 0.0625 0.03125 0.01562 0.007812 on both channels.
- H1.version. Details says Convolver 1.4.80? **ok** Details 1.4.80 Audio Unit x86 in REAPER 8539. Same track, VST3 removed.
- H1.rate. Sample rate 48000 Hz? **ok** 48000 Hz stereo matched
- H1. Echo staircase on the meter through the Audio Unit? **ok** Host meter seven seconds. 0.94 1.24 1.54 1.84 s at 0.0625 0.03125 0.01562 0.007812.
- H1.window. Badge Loaded, and no echo when bypassed? **ok** Loaded. REAPER track FX bypass -18.1 dBFS dry hits only vs -24.1 dBFS with repeats. Restored enabled.
- J1. Did every Convolver window and Status stay free of Audio fault (orange)? If not, fail and say in which part. **ok** No Audio fault observed on any inspected host window or status. Wrong rate and permission warnings were expected.

</details>

### Files

| File | SHA-256 |
| --- | --- |
| `Convolver-1.4.80-linux-x86_64.zip` | `b937f05cd9165e75dcb9df4db18c0e42a03f4021c6fe9084d88dea037c0cb205` |
| `Convolver-1.4.80-macos-arm64.pkg` | `841e2659e94a4c2e1caa6aef96a866e436f34834eb6f0af20696ae4976c0454f` |
| `Convolver-1.4.80-macos-arm64.zip` | `91f8835699f375a0857ccd65a8643147abb132a1dc17249c10a16d6b3bd40e5f` |
| `Convolver-1.4.80-macos-x86_64.pkg` | `a93407caf18897f19fdea437c820c5d1396fae0b8ff82a1e73a795c9a90d9402` |
| `Convolver-1.4.80-macos-x86_64.zip` | `ccb01bef560ebde80ab4d6d234f27beb24f6219a2c114be1a95cd15e157d9728` |
| `Convolver-1.4.80-windows-x86-unsigned-setup.exe` | `e5687b5bb1bf7ef3687c38dfb167815d0eb7222578626dd1e5e9c3c7cec4367f` |
| `Convolver-1.4.80-windows-x86.zip` | `f382550f0824eb9e1c1760b0ab76e2e304ba2f04309b4bd2a7f67480bfbca45a` |
| `Convolver-1.4.80-windows-x86_64-unsigned-setup.exe` | `209e09404efa8caf7143772def9396cc6d5fef21c7045563abc9b18d4c0990ca` |
| `Convolver-1.4.80-windows-x86_64.zip` | `4e12147c9466a41cbdc5bc8710c55fdaafce7230da45d3cb7c8ed1fd776f4227` |
| `Convolver-Doctor-1.4.80-windows-x86-unsigned.exe` | `cac9dfea5b3524318bfd068503929b7c947f92c18e9f731e788dac707b25b5a8` |
| `Convolver-source.tar.gz` | `dce5051b0c220f51fd8ddf1c9499cedcf668c536b8150bdad4caa5c02323e79e` |
| `linux-x86_64-artifact-manifest.json` | `e50b35d74e8f336c475d7e643dc3300c17dc7f01ca9e48730309a3f7ef7f3671` |
| `macos-arm64-artifact-manifest.json` | `906d9aec770f0111b3aaf03ab2fc61e46fb29fda18f5985d10b2be5bbac08212` |
| `macos-x86_64-artifact-manifest.json` | `cb570a7c96b93e718276eb1ddd2525ea74cfd87a2889d35d51951b519c9da830` |
| `windows-x86-artifact-manifest.json` | `aa69415697519589bb5fa74a276a9095a655b35fe219a84f46898a0ca906313a` |
| `windows-x86_64-artifact-manifest.json` | `c6c41e806903c0d249d6ecc04a01a2b3e9f29d706c23be919a7e49c4a993b443` |

## Dependency recheck

Against jrp's signed-off [licence review of 0.22.87](2026-12-05-licence-review.md),
as for every release since 1.2.7. The tag's release run resolved the same
versions as 1.4.71's: no resolved dependency was added or changed.

One thing is new, and jrp approved it on 24 December 2026: Convolver
Doctor (DIAG-51) links Microsoft's C++ runtime into the program (`/MT`),
where every other Windows file uses the one installed on the computer. It
contains none of Convolver's engine or its dependencies. It also imports
`COMDLG32.dll`, a part of Windows now in the release policy's list of system
libraries, which ships nothing.

| Platform | Dependency | Version |
| --- | --- | --- |
| linux-x86_64 | libsndfile | 1.2.2 |
| linux-x86_64 | lv2 | 1.18.10 |
| linux-x86_64 | pffft | 1.3.2 |
| linux-x86_64 | vst3-base | 3.8.1_build_84 |
| linux-x86_64 | vst3-cmake | 3.8.1_build_84 |
| linux-x86_64 | vst3-pluginterfaces | 3.8.1_build_84 |
| linux-x86_64 | vst3-public-sdk | 3.8.1_build_84 |
| linux-x86_64 | vst3sdk | 3.8.1_build_84 |
| macos-arm64 | audiounitsdk | 1.4.0 |
| macos-arm64 | libsndfile | 1.2.2 |
| macos-arm64 | vst3-base | 3.8.1_build_84 |
| macos-arm64 | vst3-cmake | 3.8.1_build_84 |
| macos-arm64 | vst3-pluginterfaces | 3.8.1_build_84 |
| macos-arm64 | vst3-public-sdk | 3.8.1_build_84 |
| macos-arm64 | vst3sdk | 3.8.1_build_84 |
| macos-x86_64 | audiounitsdk | 1.4.0 |
| macos-x86_64 | libsndfile | 1.2.2 |
| macos-x86_64 | vst3-base | 3.8.1_build_84 |
| macos-x86_64 | vst3-cmake | 3.8.1_build_84 |
| macos-x86_64 | vst3-pluginterfaces | 3.8.1_build_84 |
| macos-x86_64 | vst3-public-sdk | 3.8.1_build_84 |
| macos-x86_64 | vst3sdk | 3.8.1_build_84 |
| windows-x86 | libsndfile | 1.2.2 |
| windows-x86 | pffft | 1.3.2 |
| windows-x86 | vst3-base | 3.8.1_build_84 |
| windows-x86 | vst3-cmake | 3.8.1_build_84 |
| windows-x86 | vst3-pluginterfaces | 3.8.1_build_84 |
| windows-x86 | vst3-public-sdk | 3.8.1_build_84 |
| windows-x86 | vst3sdk | 3.8.1_build_84 |
| windows-x86_64 | libsndfile | 1.2.2 |
| windows-x86_64 | pffft | 1.3.2 |
| windows-x86_64 | vst3-base | 3.8.1_build_84 |
| windows-x86_64 | vst3-cmake | 3.8.1_build_84 |
| windows-x86_64 | vst3-pluginterfaces | 3.8.1_build_84 |
| windows-x86_64 | vst3-public-sdk | 3.8.1_build_84 |
| windows-x86_64 | vst3sdk | 3.8.1_build_84 |

## Installation, upgrade, uninstall and download

- Clean machine Ubuntu 22.04: [success](https://github.com/jrp2014/convolver/actions/runs/51636109924/job/159654461350)
- Clean machine Ubuntu 24.04: [success](https://github.com/jrp2014/convolver/actions/runs/51636109924/job/159654461330)
- Clean machine Debian 12: [success](https://github.com/jrp2014/convolver/actions/runs/51636109924/job/159654461362)
- Clean machine Fedora: [success](https://github.com/jrp2014/convolver/actions/runs/51636109924/job/159654461335)
- Clean machine Windows Server 2025: [success](https://github.com/jrp2014/convolver/actions/runs/51636109924/job/159654461232)
- Clean machine Windows 11 on Arm (x64 emulation): [success](https://github.com/jrp2014/convolver/actions/runs/51636109924/job/159654461352)
- Clean machine Windows Server 2025 (32-bit package): [success](https://github.com/jrp2014/convolver/actions/runs/51636109924/job/159654461205)
- Clean machine macOS 15 (Apple silicon): [success](https://github.com/jrp2014/convolver/actions/runs/51636109924/job/159654461408)
- Clean machine macOS 15 (Intel): [success](https://github.com/jrp2014/convolver/actions/runs/51636109924/job/159654461318)
- check-signed (macos-26, macos-arm64): [success](https://github.com/jrp2014/convolver/actions/runs/51636109924/job/159652772593)
- check-signed (macos-26-intel, macos-x86_64): [success](https://github.com/jrp2014/convolver/actions/runs/51636109924/job/159652772665)

## Automated checks on the tag

| Workflow | Run | Result |
| --- | --- | --- |
| Candidates | [run 51636109924](https://github.com/jrp2014/convolver/actions/runs/51636109924) | success |
| regression | [run 51636112844](https://github.com/jrp2014/convolver/actions/runs/51636112844), attempt 1 | success |
| vst3 | [run 51636116387](https://github.com/jrp2014/convolver/actions/runs/51636116387), attempt 1 | success |
| lv2 | [run 51636119820](https://github.com/jrp2014/convolver/actions/runs/51636119820), attempt 1 | success |
| au | [run 51636123136](https://github.com/jrp2014/convolver/actions/runs/51636123136), attempt 1 | success |
| fuzz | [run 51636126614](https://github.com/jrp2014/convolver/actions/runs/51636126614), attempt 1 | success |
| lint | [run 51636130285](https://github.com/jrp2014/convolver/actions/runs/51636130285), attempt 1 | success |
| workloads | [run 51636133490](https://github.com/jrp2014/convolver/actions/runs/51636133490), attempt 1 | success |

Loading responsiveness, every attempt of the candidate run's job:

- attempt 1: success

## Missing evidence

- smoke test: REAPER.Q4 "Quieter on Return? In REAPER, did the second Escape close the window? Gain -3 after close and -12 after Undo? Note any host shortcuts, and what the first Escape did: it does not yet put -12 back on macOS (PLUG-115), so that alone is not a fail." failed (Twice, Escape left field -3, slider -12 and second Escape did not close the chain. Send all keyboard input off. Return lowered peak 12 dB; Cmd-W committed -3, project Undo restored -12.)
- smoke test: GarageBand.Q4 "Quieter on Return? In REAPER, did the second Escape close the window? Gain -3 after close and -12 after Undo? Note any host shortcuts, and what the first Escape did: it does not yet put -12 back on macOS (PLUG-115), so that alone is not a fail." failed (0 to -12 dB via Return dropped peak from -24.1 to -36.1 after Clear Peaks on Outputs. Escape twice left field -3 vs slider -12. Closing applied -3. GarageBand Undo removed entire insert twice (playing via menu and stopped via Cmd-Z), Redo restored it at -3 both times.)
