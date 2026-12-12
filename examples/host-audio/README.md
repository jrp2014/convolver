<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Audio for listening checks in a host

Use [transients-48000-stereo.wav](transients-48000-stereo.wav) as the source
track for the [REAPER smoke test](../../docs/develop/host-testing.md#reaper-vst3),
or for listening checks in another host. It is a 20-second, 48 kHz stereo
16-bit PCM WAV, peaking at -18.06 dBFS. Start with playback volume low.
Every package carries it in `examples/host-audio/`, with
`transients-44100-stereo.wav`, the same clip at 44.1 kHz for a project at
that rate, such as GarageBand's.

Import it onto a stereo track at time zero in a project at its rate. This is
**input audio**, not an impulse response to load into Convolver. Use it for
the smoke test's listening and settings checks. For the
[stereo](../../docs/use/check-a-stereo-filter.md) and
[crossover](../../docs/use/check-a-crossover-in-a-host.md) numerical comparisons,
keep using those guides' supplied first-use inputs and expected outputs.

| Time | What you hear |
| --- | --- |
| 0–1 s | Silence |
| 1, 2, 3 s | A short click on the left, then right, then both channels |
| 4, 5, 6 s | The same left, right, both pattern again |
| 8–15 s | Sustained harmonic tones: 220 Hz fundamental left, 330 Hz right, with gentle fades |
| 16, 17, 18 s | One click per second on both channels |
| After 18.04 s | Silence through the end at 20 s, leaving room to hear the repeat |

With the identity preset, the sound should stay unchanged. With
`repeat-48000-stereo` (`repeat-44100-stereo` for the 44.1 kHz clip), each
click should have a quieter repeat 250 ms later, on the same side. With
`echo-48000-stereo`, each click comes back three
times, 0.3 s apart, each quieter than the last. Use the
sustained section to hear Gain, Mix and bypass changes; loop that section
if you need more time. The silence at either end makes looping the whole
file clean, but a settings change during silence cannot be judged by ear.

For a latency check, compare the rendered click onsets against the source
waveform. Listening alone cannot reliably show a few milliseconds' offset, such as
the 5.3 ms of a 256-frame Latency at 48 kHz.

## Regeneration and provenance

The audio is entirely synthetic, with no recorded or third-party material,
and uses the repository's GPL-2.0-or-later licence. The generator uses only
Python's standard library. From the repository root:

```sh
python3 examples/host-audio/generate.py
```

This replaces only the WAV beside the generator. It writes PCM samples with
no timestamps or personal metadata. The checked-in WAV is the reference;
regeneration on a different platform may differ by a quantization step due
to its mathematical library. The build makes the 44.1 kHz copy with
`--rate 44100 --output FOLDER`, so it may differ in the same way between
platforms' packages. This listening aid is not a numerical test oracle.
