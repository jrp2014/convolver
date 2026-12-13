<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Mac session on the open TODO items, parts 2 to 6, 13 December 2026

> **Dated record.** Parts 2 to 6 of jrp's guided session for the TODO items
> that need his Mac ([part 1](2026-12-11-mac-todo-session.md)), run from
> 01:01 to about 01:55 UTC on an Apple M5 Max on mains power, macOS 27.2.1
> (26B131), with REAPER 7.86 (arm64), GarageBand 10.4.15 and Audacity
> 4.0.2, the MacBook Pro's own speakers and microphone. Parts 2, 3, 4 and 6
> used the installed, signed and notarized 1.2.19 Apple silicon installer
> (SHA-256 `aec10685…`, as the
> [release evidence](2026-12-12-release-evidence-1.2.19.md) records it;
> Audio Unit executable `80691a58…`, VST3 executable `c666ff5d…`, both
> valid on disk), FFT backend Accelerate. Part 5 built `main` at
> `57e00499` (1.3.9) in Release, never installed. The hosts were driven by
> automated native interaction; audio results come from captures of the
> Mac's output (24 kHz stereo), REAPER's meters and Audacity's exports, and
> the record claims no listening by a person. The session log, the
> Convolver and host logs, 32 screenshots, the captures and the timing
> files (98 files, checksums verified) stay with jrp's evidence.

## Part 2: REAPER (VST3), 48 kHz, 128 frames

- **Presets and bypass (check 1).** With no filter, Status read `No
  filter: audio passes unchanged…`. The identity, echo and repeat presets
  loaded through REAPER's preset menu: on the meters, dry and identity
  peaked at 0.125; echo at 0.0625, then 0.03125, 0.015625 and 0.0078125
  about 300 ms apart; repeat about 250 ms apart. REAPER's FX bypass gave
  the dry signal and then the echo again, with no unexpected dialog.
- **A file chosen in the window (step 9, VST3-17).** `repeat-48000-stereo`
  chosen with **Choose Filter** read Active, and the log recorded the
  load. REAPER's top undo entry stayed *Add FX* before and after: the
  choice added no undo entry. The project was already marked changed, so
  whether the choice marks it was not seen.
- **Gain, Mix and Undo (step 9).** After a Gain drag to −18.4 dB, ⌘Z with
  the FX window in front did not bring back 0 dB, although REAPER's undo
  history held *Edit FX parameter*; a second drag to −12 dB also stayed
  after ⌘Z. *Edit › Undo* in REAPER's main window was not tried, so
  whether the drag undoes in one step is not known. Mix 0% and
  Option-click resets worked. Choosing Auto (Estimated) first showed the
  earlier −18.4 dB and then the disabled box at +2.5 dB; Manual brought
  back −18.4 dB.
- **Typing in the Gain box (step 9).** A Space typed in the box went into
  the box as a leading space while REAPER kept playing; the entry was
  corrected to −6.
- **Latency while playing (step 9).** 1024 frames chosen while playing:
  REAPER showed 0/0 and then 1024/1024 samples of delay compensation at
  once, and the log recorded the brief pause. **Copy Diagnostics** showed
  *Copied*. Saved, an empty project opened and the project reopened in the
  same REAPER process: Gain −6 dB, Mix 50%, Latency and delay compensation
  1024, with audio. REAPER was not quit for this step.
- **Wrong host rate, then a file that does not fit (steps 12 and 13, in
  that order).** With the 48 kHz echo, the host at 44.1 kHz showed
  Mismatch and silent meters; back at 48 kHz the echo returned without
  being chosen again. Then a wrong-rate file chosen while playing left the
  echo playing and Active, with the red explanation naming the rate and
  the remedy. Whether the window stays usable near the bottom of the
  screen was not checked (PLUG-76).
- **Keyboard recovery (PLUG-76).** With *Keyboard navigation* off in
  macOS (`AppleKeyboardUIMode` 0), Tab went twice round REAPER's and the
  window's text fields without reaching **Choose Filter**, as macOS moves
  only between text fields in that mode. The menu, opened with a click,
  then worked with Down and Return: the refusal cleared and the double hit
  returned. No run with *Keyboard navigation* on.
- **A preset at another rate.** REAPER's preset menu with the 44.1 kHz
  identity preset at 48 kHz made the track silent, Status asked for
  44100 Hz, and the 48 kHz echo preset brought the sound back.
- **The 2→6 crossover (step 11, partly).** On a six-channel track the
  crossover read two inputs and drove six outputs (peaks 0.061, 0.067,
  0.0074, 0.058, 0.062 and 0.0069). Mix was disabled and the window said
  bypass plays silence. REAPER's own FX bypass left the dry input on
  channels 1 and 2 (0.125) and 3 to 6 at zero; Convolver's Bypass
  silenced all six, as the window said. The guide's render and
  `convolver --compare` were not run.

## Part 3: GarageBand (Audio Unit), 44.1 kHz stereo

`auval` passed. An eight-second cycle of the packaged stereo click
fixture played on one track, metronome off.

- **Presets, bypass, save and reopen (check 5).** No filter gave dry clicks
  near 0.125; identity unchanged; echo about 0.062, 0.031, 0.016 and 0.008
  at 300 ms; repeat about 0.062 and 0.031 at 250 ms. GarageBand's plug-in
  power button gave the dry clicks and then the echo. After quitting and
  reopening, the echo was Active, 900 ms long with 300 ms spacing. With
  repeat, Latency 256, a typed Gain of −12 dB and Mix of 50%, quitting
  and reopening brought back −12 dB, 50% and 256 frames. Two simulated Mix
  drags left Mix unchanged, so the drag is undecided.
- **The track in time after a Latency change (checks 5 and 8).** A second
  track held the same clicks without Convolver; Convolver's track had Gain
  0 dB and Mix 0%, so in time the two add to one hit near 0.25. Latency
  512 chosen while stopped showed `pending: the previous latency still
  plays`, and playback began with one combined hit near 0.249. Changing
  Convolver's Latency from 512 to 1024 while playing (log: `Latency changed
  from 512 to 1024 frames; the sound paused briefly while the filter engine
  restarted`) split every hit into two near 0.125, 11.625 ms apart, for the
  rest of the cycle. 512 frames at 44.1 kHz are 11.61 ms, and the capture's
  steps are 0.042 ms. After saving, quitting and reopening at 1024 the hits
  were single again. From 1024 to 512 while playing split them the same
  way, and stopping and starting playback made them single again. So
  GarageBand applied the new latency only at the next playback, where
  REAPER (part 2) applied it at once; the
  [Latency guide](../../use/plugin-settings.md#latency-and-tail) says hosts
  differ here.
- **Recent files and Reload (check 5).** The recent list held repeat and
  several entries labelled alike, `echo-44100-stereo`. The menu names a
  file only by itself and its own folder, so copies in different places
  look the same (PLUG-100). A recent entry
  in Downloads was refused with the AU-22 advice; an echo entry that could
  be read, and **Reload filter.cfg**, kept Active and the echo playing.
- **Appearance.** Readable in macOS's light and dark appearances;
  GarageBand kept the plug-in's window dark in both.
- **The gap under Mix (PLUG-77).** Screenshots in REAPER with the 2→6
  crossover (Mix's note shown) and in GarageBand with a stereo echo (note
  hidden) show both spacings; jrp closed PLUG-77 on them.
- **VoiceOver (check 5, AU-6): not done.** With VoiceOver on, its speech
  followed another window while GarageBand took the keystrokes, so there
  was no spoken walkthrough and no Gain change by VoiceOver. The
  accessibility tree, read separately, exposed **Choose Filter**, Gain
  mode, Gain, Mix, Latency, **Technical details** and **Copy
  Diagnostics**.
- **A file that does not fit (PLUG-76).** With the 44.1 kHz echo playing,
  the installed 48 kHz echo was refused and the echo played on; the red
  explanation gave both rates and the remedy. Both files are called
  `filter.cfg`, so the wording did not say which one was refused; DIAG-33
  (pull request #624, after 1.2.19) since names each one's folder. The name
  and **Choose Filter** stayed in place; the window grew to show the lower
  controls. Placement near the bottom of the screen was not checked. Ten
  Tabs did not reach **Choose Filter**; choosing the recent repeat from
  the menu brought back the double hit and removed the extra space.
- **A preset at another rate.** A 48 kHz echo chosen from the header gave
  Mismatch and silence, and the 44.1 kHz echo brought back Active and the
  300 ms repeats.

## Part 4: Audacity (VST3), 48 kHz

User presets in the Library did not appear in Audacity's menu by
themselves, so two temporary Audacity presets were made through the
vendor menu and removed afterwards.

- **Presets during playback, bypass, save and reopen (check 4).** The
  identity, echo and repeat presets changed while playing without a
  restart, and the window read Active. An older saved state showed `Saved
  filter (no name)` beside Audacity's own preset label. The effect's power
  button during playback gave the dry 0.125 between staircases with no
  obvious click in the sampled switch. After saving, quitting and
  reopening, the peaks were 0.063, 0.032, 0.016 and 0.008 at 300 ms.
- **Applied, not played (check 4).** The echo applied to 0 to 5 s and
  exported: the first sample above 0.001 was frame 48001 in both the
  original and the result, so the effect added no shift.
- **Exports compared with the CLI (checks 4 and 10).** Five 32-bit float
  exports of `first-use/stereo` matched its `expected.wav` with
  `convolver --compare`: a preset of jrp's own made with
  `convolver-preset` and applied from Audacity's preset menu, before and
  after quitting and reopening; the `.cfg` chosen with **Choose File…** in
  a fresh instance before any playback, exported with the window open and
  again after saving, quitting and reopening; and a two-entry list,
  chosen before playback, that picked the stereo entry at 48 kHz.
  Audacity wrote 8192 frames against the reference's 7144; the largest
  difference was 7.45e-08, −137.11 dB relative to the reference's peak.
  The five audio data chunks have the same SHA-256.
- **A wrong message while waiting (DIAG-38).** Right after that `.cfg` was chosen,
  the badge read *Waiting for host* and *Host audio settings* read *Not
  sent by the host yet*, but the note under Mix said `The filter does not
  suit the host's audio settings, so there is no dry signal: Mix has no
  effect, and bypass plays silence.`
- **Gain, Mix and Latency.** Drags to −8.3 dB and 47.3% with the
  transport stopped, and back to +0.2 dB and 99.8% while playing, changed
  the peaks from about 0.078 to the staircase near 0.064. Latency 1024
  while playing: the log reported the restart at once, the window read
  Active and *Adds 21.3 ms*, and the clicks moved from about 0.32 s to
  0.34 s in the recording, with no dry track to compare with.
- **A preset at another rate, and a mono track.** The 44.1 kHz identity at
  48 kHz gave Mismatch and silence, also after stop and play, and the
  echo brought the staircase back. A project whose only track was mono
  still started Convolver with 2 in and 2 out at 48 kHz, Active, with
  repeats every 300 ms, also after saving and reopening.

## Part 5: load timing and the restore benchmark

`convolver_vst3_lifecycle` and `convolver_au_lifecycle` with
`--load-timing --small-blocks --warm` on the Release build of `57e00499`
qualified on this Mac and passed 10 of 10 each, the 30 s filter with its
history full at 64 and 128 frames among them. Every one of the 142 plug-in
phase rows had no late callback; at 64 and 128 frames the longest call
into the plug-in took 0.05 ms in the VST3 and 0.17 ms in the Audio Unit,
and the latest wake 0.09 ms, against periods of 1.33 and 2.67 ms. The
reset that took over half a 64-frame period on CI's virtual machine
([load timing](../../develop/load-timing.md)) took 0.05 ms here.

`convolver_vst3_restore_benchmark --trials 7` (medians, ms):

| Filter | State | `setState` | `setActive` | First block | `getState` | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 s | 0.4 MB | 0.2 | 0.4 | 0.3 | 0.0 | 0.9 |
| 30 s | 11.5 MB | 4.2 | 8.1 | 0.2 | 1.5 | 14.0 |
| 120 s | 46.1 MB | 16.6 | 32.2 | 0.2 | 3.7 | 52.7 |

At 120 s, preparing the engine took 31.6 ms, finding the filter's key
13.3 ms, the gain figures 6.8 ms and reading the state 4.0 ms. The build
warned of duplicate linker inputs and of Homebrew's libsndfile being built
for a newer macOS than the deployment target.

## Part 6: a 30 s reverb at Latency 0 (check 9, PERF-2)

- **REAPER, 128 frames at 48 kHz.** 61 s of playback: clicks with the
  reverb's wash and no crackle in the captured excerpt; REAPER's FX
  reading about 0.05 to 0.07%, delay compensation 0/0. Latency 0 to 1024
  to 0 and a change to the echo and back while playing each paused the
  sound briefly, then Active returned. With a dry reference track, Mix 0%
  and Latency 1024, saved and reopened in the same REAPER process: 1024
  came back with 1024/1024 compensation, and the hits added to about 0.25
  against 0.125 on the reference.
- **GarageBand, 44.1 kHz.** Over 60 s at Latency 0, the click and wash were
  present early and midway, with no all-zero gap of 20 ms or more in the
  steady part. GarageBand offered no small-buffer setting; the Audio Unit
  was given blocks of up to 1024 frames and the actual buffer is not
  known. Latency 0 to 1024 while playing gave 1.09 s of digital silence
  (64.18 to 65.27 s in the capture): the restart cut the wash, and sound
  came back with the next click of the cycle, as the
  [Latency guide](../../use/plugin-settings.md#latency-and-tail) says a
  change while playing does.

## Not covered

A person listening, VoiceOver, keyboard recovery with *Keyboard
navigation* on, REAPER's main-window Undo, the guides' stereo and
crossover journeys with their renders (check 3), placement near the bottom
of the screen, GarageBand at a small buffer, projects saved by 0.12.12
(check 9), and quitting REAPER between saving and reopening.
