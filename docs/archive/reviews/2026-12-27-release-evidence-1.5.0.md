<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Release evidence for 1.5.0, 27 December 2026

What [`packaging/evidence/1.5.0.json`](../../../packaging/evidence/1.5.0.json)
links to, drafted by `scripts/release/evidence.py` from the candidate [run 52166865513](https://github.com/jrp2014/convolver/actions/runs/52166865513)
on `v1.5.0` (commit `5c2f99ef`), its tag CI and the smoke log.
The host entries and the licence recheck were read against this page and
marked `passed`.

## Host smoke test

macOS 27.3.1 (26C91), arm64, Apple M5 Max;
REAPER 7.86.0_f6d0464u, GarageBand 10.4.15.
Walkthrough: extended (finished).
31 automatic checks passed and 0 failed.

> **Dated record.** jrp's run of the guided smoke test,
> [`scripts/mac_smoke.sh`](../../../scripts/mac_smoke.sh) (HOST-15) as
> tagged, with `CONVOLVER_SMOKE=extended` and arguments `. 52166865513`
> (previous release 1.4.99), on the signed 1.5.0 Mac candidates of that run,
> from 22:00 to about 22:58 UTC on 27 December 2026. It is the
> [production gate](../../develop/releasing.md#production-gates)'s host
> test: each format on each architecture, on the files an installer
> installed, which count for the ZIP whose files the installer installs
> byte for byte. As for 1.4.99, much of it was observed by automation:
> REAPER driven through its API, windows read and worked remotely, and
> levels from REAPER's meters and the Mac's recorded output, so listening
> stays unverified.

All 31 automatic checks passed. Of the 69 guided answers, 57 were ok,
twelve were skipped and none failed, and the script finished. The Convolver log's
"Audio fault" lines all came from `auval`, whose validation of the Intel
Audio Unit passed; no host showed Audio fault (J1, J.log).

- **Upgrade from 1.4.99.** The published 1.4.99, installed by its own
  installer, saved a REAPER project with the echo at −3 dB (B1); the 1.5.0
  Apple silicon installer named the three existing 1.4.99 items and upgraded
  them for jrp only (C1); the project reopened in 1.5.0 with its echo and
  Gain (E1).
- **Renders.** REAPER rendered, saved and reopened the first-use example
  three times with the native VST3 and once under Rosetta: every comparison
  with `expected.wav` passed, the largest difference 8.94e-08 (−135.52 dB
  relative to its peak).
- **Manual keeps the level** (E3, PLUG-119). Choosing Manual after Auto
  (Estimated) kept +0.8 dB and named the earlier −3.0 dB. Three REAPER undo
  entries went back to Auto at +0.8 dB, then to Bypass on, as E2 had it, then
  to Manual at −3 dB with Bypass off, with no unexpected rise on the meter.
- **The outputs' settings** (Q9, EDGE-20). In REAPER and GarageBand, Solo
  left only the second channel playing and a −12 dB trim lowered the first by
  12 dB. In REAPER, Bypass was silent with **Never play unfiltered sound**
  ticked and the echo came back after it, and the trim, a 20 ms delay and the
  tick came back with the saved project. Nobody listened for a click at the
  moment of a change.
- **Lists, rates and formats.** The echo/repeat list followed the device
  rate at 48 and 96 kHz with the window closed (F1, F2) and played from the
  project with its files moved away (F3); Mismatch was silent at 44.1 kHz
  and recovered at 48 kHz without reselecting (I1, I2); a wrong-rate file
  was refused while the echo kept playing (I3); the installed `formats.txt`
  chose its 48 and 96 kHz stereo entries (F4), and on a six-channel track
  its crossover, whose tweeter outputs were about 19 dB down (F5).
- **The window.** Gain's Return, Escape, close and reopen steps passed in
  both hosts, with the second Escape and Undo in REAPER (Q4). A full-screen
  window reopened whole in REAPER, also after a restart, and GarageBand
  opened its own at the first size. The empty window offered **Choose
  File…** and **Try an Example** side by side (G1).
- **GarageBand and Rosetta.** The Audio Unit, its version confirmed in
  Details and by the automatic check, played the echo and none when
  GarageBand bypassed it, and refused a copy in Downloads while the
  installed example kept playing (G2, G3). The Intel VST3 and Audio Unit
  both played the echo in REAPER under Rosetta (H1, H2).
- **Reservoir** (F6, G4). It played its long tail before and after saving
  and reopening in both hosts: in REAPER saved in 0.08 s and opened in about
  2 s from a cold start, in GarageBand about 1 s and 2.4 s.

What this run left open:

- **Skipped in both hosts:** choosing a filter with the keyboard alone and
  where the focus goes afterwards (Q2), the window near the bottom of the
  screen (Q3), every focus stop and Space key (Q5), dragging the window's
  corner (Q6/Q7; GarageBand's window has a fixed size), **Plot options**
  worked by the keyboard (Q8) and VoiceOver (M1). The parts of each that were
  seen are in the answers. 1.4.99's run passed Q2 and
  Q8 in both.
- **Not observed:** the window closed during an analysis, which finished too
  quickly, and Undo after choosing Manual in Logic Pro.
- **One name cut short.** In the picture of Response's Decay view with Show
  Bands, the first curve's name reads "Front left, all frequencie": the names
  beside the plot get at most 110 points on macOS, whatever the window's
  width. Nothing else on the pictures was cut off (PLUG-132 in
  [TODO](../../../TODO.md)).

Candidate 1.5.0 (`5c2f99ef211b`), upgrade from 1.4.99.

### Installed versions

- B.vst3: 1.4.99 (pass)
- C.vst3: 1.5.0 (pass)
- C.au: 1.5.0 (pass)
- H.vst3: 1.5.0 (pass)
- H.au: 1.5.0 (pass)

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

- B1. Echo on the meter (each click back 3 times, 0.3 s apart)? **ok** 48 kHz. Meter onsets 0.96, 1.26, 1.56 and 1.87 s, each return about half the amplitude.
- B1.window. Gain -3 dB, and the project saved? **ok** VST3 preset loaded via REAPER API. Gain -3.0 dB. Saved project 500851 bytes. Quit.
- C1. Installed without a warning? If not, fail with its exact words. **ok** Installer displayed the expected Existing Convolver installations notice for the three 1.4.99 items. Chose Install for me only, kept selection. Completed successfully without a macOS warning.
- E1.version. Details says Convolver 1.5.0? **ok** Details Convolver 1.5.0 VST3
- E1. Echo still there (falling staircase on the meter)? **ok** Reopened 1.4.99 project at 48 kHz. Peak -27.1 dBFS as before and returns at 0.30 s intervals.
- E1.window. Gain still -3 dB? **ok** -3 dB
- E2. Did the Gain box show Estimated's figure at once, and the level on the meter follow it? Did bypass remove the echo and bring it back? **ok** Auto +0.8 dB immediately, first peak 0.04425 to 0.06820. Bypass gave dry 0.125 and echo returned.
- E3. Did the level stay the same, with that figure still in the Gain box and a note saying your earlier Manual gain was -3.0 dB? **ok** 0.8 dB retained. Taken from Auto. Your earlier Manual gain was -3.0 dB.
- E3.undo. Did Undo go back to Auto (Estimated) at the same figure, then to Manual at -3 dB, and with bypass off was it never louder than either? Note how many entries that took. **ok** 3 Edit FX parameter entries via REAPER API, first Auto Estimated +0.8, then bypassed, then Manual -3 bypass off. No unexpected gain increase measured.
- F1. Each click back 3 times, a falling staircase on the meter? **ok** 3 measured returns, spacing 300 ms.
- F1.rate. Sample rate 48000 Hz? **ok** 48000 Hz
- F1.window. Badge Active, Channels 2 in -> 2 out, List entry names echo-48000-stereo? **ok** Active, 2 in to 2 out. Technical details echo-48000-stereo/filter.cfg, entry 1 of 2.
- F2. With the window closed, each click back only ONCE, a quarter of a second later (a double hit on the meter)? **ok** Meter with FX window closed, hits at 0.97/1.21, 2.95/3.22, 3.97/4.21 and 5.95/6.20 s.
- F2.rate. Sample rate 96000 Hz? **ok** 96000 Hz after setting both project and device.
- F2.window. Badge Active, List entry names repeat-96000-stereo? **ok** Active. Technical details repeat-96000-stereo/filter.cfg, entry 2.
- F3. Without the list's files: the double hit at 96 kHz, then the staircase at 48 kHz, and no message about missing files? **ok** Folder moved away. Reopened at 96 kHz, single return at 0.24 s. Changed to 48 kHz, three returns at 0.3 s intervals. No missing file alert.
- I1. At 44.1 kHz: silence on the meter, the badge Mismatch (orange), and usable rates visible before the entry names, without scrolling? **ok** Both channels silent for 7 s, Mismatch badge, 48000 and 96000 before the entry names. Direct window capture supplied.
- I2. Back at 48 kHz: the staircase again and the badge Active, without choosing the list again? **ok** Echo returned at 48 kHz without reloading, meter and filter active.
- I3. Staircase still playing and badge Active? Does Could not load name echo-44100-stereo/filter.cfg and Still playing name echo-48000-stereo/filter.cfg from echo-48k-repeat-96k.txt? Does the red box say 'The new filter is for 44100 Hz. REAPER is running at 48000 Hz.' and suggest 'Choose a filter made for 48000 Hz.'? **ok** Active, red box gave both paths, original list name, correct host and filter rates, and Choose a filter made for 48000 Hz. Echo continued.
- REAPER.Q1/Q2. Nothing clipped or confusing? Refused file, still playing and remedy clear? Echo uninterrupted, frame, Show and Gain steady, focus still on Choose Filter? **skip** Refusal showed both paths and a clear remedy with Echo active. Reselected Echo via menu. Keyboard-only path and return focus unverified.
- REAPER.Q3. Stayed on screen? Obvious there was more to scroll? Log reachable and About these figures complete? **skip** Unable to position the full-size FX window near bottom and change scroll preference.
- REAPER.Q4.return. Did the slider move to -12 and the echo get quieter immediately on Return? **ok** Return set box and slider to -12. Peak fell from 0.0625 to 0.01570.
- REAPER.Q4.escape. Did the first Escape restore -12 in the box, leaving the slider at -12 and the window open? **ok** First Escape restored -12 in both and kept chain open.
- REAPER.Q4.second. Did the second Escape close the FX chain with Gain still at -12 on reopening? **ok** Second Escape closed FX chain. Reopened at -12.
- REAPER.Q4.undo. Did project Undo restore both the Gain box and slider to -12? Note the entry name. **ok** New Edit FX parameter: Track 1 transients-48000-stereo: Convolver replaced Close FX chain. One Undo restored both to -12.
- REAPER.Q4.close. Do the Gain box and slider both show -3 or both show -12? Note which. **ok** Both -3 after closing and reopening with REAPER FX API during pending edit. Remote title-bar click alone did not close it.
- REAPER.Q5. Focus visible, scrolled into view and never stuck, on and off? With navigation off, text and plot reachable? Buttons worked without starting playback, slider passed Space to host? **skip** Tab moved between fields with navigation off. Could not verify the full on/off sequence.
- REAPER.Q6/Q7. Text readable, controls reachable, plot used the room? Reopened at your size? **skip** Full screen plot readable and FX reopened at same size. Corner drag did not resize remotely.
- REAPER.Q8. Did the menu get the keys, with playback and layout undisturbed? **skip** Frequency menu opened by click and Escape dismissed it. Tab did not establish focus on Plot options with keyboard navigation off.
- REAPER.Q9. Rows, level bars, Mute, Solo and Adjust all whole, lined up and easy to read? Did a click or Return always do what you expected? **ok** Stereo rows, bars and controls aligned. Solo, Clear Solo, Trim and Delay responded. Single size.
- REAPER.Q9.sound. With Solo, sound on the second channel only? After the trim, the first channel 12 dB lower at once, without a click or gap? **ok** Solo left silent and right 0.044247. Left dropped from 0.040934 to 0.010282 on sustained tone. No meter gap. Click not assessed by ear.
- REAPER.Q9.protect. Silence while bypassed, and the echo back afterwards? **ok** Both silent with protected bypass. Echo resumed after.
- REAPER.Q9.reopen. First row still at -12.0 dB and 20 ms, Never play unfiltered sound still ticked, and the first channel still lower? **ok** Reopened outputs.rpp at -12.0 dB, 20.00 ms (960 samples), checked. Peaks -39.1 and -27.1 dBFS. Confirmed Allow and Reset afterwards.
- REAPER.M1. Every control named, with View, legend, plot and finding, and each speaker's Mute and Solo and the box that adjusts it? Menu button, ticks and disabled items spoken? Data copied? Refusal announced once without moving focus? Diagnostics copied? Note any omission. **skip** VoiceOver speech and interaction not verified.
- F4. At 48 kHz: List entry names stereo/filter.cfg, Sample rate 48000 Hz; at 96 kHz: stereo-96000.cfg and 96000 Hz? (This filter is a short room, so read the window rather than listen.) **ok** Installed formats.txt selected stereo/filter.cfg entry 2 at 48000 and stereo-96000.cfg entry 1 at 96000. Active and playing at both rates.
- F5. Window: badge Active, Channels 2 in -> 6 out? List entry names crossover/filter.cfg? Show > Outputs: Out 1 to Out 6, with no 5.1 speaker names? Six meter bars moving, with bars 3 and 6 (the tweeters) clearly lower, about 19 dB? **ok** Active crossover/filter.cfg entry 3. Filter 2 in to 6 out. Out 1 to Out 6. Six REAPER peaks -24.2 -23.5 -42.7 -24.8 -24.1 -43.2 dBFS.
- F6. Reservoir (Try an Example): after each click a long, dark wash that keeps ringing, before and after reopening? No stale plot, freeze or dropout during changes or reopening (note if analysis finished too quickly to check)? Window after reopening: reservoir.txt, badge Active? Did saving and opening each take a few seconds at most (say how long)? **ok** Active reservoir.txt, entry reservoir-48000-stereo.wav. 68 MiB saved 0.083 s, cold launch about 2 s. Ringing, same 8 decay samples before/after. No freeze or stale plot. Analysis too fast for close mid-analysis. No continuous listening during changes.
- REAPER.Q7.restart. Did this fresh instance remember the size across host restart? **ok** Both 1728 x 1070 points after restart including the FX frame. Already full-size at first test.
- REAPER.M2. All text easy to read and every colour right? **ok** Response, Speakers, expanded details and refusal legible. Dark already enabled. Four direct window captures included.
- REAPER.large. Reopened at about that large size, with the FX window's title bar and Convolver's top line (Choose Filter, the status, Bypass) still on the screen? **ok** Already at screen maximum. Reopened at 1728 x 1070 with FX title and top row visible.
- G1.version. Details says Convolver 1.5.0? **ok** Details Convolver 1.5.0 Audio Unit 64-bit Arm.
- G1.window. Window says No filter loaded and Choose a filter to start., with Choose File... and Try an Example side by side? **ok** No filter loaded, Choose a filter to start. Both buttons side by side.
- G1.size. Window at its first size (560 by 640 points, the size it had when first opened in REAPER), not the large size from REAPER, and whole on the screen? **ok** Compact, whole. Outer frame 564 x 756 including GarageBand header rather than full-screen REAPER size.
- G2. Each click back 3 times, a falling staircase on the meter? **ok** Recorded Mac output, three falling repeats after each click.
- G2.rate. Sample rate 44100 Hz? **ok** Host and filter 44100 Hz stereo.
- G2.window. Badge Loaded, and no echo when bypassed? **ok** Loaded. Header bypass removed repeats, dry clicks only.
- GarageBand.Q1/Q2. Nothing clipped or confusing? Refused file, still playing and remedy clear? Echo uninterrupted, frame, Show and Gain steady, focus still on Choose Filter? **skip** Wrong rate named both files, remedy clear, repeats continued, Echo selected by menu. Keyboard-only and focus not verified.
- GarageBand.Q3. Stayed on screen? Obvious there was more to scroll? Log reachable and About these figures complete? **skip** Log and About present in accessibility tree. Could not verify bottom placement and scrolling preference.
- GarageBand.Q4.return. Did the slider move to -12 and the echo get quieter immediately on Return? **ok** Return set both to -12.
- GarageBand.Q4.escape. Did the first Escape restore -12 in the box, leaving the slider at -12 and the window open? **ok** Escape restored both to -12 and window remained open.
- GarageBand.Q4.close. Do the Gain box and slider both show -3 or both show -12? Note which. **ok** Both -3 on reopen after pending edit.
- GarageBand.Q5. Focus visible, scrolled into view and never stuck, on and off? With navigation off, text and plot reachable? Buttons worked without starting playback, slider passed Space to host? **skip** Tab and Shift Tab attempted. Full navigation settings and Space sequence unverified.
- GarageBand.Q6/Q7. Text readable, controls reachable, plot used the room? Reopened at your size? **skip** GarageBand fixed size.
- GarageBand.Q8. Did the menu get the keys, with playback and layout undisturbed? **skip** Opened Frequency Plot options by click during playback. Could not verify keyboard-only path.
- GarageBand.Q9. Rows, level bars, Mute, Solo and Adjust all whole, lined up and easy to read? Did a click or Return always do what you expected? **ok** Whole and lined up. Solo, Clear Solo, Trim and Delay worked. 20 ms = 882 samples.
- GarageBand.Q9.sound. With Solo, sound on the second channel only? After the trim, the first channel 12 dB lower at once, without a click or gap? **ok** Mac loopback left 0, right -27.12 dBFS on solo. After trim -39.11 and -27.12 dBFS. Did not isolate the instant of change for a click.
- GarageBand.M1. Every control named, with View, legend, plot and finding, and each speaker's Mute and Solo and the box that adjusts it? Menu button, ticks and disabled items spoken? Data copied? Refusal announced once without moving focus? Diagnostics copied? Note any omission. **skip** VoiceOver speech not verified.
- G3. Does Could not load identify the copy in Downloads and Still playing the installed example? Does the red box say macOS prevents this Audio Unit from reading Downloads and suggest copying the folder to Music/Convolver? Badge still Loaded and each click back 3 times on the meter? **ok** Loaded. Could not load named Downloads and Still playing named Convolver/examples. Failed load details said the AU hosting process cannot read Downloads. Remedy to copy the whole folder to Music/Convolver. Three repeats continued.
- G4. Reservoir: after each click a long, dark wash that keeps ringing, before and after reopening? No stale plot, freeze or dropout during changes or reopening (note if analysis finished too quickly to check)? Window after reopening: reservoir.txt, badge Loaded? Did saving and opening each take a few seconds at most (say how long)? **ok** Loaded reservoir.txt, project entry reservoir-44100-stereo.wav. Recorded long ringing before and after. Save to project window 1.03 s, cold open 2.35 s. No freeze or stale plot. Could not time a close during analysis. Live switching not continuously recorded.
- GarageBand.Q7.restart. Did this fresh instance remember the size across host restart? **ok** Fresh AU had the identical 564 x 756 point outer frame, fixed by GarageBand.
- H.intel. REAPER's Kind is Intel? **ok** vmmap reported X86-64 (translated) on REAPER 97778 launched by mac_smoke.sh.
- H2.version. Details says Convolver 1.5.0? **ok** Convolver 1.5.0 VST3 64-bit x86 in REAPER.
- H2.rate. Sample rate 48000 Hz? **ok** 48000 Hz stereo and matching filter.
- H2. Echo staircase on the meter through the VST3? **ok** Meter onsets 0.94 1.24 1.54 1.84 s with peaks 0.06250 0.03125 0.01562 0.007812.
- H1.version. Details says Convolver 1.5.0? **ok** Convolver 1.5.0 Audio Unit 64-bit x86 in REAPER.
- H1.rate. Sample rate 48000 Hz? **ok** Host and filter 48000 Hz stereo.
- H1. Echo staircase on the meter through the Audio Unit? **ok** Meter onsets 0.95 1.25 1.55 1.85 s with peaks 0.06250 0.03125 0.01562 0.007812.
- H1.window. Badge Loaded, and no echo when bypassed? **ok** Loaded after bypass. Only 4 dry clicks in 7 s at 0.94 2.95 3.95 5.95 s, peak 0.125, no repeats.
- J1. Did every Convolver window and Status stay free of Audio fault (orange)? If not, fail and say in which part. **ok** No Audio fault observed in host windows or Status. Orange rate mismatch was the expected test.

</details>

### Windows by hand

jrp's checks from 23:07 to about 23:38 UTC the same evening, with the
unsigned x64 setup of the candidate run (its SHA-256 is the one under
[Files](#files)), on Windows 11 Pro for Workstations 26H2 (26300.10251) in an
Arm virtual machine, whose x64 emulation ran REAPER 7.86 and Audacity 3.7.9,
on one display at 200% scaling. Playback, meters, project files and the project
Undo went through REAPER's scripting interface; the window was worked on the
desktop. The steps are Q1 to Q9 and P1 to P5 of
[host testing](../../develop/host-testing.md#the-windows-window-in-a-host).

- **Installer.** Setup upgraded the installed 1.4.99.
- **Passed in REAPER:** the opening layout and the echo (Q1); a wrong-rate
  file refused while the echo played on, and recovery by the keyboard with the
  focus still on Choose Filter (Q2); scrolling to the last line of Technical
  details (Q3); Return, both Escapes, Undo and closing with a number typed,
  which kept it (Q4); Tab both ways without a trap, Space on the buttons, and
  Space on the Gain slider starting REAPER (Q5); the window's size after
  closing it and after the project was reopened (Q7; REAPER itself was not
  restarted); Plot options by the keyboard (Q8); and Solo, a −12 dB trim,
  a 20 ms delay, silent Bypass with **Never play unfiltered sound** ticked,
  and all three settings back with the project (Q9). No click was heard, but
  the change fell in quiet audio.
- **Passed elsewhere:** still text and the tooltip (P1); 200% scaling, with no
  second display to move to (P2); the whole window, the echo and moving meters
  in Audacity (P4); and the installed Convolver Doctor, which reported nothing
  needing attention and hid the account's paths (P5).
- **Narrator, a partial failure** (P3). It read Gain and Mix in dB and percent
  wet, Response's controls and the plot, each refusal once without moving the
  focus, "Diagnostics copied", and Plot options with its ticked and disabled
  items. After **Copy Data** it did not say "Data copied" in three tries, one
  of them with no refusal showing, though the data was on the clipboard. The
  cause is not known (VST3-53 in [TODO](../../../TODO.md)). NVDA was not
  installed.
- **Small sizes, qualified** (Q6). Wide, the plot grew and the rows stayed
  readable. Near 560 × 640 points REAPER put scroll bars of its own around the
  window, and Bypass, the number boxes and Latency had to be scrolled to.
  Convolver asks for at least 560 points of width and the height its controls
  need; whether REAPER gave it less was not measured (PLUG-133).

The separate 32-bit Convolver Doctor and the 32-bit package were left out.

### The Linux window, by architecture

The released Linux package is x86-64 and jrp's Ubuntu machine is 64-bit Arm,
so the two checks he asked for on 27 December 2026 cover different builds and
are recorded apart (VST3-13):

| | Released package | Source on a desktop |
| --- | --- | --- |
| Architecture | x86-64 | 64-bit Arm (aarch64) |
| Built from | `v1.5.0` (`5c2f99ef`) | `v1.5.0` (`5c2f99ef`) |
| Built by | The candidate run above, on `ubuntu-22.04` with GCC 12 | jrp, on the machine it ran on, with GCC 15.2, by `tests/window/desktop_try.sh` |
| Tried in | REAPER 7.86 and Ardour 8.4.0, both window programs: **passed**, [below](#release-package-x86-64-27-december-2026) | Ardour 9.0.0 and REAPER 7.86, both window programs: **passed**, below |

#### Release package, x86-64, 27 December 2026

Added after the draft release was made. From 23:54 to 23:58 UTC, a cloud
machine with no screen (Ubuntu 24.04.5, Openbox on a virtual display) ran the
draft's `Convolver-1.5.0-linux-x86_64.zip`, whose SHA-256 is the one under
[Files](#files) and is the published file's too. All 285 files matched the
package's `artifact-manifest.json`, and the bundle each host loaded was the
unpacked one. Programs sent the pointer and key events and read the window,
the project and the log; nobody watched or listened, and the audio devices
were dummies.

| Host | Qt 6.4.2 program | GTK 4.14.5 program |
| --- | --- | --- |
| REAPER 7.86 | 19 of 19 steps | 19 of 19 steps |
| Ardour 8.4.0 | 17 of 17 steps | 17 of 17 steps |

- **Keyboard**, in both hosts: Space worked **Bypass** and left the transport
  alone, Space opened **Choose Filter…** again after Escape five times out of
  five, Return applied a typed Gain, Escape put it back and left the window
  open, and a word was refused.
- **Settings and files**, in both: a filter from the dialog, a refused file
  with the old filter kept, Mix, Latency by the pointer and then the keys, a
  resize, two instances apart, a saved project or session reopened with both,
  and no window program left when the host was killed. In REAPER one Undo took
  Gain back after a reset; Ardour's Undo does not cover a plug-in's settings.
- **No display.** Ardour's VST3 scanner found the plug-in with `DISPLAY`
  unset. REAPER, with `DISPLAY` unset and its plug-in cache removed first,
  scanned the plug-in and rendered a project saved with two of its windows
  open. The render fell at most 7.5e-8 from the package's own `convolver`,
  where the unfiltered input is 0.094 away.

#### Ubuntu desktop, 64-bit Arm, 27 December 2026

jrp's report covers Ubuntu 26.04.1 in a virtual machine: GNOME 50.1 on
Wayland with the hosts under XWayland, Qt 6.10.2, GTK 4.22.4 and Orca 50.3.
The hosts were worked with virtual mouse and key events, the windows, X focus
and accessible states inspected, and the machine's own output captured.

All 15 automated window tests passed. By hand, each with the Qt 6 and the
GTK 4 program:

- **Keyboard.** Space worked **Bypass** without moving the host's transport.
  Choose Filter… opened again with Space after Escape five times out of five
  in each host. REAPER's **Send all keyboard input to plug-in** was off.
- **Gain and Undo.** Escape put back a typed Gain and left REAPER's window
  open; one Undo in REAPER took Gain back to −6 dB in the box and on the
  slider and changed nothing else.
- **Scaling.** At 125% and 200% every control was whole and legible in both
  hosts.
- **Orca** named all eight controls in Ardour, and the controls in REAPER,
  and said "Loaded small-room.txt" and "Problem. Could not load
  not-a-filter.wav."
- **Projects** saved in both hosts reopened with the filter, Gain and
  Latency, and two instances kept their own settings.

What it found or left open, none of which jrp's report counts as a failure:

- After a refusal Orca did not go on to say the cause, which the window shows
  with its fix.
- GTK wrote warnings that a grid was measured at 256 or 258 points where it
  needs 286. Nothing was cut off once the window had settled.
- GCC 16.2, that system's default, does not build the Qt 6 program:
  `::_exit` is not declared at `plugins/window/qt6/main.cpp:214`. The file
  does not include `<unistd.h>`, the likely cause. The package is built with
  GCC 12, and a source build leaves the window out unless asked for it.
- Closing the window with the file dialog open could not be tried: GNOME
  does not allow it.

### Files

| File | SHA-256 |
| --- | --- |
| `Convolver-1.5.0-linux-x86_64.zip` | `5955fde6f996f3fd37320233daa93fc41a6986336282da9ef60020c2de7d17d5` |
| `Convolver-1.5.0-macos-arm64.pkg` | `b9fcd67b8b5f81902c21be2ef134bae2953d1433c3a767a747512dc3ca81fe91` |
| `Convolver-1.5.0-macos-arm64.zip` | `d373f44f0b55e9cac23fe067e3d73a663088896529f5f1d7450c6e69dd937cea` |
| `Convolver-1.5.0-macos-x86_64.pkg` | `15ad74262784e99d5ab12c5f011f213d3aed9adfbcd8d67cd89b3f2bf99f9385` |
| `Convolver-1.5.0-macos-x86_64.zip` | `e7409c9c3911ef22667e4a5321aa78f118fedc5eb7633bdfed56186391623402` |
| `Convolver-1.5.0-windows-x86-unsigned-setup.exe` | `716ad415407f86dcea9331a18cd051000ee637fcd766149a0fdccc2775076751` |
| `Convolver-1.5.0-windows-x86.zip` | `1abe286ae79339ed79b5718e459e96e4878088743adf723b5cffffcd424456b8` |
| `Convolver-1.5.0-windows-x86_64-unsigned-setup.exe` | `8fe719f506ddf0c57e26d50b4c6c29b10db6817764a03a183e4ae274c3c41dcb` |
| `Convolver-1.5.0-windows-x86_64.zip` | `afd61adb71d49d0b358881affac924197f35fdbc012f00e5c9e06ade4614a2d4` |
| `Convolver-Doctor-1.5.0-windows-x86-unsigned.exe` | `4ce9ba0fbb7c9980be4fa04cddfcbfc914cd15eae343e317d591553d658edf1c` |
| `Convolver-source.tar.gz` | `ecb38c86a7f23c84d80f12c114396d0074ffc637897185fc5baacebda62299bc` |
| `linux-x86_64-artifact-manifest.json` | `6ce89c2c2b7ca03551998f82fef8e730bd62874a729e4282800a6ade5fc0a091` |
| `macos-arm64-artifact-manifest.json` | `63ca640d9ad3d0475707dc9501dba9d8fa3c626e9712956624a1cb2ed39934f6` |
| `macos-x86_64-artifact-manifest.json` | `070d5f9a434bb3083e4daebe600d908aa510ff79568d6530f529bc271baeaa33` |
| `windows-x86-artifact-manifest.json` | `7a2b94999b029e581d7050dd47c955a9f45bb84606371574ba0042f4691c32c5` |
| `windows-x86_64-artifact-manifest.json` | `b27baafd4ee6a68412f337584213abb4c7258cf82271fd68e95c54c5d044af5c` |

## Dependency recheck

Against jrp's signed-off [licence review of 0.22.87](2026-12-05-licence-review.md),
as for every release since 1.2.7. The tag's release run resolved the same
versions as 1.4.99's: no resolved dependency was added or changed. The
licence files are checked in every package by `verify_artifact.py` on every
candidate.

One thing is new since 1.4.99: the Linux package holds the two programs that
draw the VST3 window (VST3-13), as jrp decided on 26 December 2026.
They are Convolver's own code. They use the Qt 6 or GTK 4 already on the
computer; the package ships neither, and the release policy lists the system
libraries each may name (`window_programs`).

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

- Clean machine Ubuntu 22.04: [success](https://github.com/jrp2014/convolver/actions/runs/52166865513/job/161329752903)
- Clean machine Ubuntu 24.04: [success](https://github.com/jrp2014/convolver/actions/runs/52166865513/job/161329752800)
- Clean machine Debian 12: [success](https://github.com/jrp2014/convolver/actions/runs/52166865513/job/161329752824)
- Clean machine Fedora: [success](https://github.com/jrp2014/convolver/actions/runs/52166865513/job/161329752911)
- Clean machine Windows Server 2025: [success](https://github.com/jrp2014/convolver/actions/runs/52166865513/job/161329752818)
- Clean machine Windows 11 on Arm (x64 emulation): [success](https://github.com/jrp2014/convolver/actions/runs/52166865513/job/161329752807)
- Clean machine Windows Server 2025 (32-bit package): [success](https://github.com/jrp2014/convolver/actions/runs/52166865513/job/161329752810)
- Clean machine macOS 15 (Apple silicon): [success](https://github.com/jrp2014/convolver/actions/runs/52166865513/job/161329752814)
- Clean machine macOS 15 (Intel): [success](https://github.com/jrp2014/convolver/actions/runs/52166865513/job/161329752830)
- check-signed (macos-26, macos-arm64): [success](https://github.com/jrp2014/convolver/actions/runs/52166865513/job/161328136306)
- check-signed (macos-26-intel, macos-x86_64): [success](https://github.com/jrp2014/convolver/actions/runs/52166865513/job/161328136365)
- Windows packages side by side, 1.4.99's two installers and then this release's
  over them, the 32-bit one first: [success](https://github.com/jrp2014/convolver/actions/runs/52166865513/job/161329752737)
- The same, the x64 one first: [success](https://github.com/jrp2014/convolver/actions/runs/52166865513/job/161329752811)

## Automated checks on the tag

| Workflow | Run | Result |
| --- | --- | --- |
| Candidates | [run 52166865513](https://github.com/jrp2014/convolver/actions/runs/52166865513) | success |
| regression | [run 52166867652](https://github.com/jrp2014/convolver/actions/runs/52166867652), attempt 1 | success |
| vst3 | [run 52166869839](https://github.com/jrp2014/convolver/actions/runs/52166869839), attempt 1 | success |
| lv2 | [run 52166871960](https://github.com/jrp2014/convolver/actions/runs/52166871960), attempt 1 | success |
| au | [run 52166874000](https://github.com/jrp2014/convolver/actions/runs/52166874000), attempt 1 | success |
| fuzz | [run 52166876154](https://github.com/jrp2014/convolver/actions/runs/52166876154), attempt 1 | success |
| lint | [run 52166878137](https://github.com/jrp2014/convolver/actions/runs/52166878137), attempt 1 | success |
| workloads | [run 52166915704](https://github.com/jrp2014/convolver/actions/runs/52166915704), attempt 1 | success |

Loading responsiveness, every attempt of the candidate run's job:

- attempt 1: success

## Missing evidence

None that the production gate requires.
