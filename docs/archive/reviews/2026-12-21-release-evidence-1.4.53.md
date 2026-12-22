<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Release evidence for 1.4.53, 21 December 2026

What [`packaging/evidence/1.4.53.json`](../../../packaging/evidence/1.4.53.json)
links to, drafted by `scripts/release/evidence.py` from the candidate [run 50815470187](https://github.com/jrp2014/convolver/actions/runs/50815470187)
on `v1.4.53` (commit `82fbd793`), its tag CI and the smoke log.
Entries marked `pending` in the file wait for a person to read what this
page lists and write `passed`.

## Host smoke test

macOS 27.3 (26C62), arm64, Apple M5 Max;
REAPER 7.86.0_f6d0464u, GarageBand 10.4.15.
40 automatic checks passed and 0 failed.

> **Dated record.** jrp's run of the guided smoke test,
> [`scripts/mac_smoke.sh`](../../../scripts/mac_smoke.sh) (HOST-15) as
> tagged, with arguments `. 50815470187` (previous release 1.4.31, the
> latest published), on the signed 1.4.53 Mac candidates of that run, from
> 20:16 to about 20:50 UTC on 21 December 2026, after a first attempt
> stopped during an app update before installing anything and was
> restarted from the beginning. It is the
> [production gate](../../develop/releasing.md#production-gates)'s host
> test: each format on each architecture, on the files an installer
> installed, which count for the ZIP whose files the installer installs
> byte for byte (both native plug-in executables matched the release ZIP's).
> As for 1.4.31, the guided answers were observed with REAPER driven
> through ReaScript and a private profile, the windows read through macOS
> accessibility, track peaks in REAPER and GarageBand exports; audio
> results come from meters, renders and exports, so listening, and the
> colours of the badges, stay unverified. The window pictures were taken
> after the session, once macOS allowed screen recording; the logs and
> pictures stay with his release evidence.

All 40 automatic checks passed, all 19 guided answers were as expected and
the script exited 0. The 39 "Audio fault" lines in the Convolver log all
came from `auval`, whose validations passed; no host showed Audio fault.
F2's answer was entered after F3's, because of an extra Return.

- **Upgrade from 1.4.31.** The published 1.4.31, installed by its own
  installer, saved a REAPER project with the echo at −3 dB (B1); the 1.4.53
  Apple silicon installer listed the existing 1.4.31 VST3, Audio Unit and
  support folder and upgraded them for jrp only, with no other warning
  (C1); the project reopened in 1.4.53 with its echo and Gain (E1).
- **Renders.** Three native VST3 runs of REAPER from one command, the first
  under `auval`'s load, and one under Rosetta, rendered, saved and reopened
  the first-use example: all eight comparisons with `expected.wav` passed
  each time, the largest difference 8.94e-08 (−135.52 dB relative to its
  peak).
- **Lists and formats.** The echo/repeat list followed the device rate at 48
  and 96 kHz with the window closed and after reopening without its files
  (F2, F3); the installed `formats.txt` chose its entry at both rates and
  the crossover on a six-channel track, its tweeter outputs about 19 dB down
  on REAPER's multichannel meter (F4, F5); Reservoir saved and reopened in
  REAPER (0.071 s, about 2 s) and GarageBand (0.81 s, about 2 s), its
  complete GarageBand exports before and after identical (F6, G4).
- **GarageBand and Rosetta.** The Audio Unit played the echo and none when
  GarageBand bypassed it, and refused a copy in Downloads while the
  installed example kept playing, its export identical to the one before
  (G2, G3); the Intel package played in REAPER under Rosetta (macOS
  `sample` reported X86-64, translated) (H1).
- **Corner cases.** No entry for 44.1 kHz showed Mismatch and silence, with
  the usable rates before the entries' names, and 48 kHz played again
  without choosing the list (I1, I2); a 44.1 kHz file was refused while the
  list's 48 kHz entry played (I3).
- **The window fixes since 1.4.31 (PLUG-102, PLUG-107)** held in a host:
  the crossover showed **Outputs** and Out 1 to Out 6 with no 5.1 names
  (F5); the Audio Unit showed **Loaded**, and still Loaded when the host
  bypassed it (G2, H1); the 44.1 kHz Mismatch named the usable rates first
  (I1); and Auto (Estimated)'s +0.8 dB showed in the Gain box at the first
  reading, about 0.4 s after the choice (E2). Noted for follow-up, not
  failures of the gate: Technical details still stops mid-sentence at the
  window's bottom with no scroll bar at rest, as macOS hides it until you
  scroll (jrp's follow-up pictures); and Software's "built with VST3 SDK
  3.8.1_build_84, commit 3cdf9ca5d1f5" was first read as Convolver's own
  commit, which is 82fbd793 (F1, G1).

<details><summary>Guided answers</summary>

- B1. Echo on the meter (each click back 3 times, 0.3 s apart)? Gain -3 dB? Saved?: Yes. REAPER private profile, built-in MacBook Pro devices at 48000 Hz / 512. Loaded shipped .vstpreset via TrackFX_SetPreset, typed -3 dB. Track peaks .04425, .02212, .01106, .005531 at .95, 1.25, 1.55, 1.85 s. Saved saved-with-1.4.31.rpp via REAPER and quit.
- C1. Installer warnings (exact text), or none: Existing Convolver installations notice listed VST3, AU and support files at 1.4.31. Exact text in installer-notice.txt. Selected home folder, current user only. Three upgrades. Installation completed successfully, no other warnings. Screenshot denied by macOS, AX destination text saved.
- E1. Echo still there (falling staircase on the meter)? Gain still -3 dB? Window says 1.4.53?: Yes, 1.4.53 in Details, -3 dB, same four peaks at 0.30 s intervals, -27.1 dBFS on both channels.
- E2. Did the Gain box show Estimated's figure at once, and the level on the meter follow it? Did bypass remove the echo and bring it back?: Yes. Auto (Estimated) showed +0.8 dB at first read (~0.4 s), peak rose from -27.1 to -23.3 dBFS. Bypass gave only dry hits at -18.1, echoes returned when disengaged.
- F1. Each click back 3 times, a falling staircase on the meter? Window: badge Active, Sample rate 48000 Hz, Channels 2 in -> 2 out? List entry names echo-48000-stereo?: Yes. 48 kHz Active 2 in and 2 out, echo-48000-stereo/filter.cfg entry 1. Falling staircase in peaks, -24.1 dBFS. Details says 1.4.53 but displays commit 3cdf9ca5d1f5. Receipt source is 82fbd7936a26.
- F2. With the window closed, now each click back only ONCE, a quarter of a second later (a double hit on the meter)? Then open the window: badge Active, Sample rate 96000 Hz? List entry names repeat-96000-stereo?: (no answer)
- F3. Without the list's files: the double hit at 96 kHz, then the staircase at 48 kHz? Any message about missing files?: F3 yes, double hit at 96 then echo at 48 without files. Active, no missing-file message observed. F2 answer (earlier blank from an extra Return): with editor closed one repeat about 0.25 s later at 96 (2.96/3.20, 5.96/6.20). Reopened Active 96000 Hz, repeat-96000-stereo/filter.cfg entry 2.
- F4. At 48 kHz: List entry names stereo/filter.cfg, Sample rate 48000 Hz; at 96 kHz: stereo-96000.cfg and 96000 Hz? (This filter is a short room, so read the window rather than listen.): Yes. Installed formats.txt Active, stereo/filter.cfg entry 2 at 48000 and stereo-96000.cfg entry 1 at 96000. Both played.
- F5. Window: badge Active, Channels 2 in -> 6 out? List entry names crossover/filter.cfg? Button labelled Outputs, with no 5.1 speaker names? Six meter bars moving, with bars 3 and 6 (the tweeters) clearly lower, about 19 dB?: Yes. Active 2 in to 6 out, crossover/filter.cfg entry 3, Outputs with Out 1 to Out 6 and no 5.1 labels. Default REAPER meter showed two. Track > Meters > Multichannel peaks gave -24.2, -23.5, -42.7, -24.8, -24.1, -43.2 dBFS matching Convolver. Tweeters about 19 dB down. Stereo hardware.
- F6. Reservoir (Try an Example): after each click a long, dark wash that keeps ringing, before and after reopening? Window after reopening: reservoir.txt, badge Active? Did saving and opening each take a few seconds at most (say how long)?: Yes by meters. 30 s reservoir.txt Active. Sustained output between clicks, peaks -14.0 / -14.9 dBFS before and after. Save 0.071 s (95,490,609 bytes), launch through loaded project about 2 s. Timbre not assessed by ear.
- G1. Does the window say No filter loaded and Show > Details say 1.4.53?: Yes. Fresh untitled project opened from packaged WAV. No Input, monitoring/metronome off, MacBook Pro Speakers and Microphone. Inserted AU via Recent. No filter loaded, Details 1.4.53 Audio Unit #1, 44.1 kHz stereo. Clarification for F1: 3cdf9ca5d1f5 is the VST3 SDK revision per cmake/ConvolverSdkDescription.cmake. No discrepancy with Convolver tag. Both installed native binaries matched ZIP SHA-256.
- G2. Window: badge Loaded, Sample rate 44100 Hz? Each click back 3 times, a falling staircase on the meter, and none when bypassed?: Yes, Loaded at 44100 Hz. Live host playback plus 24-bit WAVE exports. First hit at 1.00 s and returns at 1.30/1.60/1.90 s, peak samples 524288/262144/131072/65536. Header bypass left only dry hits (1, 3, 4 s), badge still Loaded.
- G3. Does Could not load identify the copy in Downloads and Still playing the installed example? Does the red box say macOS prevents this Audio Unit from reading Downloads and suggest copying the folder to Music/Convolver? Badge still Loaded and each click back 3 times on the meter? Open Technical details and record the reason under Failed load details.: Yes. Could not load Downloads/…/echo-44100-stereo/filter.cfg. Still playing Convolver/examples/echo-44100-stereo/filter.cfg. Loaded. macOS prevents this Audio Unit from reading Downloads. Fix says copy whole folder including audio to Music/Convolver and choose copy. Failed load details: filter.cfg: cannot read this file. The filter “filter.cfg” from /Users/jrp/Library/Application Support/Convolver/examples/echo-44100-stereo keeps playing. Cause says AU hosting process cannot read Downloads even via the chooser (Operation not permitted). Separate Refused file row names full path. 20 s stereo PCM identical to G2 wet export.
- G4. Reservoir: after each click a long, dark wash that keeps ringing, before and after reopening? Window after reopening: reservoir.txt, badge Loaded? Did saving and opening each take a few seconds at most (say how long)?: Loaded reservoir.txt, 30.00 s, 44100 Hz stereo before and after. Sustained decay between clicks on meters. Complete 41.61 s 24-bit stereo exports bit-identical (11,010,048 PCM bytes). Timbre not assessed by ear. Save 0.81 s, relaunch to restored AU about 2 s. No refusal on reopen.
- H1. REAPER's Kind is Intel? Details says 1.4.53, badge Loaded, Sample rate 48000 Hz? Echo staircase on the meter, gone when bypassed?: Yes. REAPER PID 8703 verified via macOS sample, X86-64 (translated). Details 1.4.53 Audio Unit, Loaded 48000 Hz. Three repeats at 0.30 s intervals, -24.1 dBFS peak. With FX Active off, BYPASSED in REAPER, Loaded in Convolver, -18.1 dBFS dry hits only, no repeats.
- I1. At 44.1 kHz: silence on the meter, the badge Mismatch (orange), and usable rates visible before the entry names, without scrolling?: Yes. 48 kHz staircase then both track peaks zero for 7 s at 44100 Hz. Mismatch. AX at initial scroll position 0 starts “Convolver plays silence. This track can use 48000 or 96000 Hz.” before file names. Colour not verified, screen capture unavailable.
- I2. Back at 48 kHz: the staircase again and the badge Active, without choosing the list again?: Yes. Back to Active and three returns, same -24.1 dBFS, no reload needed.
- I3. Staircase still playing and badge Active? Does Could not load name echo-44100-stereo/filter.cfg and Still playing name echo-48000-stereo/filter.cfg from echo-48k-repeat-96k.txt? Does the red box say 'The new filter is for 44100 Hz. REAPER is running at 48000 Hz.' and suggest 'Choose a filter made for 48000 Hz.'?: Yes. Active, repeats continued on replay at -24.1 dBFS. Could not load “echo-44100-stereo/filter.cfg”. Still playing “echo-48000-stereo/filter.cfg” From “echo-48k-repeat-96k.txt”. The new filter is for 44100 Hz. REAPER is running at 48000 Hz. Fix: Choose a filter made for 48000 Hz. Verified wording via accessibility, colour not verified.
- J1. Did Convolver's window or Status show Audio fault (orange) at any point? If so, in which part.: No Audio fault observed in the sampled window and Status readings. AX text and real host meters used, plus GarageBand WAV exports. No assessment by ear. All three screenshot attempts failed, macOS capture preflight remained false despite permission change.

</details>

### Files

| File | SHA-256 |
| --- | --- |
| `Convolver-1.4.53-linux-x86_64.zip` | `780bb3b9eea5764e3c36973a0e68c1c7fafbf2b30c54a06d6c3dcb3057e3ba36` |
| `Convolver-1.4.53-macos-arm64.pkg` | `6ae5bbd64db8897925a81f71533b2752b01c75b10af38af25bf11cdc033d1137` |
| `Convolver-1.4.53-macos-arm64.zip` | `8cdf25c917e6a1e1a407a2867537ba416d8c29e828cc465467f853f88fe9473e` |
| `Convolver-1.4.53-macos-x86_64.pkg` | `30a225bb89208220e6705e656d763d46162f3206974c14e35a4a978322d88bae` |
| `Convolver-1.4.53-macos-x86_64.zip` | `d31c1ed1f0c6d41a8801bcdc144d88d45b8e94b1428fbbd90fb79399065227ba` |
| `Convolver-1.4.53-windows-x86-unsigned-setup.exe` | `e3d8b08d28410b61a5955ea1f6d8ae985c46dfd2c2478da68b977e644405f75b` |
| `Convolver-1.4.53-windows-x86.zip` | `9dc1c331ef552eb8ef1019f44cf4a30bed323bd2b2abbd8c0d121b4c3c65828a` |
| `Convolver-1.4.53-windows-x86_64-unsigned-setup.exe` | `b42ab5e6c0afec2d81c63687723c300900879bccea66ac255a18ea6498681664` |
| `Convolver-1.4.53-windows-x86_64.zip` | `f55e33fe53d3b1ffcf5b94590b8a2e7b6c7a5a7dc8e774da240ef5be05587c1c` |
| `Convolver-source.tar.gz` | `07a16fe6978d2650f79739558f80057ea72c1a04913e93e94b030f6cc0390b27` |
| `linux-x86_64-artifact-manifest.json` | `efe3f0bd3d67c3d10e83eaf7d75b9af243009316576b0ca2d601f9812c4c1e6d` |
| `macos-arm64-artifact-manifest.json` | `d189f7184b82bb041af6dccf0d2c665e13c87651714dc060f3feb1a87be46175` |
| `macos-x86_64-artifact-manifest.json` | `911c7799d4d93fd9356194acad34bb0770292fbdf51f3402cc9284c663b88b8f` |
| `windows-x86-artifact-manifest.json` | `01494b9ff046f0a9cb9a53e841c1d3bc0c355ee906a0758f5e52bcc8673759b1` |
| `windows-x86_64-artifact-manifest.json` | `70540f69003941d8af0fa5b428c669200810914bd1bdb62b6ce99712acb6705c` |

## Dependency recheck

Against jrp's signed-off [licence review of 0.22.87](2026-12-05-licence-review.md),
as for every release since 1.2.7. The tag's release run resolved the same
versions as 1.4.31's, each its newest formal release: VST 3 SDK 3.8.1
(`v3.8.1_build_84`), libsndfile 1.2.2, PFFFT 1.3.2, lv2 1.18.10 and
AudioUnitSDK 1.4.0. No resolved dependency was added or changed since
1.4.31. Ooura's FFT, which the review already covers with
`licenses/Ooura.txt` for Linux and Windows, is now compiled into the
command line's response analysis on every platform, so the macOS packages
carry `licenses/Ooura.txt` too (EDGE-2; jrp's decision of 20 December
2026). The licence files are checked in every package by
`verify_artifact.py` on every candidate.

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

- Clean machine Ubuntu 22.04: [success](https://github.com/jrp2014/convolver/actions/runs/50815470187/job/157019413754)
- Clean machine Ubuntu 24.04: [success](https://github.com/jrp2014/convolver/actions/runs/50815470187/job/157019413826)
- Clean machine Debian 12: [success](https://github.com/jrp2014/convolver/actions/runs/50815470187/job/157019413965)
- Clean machine Fedora: [success](https://github.com/jrp2014/convolver/actions/runs/50815470187/job/157019413760)
- Clean machine Windows Server 2025: [success](https://github.com/jrp2014/convolver/actions/runs/50815470187/job/157019413755)
- Clean machine Windows 11 on Arm (x64 emulation): [success](https://github.com/jrp2014/convolver/actions/runs/50815470187/job/157019413801)
- Clean machine Windows Server 2025 (32-bit package): [success](https://github.com/jrp2014/convolver/actions/runs/50815470187/job/157019413770)
- Clean machine macOS 15 (Apple silicon): [success](https://github.com/jrp2014/convolver/actions/runs/50815470187/job/157019413810)
- Clean machine macOS 15 (Intel): [success](https://github.com/jrp2014/convolver/actions/runs/50815470187/job/157019413653)
- check-signed (macos-26, macos-arm64): [success](https://github.com/jrp2014/convolver/actions/runs/50815470187/job/157014714742)
- check-signed (macos-26-intel, macos-x86_64): [success](https://github.com/jrp2014/convolver/actions/runs/50815470187/job/157014714842)

## Automated checks on the tag

| Workflow | Run | Result |
| --- | --- | --- |
| Candidates | [run 50815470187](https://github.com/jrp2014/convolver/actions/runs/50815470187) | success |
| regression | [run 50815474466](https://github.com/jrp2014/convolver/actions/runs/50815474466), attempt 1 | success |
| vst3 | [run 50815479439](https://github.com/jrp2014/convolver/actions/runs/50815479439), attempt 1 | success |
| lv2 | [run 50815483531](https://github.com/jrp2014/convolver/actions/runs/50815483531), attempt 1 | success |
| au | [run 50815487629](https://github.com/jrp2014/convolver/actions/runs/50815487629), attempt 1 | success |
| fuzz | [run 50815491350](https://github.com/jrp2014/convolver/actions/runs/50815491350), attempt 1 | success |
| lint | [run 50815496235](https://github.com/jrp2014/convolver/actions/runs/50815496235), attempt 1 | success |
| workloads | [run 50815500409](https://github.com/jrp2014/convolver/actions/runs/50815500409), attempt 1 | success |

Loading responsiveness, every attempt of the candidate run's job:

- attempt 1: success

## Missing evidence

None.
