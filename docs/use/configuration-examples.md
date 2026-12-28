<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Configuration examples

[Using Convolver](README.md) · [Configuration files](configuration.md)

For anyone writing a `.cfg` by hand: short recipes for routing, gain, delay
and matrices, each checked with `convolver --validate` and a render. The
format itself is described in [configuration files](configuration.md).

**In short:**

- A one-sample IR file of value 1, the unit filter, lets a `.cfg` route,
  mix, invert and delay channels without filtering them.
- A route number's fraction is a gain below 1; repeat a route to add more,
  so `0 0.5` plays channel 0 at gain 1.5.
- Several paths that end on one output add together, which builds mixes,
  a subwoofer feed and full matrices.
- Copy a recipe beside its IR files, change the sample rate on its first
  line to theirs, and check it with `convolver --validate`.

Every recipe here is for 48 kHz; change the first number for another rate.
The IR files named, such as `left.wav`, stand for your own; each must be at
the rate on the first line.

## A unit filter

A filter whose only sample is 1 passes audio unchanged, so a `.cfg` that
names it does nothing but route. Make one as a raw filter: four bytes, the
number 1 as a 32-bit float, which Convolver reads at the configuration's
rate whatever it is.

On macOS or Linux:

```sh
printf '\x00\x00\x80\x3f' > unit.pcm
```

On Windows, in PowerShell:

```powershell
[IO.File]::WriteAllBytes("$PWD\unit.pcm", [byte[]](0,0,0x80,0x3f))
```

The command line says `raw filter 'unit.pcm' read as mono f32le` when it
uses it. Programs other than Convolver that read `.cfg` files expect sound
files ([IR file formats](configuration.md#ir-file-formats)); for them,
convert it to a one-sample WAV at the configuration's rate and name that
instead, for example with SoX, which warns that one sample clipped (it is
the 1 itself, kept exactly):

```sh
sox -t raw -r 48000 -c 1 -e floating-point -b 32 -L unit.pcm unit.wav
```

## Swap left and right

```text
// swap left and right
48000 2 2 3
0 0
0 0
unit.pcm
0
0
1
unit.pcm
0
1
0
```

## Invert one channel's polarity

A negative route inverts. Here the right channel (1) is inverted; to invert
the left channel, write `-0`, which is channel 0 at gain −1.

```text
// invert the right channel's polarity
48000 2 2 3
0 0
0 0
unit.pcm
0
0
0
unit.pcm
0
1
-1
```

## Line up speakers in time

The output delay line delays each speaker by milliseconds, rounded down to
whole samples: 1.5 ms is 72 samples at 48 kHz. Delay the nearer speakers so
that every speaker's sound arrives together; sound travels about 0.343 m in
1 ms.

```text
// delay the left speaker by 1.5 ms and the right by 0.25 ms
48000 2 2 3
0 0
1.5 0.25
unit.pcm
0
0
0
unit.pcm
0
1
1
```

The same delays work with your own IR files in place of `unit.pcm`. On macOS
and Windows the plug-in's window can find the delays by ear or measurement and
[write them into a copy of your `.cfg`](line-up-speakers.md#4-take-the-alignment-to-another-program).

## Mix stereo to mono

Input routes add before the filter, so one path with both inputs at gain 0.5
makes a mono mix. The speaker mask `4` labels the output front centre.

```text
// stereo to mono: half of each side
48000 2 1 4
0 0
0
unit.pcm
0
0.5 1.5
0
```

## Mid and side

Mid is half of left plus half of right; side is half of left minus half of
right.

```text
// left and right to mid (output 0) and side (output 1)
48000 2 2 0
0 0
0 0
// mid = 0.5 left + 0.5 right
unit.pcm
0
0.5 1.5
0
// side = 0.5 left - 0.5 right
unit.pcm
0
0.5 -1.5
1
```

## A gain above 1

A route's fraction is always below 1, but a route named twice adds twice.
`0 0.5` is channel 0 at gain 1 plus channel 0 at gain 0.5, so gain 1.5
(+3.5 dB):

```text
// the left channel at gain 1.5 (+3.5 dB), the right unchanged
48000 2 2 3
0 0
0 0
unit.pcm
0
0 0.5
0
unit.pcm
0
1
1
```

For a gain on every channel, use the plug-ins' Gain or `--gain-db` instead.

## A subwoofer fed from both sides (2.1)

Three outputs: each side through its own room correction, and the
subwoofer through its own filter, fed half of each side. The mask `B`
labels the outputs front left, front right and LFE. Give the subwoofer's
distance its own output delay if it needs one.

```text
// 2.1: room correction for each side, and a subwoofer fed from both
48000 2 3 B
0 0
0 0 0
left.wav
0
0
0
right.wav
0
1
1
sub.wav
0
0.5 1.5
2
```

## A two-by-two matrix

Four paths, one from each input to each output, the paths to one output
adding together. Cross-talk cancellation for a pair of speakers takes this
shape, with a filter for the direct path and one for the cross path. A
four-channel true-stereo IR file plays the same shape by itself
([mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files)).

```text
// 2 x 2 matrix, such as cross-talk cancellation for two speakers
48000 2 2 3
0 0
0 0
// left input to left speaker
direct.wav
0
0
0
// right input to left speaker
cross.wav
0
1
0
// right input to right speaker
direct.wav
0
1
1
// left input to right speaker
cross.wav
0
0
1
```

A matrix costs one path's work for each of its paths, so an 8 × 8 matrix
costs 64 ([what costs processor time](processing.md#what-costs-processor-time)).
A `.cfg` cannot name a filter that follows another. For filters in series,
make one of them with `convolver --combine`
([combining filters](command-line.md#combining-filters)).

## Check a recipe

```sh
convolver --validate swap.cfg
convolver --inspect swap.cfg
convolver --filter swap.cfg --input music.wav --output swapped.wav
```

`--inspect` shows each path's routes as channel and gain, and each delay in
samples, which is the quickest way to see that a recipe does what you meant
([inspecting](command-line-checks.md#inspecting-and-validating-configurations)).
A filter for each sample rate you play goes in a
[configuration list](configuration.md#paths-and-configuration-lists).
