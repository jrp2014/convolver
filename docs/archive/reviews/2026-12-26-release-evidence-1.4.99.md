<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Release evidence for 1.4.99, 26 December 2026

What [`packaging/evidence/1.4.99.json`](../../../packaging/evidence/1.4.99.json)
links to, drafted by `scripts/release/evidence.py` from the candidate [run 51964578528](https://github.com/jrp2014/convolver/actions/runs/51964578528)
on `v1.4.99` (commit `0203ef7c`), its tag CI and the smoke log.
The host entries and the licence recheck were read against this page and
marked `passed`.

## Host smoke test

macOS 27.3.1 (26C91), arm64, Apple M5 Max;
REAPER 7.86.0_f6d0464u, GarageBand 10.4.15.
Walkthrough: extended (finished).
31 automatic checks passed and 0 failed.

> **Dated record.** jrp's run of the guided smoke test,
> [`scripts/mac_smoke.sh`](../../../scripts/mac_smoke.sh) (HOST-15) as
> tagged, with `CONVOLVER_SMOKE=extended` and arguments `. 51964578528`
> (previous release 1.4.71, the latest full release), on the signed 1.4.99
> Mac candidates of that run, from 18:52 to about 19:56 UTC on 26
> December 2026. It is the
> [production gate](../../develop/releasing.md#production-gates)'s host
> test: each format on each architecture, on the files an installer
> installed, which count for the ZIP whose files the installer installs
> byte for byte. As for 1.4.71, much of it was observed by automation:
> REAPER driven through its API and a private profile, windows read through
> macOS accessibility and remote control, and levels from REAPER's meters
> and GarageBand's system output, so listening stays unverified.

All 31 automatic checks passed. Of the 61 guided answers, 52 were ok, nine
were skipped and none failed, and the script finished. The Convolver log's
"Audio fault" lines all came from `auval`, whose scored validation, of the
Intel Audio Unit, passed; no host showed Audio fault (J1).

- **Upgrade from 1.4.71.** The published 1.4.71, installed by its own
  installer, saved a REAPER project with the echo at −3 dB (B1); the 1.4.99
  Apple silicon installer named the three existing 1.4.71 items and upgraded
  them for jrp only (C1); the project reopened in 1.4.99 with its echo and
  Gain (E1).
- **Renders.** REAPER rendered, saved and reopened the first-use example
  three times with the native VST3 and once under Rosetta: every comparison
  with `expected.wav` passed, the largest difference 8.94e-08 (−135.52 dB
  relative to its peak).
- **Lists, rates and formats.** The echo/repeat list followed the device
  rate at 48 and 96 kHz with the window closed (F1, F2) and played from the
  project with its files moved away (F3); Mismatch was silent at 44.1 kHz
  and recovered at 48 kHz without reselecting (I1, I2); a wrong-rate file
  was refused while the echo kept playing (I3); the installed `formats.txt`
  chose its 48 and 96 kHz stereo entries (F4), and on a six-channel track
  its crossover, whose tweeter outputs were about 19 dB down (F5).
- **The window.** Gain's Return, Escape, close and reopen steps passed in
  both hosts, with the second Escape and Undo in REAPER (Q4, PLUG-115); a
  nearly full-screen window reopened whole in REAPER, also after a restart
  (PLUG-120), and GarageBand opened its own at the first size (G1, AU-28).
- **GarageBand and Rosetta.** The Audio Unit, its version confirmed in
  Details and by the automatic check, played the echo and none when
  GarageBand bypassed it, and refused a copy in Downloads while the
  installed example kept playing (G2, G3). The Intel VST3 and Audio Unit
  both played the echo in REAPER under Rosetta (H1, H2).
- **Extra check: Response's cursor** (PLUG-126). In REAPER, with the native
  VST3 and the Intel Audio Unit, fast drags past either end of the plot
  reached 20.1 Hz and 20 kHz, as Home and End do. In GarageBand remote
  pointer input did not reach the window reliably, so only Home and End
  were seen to work there.
- **Reservoir** (F6, G4). It played its long tail before and after saving
  and reopening in both hosts: saved in 0.06 s and opened in 0.51 s in
  REAPER, about 1.2 s and 4.3 s (from a cold start) in GarageBand.

What this run left open:

- **F6, skipped.** Command-W pressed at once after choosing Reservoir in
  REAPER closed the window, which reopened on Echo. The Convolver log holds
  no request for that choice: its numbers go from 5 (Echo) straight to 6
  (Reservoir chosen again), and a refused load is numbered too. A choice
  made while the window is open is loaded or refused, and numbered, before
  the menu action returns (`fileChosen:` in
  `plugins/editor/mac/diagnostic_view.mm`), so this one never reached the
  plug-in. Either the key press ended the menu first, or the action ran
  after the window had gone, when it only beeps; which is not known. Echo
  went on playing, the reopened window said so, and choosing Reservoir again
  worked. Nothing froze and no stale plot showed, but closing the window
  *during* an analysis (PLUG-126) was not observed in either host.
- **Skipped in both hosts:** the window near the bottom of the screen (Q3),
  every focus stop and Space key (Q5), the window's size and corner (Q6/Q7:
  dragging it in REAPER; GarageBand's window has a fixed size) and
  VoiceOver (M1). The parts of each that were seen are in the
  answers. REAPER closing during Q5 was jrp's doing, not a crash.
- **Dark** (M2) read well in REAPER; no pictures were kept.

### Windows by hand

jrp's six checks on the same evening, in x64 REAPER 7.86 on Windows 11 Pro
for Workstations 26H2 (26300.10251) in an Arm virtual machine, at 200%
scaling, with the setup and the separate Doctor of that candidate run. All
six passed:

- **Upgrade from 1.4.80.** With REAPER running, setup stopped, named the
  VST3 file in use and changed nothing: the installed file kept its
  SHA-256 and the open instance went on playing Echo. Run again with REAPER
  gone, it installed 1.4.99 (REL-55). REAPER, still running 1.4.80, had not
  closed normally in time and was ended by hand; why was not looked into.
- **Response.** The words of Echo's Largest cut (−9.9 dB at 21.7 Hz) left
  the mark's ring clear (PLUG-127).
- **Keyboard.** With Ping-pong's two speakers in the legend, Tab and
  Shift-Tab reached both, and Space chose each and kept the focus on it
  (PLUG-125).
- **Typed Gain.** −12, typed and followed by a click on the finding's text,
  was applied (PLUG-127).
- **High contrast.** Turning the Night sky theme on and off with a refusal
  showing changed the colours at once, and the refusal stayed readable
  (PLUG-127).
- **Convolver Doctor.** The installed x64 and the separate 32-bit program
  read clearly, reported that nothing needs attention, and named neither
  the account nor its folder (DIAG-51).

Narrator, a second Windows host and the 32-bit package in a host were left
out.

Candidate 1.4.99 (`0203ef7c0ad2`), upgrade from 1.4.71.

### Installed versions

- B.vst3: 1.4.71 (pass)
- C.vst3: 1.4.99 (pass)
- C.au: 1.4.99 (pass)
- H.vst3: 1.4.99 (pass)
- H.au: 1.4.99 (pass)

### Gain and Escape (Q4)

- REAPER Return: **ok**
- REAPER Escape: **ok**
- REAPER second Escape: **ok**
- REAPER Undo: **ok**
- REAPER close and reopen: **ok**
- GarageBand Return: **ok**
- GarageBand Escape: **ok**
- GarageBand close and reopen: **ok**

<details><summary>Guided answers</summary>

- B1. Echo on the meter (each click back 3 times, 0.3 s apart)? **ok** REAPER 7.86 private profile, stereo 48000 Hz 512 frames. Packaged preset via REAPER API. Peaks 0.04425, 0.02212, 0.01106, 0.005531 at 0.3 s spacing.
- B1.window. Gain -3 dB, and the project saved? **ok** Manual -3 on box and slider, saved via Main_SaveProjectEx and verified RPP on disk.
- C1. Installed without a warning? If not, fail with its exact words. **ok** Existing installations notice correctly named all three 1.4.71 items. Install for me only, default components, successful without further warnings.
- E1.version. Details says Convolver 1.4.99? **ok** Details Convolver 1.4.99 VST3 in REAPER.
- E1. Echo still there (falling staircase on the meter)? **ok** 7 s staircase peaks 0.04425 0.02212 0.01106 0.005531.
- E1.window. Gain still -3 dB? **ok** Manual -3 in box and slider.
- E2. Did the Gain box show Estimated's figure at once, and the level on the meter follow it? Did bypass remove the echo and bring it back? **ok** Auto displayed 0.8 dB after a brief update (first accessibility read still -3). Meter repeat rose from 0.02212 to 0.03410, bypass dry 0.125 then four wet peaks again 0.06820 to 0.008525.
- F1. Each click back 3 times, a falling staircase on the meter? **ok** 0.0625 to 0.0078125 in four steps, 0.30 s apart.
- F1.rate. Sample rate 48000 Hz? **ok** 48000 Hz in host and Details.
- F1.window. Badge Active, Channels 2 in -> 2 out, List entry names echo-48000-stereo? **ok** Active, 2 in to 2 out, echo-48000-stereo/filter.cfg entry 1 of 2.
- F2. With the window closed, each click back only ONCE, a quarter of a second later (a double hit on the meter)? **ok** FX closed. Actual 96 kHz double hit 0.06319 then 0.03159 about 0.25 s later.
- F2.rate. Sample rate 96000 Hz? **ok** Set both project and device. Confirmed 96000 Hz in host and Technical details.
- F2.window. Badge Active, List entry names repeat-96000-stereo? **ok** Active repeat-96000-stereo/filter.cfg entry 2 of 2.
- F3. Without the list's files: the double hit at 96 kHz, then the staircase at 48 kHz, and no message about missing files? **ok** Original folder moved away, restored entry 2 from RPP. Repeated after host startup. Measured double at 96 kHz, then staircase at 48 kHz, no missing-file message.
- I1. At 44.1 kHz: silence on the meter, the badge Mismatch (orange), and usable rates visible before the entry names, without scrolling? **ok** Both channels silent for 7 s. Orange Mismatch, 48000 or 96000 Hz before names without scrolling.
- I2. Back at 48 kHz: the staircase again and the badge Active, without choosing the list again? **ok** Active, measured four-step pattern at 48 kHz automatically.
- I3. Staircase still playing and badge Active? Does Could not load name echo-44100-stereo/filter.cfg and Still playing name echo-48000-stereo/filter.cfg from echo-48k-repeat-96k.txt? Does the red box say 'The new filter is for 44100 Hz. REAPER is running at 48000 Hz.' and suggest 'Choose a filter made for 48000 Hz.'? **ok** Active with meter continuing. Red box named echo-44100-stereo/filter.cfg, still playing echo-48000-stereo/filter.cfg from echo-48k-repeat-96k.txt. Both rates and remedy exactly as asked.
- REAPER.Q1/Q2. Nothing clipped or confusing? Refused file, still playing and remedy clear? Echo uninterrupted, frame, Show and Gain steady, focus still on Choose Filter? **ok** Keyboard navigation enabled. Refusal clear. Tab, Space, Try an Example, Echo. Focus ring returned to Choose Filter, same frame, Show and Gain. Live peaks continued.
- REAPER.Q3. Stayed on screen? Obvious there was more to scroll? Log reachable and About these figures complete? **skip** When scrolling enabled. About these figures complete and Log reachable at near-full size. Bottom-edge case not established.
- REAPER.Q4.return. Did the slider move to -12 and the echo get quieter immediately on Return? **ok** Return moved slider to -12. Peak fell from -24.1 to -36.1 dBFS, judged by meter.
- REAPER.Q4.escape. Did the first Escape restore -12 in the box, leaving the slider at -12 and the window open? **ok** First Escape restored -12, window stayed open.
- REAPER.Q4.second. Did the second Escape close the FX chain with Gain still at -12 on reopening? **ok** Second closed FX chain. Both -12 on reopening.
- REAPER.Q4.undo. Did project Undo restore both the Gain box and slider to -12? Note the entry name. **ok** Edit FX parameter: Track 1 transients-48000-stereo: Convolver replaced Close FX chain. Project Undo restored -12 in box and slider.
- REAPER.Q4.close. Do the Gain box and slider both show -3 or both show -12? Note which. **ok** Both -3 after closing via Command-W (sharing control covered title-bar button) and reopening.
- REAPER.Q5. Focus visible, scrolled into view and never stuck, on and off? With navigation off, text and plot reachable? Buttons worked without starting playback, slider passed Space to host? **skip** Tab and Shift-Tab reached plot in both modes. Space opened Details, copied diagnostics, opened Choose Filter. Did not verify all Space actions. Test process exited during focus checks, no crash report found, continued in new profile instance.
- REAPER.Q6/Q7. Text readable, controls reachable, plot used the room? Reopened at your size? **skip** Near-full window reopened and plot used width. Dragging corner did not shrink FX chain via remote control. Extra check passed: fast drags past both Frequency ends matched Home 20.1 Hz and End 20 kHz.
- REAPER.Q8. Did the menu get the keys, with playback and layout undisturbed? **ok** Space opened, Down twice and Return toggled Show Cursor, Return reopened with tick, Escape dismissed. Focus stayed on Plot options with Echo looping.
- REAPER.M1. Every control named, with View, legend, plot, finding and Speaker? Menu button, ticks and disabled items spoken? Data copied? Refusal announced once without moving focus? Diagnostics copied? Note any omission. **skip** Command-F5 did not visibly launch VoiceOver. Verified accessible labels and Copied confirmation only.
- F4. At 48 kHz: List entry names stereo/filter.cfg, Sample rate 48000 Hz; at 96 kHz: stereo-96000.cfg and 96000 Hz? (This filter is a short room, so read the window rather than listen.) **ok** Installed formats.txt, stereo/filter.cfg at 48000 Hz and stereo-96000.cfg at 96000 Hz, verified actual device rates. Correction to Q5: user confirmed they quit REAPER to access chat, not a crash.
- F5. Window: badge Active, Channels 2 in -> 6 out? List entry names crossover/filter.cfg? Show > Outputs: Out 1 to Out 6, with no 5.1 speaker names? Six meter bars moving, with bars 3 and 6 (the tweeters) clearly lower, about 19 dB? **ok** Active 2 in to 6 out, crossover/filter.cfg, Out 1 through 6 without speaker names. Six-channel peak readings -24.2 -23.5 -42.7 -24.8 -24.1 -43.2 dBFS.
- F6. Reservoir (Try an Example): after each click a long, dark wash that keeps ringing, before and after reopening? No stale plot, freeze or dropout during changes or reopening (note if analysis finished too quickly to check)? Window after reopening: reservoir.txt, badge Active? Did saving and opening each take a few seconds at most (say how long)? **skip** Confirmed long ringing before and after, 10 s stereo peaks -14.0/-14.9 dBFS both times. Saved 0.062 s, opened 0.512 s, reservoir.txt Active 30 s. Immediate Command-W on final selection reopened on Echo, no Reservoir load logged for that selection. Reselected Reservoir and confirmed active before saving. No freeze or stale plot observed, overlap with analysis and uninterrupted transition unverified.
- REAPER.Q7.restart. Did this fresh instance remember the size across host restart? **ok** Fresh instance opened at same large size after host restart, 3456 x 2140 backing pixels including FX chain.
- REAPER.M2. All text easy to read and every colour right? **ok** Inspected Dark Response, Speakers, expanded Technical details and refusal. Readable, no apparent colour issues. No separate screenshot files saved.
- REAPER.large. Reopened at about that large size, with the FX window's title bar and Convolver's top line (Choose Filter, the status, Bypass) still on the screen? **ok** Reopened at 3456 x 2140 backing pixels with title, Choose Filter, Active and Bypass visible.
- G1.version. Details says Convolver 1.4.99? **ok** 1.4.99 Audio Unit 64-bit Arm in Technical details, 44100 Hz stereo
- G1.window. Window says No filter loaded? **ok** No filter loaded, audio passes unchanged
- G1.size. Window at its first size (560 by 640 points, the size it had when first opened in REAPER), not the large size from REAPER, and whole on the screen? **ok** Fully visible 1128 x 1512 backing pixels including host header, independent of large REAPER size
- G2. Each click back 3 times, a falling staircase on the meter? **ok** Three fading repeats audible in system output over first 7 s, single dry clicks on comparison
- G2.rate. Sample rate 44100 Hz? **ok** 44100 Hz stereo
- G2.window. Badge Loaded, and no echo when bypassed? **ok** Loaded with installed filter.cfg, header bypass removed repeats
- GarageBand.Q1/Q2. Nothing clipped or confusing? Refused file, still playing and remedy clear? Echo uninterrupted, frame, Show and Gain steady, focus still on Choose Filter? **ok** Wrong 48 kHz filter and retained 44.1 kHz filter clearly identified with remedy. Echo heard, keyboard Echo kept focus on Choose Filter, Show and Gain steady.
- GarageBand.Q3. Stayed on screen? Obvious there was more to scroll? Log reachable and About these figures complete? **skip** About these figures complete and Log visible after scrolling. Could not reposition floating window at screen bottom.
- GarageBand.Q4.return. Did the slider move to -12 and the echo get quieter immediately on Return? **ok** Pending field set via accessibility. Return immediately moved slider to -12, quieter echo. Peaks after clearing -36.1 both, previously -27.1 at -3.
- GarageBand.Q4.escape. Did the first Escape restore -12 in the box, leaving the slider at -12 and the window open? **ok** Pending -3 cancelled, box and slider -12 with window open
- GarageBand.Q4.close. Do the Gain box and slider both show -3 or both show -12? Note which. **ok** Clicked AU close button with pending -3. Both -3 on reopening.
- GarageBand.Q5. Focus visible, scrolled into view and never stuck, on and off? With navigation off, text and plot reachable? Buttons worked without starting playback, slider passed Space to host? **skip** Tab and reverse reached fields and plot with navigation off, controls on. Space expanded Technical details, Copied appeared, Choose Filter opened and escaped. Unable to isolate transport reaction to slider Space.
- GarageBand.Q6/Q7. Text readable, controls reachable, plot used the room? Reopened at your size? **skip** Reopened 1128 x 1512. Corner drag did not resize. Extra AU plot test inconclusive: coordinate clicks and drags did not actuate even Show controls, AX click moved cursor and Home/End reached 20.1 Hz and 20 kHz.
- GarageBand.Q8. Did the menu get the keys, with playback and layout undisturbed? **ok** Space opened Plot options, Down and Return toggled cursor, Return reopened and Escape dismissed. Playback and layout intact. Restored cursor.
- GarageBand.M1. Every control named, with View, legend, plot, finding and Speaker? Menu button, ticks and disabled items spoken? Data copied? Refusal announced once without moving focus? Diagnostics copied? Note any omission. **skip** VoiceOver shortcut unavailable through remote controls. Verified Copy Diagnostics button changed to Copied.
- G3. Does Could not load identify the copy in Downloads and Still playing the installed example? Does the red box say macOS prevents this Audio Unit from reading Downloads and suggest copying the folder to Music/Convolver? Badge still Loaded and each click back 3 times on the meter? **ok** Loaded stayed on installed example, heard three repeats, stereo peak -24.1. Warning identified Downloads copy, explained macOS restriction and copying whole folder to Music/Convolver. Failed load details: filter.cfg cannot read this file.
- G4. Reservoir: after each click a long, dark wash that keeps ringing, before and after reopening? No stale plot, freeze or dropout during changes or reopening (note if analysis finished too quickly to check)? Window after reopening: reservoir.txt, badge Loaded? Did saving and opening each take a few seconds at most (say how long)? **ok** Heard long wash before and after. Echo to Reservoir to Echo to Reservoir while playing. Closed AU once Loaded, analysis too fast to confirm overlap. No stale plot, freeze or obvious dropout. Reopened reservoir.txt Loaded 30.00 s. Save ~1.2 s, cold Finder launch to project title ~4.3 s including automation.
- GarageBand.Q7.restart. Did this fresh instance remember the size across host restart? **ok** New empty project and fresh AU matched default size 1128 x 1512 backing pixels after restart. Custom resize unavailable.
- H.intel. REAPER's Kind is Intel? **ok** macOS vmmap confirmed X86-64 (translated) REAPER 7.86 PID 4207
- H2.version. Details says Convolver 1.4.99? **ok** 1.4.99 VST3 64-bit x86 in translated REAPER 7.86 PID 4236
- H2.rate. Sample rate 48000 Hz? **ok** 48000 Hz 2 in 2 out
- H2. Echo staircase on the meter through the VST3? **ok** Meter over 7 s: 0.0625 then 0.03125, 0.01562, 0.007812 at about 0.3 s intervals.
- H1.version. Details says Convolver 1.4.99? **ok** 1.4.99 Audio Unit 64-bit x86. Extra Response fast drag in this AU in REAPER matched Home/End 20.1 Hz and 20 kHz.
- H1.rate. Sample rate 48000 Hz? **ok** 48000 Hz stereo
- H1. Echo staircase on the meter through the Audio Unit? **ok** 7 s, 0.0625 then half three times at 0.3 s spacing. Stereo peak -24.1 dBFS.
- H1.window. Badge Loaded, and no echo when bypassed? **ok** Loaded, host bypass gave 0.125 singles without repeats, peak -18.1 dBFS.
- J1. Did every Convolver window and Status stay free of Audio fault (orange)? If not, fail and say in which part. **ok** No orange Audio fault seen in either host. Expected mismatch and refused-file diagnostics only.

</details>

### Files

| File | SHA-256 |
| --- | --- |
| `Convolver-1.4.99-linux-x86_64.zip` | `a6fae98369c7e0b3c66274e8c277a819a469173142e2c24eeb80cc52a5445db3` |
| `Convolver-1.4.99-macos-arm64.pkg` | `139c083f9d5409bdcf22d0d204ee1e269dffe7ae2812659e65fc1fc64d43f69e` |
| `Convolver-1.4.99-macos-arm64.zip` | `cb654e235a255726c701bd6eb1c2745374ac520056cd18476265d0e119d6a2f5` |
| `Convolver-1.4.99-macos-x86_64.pkg` | `70f6c25bbecf59f243ef25e6f111d67613c93cb8eed7880872636e0bd2d7c9f3` |
| `Convolver-1.4.99-macos-x86_64.zip` | `09d3b52919873738bfe2fa8c24d8a2fddc6373ccd38171c1369c1f379409b72d` |
| `Convolver-1.4.99-windows-x86-unsigned-setup.exe` | `61194b1d27cae44c4eeb88b40fea5764ce2f487bceffc9aeb0ec83e4a3550a04` |
| `Convolver-1.4.99-windows-x86.zip` | `4e744df5e22a44be86b7428e8931443616b8961f8244d41e73e31b25e948198a` |
| `Convolver-1.4.99-windows-x86_64-unsigned-setup.exe` | `a51f84e01e1b1c217338c86e426f91ba335c5ab29ca373bd6e557a9b97677fad` |
| `Convolver-1.4.99-windows-x86_64.zip` | `2ca1d34755619b32291866c5597dacab09a9b535dd7cd1d5c83250aab8ee2834` |
| `Convolver-Doctor-1.4.99-windows-x86-unsigned.exe` | `d744498ab62da9f23d1f51513534f50ca93382999faf2ea8369ad263172cbd0f` |
| `Convolver-source.tar.gz` | `45aa41a4c3051b0108ac937a46e60c1a06cfdd0e51caa0e645dcfbbc4573b069` |
| `linux-x86_64-artifact-manifest.json` | `195f915525fe357ac6912622832b907b1a738ed26e4b69ff41789855fa50f68a` |
| `macos-arm64-artifact-manifest.json` | `1499c9709b4798fba20d4d50a2640776214a6b3ae54b97ee57c6e85b84817aa7` |
| `macos-x86_64-artifact-manifest.json` | `49709e5f4d5ec4f30e898c7a6fab76e818aad091f192dc4945fb42630d331baa` |
| `windows-x86-artifact-manifest.json` | `c8d8558a48b4fbdc8688c91bc208fe43fffa801bd218f2db2d4ef55f59af815f` |
| `windows-x86_64-artifact-manifest.json` | `fe2bd4067a245b4b3f866cd300c9f51803a2a863c687317f4a3f61da9a19de41` |

## Dependency recheck

Against jrp's signed-off [licence review of 0.22.87](2026-12-05-licence-review.md),
as for every release since 1.2.7. The tag's release run resolved the same
versions as 1.4.71's: no resolved dependency was added or changed. The
licence files are checked in every package by `verify_artifact.py` on every
candidate.

One thing is new since 1.4.71, and jrp approved it on 24 December 2026:
Convolver Doctor (DIAG-51) links Microsoft's C++ runtime into the program
(`/MT`), where every other Windows file uses the one installed on the
computer. It contains none of Convolver's engine or its dependencies. It
also imports `COMDLG32.dll`, a part of Windows now in the release policy's
list of system libraries, which ships nothing.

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

- Clean machine Ubuntu 22.04: [success](https://github.com/jrp2014/convolver/actions/runs/51964578528/job/160686475637)
- Clean machine Ubuntu 24.04: [success](https://github.com/jrp2014/convolver/actions/runs/51964578528/job/160686475665)
- Clean machine Debian 12: [success](https://github.com/jrp2014/convolver/actions/runs/51964578528/job/160686475681)
- Clean machine Fedora: [success](https://github.com/jrp2014/convolver/actions/runs/51964578528/job/160686475647)
- Clean machine Windows Server 2025: [success](https://github.com/jrp2014/convolver/actions/runs/51964578528/job/160686475619)
- Clean machine Windows 11 on Arm (x64 emulation): [success](https://github.com/jrp2014/convolver/actions/runs/51964578528/job/160686475655)
- Clean machine Windows Server 2025 (32-bit package): [success](https://github.com/jrp2014/convolver/actions/runs/51964578528/job/160686475690)
- Clean machine macOS 15 (Apple silicon): [success](https://github.com/jrp2014/convolver/actions/runs/51964578528/job/160686475743)
- Clean machine macOS 15 (Intel): [success](https://github.com/jrp2014/convolver/actions/runs/51964578528/job/160686475670)
- check-signed (macos-26, macos-arm64): [success](https://github.com/jrp2014/convolver/actions/runs/51964578528/job/160681747970)
- check-signed (macos-26-intel, macos-x86_64): [success](https://github.com/jrp2014/convolver/actions/runs/51964578528/job/160681748042)

## Automated checks on the tag

| Workflow | Run | Result |
| --- | --- | --- |
| Candidates | [run 51964578528](https://github.com/jrp2014/convolver/actions/runs/51964578528) | success |
| regression | [run 51964580990](https://github.com/jrp2014/convolver/actions/runs/51964580990), attempt 1 | success |
| vst3 | [run 51964580761](https://github.com/jrp2014/convolver/actions/runs/51964580761), attempt 1 | success |
| lv2 | [run 51964580775](https://github.com/jrp2014/convolver/actions/runs/51964580775), attempt 1 | success |
| au | [run 51964580907](https://github.com/jrp2014/convolver/actions/runs/51964580907), attempt 1 | success |
| fuzz | [run 51964580489](https://github.com/jrp2014/convolver/actions/runs/51964580489), attempt 1 | success |
| lint | [run 51964580740](https://github.com/jrp2014/convolver/actions/runs/51964580740), attempt 1 | success |
| workloads | [run 51964580851](https://github.com/jrp2014/convolver/actions/runs/51964580851), attempt 1 | success |

Loading responsiveness, every attempt of the candidate run's job:

- attempt 1: success

## Missing evidence

None.
