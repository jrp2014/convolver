<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-21 paced playback, 20 December 2026

The first check of [live PCM and local control](../../../develop/build.md#live-pcm-and-local-control)
with real music arriving in real time and a browser changing settings while
it played. No one listened, and no audio device was involved: this records
what the samples and timings show.

**Result.** All 45.8 seconds of music came back, sample for sample in count,
in 45.8 seconds of wall time. Each of the seven changes made in the page was
applied and shown as applied within 0.4 seconds of the click. Where the
Identity filter played, before the first change and after the last, the
output was bit-identical to the decoded music. Near each change, the
largest step between neighbouring output samples was no larger than the
music's own largest step there, give or take 0.015. That rules out a
gross discontinuity, not a quieter click: only listening can.

## Setup

- **Build.** `convolver-stream` from PR #722 at its first implementation
  (`a6dad2b`), the sanitizer Debug build in
  [the build guide](../../../develop/build.md#sanitizer-build-for-changes),
  Clang 23.1.8 on Linux x86-64 (4 vCPUs of an Intel Xeon at 2.30 GHz,
  a Claude Code cloud container).
- **Music.** Brahms, Hungarian Dance No. 5, arranged for string orchestra
  and played by the US Army Strings: a 45.8-second public-domain excerpt
  from [Musopen](https://musopen.org/music/43805-hungarian-dance-no-5-in-f-sharp-minor-woo-1-string-orch),
  as `Hungarian_Dance_number_5_-_Allegro_in_F_sharp_minor_(string_orchestra).hq.ogg`
  from the [librosa data repository](https://github.com/librosa/data),
  44.1 kHz stereo Vorbis.
- **Pacing.** FFmpeg 6.1.1 decoded it with `-re` (real-time reading) to
  interleaved 32-bit float at 44.1 kHz into
  [`stream_player.py`](../../../../scripts/stream_player.py), whose output a
  Python reader collected and timed. The filters were four Try an Example
  lists: Identity (first), Concert hall, Telephone and Echo.
- **Controls.** Headless Chromium, driven by Python Playwright, opened the page's link
  and, at fixed times, changed the form and pressed Apply together. Each
  step waited for the page to say "Applied revision N".
- **Method.** [`paced_check.py`](paced_check.py) did all of this and wrote
  [`summary.json`](summary.json); [`page.png`](page.png) is the page after
  the change to Echo.

## Measurements

| Measure | Result |
| --- | --- |
| Music length and wall time | 45.845 s and 45.829 s |
| Samples in and out | 4,043,520 and 4,043,520 |
| First output after start | 0.074 s |
| Longest wait between output reads | 34 ms, none over 50 ms |
| Samples differing from the input, 0 to 7 s (Identity) | 0 |
| Samples differing from the input, 42 s to the end (Identity again) | 0 |
| Non-finite samples | 0 |
| Player exit status and error output | 0, none |
| Largest step between neighbouring samples, whole piece | Input 0.175, output 0.163 |

| Time of click (s) | Change, one Apply together each | Shown as applied (s) | Largest step near it, output / input |
| --- | --- | --- | --- |
| 8.08 | Load Concert hall | 8.47 | 0.102 / 0.102 |
| 16.06 | Manual gain −6 dB | 16.08 | 0.097 / 0.083 |
| 22.05 | Wet mix 50% | 22.08 | 0.033 / 0.074 |
| 27.06 | Load Telephone, gain 0 dB, mix 100% together | 27.37 | 0.068 / 0.069 |
| 32.06 | Bypass | 32.27 | 0.029 / 0.030 |
| 35.07 | Load Echo and leave bypass together | 35.42 | 0.070 / 0.085 |
| 40.05 | Load Identity | 40.32 | 0.149 / 0.151 |

"Near it" is from 0.1 s before the click to 0.6 s after the page showed the
change. The time to "applied" includes the page's 0.35-second status poll
and, for a load, reading and preparing the filter on the control thread.

## Limits

- Nobody listened to the output. A copy was offered to jrp for that.
- The output went to a reader, not a device, so this does not show how
  the stream behaves with a device clock. The pump has no hard real-time
  guarantee (see the protocol notes).
- One run, on one machine, with one piece. The sanitizer build is slower
  than a release build, so a release build has more headroom.
- The page and its link were exercised; a person using the page was not.
