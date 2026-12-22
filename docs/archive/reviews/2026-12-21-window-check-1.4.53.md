<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Convolver 1.4.53 in Mac and Windows hosts, 21 December 2026

[Window checks](../../develop/host-testing.md#the-window-in-a-host) ·
[Host compatibility](../../project/host-compatibility.md)

**REAPER took keys meant for the plug-in on both systems.** On macOS Space
started playback on two focused controls. On Windows Escape applied an edit
and closed the window. Changing REAPER's keyboard routing on Windows
restored both Return and Escape. Narrator gave the Gain slider's position
as a percentage even when the box showed −12 dB.

These were scripted interactions with the released plug-ins in real hosts.
The observations come from the windows, keyboard focus, host parameters,
meters, VoiceOver captions and Narrator Speech Recap. No listening test,
independent Windows tester or newcomer's walkthrough took place. This
version predates Response and the later scrolling and resizing changes.

## Setup

Both REAPER 7.86 sessions used private profiles, stereo tracks, the packaged
48 kHz transients, 512 frames and **Choose Filter › Try an Example › Echo**.
The refusal test opened `examples/echo-44100-stereo/filter.cfg` at 48 kHz.
The logs use ~ for the home directory and LF line endings.

- [Mac log](../test-results/2026-12-21-window-check-1.4.53/mac.txt).
  macOS 27.3 (26C62), Apple silicon, 1728 × 1117 points, built-in microphone
  and speakers, Accelerate (vDSP). Arm64 package SHA-256
  `6ae5bbd64db8897925a81f71533b2752b01c75b10af38af25bf11cdc033d1137`.
- [Windows log](../test-results/2026-12-21-window-check-1.4.53/windows.txt).
  Windows 11 Pro for Workstations build 26300 on Arm in Parallels, 250%
  scaling (240 dpi), x64 hosts and plug-in under emulation, PFFFT.
  Windows x64 setup SHA-256
  `b42ab5e6c0afec2d81c63687723c300900879bccea66ac255a18ea6498681664`.

## Mac

REAPER used VST3. GarageBand used the Audio Unit.

- **W1. Speakers.** Out 1, Front left, In 1 and Out 2, Front right, In 2
  both peaked at −24.1 dBFS. Current levels changed from −47.2 and −27.3
  to −37.1 dBFS on both outputs.
- **W2. Clear Peaks.** Expected a new measurement with the settings
  unchanged. After typing and applying −12 dB the peak still read −24.1.
  Clear Peaks restarted it at −36.1 dBFS. Gain stayed at −12 dB.
- **W3. Undo.** One drag from −12 to −4 dB made one *Edit FX parameter*
  entry. One REAPER undo via ReaScript restored −12 dB in the window and
  host. The peak after clearing went from −28.1 back to −36.1 dBFS.
- **W4. Technical details.** No clear scroll cue at rest. A line was cut
  in half. Scrolling reached Processing time and the full Log line close
  to the bottom edge. The same happened again after a refusal in Dark.
- **W5. Keyboard navigation.** With Keyboard navigation on, Tab from the
  name reached Bypass, Details, Technical details, Copy Diagnostics, Show
  Log in Finder, the scroll bar, Gain mode, Gain slider and box, Mix slider
  and box, then Latency. Two stops reported the FX window before REAPER's
  preset and toolbar. Shift-Tab went back through to Choose Filter. A
  refusal added its text and Choose File before Details. In a fresh session
  Space on Technical details started playback and left it closed. Space on
  Copy Diagnostics also started playback and its label stayed unchanged.
  [Focus and transport readings](../test-results/2026-12-21-window-check-1.4.53/mac-space.txt)
  show elapsed seconds, playback position in seconds and play state on the
  numeric lines. Both presses took the state from stopped (0) to playing (1).
- **W6. VoiceOver.** Captions included “echo.txt”, “selected, image”,
  “Active, Status”, “Bypass, unticked, checkbox”, “Filter description”,
  “Show, radio group”, the peak summary, Clear Peaks and both outputs.
  Playback gave “Manual, Gain mode, pop up button”, “−12 dB, Gain, slider”,
  “−12, contents selected, Gain (dB), edit text”, “100% wet, Mix, slider”,
  “100, contents selected, Mix (% wet), edit text” and “0 frames, Latency,
  pop-up button”. Both boxes had names.
- **W7. Refusal and copy.** The window identified both files. One delayed
  caption said “Could not load ‘echo-44100-stereo/filter.cfg’.” A longer
  repeat showed Copy Diagnostics and its help instead. Copy put the report
  on the clipboard and the button changed to Copied. Neither repeated
  clicks nor an accessibility press captured “Diagnostics copied”.
  Caption sampling leaves the spoken confirmation, a single immediate
  refusal and focus across the file sheet unverified.
- **W8. Dark.** After enabling REAPER's *Allow 10.14+ dark mode* and
  restarting, [Speakers](../test-results/2026-12-21-window-check-1.4.53/dark-speakers.png),
  the [refusal](../test-results/2026-12-21-window-check-1.4.53/dark-refused.png)
  and [Mismatch](../test-results/2026-12-21-window-check-1.4.53/dark-mismatch.png)
  were legible. Disabled controls were dim. No panel stayed light.
  Expanded details still cut a line as in W4. That capture contains a
  local path and is omitted.
- **W9. GarageBand 10.4.15.** In a copy of the smoke project, Echo replaced
  Reservoir on the stereo 44.1 kHz transients track (up to 1024 frames).
  The badge read Loaded. Both outputs moved and peaked at −24.1 dBFS.
  Tab cycled through Outputs, Clear Peaks, Gain mode, Gain slider and box,
  Mix slider and box, Latency and Choose Filter, staying inside the group.
  Shift-Tab reversed it. VoiceOver reached Loaded, Show, the peak, Clear
  Peaks, both output lines, “0 dB, Gain, slider”, “100% wet, Mix, slider”,
  both named fields and “0 frames, Latency, pop-up button”. The window
  showed Outputs without speaker assignments.

### Mismatch picture

For the [troubleshooting picture](../../use/troubleshooting.md#a-plug-in-plays-silence),
REAPER reopened the saved 48/96 kHz list with project and device at 44.1 kHz.
Both channels read zero on all 237 meter polls in seven seconds. Mismatch
recurred after the restart in Dark. Returning to 48 kHz restored Active
without reloading the list.

## Windows

REAPER used the floating VST3 window. The
[focus trace](../test-results/2026-12-21-window-check-1.4.53/windows-tab.txt)
records the controls and their positions in both directions.

- **N1. First use.** “No filter loaded”, “No filter” and a blue box with
  “Audio passes unchanged” pointed to Try an Example. After Echo the badge
  turned green and read Active. Outputs became
  [Speakers](../test-results/2026-12-21-window-check-1.4.53/N2-speakers.png)
  and both readings moved.
- **N2. Tooltips.** All 18 targets showed a tooltip, including all three
  Host and signal lines and both diagnostics buttons. No definite clipping
  or persistent tooltip. A fading one covered part of a refusal briefly.
- **N3. Gain box.** Space entered a space and left REAPER stopped. Return
  left a pending edit and Escape applied it on closing the window. The
  [routing comparison](#reaper-keyboard-routing-on-windows) reproduced both.
- **N4. Tab and trackbar.** From the Gain box, Tab reached Mix slider and
  box, Latency, REAPER's preset, +, Param, 2 in+out, UI and a host checkbox
  with no name in the trace. Then Choose Filter, Bypass, Speakers, Clear
  Peaks, output text, Gain mode, Gain slider and box. Shift-Tab reversed
  the order. With −24 pending, a trackbar click set −6.5 dB and one undo
  restored −12. Ctrl-click with −24 pending set 0 dB and one undo restored
  −12. Both repeated. Bypass reported unfiltered input and switching it
  off restored the filter.
- **N5. Refusal.** The [red box](../test-results/2026-12-21-window-check-1.4.53/N5-refused.png)
  named `echo-44100-stereo/filter.cfg` under Could not load and
  `echo-48000-stereo.cfg` from `echo.txt` under Still playing. It asked for
  a 48000 Hz filter. The badge stayed Active and both meters kept moving.
- **N6. Technical details.** A visible scroll bar led to Processing time
  through Log. The report showed no measured real-time blocks just after
  a host restart.
- **N7. Narrator.** On two passes at −12 dB,
  [Speech Recap](../test-results/2026-12-21-window-check-1.4.53/N7repeat.png)
  showed “Gain, slider, 48%”, then “49%” twice and “50%” twice after
  two Right presses. The box and host agreed on −10.9 dB. Right at
  “Mix, slider, 100%” went no higher. After lowering Mix and refocusing,
  Recap showed “Mix, slider, 98%”, “99%” twice and “100%” twice, without
  “wet”. Duplicate strings do not establish how often they were spoken.
  Two fresh refusals, clearing with Echo between them, gave no automatic
  headline in Recap. Moving to the message exposed Still playing, source,
  cause and fix. Copy gave “Copy Diagnostics, button”, “Copied, button”,
  “Copy Diagnostics, button”. NVDA was untested.
- **N8. Audacity 3.7.9 x64 portable.** **Realtime Effects › Add effect ›
  VST3 › Convolver** opened the whole window. With the same 48 kHz file,
  Echo went from Waiting for host to Active on playback. The host ran at
  44.1 kHz stereo, up to 512 frames. The outputs changed from −55.8 and
  −35.8 to −26.8 and −46.8 dBFS and both peaked at −24.0 dBFS.

### REAPER keyboard routing on Windows

Right-click the floating FX window's title bar to change **Send all
keyboard input to plug-in**. Compare the Gain box with REAPER's parameter
after each edit.

| Setting | Return | Escape |
| --- | --- | --- |
| Off, the initial setting | Box showed −12, host still at 0 dB after two seconds. Tab applied −12. | Typing −3 then Escape closed the window and applied −3. Repeated after reopening. |
| On | Applied −12 dB. | Reverted −3 to −12 and kept the window open. |
| Off again | Box showed −8, host stayed at −12 dB. Tab applied −8. | Closed the window and applied −2. |

The [host readings](../test-results/2026-12-21-window-check-1.4.53/windows-reaper.txt)
show the effect of the routing choice. The cause within the host or plug-in
remains open. No equivalent workaround was verified on macOS.

### Second-host control

Carla 2.5.10 win64 failed opening the test project. It also failed with
only its internal audio-file player and no Convolver. Both events named
`libcarla_standalone2.dll` at `0xee982`. There was no Convolver start in
that process. This is why N8 used Audacity. The crash cannot be attributed
to Convolver from this run.
