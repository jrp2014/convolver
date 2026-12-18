<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# VSTHost 1.57 and 1.58 with 32-bit Convolver on Windows

18 December 2026. This record explains why a stereo reverb could stay
audible when Convolver showed **Bypassed**. For the workaround, see the
[VSTHost guide](../../../use/plugin-hosts.md#vsthost).

**In short:** VSTHost 1.57 accepted edits from Convolver's window but
sent the audio processor the controls' positions in a list instead of
their VST3 parameter IDs. VSTHost's own Bypass command used the correct
ID. In 1.58 both routes worked.

## What the recorder captured

![Middle C and the reverb tail. In 1.57 only host bypass removes the tail. In 1.58 editor bypass and Mix at 0% also remove it.](scope.png)

The chart shows the left channel of two VSTHost Wave Recorder captures
with the same unmodified Convolver 0.22.87 module. Each row shows 10 ms
of a sustained note and the first five seconds after release. The release
plots show the peak magnitude in successive 26 ms intervals.

| VSTHost | Convolver | Editor Bypass | Mix at 0% | Host Bypass |
| --- | --- | --- | --- | --- |
| 1.57 | 0.22.87 | Wet | Wet | Dry |
| 1.58 | 0.22.87 | Dry | Dry | Dry |
| 1.57 | Local 1.4.10 | Wet | Wet | Dry |

On both channels, dry matched the input sample for sample. Wet matched
the initial fully filtered note within one 16-bit PCM unit. Over the
interval from two to seven seconds after onset the wet signal peaked at
1,182 units and the dry signal was silent.

### Playback method

Windows 11 ARM64 build 10.0.26300.10251 in Parallels ran the x86 host
and x86 plug-in in one process. The filter used PFFFT, 44.1 kHz, two
inputs and two outputs. The host settled on a maximum of 1,764 frames
per block. The [session logs and control readings](sessions.txt) show
the change from the initial block limit.

1. Start a clean host with hardware audio and MIDI disabled. Route the
   Wave Player through Convolver with **Add to Input** on. Load a
   synthetic 314,543-tap stereo impulse response with a 7.13 s decay,
   identical channels and a worst-case gain of +37.9 dB. Set manual
   gain to +3.5 dB, latency to zero and Mix to 100%.
2. Keep the engine running. Record one-second middle Cs, twelve seconds
   apart. Start fully wet. Between notes, after the tail has died away,
   tick editor Bypass, clear it, drag Mix to 0%, restore Mix to 100%
   and engage host bypass, then clear host bypass. Each drag takes
   about half a second in 20 steps.
3. Compare seven seconds from each of the six onsets with the dry
   input and the first wet note. The onsets in the recordings were at
   5, 17, 29, 41, 53 and 65 seconds.

Two more runs on 1.57 with 0.22.87 changed the controls during the
note and during the tail. The editor controls left both recordings wet.
Host bypass cut off the effect about 0.72 s after onset in the first
case and 2.73 s after onset in the second. These times locate the edits
in the recordings.

The Wave Player reproduced the symptom without a sampler. VSampler 3
loaded alongside Convolver, but its demo produced no sound in a separate
MIDI test. This record covers synthetic playback under x86 emulation.

## Which changes reached the processor

The [trace extracts](trace.txt) include the 1.57 tracing edition with
unmodified 0.22.87. For example, the host logged the start of the Bypass
edit as `beginEdit(1000/4)` and then `performEdit(4, 1.00000) OK`.

To identify what the numbers meant, a private build of 1.4.10 recorded
the IDs and values sent by the editor and received in the processor's
input queues. A second build changed only the order of registration.
The IDs in both builds stayed the same. Positions count from zero.
In the extracts, `EDIT` records an editor change, `SET` a host change
to the controller and `IN` a point arriving at the processor.

| Control | VST3 ID | Processor received in 1.57 | After reordering in 1.57 | Either order in 1.58 |
| --- | ---: | ---: | ---: | ---: |
| Editor Gain | 0 | 0 | 2 | 0 |
| Editor Bypass | 1000 | 4 | 1 | 1000 |
| Editor Mix | 1003 | 2 | 5 | 1003 |
| Host Bypass | 1000 | 1000 | 1000 | 1000 |

Each run accounted for all 46 values in order, including all 40 Mix
steps. The IDs returned by 1.57 followed the new positions. Even Gain
stopped working when it moved away from position zero. Convolver has
no parameters with IDs 1, 2, 4 or 5, so those changes left the audio
settings untouched. This explains why the window changed while the sound
stayed wet. The engine kept running and the host accepted every edit.

## Files tested

The packaged module came from v0.22.87 (`0f471e7e`). The local builds
used 1.4.10 (`40cf0aa8`). The commit field beside the VST3 SDK version
in the logs identifies the SDK.

| File | SHA-256 |
| --- | --- |
| Convolver 0.22.87 Windows x86 package | `f166767d8811aa8df94575cd0db23eaba508e069f590650c4722cd09500a168a` |
| Local 1.4.10 x86 module used for playback | `5a8dfe47e37e19b860e9a27855b2383428284c6c8c34b38a54d6376245cef0ef` |
| VSTHost 1.57 x86 archive | `dd52a1659c6692fa12e03fec2e4467ebfb3050e380c307cea6723821175b569e` |
| VSTHost 1.58 x86 archive | `41e9f570f8f7286114c4429721cb6741da59534ccac1c8dd184ad2213a74bb7e` |
