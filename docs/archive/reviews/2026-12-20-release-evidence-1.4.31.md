<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Release evidence for 1.4.31, 20 December 2026

What [`packaging/evidence/1.4.31.json`](../../../packaging/evidence/1.4.31.json)
links to, drafted by `scripts/release/evidence.py` from the candidate [run 50648399774](https://github.com/jrp2014/convolver/actions/runs/50648399774)
on `v1.4.31` (commit `ba0b49c6`), its tag CI and the smoke log.
Entries marked `pending` in the file wait for a person to read what this
page lists and write `passed`.

## Host smoke test

macOS 27.3 (26C62), arm64, Apple M5 Max;
REAPER 7.86.0_f6d0464u, GarageBand 10.4.15.
40 automatic checks passed and 0 failed.

> **Dated record.** jrp's run of the guided smoke test,
> [`scripts/mac_smoke.sh`](../../../scripts/mac_smoke.sh) (HOST-15) as
> tagged, with arguments `. 50648399774` (previous release 1.4.14, the
> latest published), on the signed 1.4.31 Mac candidates of that run, from
> 17:04 to 17:39 UTC on 20 December 2026. It is the
> [production gate](../../develop/releasing.md#production-gates)'s host
> test: each format on each architecture, on the files an installer
> installed, which count for the ZIP whose files the installer installs
> byte for byte. The logs stay with his release evidence. As for 1.4.14,
> the guided answers were observed with REAPER driven through ReaScript and
> a private profile, macOS automation and short loopback recordings of the
> Mac's output of the script's synthetic audio; audio results come from
> renders, meters and recordings, so listening stays unverified.

All 40 automatic checks passed, all 19 guided answers were as expected and
the script exited 0. The 39 "Audio fault" lines in the Convolver log all
came from `auval`, whose validations passed; no host showed Audio fault.

- **Upgrade from 1.4.14.** The published 1.4.14, installed by its own
  installer, saved a REAPER project with the echo at −3 dB (B1); the 1.4.31
  Apple silicon installer listed the existing 1.4.14 VST3, Audio Unit and
  support folder and upgraded them for jrp only, with no other warning
  (C1); the project reopened in 1.4.31 with its echo and Gain (E1).
- **Renders.** Three native VST3 runs of REAPER from one command, the first
  under `auval`'s load, and one under Rosetta, rendered, saved and reopened
  the first-use example: all eight comparisons with `expected.wav` passed,
  the largest difference 8.94e-08 (−135.52 dB relative to its peak).
- **Lists and formats.** The echo/repeat list followed the device rate at 48
  and 96 kHz with the window closed and after reopening without its files
  (F2, F3); the installed `formats.txt` chose its entry at both rates and
  the crossover on a six-channel track (F4, F5); Reservoir saved and
  reopened in REAPER (0.112 s, about 2 s) and GarageBand (about 0.8 s and
  1 s) (F6, G4).
- **GarageBand and Rosetta.** The Audio Unit played the echo and none when
  GarageBand bypassed it, and refused a copy in Downloads while the
  installed example kept playing (G2, G3); the Intel package played in
  REAPER under Rosetta (macOS `sample` reported X86-64, translated) (H1).
- **Corner cases.** No entry for 44.1 kHz showed Mismatch and silence, and
  48 kHz played again without choosing the list (I1, I2); a 44.1 kHz file
  was refused while the list's 48 kHz entry played (I3).
- **First real-host look at the rearranged window (PLUG-102).** Not
  failures of the gate, but noted for follow-up: Speakers names the
  crossover's six outputs as surround positions although its `.cfg`
  declares no speaker labels (F5); host bypass in GarageBand and REAPER
  leaves the badge at Active (G2, H1); the Mismatch box and Technical
  details stop at the window's bottom with no clear scroll cue, and the
  rate under the warning reads like the host's (I1); "Reset Peaks" was not
  self-explanatory (jrp, 20 December 2026); and the Auto (Estimated) Gain
  figure appears just after the mode changes, under half a second after the choice, and is faint (E2).

<details><summary>Guided answers</summary>

- B1. Echo on the meter (each click back 3 times, 0.3 s apart)? Gain -3 dB? Saved?: Yes. REAPER 7.86 VST3 at 48000 Hz, 512 frames, MacBook Pro mic and speakers. Imported the packaged 48 kHz echo .vstpreset and set Gain to -3 dB. First click and returns 0.04425, 0.02212, 0.01106, 0.00553 at 0.30 s intervals. Saved saved-with-1.4.14.rpp and quit. Initial file-picker automation selected a prior .cfg in error, then verified the correct preset path before importing.
- C1. Installer warnings (exact text), or none: No macOS warning. Installer showed 'Existing Convolver installations' listing VST3, Audio Unit and support 1.4.14. Saved the full wording in installer-notice.txt. Selected Install for me only, confirmed home folder, kept all items, installation completed successfully. Saved mac-installer-destination.jpg with a native window capture in place of the interactive picker.
- E1. Echo still there (falling staircase on the meter)? Gain still -3 dB? Window says 1.4.31?: Yes. Version 1.4.31 visible via Show > Details. Speakers view Active, echo-48000-stereo, 48000 Hz, Gain -3 dB. The 0.30 s staircase was preserved with matching -27.1 dBFS peak.
- E2. Did the Gain box show Estimated's figure at once, and the level on the meter follow it? Did bypass remove the echo and bring it back?: Auto (Estimated) reached 0.8 dB by the next refresh. A small visible lag: on rechecking, mode showed Auto but Gain still -3 at 399 ms from initiating the selection and 0.8 at 440 ms. Low-contrast grey value. Peak rose to -23.3 dBFS. Bypass removed the returns (-18.1 dBFS) and turning it off restored them.
- F1. Each click back 3 times, a falling staircase on the meter? Window: badge Active, Sample rate 48000 Hz, Channels 2 in -> 2 out? List entry names echo-48000-stereo?: Yes. 48000 Hz Active, 2 in to 2 out, Technical details under Show > Details identifies echo-48000-stereo/filter.cfg (1 of 2). 0.0625/0.03125/0.01562/0.007812 at 0.30 s intervals. Both Speakers rows active in separate window-reaper-stereo.jpg capture.
- F2. With the window closed, now each click back only ONCE, a quarter of a second later (a double hit on the meter)? Then open the window: badge Active, Sample rate 96000 Hz? List entry names repeat-96000-stereo?: Yes. With editor closed and project and actual device both 96000 Hz, one repeat per click about 0.25 s later. Reopened Active, 96000 Hz, repeat-96000-stereo/filter.cfg, entry 2 of 2. Changing the project rate alone initially kept the device and filter at 48000 Hz until the requested device rate was applied.
- F3. Without the list's files: the double hit at 96 kHz, then the staircase at 48 kHz? Any message about missing files?: Yes. Quit and reopened at 96 kHz while the list folder was moved away. Meter showed a double hit about 0.25 s apart. At 48 kHz all three returns came back 0.30 s apart. Active, entry 1, Filter source the project or preset. No missing-file warning.
- F4. At 48 kHz: List entry names stereo/filter.cfg, Sample rate 48000 Hz; at 96 kHz: stereo-96000.cfg and 96000 Hz? (This filter is a short room, so read the window rather than listen.): Yes. Installed formats.txt Active at both rates. Details > Technical details showed stereo/filter.cfg (2 of 3, 3001 taps) at 48000 Hz and stereo-96000.cfg (1 of 3, 6001 taps) at 96000 Hz. Both 62.5 ms, stereo, nonzero levels.
- F5. Window: badge Active, Channels 2 in -> 6 out? List entry names crossover/filter.cfg? Six meter bars moving, with bars 3 and 6 (the tweeters) clearly lower, about 19 dB?: Yes. Active 48000 Hz, 2 in -> 6 out, crossover/filter.cfg entry 3 of 3. REAPER Track > Meters > Multichannel peaks and plug-in showed -24.2, -23.5, -42.7, -24.8, -24.1, -43.2 dBFS. Tweeters 3 and 6 about 19 dB lower. UX concern: Speakers labels 3 Front centre and 6 Back right, 4 Subwoofer. Those are surround positions, not the crossover driver roles. See window-six-outputs.jpg.
- F6. Reservoir (Try an Example): after each click a long, dark wash that keeps ringing, before and after reopening? Window after reopening: reservoir.txt, badge Active? Did saving and opening each take a few seconds at most (say how long)?: Yes. Long ringing wash after each click in both 10 s passes (system output and live meter). Active reservoir.txt, 30.00 s, 48000 Hz on reopening. REAPER save copy 0.112 s for 95490609 bytes, fresh process to loaded filter ~2 s. Automation temporarily lost access to the quit dialogue after the first save. Verified REAPER exited before relaunch.
- G1. Does the window say 1.4.31 and No filter loaded?: Yes. New GarageBand stereo track, No Input, monitoring and metronome off. MacBook Pro Speakers and Microphone selected. Copied just the current test WAV region from a temporary source project to bar 1 in an empty project, inserted a fresh AU. No filter loaded, No filter badge. Show > Details confirms 1.4.31 Audio Unit #1, 44100 Hz, 2 in -> 2 out. Version hidden in default view.
- G2. Window: badge Active, Sample rate 44100 Hz? Each click back 3 times, a falling staircase on the meter, and none when bypassed?: Yes. Active, 44100 Hz. Measured system output at 1.05, 1.35, 1.65 and 1.95 s, peaks 2045/1021/510/255, then the same staircase per click. With the GarageBand header power off, one dry click per second and no returns. UX: grey power icon and dry sound, yet the plug-in still says Active. Bypass restored.
- G3. Does Could not load identify the copy in Downloads and Still playing the installed example? Does the red box say macOS prevents this Audio Unit from reading Downloads and suggest copying the folder to Music/Convolver? Badge still Active and each click back 3 times on the meter? Open Technical details and record the reason under Failed load details.: Yes. Could not load “Downloads/…/echo-44100-stereo/filter.cfg”. Still playing “Convolver/examples/echo-44100-stereo/filter.cfg”. Red box explains macOS prevents this Audio Unit from reading Downloads and says to copy the whole folder including audio files to Music/Convolver and choose the copy. Active with three returns still present (2046/1022/511/255 at 300 ms intervals). Details > Technical details > Failed load details reads “filter.cfg: cannot read this file. The filter “filter.cfg” from /Users/jrp/Library/Application Support/Convolver/examples/echo-44100-stereo keeps playing.” Banner clearer than technical reason.
- G4. Reservoir: after each click a long, dark wash that keeps ringing, before and after reopening? Window after reopening: reservoir.txt, badge Active? Did saving and opening each take a few seconds at most (say how long)?: Yes. Long wash heard before and after (over 10 s each). Active reservoir.txt 44100 Hz 2 in -> 2 out 30.00 s after relaunch. ~0.8 s from Save to project title (177 MiB on disk). Launched 17:32:09 and fresh AU process 95347 reported restored filter at 17:32:10, ~1 s. No warning carried over from G3.
- H1. REAPER's Kind is Intel? Window says 1.4.31, badge Active, Sample rate 48000 Hz? Echo staircase on the meter, gone when bypassed?: Yes. Used macOS sample on the live REAPER 7.86 process 95662 instead of Activity Monitor. X86-64 (translated), same Rosetta wrapper with the private smoke profile. Details 1.4.31 Audio Unit, Active 48000 Hz 2 in -> 2 out at 512 frames. -24.1 dBFS, three returns 0.30 s apart. Host bypass gave -18.1 dBFS with no returns, although the AU badge stayed Active even with BYPASSED in the title (also seen in GarageBand). Quit without saving.
- I1. At 44.1 kHz: silence on the meter, the badge Mismatch (orange), and a message naming the list's entries and the rates that would play one?: Yes, with a visibility issue. Confirmed 48 kHz staircase after device apply, then 44100 Hz on both project and device. Both channels silent for 7 s, orange Mismatch. Echo at 48000 and repeat at 96000 named, but the second filename breaks at the slash and its rate is below the fold with no obvious scroll cue. Scrolling exposes the last line. The unlabelled 48000 Hz under the warning is easy to read as the host rate.
- I2. Back at 48 kHz: the staircase again and the badge Active, without choosing the list again?: Yes. Active echo-48k-repeat-96k.txt at 48000 Hz without reselecting. Meter 0.0625, 0.03125, 0.01562, 0.007812 at 0.95/1.25/1.55/1.85 seconds.
- I3. Staircase still playing and badge Active? Does Could not load name echo-44100-stereo/filter.cfg and Still playing name echo-48000-stereo/filter.cfg from echo-48k-repeat-96k.txt? Does the red box say 'The new filter is for 44100 Hz. REAPER is running at 48000 Hz.' and suggest 'Choose a filter made for 48000 Hz.'?: Yes. Chose 44.1 kHz file during playback. Active, live output, then confirmed 0.0625/0.03125/0.01562/0.007812 on a second 7 s pass. “Could not load” echo-44100-stereo/filter.cfg and “Still playing” echo-48000-stereo/filter.cfg from echo-48k-repeat-96k.txt. Exact expected rate and fix wording. Both roles easy to read. Window capture saved as screenshots/window-refused-rate.jpg with the Mac window capture tool.
- J1. Did Convolver's window or Status show Audio fault (orange) at any point? If so, in which part.: No orange Audio fault in the window or Status during the walkthrough. Expected orange Mismatch in I1. All three interactive screenshot prompts were replaced with direct Mac window captures under screenshots/ (JPEG).

</details>

### Files

| File | SHA-256 |
| --- | --- |
| `Convolver-1.4.31-linux-x86_64.zip` | `b50eeea6c87c8881d33c54c21b06564f5bf1f74ae5784ac99685b520926add11` |
| `Convolver-1.4.31-macos-arm64.pkg` | `477e19669ccfe3b915d8860a87280fa689fb32bf61ffceddab22e5020a2fcc63` |
| `Convolver-1.4.31-macos-arm64.zip` | `64459a30619555dbb45b159c41064671ddea97b7b3e1705e0687c1e3b947277a` |
| `Convolver-1.4.31-macos-x86_64.pkg` | `995653ec619e1a438364948540fc53b736bf48e520e63d2b3b271747a3c0db81` |
| `Convolver-1.4.31-macos-x86_64.zip` | `8672151bd6a72d2d66ee2b0bf77ab56528ab5af5b892286ee7039f4f8ac70cc5` |
| `Convolver-1.4.31-windows-x86-unsigned-setup.exe` | `7df3e7826a2db45126a5c74e635e10303fae7f3c911d44caeae9033e46e6b81e` |
| `Convolver-1.4.31-windows-x86.zip` | `a3c0b15503a1a956745bfeca3fa189cbc4227c557f3b6bbeec299cb5590d1f8c` |
| `Convolver-1.4.31-windows-x86_64-unsigned-setup.exe` | `3fd56318927e1837a7f234422829cfec557f34d79bdbbfb0834be5be403ea942` |
| `Convolver-1.4.31-windows-x86_64.zip` | `da1c613f9fe42fc6ef48c4b47de5bc6857f34f334c445fb4cac69cbb78db5cf9` |
| `Convolver-source.tar.gz` | `01da9ac7d6e77dc720c5298dc87fa1abbd6f305166ca5ece4fab55d84552fd5f` |
| `linux-x86_64-artifact-manifest.json` | `040e3a0580ee96816e9f03e0d6cee8a33febfd6aa9ab3c8a5be81e7907902fd8` |
| `macos-arm64-artifact-manifest.json` | `be4534d969f70c4518f4c50696ddf86a7d8602fb22011c80a0cf375f9c578efc` |
| `macos-x86_64-artifact-manifest.json` | `cff1a81041db98080a1138a547abcbcf5b84410d1b93d7d39fcc828211d67478` |
| `windows-x86-artifact-manifest.json` | `f52ab0010dad3b525889f8f7159904b46eba4fe6576daab0678c68c4dfb57cf1` |
| `windows-x86_64-artifact-manifest.json` | `0a2aacaf9f91c1910ec6665b1e1df8818bb2a7e7dfbe709c5c0e0588d54a8ef4` |

## Dependency recheck

Against jrp's signed-off [licence review of 0.22.87](2026-12-05-licence-review.md),
as for every release since 1.2.7. The tag's release run resolved the same
versions as 1.4.14's, each its newest formal release: VST 3 SDK 3.8.1
(`v3.8.1_build_84`), libsndfile 1.2.2, PFFFT 1.3.2, lv2 1.18.10 and
AudioUnitSDK 1.4.0. No shipped dependency was added or changed since
1.4.14; `convolver-stream` (EDGE-21), new since then, is built only from
source and is in no package. The licence files the review asked for are
checked in every package by `verify_artifact.py` on every candidate.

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

- Clean machine Ubuntu 22.04: [success](https://github.com/jrp2014/convolver/actions/runs/50648399774/job/156296396683)
- Clean machine Ubuntu 24.04: [success](https://github.com/jrp2014/convolver/actions/runs/50648399774/job/156296396710)
- Clean machine Debian 12: [success](https://github.com/jrp2014/convolver/actions/runs/50648399774/job/156296396669)
- Clean machine Fedora: [success](https://github.com/jrp2014/convolver/actions/runs/50648399774/job/156296396640)
- Clean machine Windows Server 2025: [success](https://github.com/jrp2014/convolver/actions/runs/50648399774/job/156296396646)
- Clean machine Windows 11 on Arm (x64 emulation): [success](https://github.com/jrp2014/convolver/actions/runs/50648399774/job/156296396685)
- Clean machine Windows Server 2025 (32-bit package): [success](https://github.com/jrp2014/convolver/actions/runs/50648399774/job/156296396670)
- Clean machine macOS 15 (Apple silicon): [success](https://github.com/jrp2014/convolver/actions/runs/50648399774/job/156296396665)
- Clean machine macOS 15 (Intel): [success](https://github.com/jrp2014/convolver/actions/runs/50648399774/job/156296396723)
- check-signed (macos-26-intel, macos-x86_64): [success](https://github.com/jrp2014/convolver/actions/runs/50648399774/job/156295210081)
- check-signed (macos-26, macos-arm64): [success](https://github.com/jrp2014/convolver/actions/runs/50648399774/job/156295210099)

## Automated checks on the tag

| Workflow | Run | Result |
| --- | --- | --- |
| Candidates | [run 50648399774](https://github.com/jrp2014/convolver/actions/runs/50648399774) | success |
| regression | [run 50648402802](https://github.com/jrp2014/convolver/actions/runs/50648402802), attempt 1 | success |
| vst3 | [run 50648405370](https://github.com/jrp2014/convolver/actions/runs/50648405370), attempt 1 | success |
| lv2 | [run 50648407996](https://github.com/jrp2014/convolver/actions/runs/50648407996), attempt 1 | success |
| au | [run 50648410828](https://github.com/jrp2014/convolver/actions/runs/50648410828), attempt 1 | success |
| fuzz | [run 50648413252](https://github.com/jrp2014/convolver/actions/runs/50648413252), attempt 1 | success |
| lint | [run 50648415864](https://github.com/jrp2014/convolver/actions/runs/50648415864), attempt 1 | success |
| workloads | [run 50648418836](https://github.com/jrp2014/convolver/actions/runs/50648418836), attempt 1 | success |

Loading responsiveness, every attempt of the candidate run's job:

- attempt 1: success

## Missing evidence

None.
