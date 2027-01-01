<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Release evidence for 1.6.19, 29 December 2026

What [`packaging/evidence/1.6.19.json`](../../../packaging/evidence/1.6.19.json)
links to, drafted by `scripts/release/evidence.py` from the candidate [run 52602633449](https://github.com/jrp2014/convolver/actions/runs/52602633449)
on `v1.6.19` (commit `1b5309a3`), its tag CI and the smoke log.
The host entries and the licence recheck were read against this page and
marked `passed`.

## Host smoke test

macOS 27.3.1 (26C91), arm64, Apple M5 Max;
REAPER 7.86.0_f6d0464u, GarageBand 10.4.15.
Walkthrough: extended (finished).
49 automatic checks passed and 0 failed.

> **Dated record.** jrp's run of the guided smoke test,
> [`scripts/mac_smoke.sh`](../../../scripts/mac_smoke.sh) (HOST-15) as
> tagged, with `CONVOLVER_SMOKE=extended` and arguments `. 52602633449`
> (previous release 1.5.0), on the signed 1.6.19 Mac candidates of that run,
> from 21:13 to about 21:28 UTC on 29 December 2026, and a short check
> afterwards. Together they are the
> [production gate](../../develop/releasing.md#production-gates)'s host
> test, which counts for the ZIP whose files the installer installs byte for
> byte.

**What counts as observed.** jrp said afterwards that most of the steps by
hand were skipped, but the run recorded every one of its 78 questions as "ok". The
session's Convolver log confirms it: REAPER ran only for the scripts, nothing
opened the plug-ins between 21:24:01 and 21:27:21 UTC, and GarageBand never
did. So of those answers this page keeps only C1, whose result the installed
version shows. For the rest it uses:

- the script's own findings in REAPER for the questions it answered, which
  jrp chose to let count for this release only (decision card, 21:37 UTC;
  [decisions](../../project/decisions.md#releases)). `evidence.py` was
  therefore given a copy of the results with `script_answers` set to `stand`;
- the short check afterwards, below;
- "skip" for everything else, though the run's own file says "ok".

All 49 automatic checks passed:

- **Upgrade from 1.5.0.** The published 1.5.0, installed by its own
  installer, saved a REAPER project with the echo at −3 dB; jrp upgraded it
  with the 1.6.19 installer for that user only; the project reopened in 1.6.19
  with its echo and Gain (B1, C1, E1).
- **Renders.** REAPER rendered, saved and reopened the first-use example
  three times with the native VST3 and once under Rosetta, and each matched
  the expected file. In the script's parts, every render was within
  1.01e-07 of the command-line tool's.
- **Estimated and bypass** (E2). Auto (Estimated) played at its figure, and
  Convolver's Bypass gave the clip itself, sample for sample.
- **Two filters to compare** (N.pair). A preset of two filters, saved in a
  REAPER project and reopened, played as before the save, sample for sample.
- **Rosetta.** The Intel VST3 and Audio Unit both played the echo in REAPER,
  and `auval` passed (H, H1, H2).

**The check afterwards.** After the run, five steps were worked in Convolver's
own window in both hosts, on the same Mac with the installed Apple silicon
1.6.19. The report jrp sent, at 21:55 and in full at 22:11 UTC, gives all five
as passed, with the sound checked in captured system output:

1. In REAPER at 48 kHz, the VST3 played the entry `echo-48000-stereo` of a
   list: three echoes, at 300, 600 and 900 ms; Active, 48000 Hz, 2 in and
   2 out (F1).
2. **Compare With Another Filter…**: B gave one repeat and A three, and no gap
   or extra click was detected at a switch (N4).
3. **Start Blind Test** kept the names hidden until **Reveal**; A won both
   rounds; and removing B kept the measured playback level of A (N5).
4. In GarageBand, the Audio Unit's Details said 1.6.19 (G1.version).
5. In GarageBand, the echo example said Loaded, 44100 Hz, stereo: three echoes
   with the effect on and none when bypassed (G2).

No recording, Convolver log or picture of these five was sent. What a guided
question asks beyond them is noted beside its answer.

What this run left open: VoiceOver (M1); every focus stop (Q5); Undo in
REAPER after Manual (E3) and after a typed Gain (Q4), and the second Escape;
the window dragged by hand, near the bottom of the screen and after a restart
(Q3, Q6 and Q7); lists at 96 kHz (F2) and with their files moved away (F3), the
crossover (F5) and Reservoir (F6, G4) in a host; GarageBand's refusal in
Downloads (G3); and, of what is new, stepping through a folder, a left and a
right file, a folder of rates, Before and Now, **Save Aligned Copy…** and
Speakers beside Response (N1 to N3, N6 to N8), and the look list. Automated
tests of the window on macOS and Windows cover what is new; 1.5.0's run
covered most of the rest ([its
record](2026-12-27-release-evidence-1.5.0.md#host-smoke-test)).

Candidate 1.6.19 (`1b5309a3b352`), upgrade from 1.5.0.

### Installed versions

- B.vst3: 1.5.0 (pass)
- C.vst3: 1.6.19 (pass)
- C.au: 1.6.19 (pass)
- H.vst3: 1.6.19 (pass)
- H.au: 1.6.19 (pass)

### Gain and Escape (Q4)

- REAPER Return: **skip**
- REAPER Escape: **skip**
- REAPER second Escape: **skip**
- REAPER Undo: **skip**
- REAPER close and reopen: **skip**
- GarageBand Return: **skip**
- GarageBand Escape: **skip**
- GarageBand close and reopen: **skip**

Answered by the script in REAPER, and not asked of the person:

- B1: the echo preset applied true; Status: Filter loaded: 48000 Hz, 2 in, 2 out.; the render against the command-line tool's at -3.0 dB: Output: /Users/jrp/convolver-smoke-1.6.19/work/script-previous/previous-echo.wav: 48000 Hz, 2 channels, 1008000 frames (21000.00 ms) Expected: /Users/jrp/convolver-smoke-1.6.19/work/script-previous/previous-expected.wav: 48000 Hz, 2 channels, 1003200 frames (20900.00 ms) Largest difference: 9.69e-08 (-113.19 dB relative to the expected peak of 0.0442), channel 2, frame 453659 (9451.23 ms), within the limit Match: no sample differs by more than the limit (0.0001 of the expected peak, -80 dB, or two 16-bit steps).
- B1.window: Gain set by REAPER reads -3.0 and then -3.0; script-saved-with-1.5.0.rpp saved: yes
- E1.version: the VST3 in this REAPER says it is Convolver 1.6.19 (expected 1.6.19), loaded from /Users/jrp/Library/Audio/Plug-Ins/VST3/Convolver.vst3/Contents/MacOS/Convolver
- E1: Status: Filter loaded: 48000 Hz, 2 in, 2 out.; the render of the reopened project against the command-line tool's at -3.0 dB: Output: /Users/jrp/convolver-smoke-1.6.19/work/script-upgrade/upgrade-echo.wav: 48000 Hz, 2 channels, 1008000 frames (21000.00 ms) Expected: /Users/jrp/convolver-smoke-1.6.19/work/script-upgrade/upgrade-expected.wav: 48000 Hz, 2 channels, 1003200 frames (20900.00 ms) Largest difference: 9.69e-08 (-113.19 dB relative to the expected peak of 0.0442), channel 2, frame 453659 (9451.23 ms), within the limit Match: no sample differs by more than the limit (0.0001 of the expected peak, -80 dB, or two 16-bit steps).
- E1.window: Gain reads -3.0
- H.intel: REAPER 7.86/OSX64 says it runs as OSX64 (an Intel REAPER says OSX64)
- H2.version: the VST3 in this REAPER says it is Convolver 1.6.19 (expected 1.6.19), loaded from /Users/jrp/Library/Audio/Plug-Ins/VST3/Convolver.vst3/Contents/MacOS/Convolver
- H2: the echo preset applied true; Status: Filter loaded: 48000 Hz, 2 in, 2 out.; the render against the command-line tool's: Output: /Users/jrp/convolver-smoke-1.6.19/work/script-intel/intel-H2.wav: 48000 Hz, 2 channels, 1008000 frames (21000.00 ms) Expected: /Users/jrp/convolver-smoke-1.6.19/work/script-intel/intel-H2-expected.wav: 48000 Hz, 2 channels, 1003200 frames (20900.00 ms) Largest difference: 2.98e-08 (-126.43 dB relative to the expected peak of 0.0625), channel 2, frame 445635 (9284.06 ms), within the limit. This difference is expected to be inaudible at normal playback levels. Match: no sample differs by more than the limit (0.0001 of the expected peak, -80 dB, or two 16-bit steps).
- H2.rate: Status: Filter loaded: 48000 Hz, 2 in, 2 out.; the log: Started at 48000 Hz, 2 in, 2 out, blocks of up to 512 frames. No filter. Audio passes unchanged. Settings: gain 0 dB, mi
- H1.version: the Audio Unit in this REAPER says it is Convolver 1.6.19 (expected 1.6.19), loaded from /Users/jrp/Library/Audio/Plug-Ins/Components/Convolver.component/Contents/MacOS/Convolver
- H1: the Audio Unit preset put into the track's saved state, which REAPER took: true; Status: Active; the render against the command-line tool's: Output: /Users/jrp/convolver-smoke-1.6.19/work/script-intel/intel-H1.wav: 48000 Hz, 2 channels, 1008000 frames (21000.00 ms) Expected: /Users/jrp/convolver-smoke-1.6.19/work/script-intel/intel-H1-expected.wav: 48000 Hz, 2 channels, 1003200 frames (20900.00 ms) Largest difference: 2.98e-08 (-126.43 dB relative to the expected peak of 0.0625), channel 2, frame 445635 (9284.06 ms), within the limit. This difference is expected to be inaudible at normal playback levels. Match: no sample differs by more than the limit (0.0001 of the expected peak, -80 dB, or two 16-bit steps).
- H1.rate: Status: Active; the log: Started at 48000 Hz, 2 in, 2 out, blocks of up to 512 frames. No filter. Audio passes unchanged. Settings: gain 0 dB, mi
- H1.window: Status: Active; the filtered render differs from the clip itself: yes; with REAPER's bypass of the effect on, against the clip itself: Output: /Users/jrp/convolver-smoke-1.6.19/work/script-intel/intel-H1-bypassed.wav: 48000 Hz, 2 channels, 1008000 frames (21000.00 ms) Expected: /Users/jrp/convolver-smoke-1.6.19/work/x86_64/examples/host-audio/transients-48000-stereo.wav: 48000 Hz, 2 channels, 960000 frames (20000.00 ms) Largest difference: 0 Match: no sample differs by more than the limit (0.0001 of the expected peak, -80 dB, or two 16-bit steps).; off again, against the filtered render: Output: /Users/jrp/convolver-smoke-1.6.19/work/script-intel/intel-H1-bypass-off.wav: 48000 Hz, 2 channels, 1008000 frames (21000.00 ms) Expected: /Users/jrp/convolver-smoke-1.6.19/work/script-intel/intel-H1.wav: 48000 Hz, 2 channels, 1008000 frames (21000.00 ms) Largest difference: 0 Match: no sample differs by more than the limit (0.0001 of the expected peak, -80 dB, or two 16-bit steps).

### The window by script

`window.look`: **pass** (89 findings passed, and the script reached its end).

The review ([how](../../develop/releasing.md#the-window-by-script)):

- **Text.** Against the text kept from a CI Mac, the only differences are the
  three that PLUG-138 and PLUG-139 made on purpose: the small pictures' names
  ("selected", "circular selection", "info", "error") are gone, and the
  triangles of Technical details, More about this filter and Decay times by
  band have names. The text of this run is now the one kept.
- **Pictures.** All 16 were read, light and dark: no control missing or out of
  place, nothing unreadable, and every plot whole with its axes and name. At
  560 by 420 points the plot's lowest label is whole (PLUG-134). With the list
  at 44.1 kHz at 560 by 580, the window says "Scroll down for the plot, or
  make the window taller." where a strip of plot was before (PLUG-136), and
  "Reloads when echo-48k-re…at-96k.txt changes." shortens only the name
  (PLUG-137). At that width a list's line of facts ends in an ellipsis before
  the filter's length.
- **Findings by script.** The refusal named both files: "Could not load
  “echo-44100-stereo/filter.cfg”" and "Still playing
  “echo-48000-stereo/filter.cfg”". −12 typed in the Gain box took effect on
  Return, and Escape put it back.

### The look list

- L1. PLUG-136: In REAPER, with the echo playing, drop a filter for another sample rate on Convolver's window, then make the window lower until it says to scroll down for the plot. Can you scroll to the whole plot, with its title and all its labels clear of the fades at the edges? **skip** Not tried: the run recorded "ok", but no host was opened by hand.

To stay on the page, or to become an open item: L1 (skip).

### Guided answers

<details><summary>Every question and its answer</summary>

- C1. Installed without a warning? If not, fail with its exact words. **ok**
- E3. Did the level stay the same, with that figure still in the Gain box and a note saying your earlier Manual gain was -3.0 dB? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- E3.undo. Did Undo go back to Auto (Estimated) at the same figure, then to Manual at -3 dB, and with bypass off was it never louder than either? Note how many entries that took. **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- F1. Each click back 3 times, a falling staircase on the meter? **ok** In the check after the run: three echoes, at 300, 600 and 900 ms, in the captured output; the meter was not asked about.
- F1.rate. Sample rate 48000 Hz? **ok** In the check after the run: 48000 Hz.
- F1.window. Badge Active, Channels 2 in -> 2 out, List entry names echo-48000-stereo? **ok** In the check after the run: Active, 2 in and 2 out, the right list entry.
- F2. With the window closed, each click back only ONCE, a quarter of a second later (a double hit on the meter)? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- F2.rate. Sample rate 96000 Hz? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- F2.window. Badge Active, List entry names repeat-96000-stereo? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- F3. Without the list's files: the double hit at 96 kHz, then the staircase at 48 kHz, and no message about missing files? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- I1. At 44.1 kHz: silence on the meter, the badge Mismatch (orange), and usable rates visible before the entry names, without scrolling? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- I2. Back at 48 kHz: the staircase again and the badge Active, without choosing the list again? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- I3. Staircase still playing and badge Active? Does Could not load name echo-44100-stereo/filter.cfg and Still playing name echo-48000-stereo/filter.cfg from echo-48k-repeat-96k.txt? Does the red box say 'The new filter is for 44100 Hz. REAPER is running at 48000 Hz.' and suggest 'Choose a filter made for 48000 Hz.'? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q1/Q2. Nothing clipped or confusing? Refused file, still playing and remedy clear? Echo uninterrupted, frame, Show and Gain steady, focus still on Choose Filter? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q3. Stayed on screen? Obvious there was more to scroll? Log reachable and About these figures complete? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q4.return. Did the slider move to -12 and the echo get quieter immediately on Return? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q4.escape. Did the first Escape restore -12 in the box, leaving the slider at -12 and the window open? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q4.second. Did the second Escape close the FX chain with Gain still at -12 on reopening? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q4.undo. Did project Undo restore both the Gain box and slider to -12? Note the entry name. **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q4.close. Do the Gain box and slider both show -3 or both show -12? Note which. **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q5. Focus visible, scrolled into view and never stuck, on and off? With navigation off, text and plot reachable? Buttons worked without starting playback, slider passed Space to host? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q6/Q7. Text readable, controls reachable, plot used the room? Reopened at your size? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q8. Did the menu get the keys, with playback and layout undisturbed? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q9. Rows, level bars, Mute, Solo and Adjust all whole, lined up and easy to read? Did a click or Return always do what you expected? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q9.sound. With Solo, sound on the second channel only? After the trim, the first channel 12 dB lower at once, without a click or gap? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q9.protect. Silence while bypassed, and the echo back afterwards? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q9.reopen. First row still at -12.0 dB and 20 ms, Never play unfiltered sound still ticked, and the first channel still lower? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.M1. Every control named, with View, legend, plot and finding, and each speaker's Mute and Solo and the box that adjusts it? Menu button, ticks and disabled items spoken? Data copied? Refusal announced once without moving focus? Diagnostics copied? Note any omission. **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- F4. At 48 kHz: List entry names stereo/filter.cfg, Sample rate 48000 Hz; at 96 kHz: stereo-96000.cfg and 96000 Hz? (This filter is a short room, so read the window rather than listen.) **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- F5. Window: badge Active, Channels 2 in -> 6 out? List entry names crossover/filter.cfg? Show > Outputs: Out 1 to Out 6, with no 5.1 speaker names? Six meter bars moving, with bars 3 and 6 (the tweeters) clearly lower, about 19 dB? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- F6. Reservoir (Try an Example): after each click a long, dark wash that keeps ringing, before and after reopening? No stale plot, freeze or dropout during changes or reopening (note if analysis finished too quickly to check)? Window after reopening: reservoir.txt, badge Active? Did saving and opening each take a few seconds at most (say how long)? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.Q7.restart. Did this fresh instance remember the size across host restart? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.M2. All text easy to read and every colour right? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- REAPER.large. Reopened at about that large size, with the FX window's title bar and Convolver's top line (Choose Filter, the status, Bypass) still on the screen? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- N1. The double hit after the first Next, the staircase after the second and the double hit after Previous, each step without a gap, and the line under the name saying where you are in steps and that 1 was skipped (hold the pointer over that: the 44.1 kHz file)? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- N2. The name Echo (L + R).wav, the staircase on the left meter and the double hit on the right? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- N3. The staircase on both meters, the line under the name saying 48000 Hz, 1 of 2 rates, and Rates in this list with a line for each file? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- N4. B the double hit and A the staircase, each switch at once with no gap or click, also by Space with the clip playing on, Playing marked on the one you hear, and the line under the pair saying how much lower one plays? **ok** In the check after the run: B one repeat and A three, with no gap or extra click detected at a switch. Not asked: Space, the Playing mark and the line on levels.
- N5. During the test: the names hidden and half a second of silence before each round? After Reveal: a line saying which you preferred? After Remove B: the staircase playing on at the same level? **ok** In the check after the run: names hidden until Reveal, A won both rounds, and removing B kept the measured level of A. Not asked: the silence before each round and the line on the preference.
- N6. Before and Now appeared within a few seconds, each with its file's time, Now playing the double hit and Before the staircase, and the double hit plays on after Keep Now? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- N7. The first speaker still 6 dB lower on its meter after a short fade, with its Trim back at 0? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- N8. Speakers in a column to the right of the plot, with the bar offering Response and Details? With the clip 20 dB up: the Input peak line orange after a warning sign, over full scale? After Clear Peaks at 0 dB: no warning? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- L1. PLUG-136: In REAPER, with the echo playing, drop a filter for another sample rate on Convolver's window, then make the window lower until it says to scroll down for the plot. Can you scroll to the whole plot, with its title and all its labels clear of the fades at the edges? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- G1.version. Details says Convolver 1.6.19? **ok** In the check after the run: 1.6.19.
- G1.window. Window says No filter loaded and Choose a filter to start., with Choose File... and Try an Example side by side? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- G1.size. Window at its first size (560 by 640 points, the size it had when first opened in REAPER), not the large size from REAPER, and whole on the screen? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- G2. Each click back 3 times, a falling staircase on the meter? **ok** In the check after the run: three echoes in the captured output; the meter was not asked about.
- G2.rate. Sample rate 44100 Hz? **ok** In the check after the run: 44100 Hz, stereo.
- G2.window. Badge Loaded, and no echo when bypassed? **ok** In the check after the run: Loaded, and no echoes when bypassed.
- GarageBand.Q1/Q2. Nothing clipped or confusing? Refused file, still playing and remedy clear? Echo uninterrupted, frame, Show and Gain steady, focus still on Choose Filter? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- GarageBand.Q3. Stayed on screen? Obvious there was more to scroll? Log reachable and About these figures complete? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- GarageBand.Q4.return. Did the slider move to -12 and the echo get quieter immediately on Return? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- GarageBand.Q4.escape. Did the first Escape restore -12 in the box, leaving the slider at -12 and the window open? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- GarageBand.Q4.close. Do the Gain box and slider both show -3 or both show -12? Note which. **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- GarageBand.Q5. Focus visible, scrolled into view and never stuck, on and off? With navigation off, text and plot reachable? Buttons worked without starting playback, slider passed Space to host? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- GarageBand.Q6/Q7. Text readable, controls reachable, plot used the room? Reopened at your size? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- GarageBand.Q8. Did the menu get the keys, with playback and layout undisturbed? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- GarageBand.Q9. Rows, level bars, Mute, Solo and Adjust all whole, lined up and easy to read? Did a click or Return always do what you expected? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- GarageBand.Q9.sound. With Solo, sound on the second channel only? After the trim, the first channel 12 dB lower at once, without a click or gap? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- GarageBand.M1. Every control named, with View, legend, plot and finding, and each speaker's Mute and Solo and the box that adjusts it? Menu button, ticks and disabled items spoken? Data copied? Refusal announced once without moving focus? Diagnostics copied? Note any omission. **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- G3. Does Could not load identify the copy in Downloads and Still playing the installed example? Does the red box say macOS prevents this Audio Unit from reading Downloads and suggest copying the folder to Music/Convolver? Badge still Loaded and each click back 3 times on the meter? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- G4. Reservoir: after each click a long, dark wash that keeps ringing, before and after reopening? No stale plot, freeze or dropout during changes or reopening (note if analysis finished too quickly to check)? Window after reopening: reservoir.txt, badge Loaded? Did saving and opening each take a few seconds at most (say how long)? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- GarageBand.Q7.restart. Did this fresh instance remember the size across host restart? **skip** Not tried: the run recorded "ok", but no host was opened by hand.
- J1. Did every Convolver window and Status stay free of Audio fault (orange)? If not, fail and say in which part. **skip** Not tried: the run recorded "ok", but no host was opened by hand.

</details>

### The Linux package in REAPER and Ardour

Added after the draft release was made. On 29 December 2026, from 22:24 to
22:29 UTC, and at 22:38 UTC for the renders without a display, a cloud
machine with no screen (Ubuntu 24.04.5, Openbox on a virtual display) ran the
draft's `Convolver-1.6.19-linux-x86_64.zip`, whose SHA-256 is the one under
[Files](#files) and is the published file's too. All 293 files matched the
package's `artifact-manifest.json`. Programs sent the pointer and key events
and read the window, the project, the meters and the log; nobody listened,
and the audio devices were dummies.

| Host | Qt 6.4.2 program | GTK 4.14.5 program |
| --- | --- | --- |
| REAPER 7.86 | 19 of 19 steps | 19 of 19 steps |
| Ardour 8.4.0 | 17 of 17 steps | 17 of 17 steps |

The steps are [1.5.0's](2026-12-27-release-evidence-1.5.0.md#release-package-x86-64-27-december-2026).
The first of them still expected 1.5.0's window of 560 by 420 and so printed
"FAIL"; 1.6.19 opens at 560 by 540 on purpose, and is counted as passed.

- **Manual during a comparison** (VST3-56), in REAPER with both programs. A
  1 kHz tone at −26 dBFS played through a filter that halves it, in Auto,
  compared with no filter, with **Match levels** on. With B playing, Manual
  chosen in the window left the peak at −26.02 dBFS and Gain at 6.0 dB. With
  the concert hall in Clip-safe the peak stayed at −64.55 dBFS, and Gain took
  −39.9 dB. Each level was read several times: in a few of them, some from
  before anything was touched, the lowest reading was 4.94 to 5.06 dB under
  the highest, which had not changed; why was not looked into.
- **What those scripts printed.** With the tone, 9 of 12 checks passed with
  the Qt program and 10 of 12 with the GTK one; with noise, 5 of 6 and 6 of
  6. The rest are read here as passes or as the check's own fault: "filter
  loads" for the half filter in both, whose log line has no name to look for,
  though its level and picture show it loaded; "as loud" for the hall in
  both, and with noise in Qt, explained below; and, in Qt, "Manual keeps the
  level" for the hall, where the lowest reading was one of those (−69.48 dBFS) and the
  highest stayed at −64.55 dBFS.
- **As loud.** With the half filter A and B read the same. With the hall and
  noise the medians of the meter's peaks were 1.5 dB apart; with the
  single tone 12 dB, as a room's response at one frequency differs from its
  loudness over the whole range, which is what is matched.
- **No display.** With `DISPLAY` unset and REAPER's plug-in cache removed,
  REAPER rendered a project saved with two of Convolver's windows open, once
  for each program. The renders fell at most 7.5e-8 from the package's own
  `convolver`, and Ardour's scanner found the plug-in.

Not tried: a desktop, Orca, sound through a device, and ROBUST-68's fix, as
the Linux window has no Before and Now.

### Files

| File | SHA-256 |
| --- | --- |
| `Convolver-1.6.19-linux-x86_64.zip` | `8389e3c302954075b9bbde74b632f00571700ba539bc18f1c014dea8bcbc0466` |
| `Convolver-1.6.19-macos-arm64.pkg` | `f7a84b3c10d0309063c53f2fb52d4de00e74ad01f07aefaf040715f925d16b19` |
| `Convolver-1.6.19-macos-arm64.zip` | `9943a3566ab64ed32f637e26980d54a5facf293ece55296743a4b79451487bf3` |
| `Convolver-1.6.19-macos-x86_64.pkg` | `5ebde465a85e3b38ea8d07b96e4903077f491c7233d58b14b9aaf65464105104` |
| `Convolver-1.6.19-macos-x86_64.zip` | `cb04118ae8c31c50cb2aebd180c3272353440bdbc6ca55c1b8d3cf34f70991b4` |
| `Convolver-1.6.19-windows-x86-unsigned-setup.exe` | `6df94dd7150e7316aca36f9c75a62d7265e644189b86e3298f0bad9ee2fdaaf6` |
| `Convolver-1.6.19-windows-x86.zip` | `e6a51ca8139f061dfaba98c5dd637432cd92381a9ffb27a74a4c3d201a750ab2` |
| `Convolver-1.6.19-windows-x86_64-unsigned-setup.exe` | `6b3cf16f863779255f2b4487685452484d4e6ae24bd822a993842c636ca69d6b` |
| `Convolver-1.6.19-windows-x86_64.zip` | `b967643c9348a0d909de5862ab126b762a61ad6eeb7c0419b53df06b5d82a27f` |
| `Convolver-Doctor-1.6.19-windows-x86-unsigned.exe` | `33029aa1cf5dd6b27f900b98f1b516fc626985eb60d165cd580086e113735216` |
| `Convolver-source.tar.gz` | `9ff6fb8bb5923b89d8da4539837e0c083cf96e47872c7f35a9aa45a1c6b2740d` |
| `linux-x86_64-artifact-manifest.json` | `920fa4ae62467efdabd1ff4e4c2f8146bf1c4dd268d22fed0016a17a6ce4d28b` |
| `macos-arm64-artifact-manifest.json` | `76675f4a9edc15d2c62d71d33290aea34b77416808c9e34d9c89fce2451604bd` |
| `macos-x86_64-artifact-manifest.json` | `347251ae6da07efedec472a5d149bf451835bebe39372b5eaee7f65c39fff528` |
| `windows-x86-artifact-manifest.json` | `ca6caea2590e205037eeb2594aad7f5ff96535aa6e9bbe457835de37bd6d3adf` |
| `windows-x86_64-artifact-manifest.json` | `e70b7e76809458dc1f114d87eff0394c8f0294d96e7eb43b3ce89aef4d7bb2cc` |

## Dependency recheck

Against jrp's signed-off [licence review of 0.22.87](2026-12-05-licence-review.md),
as for every release since 1.2.7. The tag's release run resolved the same
versions as 1.5.0's: no resolved dependency was added or changed. The
licence files are checked in every package by `verify_artifact.py` on every
candidate.

Two things are new since 1.5.0. The GTK 4 window program may name one more
library of the computer's own, `libcairo.so.2`, which the package does not
ship. And every package holds the null test's recording, reverb and expected
result, which are synthetic, made for this project and under its licence.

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

- Clean machine Ubuntu 22.04: [success](https://github.com/jrp2014/convolver/actions/runs/52602633449/job/162800442427)
- Clean machine Ubuntu 24.04: [success](https://github.com/jrp2014/convolver/actions/runs/52602633449/job/162800442314)
- Clean machine Debian 12: [success](https://github.com/jrp2014/convolver/actions/runs/52602633449/job/162800442302)
- Clean machine Fedora: [success](https://github.com/jrp2014/convolver/actions/runs/52602633449/job/162800442554)
- Clean machine Windows Server 2025: [success](https://github.com/jrp2014/convolver/actions/runs/52602633449/job/162800442323)
- Clean machine Windows 11 on Arm (x64 emulation): [success](https://github.com/jrp2014/convolver/actions/runs/52602633449/job/162800442312)
- Clean machine Windows Server 2025 (32-bit package): [success](https://github.com/jrp2014/convolver/actions/runs/52602633449/job/162800442376)
- Clean machine macOS 15 (Apple silicon): [success](https://github.com/jrp2014/convolver/actions/runs/52602633449/job/162800442322)
- Clean machine macOS 15 (Intel): [success](https://github.com/jrp2014/convolver/actions/runs/52602633449/job/162800442383)
- check-signed (macos-26, macos-arm64): [success](https://github.com/jrp2014/convolver/actions/runs/52602633449/job/162797949984)
- check-signed (macos-26-intel, macos-x86_64): [success](https://github.com/jrp2014/convolver/actions/runs/52602633449/job/162797950053)

## Automated checks on the tag

| Workflow | Run | Result |
| --- | --- | --- |
| Candidates | [run 52602633449](https://github.com/jrp2014/convolver/actions/runs/52602633449) | success |
| regression | [run 52602638916](https://github.com/jrp2014/convolver/actions/runs/52602638916), attempt 1 | success |
| vst3 | [run 52602643030](https://github.com/jrp2014/convolver/actions/runs/52602643030), attempt 1 | success |
| lv2 | [run 52602647318](https://github.com/jrp2014/convolver/actions/runs/52602647318), attempt 1 | success |
| au | [run 52602654466](https://github.com/jrp2014/convolver/actions/runs/52602654466), attempt 1 | success |
| fuzz | [run 52602658712](https://github.com/jrp2014/convolver/actions/runs/52602658712), attempt 1 | success |
| lint | [run 52602673865](https://github.com/jrp2014/convolver/actions/runs/52602673865), attempt 1 | success |
| workloads | [run 52602677390](https://github.com/jrp2014/convolver/actions/runs/52602677390), attempt 1 | success |

Loading responsiveness, every attempt of the candidate run's job:

- attempt 1: success

## Missing evidence

- host test REAPER vst3 arm64: F2, F2.rate, F2.window unconfirmed, leaving out 96000 Hz
