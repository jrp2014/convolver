<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Release evidence for 1.4.71, 24 December 2026

What [`packaging/evidence/1.4.71.json`](../../../packaging/evidence/1.4.71.json)
links to, drafted by `scripts/release/evidence.py` from the candidate [run 51398989188](https://github.com/jrp2014/convolver/actions/runs/51398989188)
on `v1.4.71` (commit `c7f964e9`), its tag CI and the smoke log.
Entries marked `pending` in the file wait for a person to read what this
page lists and write `passed`.

## Host smoke test

macOS 27.3.1 (26C91), arm64, Apple M5 Max;
REAPER 7.86.0_f6d0464u, GarageBand 10.4.15.
Walkthrough: core (finished).
27 automatic checks passed and 0 failed.

> **Dated record.** jrp's run of the guided smoke test,
> [`scripts/mac_smoke.sh`](../../../scripts/mac_smoke.sh) (HOST-15) as
> tagged, with `CONVOLVER_SMOKE=core` and arguments `. 51398989188`
> (previous release 1.4.53, the latest published), on the signed 1.4.71
> Mac candidates of that run, from 00:02 to about 00:30 UTC on 24
> December 2026. It is the
> [production gate](../../develop/releasing.md#production-gates)'s host
> test: each format on each architecture, on the files an installer
> installed, which count for the ZIP whose files the installer installs
> byte for byte (both installed arm64 plug-ins matched 1.4.71's). The
> core run leaves out the window walkthrough (Q1–Q8, M1–M2), which jrp's
> walkthrough of the 1.4.68 candidate had covered; since 1.4.68 the only
> Mac window change is the Audio Unit's opening size (AU-26), which G1
> shows. As for 1.4.53, the guided answers were observed with REAPER
> driven through ReaScript and a private profile, windows read through
> macOS accessibility and window captures, and levels from REAPER's
> meters and GarageBand's system output, so listening stays unverified.

All 27 automatic checks passed, the guided answers were as expected
except G1's finding below, and the script finished. The Convolver log's
"Audio fault" lines all came from `auval`, whose validations passed; no
host showed Audio fault (J1).

- **Upgrade from 1.4.53.** The published 1.4.53, installed by its own
  installer, saved a REAPER project with the echo at −3 dB (B1); the 1.4.71
  Apple silicon installer listed the existing 1.4.53 VST3, Audio Unit and
  support folder and upgraded them for jrp only (C1); the project reopened
  in 1.4.71 with its echo and Gain (E1).
- **Renders.** REAPER rendered, saved and reopened the first-use example
  with the native VST3 and under Rosetta: every comparison with
  `expected.wav` passed, the largest difference 8.94e-08 (−135.52 dB
  relative to its peak).
- **Lists, rates and formats.** The echo/repeat list followed the device
  rate at 48 and 96 kHz with the window closed (F1, F2), Mismatch was
  silent at 44.1 kHz and recovered at 48 kHz without reselecting (I1, I2),
  a wrong-rate file was refused while the echo kept playing (I3), the
  crossover's tweeter outputs were about 19 dB down on a six-channel track
  (F5), and Reservoir saved and reopened in REAPER (0.06 s, 0.80 s) and
  GarageBand (about 0.8 s, about 1.1 s with GarageBand running) (F6, G4).
- **GarageBand and Rosetta.** The Audio Unit, its version confirmed in
  Details and by the automatic check, played the echo and none when
  GarageBand bypassed it, and refused a copy in Downloads with the
  sandbox's reason while the installed example kept playing (G2, G3); the
  Intel package played in REAPER under Rosetta (H1).
- **G1: the window at another host's size.** The window opened whole at
  560 × 640 with the remembered size left out. With it, GarageBand opened
  the window at the 1469 × 982 points jrp had last given it in REAPER, a
  1473 × 1098 frame at (538, 278) on a 1728 × 1117 screen, which ran off
  the screen's right and bottom; GarageBand cannot resize it. New since
  1.4.53, which neither resized nor remembered a size. jrp chose to
  publish with it as a known limitation (24 December 2026); the release
  notes give the way out.
- **Windows, by hand, at 250% scaling** (jrp, 24 December 2026, not part
  of the script): uninstalling 1.4.68, installing the published 1.4.53 and
  running the 1.4.71 x64 setup interactively finished with no installer
  error, and REAPER's Details showed 1.4.71 (REL-54); with Echo loaded,
  Bypass toggled eight times left "Active" and "Bypassed" whole each time
  (VST3-52).

<details><summary>Guided answers</summary>

- B1. Echo on the meter (each click back 3 times, 0.3 s apart)? Gain -3 dB? Saved?: ok 1.4.53 stereo VST3 at 48000 Hz, 512 frames, private profile. ReaScript loaded preset, set Gain -3.0, measured -27.1 dBFS and three fading returns at ~0.3 s spacing. Saved with REAPER API and quit.
- C1. Installer warnings (exact text), or none: Per-user upgrade successful. Notice: Existing Convolver installations /Users/jrp/Library/Audio/Plug-Ins/VST3/Convolver.vst3 — 1.4.53 /Users/jrp/Library/Audio/Plug-Ins/Components/Convolver.component — 1.4.53 /Users/jrp/Library/Application Support/Convolver — 1.4.53 Only for me: the selected items install or update to 1.4.71 in your own Library. Copies for all users stay; to remove them, run sudo sh "/Library/Application Support/Convolver/uninstall.sh" in Terminal. All users: the selected items install or update to 1.4.71 in /Library. Then, with Move older copies in your account to the Trash, each of your own plug-ins whose version is known and no newer goes to your Trash, named with its version; a newer one, or one of unknown version, stays, and hosts keep using it. Once none of your plug-ins is left, your own tools are removed if their recorded version is no newer; files you added stay. Window > Installer Log lists what moved and what stayed.
- E1. Echo still there (falling staircase on the meter)? Gain still -3 dB? Window says 1.4.71?: ok Details Convolver 1.4.71, Active, Gain -3 dB unchanged. Reopened project peaks -27.1 dBFS, three fading 300 ms repeats as before.
- E2. Did the Gain box show Estimated's figure at once, and the level on the meter follow it? Did bypass remove the echo and bring it back?: Auto (Estimated) showed 0.8 dB on first read. Bypassed -18.1 dBFS direct clicks only, Active again -23.3 dBFS with repeats.
- F1. Each click back 3 times, a falling staircase on the meter? Window: badge Active, Sample rate 48000 Hz, Channels 2 in -> 2 out? List entry names echo-48000-stereo?: ok Three repeats at 300 ms intervals, each half the previous peak. Active 48000 Hz, 2 in to 2 out. Technical details echo-48000-stereo/filter.cfg entry 1. Using targeted window captures in screenshots/.
- F2. With the window closed, now each click back only ONCE, a quarter of a second later (a double hit on the meter)? Then open the window and Show > Details > Technical details: badge Active, Sample rate 96000 Hz? List entry names repeat-96000-stereo?: ok Device and project both 96000 Hz, editor closed. Single repeat about 250 ms later. Reopened Active, 96000 Hz, repeat-96000-stereo/filter.cfg entry 2.
- I1. At 44.1 kHz: silence on the meter, the badge Mismatch (orange), and usable rates visible before the entry names, without scrolling?: Both channels silent over 7 s. Orange Mismatch. 48000 or 96000 Hz visible above entry names without scrolling. See window-rate-mismatch-targeted.png.
- I2. Back at 48 kHz: the staircase again and the badge Active, without choosing the list again?: Active and all three fading repeats returned without reselecting.
- I3. Staircase still playing and badge Active? Does Could not load name echo-44100-stereo/filter.cfg and Still playing name echo-48000-stereo/filter.cfg from echo-48k-repeat-96k.txt? Does the red box say 'The new filter is for 44100 Hz. REAPER is running at 48000 Hz.' and suggest 'Choose a filter made for 48000 Hz.'?: Active, staircase continued. Could not load echo-44100-stereo/filter.cfg, Still playing echo-48000-stereo/filter.cfg from echo-48k-repeat-96k.txt. Both rate sentences and suggested fix exactly as prompted. See window-refused-rate-targeted.png.
- F5. Window: badge Active, Channels 2 in -> 6 out? List entry names crossover/filter.cfg? Show > Outputs: Out 1 to Out 6, with no 5.1 speaker names? Six meter bars moving, with bars 3 and 6 (the tweeters) clearly lower, about 19 dB?: Active 2 in to 6 out, crossover/filter.cfg. Out 1 to Out 6 without speaker names. All six REAPER meters measured via API, peaks -24.2, -23.5, -42.7, -24.8, -24.1, -43.2 dBFS. 3 and 6 about 19 dB lower.
- F6. Reservoir (Try an Example): after each click a long, dark wash that keeps ringing, before and after reopening?  Window after reopening: reservoir.txt, badge Active? Did saving and opening each take a few seconds at most (say how long)?: Reservoir sustained between clicks before and after reopening. REAPER peak traces matched closely, including -38 dBFS at 2.5 s. Measured decay rather than subjective tone. Reopened reservoir.txt Active. Save 0.06 s, open 0.80 s via REAPER API.
- G1. Does the window say No filter loaded and Show > Details say 1.4.71?: No filter loaded. Details 1.4.71. First open inherited REAPER dimensions 1469 x 982 from response-view.txt. Host frame 1473 x 1098 at (538,278) on 1728 x 1117 display extended off right and bottom. With saved width/height temporarily omitted, reopened at 560 x 640 (564 x 756 including GarageBand frame), all visible. See garageband-G1-first.png and garageband-G1-default.png.
- G2. Window: badge Loaded, Sample rate 44100 Hz? Each click back 3 times, a falling staircase on the meter, and none when bypassed?: ok Loaded, 44100 Hz. System output first click amplitudes 1976, 985, 491, 245 at 300 ms intervals. Host bypass gave direct clicks only.
- G3. Does Could not load identify the copy in Downloads and Still playing the installed example? Does the red box say macOS prevents this Audio Unit from reading Downloads and suggest copying the folder to Music/Convolver? Badge still Loaded and each click back 3 times on the meter? Open Technical details and record the reason under Failed load details.: Could not load Downloads/…/echo-44100-stereo/filter.cfg. Still playing Convolver/examples/echo-44100-stereo/filter.cfg. Loaded, three fading echoes verified on output. Red box explained Downloads restriction and copying whole folder to Music/Convolver. Failed load details: filter.cfg: cannot read this file. Cause: The host runs plug-ins in Apple's Audio Unit hosting process, which macOS never lets read the Downloads folder, even for a file chosen in the window (Operation not permitted).
- G4. Reservoir: after each click a long, dark wash that keeps ringing, before and after reopening?  Window after reopening: reservoir.txt, badge Loaded? Did saving and opening each take a few seconds at most (say how long)?: Reservoir ringing sustained between clicks before and after reopening, verified by system output peaks, not subjective tone. reservoir.txt Loaded, 44100 Hz. About 0.8 s to saved title. About 6.3 s including GarageBand startup, then 1.1 s to open via File > Open with GarageBand running.
- H1. REAPER's Kind is Intel? Details says 1.4.71, badge Loaded, Sample rate 48000 Hz? Echo staircase on the meter, gone when bypassed?: ok REAPER X86-64 (translated) verified by sample. AU Details 1.4.71 Loaded 48000 Hz. Three repeats falling by 6 dB each, -24.1 dBFS peak. Host bypass direct clicks only at -18.1 dBFS.
- J1. Did Convolver's window or Status show Audio fault (orange) at any point? If so, in which part.: No Audio fault observed in any host window or Status. The orange I1 was Mismatch. Restored the backed-up Convolver view preferences after the default-size check. Both installed arm64 plug-ins match 1.4.71. Screen captures made by window ID in screenshots/ instead of interactive picker.

</details>

### Files

| File | SHA-256 |
| --- | --- |
| `Convolver-1.4.71-linux-x86_64.zip` | `813dc1030bd01dd52df659d0a60245a03afffc197c9e3b4a45ddb9d339301565` |
| `Convolver-1.4.71-macos-arm64.pkg` | `ca87ab48170c65716f78ae7534fe3f9970c54a04484f8d979062025d4ac4f586` |
| `Convolver-1.4.71-macos-arm64.zip` | `9162bd9ab2c69288180ad532fd6718f8d2aa9dbad5c1804be331dd966ef791ca` |
| `Convolver-1.4.71-macos-x86_64.pkg` | `06e6adcca27cf65790970c267e4bec25e31ad9fe87dc8acad1d5f7d5f9c6af1d` |
| `Convolver-1.4.71-macos-x86_64.zip` | `74c7658ff20e2f37b206dcdba8bb61090825513405fa289e9a7e3307cc6eaec4` |
| `Convolver-1.4.71-windows-x86-unsigned-setup.exe` | `b0053f7a48641fd79870cbab01e41b999413195fe0f1a2b16554f83e4b00fd82` |
| `Convolver-1.4.71-windows-x86.zip` | `e88a725165a5cf55e08c2806c2b9d96c4dd5447aaaa843955156c46e1ebbed9a` |
| `Convolver-1.4.71-windows-x86_64-unsigned-setup.exe` | `0303ba238f1d742d82f8a9fb80674a6fd82dc55d83859735b1e2f0348216cc13` |
| `Convolver-1.4.71-windows-x86_64.zip` | `693e67f000f3e29b35c7f48445860729f64f24402eaa6160c861dbf7a63a8dfb` |
| `Convolver-source.tar.gz` | `d15008ac022076f44443ed321427d0f2e7e72a8d9624eb35977822c85f54cf60` |
| `linux-x86_64-artifact-manifest.json` | `bc11b67b9742ca2dae844ffad85abb1bc2c44ec010e2f174ff5323b6384e864d` |
| `macos-arm64-artifact-manifest.json` | `ef60eb4aa548c43424c8bee7a9786afbf49670595291215337eaa7fb58c60724` |
| `macos-x86_64-artifact-manifest.json` | `35c56ddc1c34b98863fde6e1207b46a0b6e6d8ba6c06f96bf2802eb72cf159e5` |
| `windows-x86-artifact-manifest.json` | `6037d0d2864e246bb1c7c9bc5ecd0a4d51565a7777e991b16aa3ef925d7e11cf` |
| `windows-x86_64-artifact-manifest.json` | `cf7da9c28281e49d1d86ff04248d8eba57d3c357aa839a418ce41f134da91111` |

## Dependency recheck

Against jrp's signed-off [licence review of 0.22.87](2026-12-05-licence-review.md),
as for every release since 1.2.7. The tag's release run resolved the same
versions as 1.4.53's, each its newest formal release: VST 3 SDK 3.8.1
(`v3.8.1_build_84`), libsndfile 1.2.2, PFFFT 1.3.2, lv2 1.18.10 and
AudioUnitSDK 1.4.0. No resolved dependency was added or changed since
1.4.53. The Windows packages now import `UIAutomationCore.dll`, a part of
Windows listed among the release policy's system libraries, which ships
nothing. The licence files are checked in every package by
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

- Clean machine Ubuntu 22.04: [success](https://github.com/jrp2014/convolver/actions/runs/51398989188/job/159046975870)
- Clean machine Ubuntu 24.04: [success](https://github.com/jrp2014/convolver/actions/runs/51398989188/job/159046975788)
- Clean machine Debian 12: [success](https://github.com/jrp2014/convolver/actions/runs/51398989188/job/159046975823)
- Clean machine Fedora: [success](https://github.com/jrp2014/convolver/actions/runs/51398989188/job/159046975862)
- Clean machine Windows Server 2025: [success](https://github.com/jrp2014/convolver/actions/runs/51398989188/job/159046975711)
- Clean machine Windows 11 on Arm (x64 emulation): [success](https://github.com/jrp2014/convolver/actions/runs/51398989188/job/159046976013)
- Clean machine Windows Server 2025 (32-bit package): [success](https://github.com/jrp2014/convolver/actions/runs/51398989188/job/159046975809)
- Clean machine macOS 15 (Apple silicon): [success](https://github.com/jrp2014/convolver/actions/runs/51398989188/job/159046975784)
- Clean machine macOS 15 (Intel): [success](https://github.com/jrp2014/convolver/actions/runs/51398989188/job/159046975932)
- check-signed (macos-26-intel, macos-x86_64): [success](https://github.com/jrp2014/convolver/actions/runs/51398989188/job/159044871965)
- check-signed (macos-26, macos-arm64): [success](https://github.com/jrp2014/convolver/actions/runs/51398989188/job/159044871978)

## Automated checks on the tag

| Workflow | Run | Result |
| --- | --- | --- |
| Candidates | [run 51398989188](https://github.com/jrp2014/convolver/actions/runs/51398989188) | success |
| regression | [run 51398993766](https://github.com/jrp2014/convolver/actions/runs/51398993766), attempt 1 | success |
| vst3 | [run 51404761832](https://github.com/jrp2014/convolver/actions/runs/51404761832), attempt 1 | success |
| lv2 | [run 51399003485](https://github.com/jrp2014/convolver/actions/runs/51399003485), attempt 1 | success |
| au | [run 51399007678](https://github.com/jrp2014/convolver/actions/runs/51399007678), attempt 1 | success |
| fuzz | [run 51399011764](https://github.com/jrp2014/convolver/actions/runs/51399011764), attempt 1 | success |
| lint | [run 51399016371](https://github.com/jrp2014/convolver/actions/runs/51399016371), attempt 1 | success |
| workloads | [run 51399020831](https://github.com/jrp2014/convolver/actions/runs/51399020831), attempt 1 | success |

The first vst3 run on the tag, [run 51398999476](https://github.com/jrp2014/convolver/actions/runs/51398999476),
failed in one job, `vst3 (windows-latest, AUTO, Win32)`: VSTHost wrote no
Convolver log and reported no session within 45 seconds, so the plug-in
never loaded. It was the first such failure in 60 vst3 runs, the same job
passed in the overnight run an hour earlier on the same code, and the run
above, started again on the tag, passed in full.

Loading responsiveness, every attempt of the candidate run's job:

- attempt 1: success

## Missing evidence

None.
