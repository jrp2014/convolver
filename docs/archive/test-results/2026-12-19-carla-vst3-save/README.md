<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Carla 2.5.10 saves the previous VST3 settings with the rack slot off

19 December 2026. Carla displayed the new **Latency** and **Gain mode**
but saved their previous values while the rack slot was off. Switching the
slot back on let the changes reach Convolver without entering them again.
See the [Carla workaround](../../../use/plugin-hosts.md#carla).

## Test setup

- Ubuntu 26.04.1 LTS ARM64 in Parallels on Apple silicon. Carla
  `2.5.10-0ubuntu4` hosted VST3 through JUCE 7.0.1 with **Use Chunks**
  selected. Automated mouse clicks operated Carla's window on a private
  Xvfb display. JACK used its dummy driver at 48 kHz and 512 frames.
- Convolver 1.4.13, built from tag `v1.4.13` (`c4bc152a`) in Release mode
  with GCC 16.2 and PFFFT. This was a source build, with no release
  package checksum. The filter and input came from the
  [stereo example](../../../../examples/first-use/stereo/), 2 in → 2 out.

## Reproduce in Carla

1. Open a project with the stereo filter loaded. With the rack slot on,
   set **Gain mode** to **Auto (Estimated)** and **Latency** to 256 frames
   in **Parameters**. Save the project.
2. Turn off the slot with its rack power button. Set **Gain mode** to
   **Clip-safe (Static)** and **Latency** to 1,024 frames. Both controls
   show the new values. Click **Save**. Save a second copy of the project
   file outside Carla to keep this result for comparison.
3. Leave the slot off and save again. Even 21 seconds after the first
   save with the slot off, the saved settings were still 256 and Estimated.
4. Switch the slot on, let audio run and save without touching either
   control. Reopen each project in a fresh process. For the copy saved
   with the slot off, switch it on after reopening to measure playback.

The comparison decoded the VST3 component state inside each separate
Carla project file. The window also showed 256 and Estimated when a fresh
Carla process reopened the file saved with the slot off. Separate Carla
engine processes played the example through JACK and recorded the output.

| When saved | Latency and Gain mode in the file | Measured delay and gain after reopening |
| --- | --- | --- |
| Slot on, ordinary edits | 1,024 and Clip-safe | 1,024 frames, −3.24606 dB |
| Slot off during edits and save | 256 and Estimated | 256 frames, −1.20512 dB |
| Same edits, slot switched back on before saving | 1,024 and Clip-safe | 1,024 frames, −3.24606 dB |

With the slot on and VST3 **Bypass** selected, the saved file also held
1,024 and Clip-safe. The rack power button and **Bypass** have different
effects. The measured delays above come from the audio, independently of
the latency Carla reports to JACK.

These are the relevant Convolver log messages from the original instance,
with timestamps in UTC. The complete temporary log was not retained.
The last two entries appeared when the slot was switched back on.

```text
00:34:08 Gain mode set to Estimated: gain -1.2 dB (Estimated).
00:34:09 Latency changed from 1024 to 256 frames; the sound paused briefly while the filter engine restarted.
00:35:04 Gain mode set to Clip-safe: gain -3.2 dB (Clip-safe).
00:35:04 Latency changed from 256 to 1024 frames; the sound paused briefly while the filter engine restarted.
```

## Why the settings were missing

Carla stops calling JUCE's audio processing function when the slot is off.
In the JUCE 7.0.1 VST3 host, changing a parameter updates a cache. The
next audio block passes the change to the plug-in and queues the controller
update. Saving flushes queued controller updates, but the new values are
still in the first cache if no block has run.

A small host without Carla loaded the same Convolver binary and the
256-frame project state. It changed both controls to 1,024 and Clip-safe
and read back the component state before and after one block. The same
test ran with processing active and with resources released before editing.

| JUCE host | Immediately after edits | Prepared again, before processing | After one block |
| --- | --- | --- | --- |
| 7.0.1 from Carla | Previous settings | Previous settings | New settings |
| 9.0.3 | New settings | New settings | New settings |

The component bytes matched the corresponding Carla saves exactly.
Carla's `juce_VST3PluginFormat.cpp` matched upstream JUCE 7.0.1 byte for
byte. In `juce-framework/JUCE` commit
`210ed82ca26b047b2e00f0d8f913996a2dc9228c` (5 January 2023), JUCE began
sending edits to the controller without waiting for an audio block.

These results concern the JUCE host in the tested Ubuntu build.
Carla's native VST3 host and other releases were outside this comparison.
No Convolver code changed.
