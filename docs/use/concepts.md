<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Audio and processing concepts

[Using Convolver](README.md)

For anyone who wants to understand the terms the other pages use: what a
filter does to audio, the words for the files you give Convolver, latency,
tails, and files versus live streams.

## What goes in and what comes out

Convolver takes audio samples and filter coefficients, then produces filtered
audio. For one channel, each output sample is the sum of recent input samples
multiplied by the corresponding filter coefficients. This is **convolution**.
A **finite impulse response (FIR)** filter has a finite number of coefficients.

For example, the two coefficients `[1, 0.5]` produce the current input plus half
of the previous input. A single input sample of value 1 followed by silence
therefore produces 1, then 0.5, then silence, after the processing delay.
A real room-correction filter typically has many more coefficients.

With multiple channels, a configuration specifies **paths**. Each path mixes
its selected inputs, applies one IR channel, and adds the result to its selected
outputs. Paths can reuse one IR file. Outputs add contributions from all paths;
they are not automatically normalized.

## Vocabulary

| Term | Meaning in this repository |
| --- | --- |
| Sample | One numeric value for one audio channel at one instant |
| Frame | One sample for every channel at the same instant; stereo has two samples per frame |
| Sample rate | Frames per second, such as 48,000 Hz |
| Tap | One coefficient of an impulse response, one sample long; a 65,536-tap filter at 48 kHz lasts about 1.4 s |
| Full scale, 0 dBFS | The level counted as the largest: ±1 for floating-point samples, which can hold larger values until they are converted to integers, and the largest integer for PCM. Levels below it are negative dBFS |
| Dry / wet | The input without the filter (dry, delayed by the latency so the two line up) and after it (wet); the plug-ins' Mix sets the share of wet, and 100% is fully wet |
| True stereo | A stereo reverb with four responses, left to left, left to right, right to left and right to right, so each input reaches both outputs; a four-channel IR file holds them ([mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files)) |
| Interleaved | Samples ordered by frame: left, right, left, right, … |
| Planar | One separate sample buffer per channel, as used by many plug-in hosts |
| Block size B | The command line's name for the latency (`--block-size`), in frames; not the size of the blocks the engine divides a filter into |
| FFT | Fast Fourier transform; used to calculate long convolutions efficiently |
| FFT plan | Prepared data or a selected algorithm for a transform of a particular size |
| FFTW wisdom | FFTW's saved plan information; useful for avoiding measured planning at startup |
| Latency | Delay introduced by processing: B frames in the command-line tool before it trims them (0 by default), and the Latency setting in the plug-ins (0 frames by default) |
| Tail | FIR and routing-delay output that can remain after input ends; excludes processing latency |
| PCM | Pulse-code modulation; the CLI's PCM format names refer to integer samples, such as 16-bit or 24-bit WAV |
| Dither | Low-level noise added before integer rounding to reduce signal-dependent quantization distortion |
| Noise shaping | Feedback that changes the frequency distribution of quantization error |
| DAW / host | A digital audio workstation, or another application that schedules audio processing and loads plug-ins; its rate and channels are shown on the window's Host line, or as "Host sample rate" and "Host channels" when they do not suit the filter |

## Words Convolver uses

The command-line tool, the plug-ins' windows and messages, and these pages
use these words for the files you give Convolver and for what a host saves.

| Word | Means | Not called |
| --- | --- | --- |
| Filter | What Convolver applies to audio. You give it as an IR file, a `.cfg` or a configuration list; a preset or project carries a copy of it. The file you choose is the filter file | |
| Impulse response (IR) | The finite sequence of coefficients that filters one channel | |
| IR file | A sound file holding one IR per channel: WAV, AIFF, CAF, FLAC and other formats Convolver reads. Used directly as a filter, or named by a `.cfg`. A headerless `.pcm` or `.raw` IR file is a raw filter ([filter files](configuration.md#filter-files)) | IR sound file, audio file |
| Sound file | Any file of audio samples: an IR file, or the input and output of the command-line tool. Used where the file's format matters | |
| Configuration, `.cfg` | Convolver's text file that routes inputs through IRs to outputs ([configuration files](configuration.md)) | config, config file, filter configuration |
| Configuration list | A text file that names several configurations or IR files; Convolver uses the first that fits the audio | list file |
| Preset | A plug-in's filter and settings saved in the host's preset format (`.vstpreset`, `.aupreset` or an LV2 preset bundle) and loaded from the host's preset menu. A Convolver preset holds the whole filter. The host saves one from its preset menu, and `convolver-preset` makes one from a filter ([plug-in presets](presets.md)) | a `.cfg` or IR file |
| Project | The host's saved document, which keeps Convolver's filter and settings as a preset does. Ardour calls it a session | |
| Settings | Gain, Gain mode, Mix, Latency and Bypass, in Convolver's window; hosts list them as parameters, with the read-only Status ([settings](plugins.md#settings)) | |
| Audio settings | The sample rate and channels the host gives the plug-in, usually when the plug-in is added or the project opens, not when you press Play. Until then the Status parameter of a plug-in with a filter loaded reads Waiting: Convolver cannot yet tell whether the filter fits | |

At 48 kHz, 256 frames of latency is about 5.33 ms. That is Convolver's delay;
audio devices and the host can add more. Less latency reduces this delay but
can increase processor work. FFTW planning does not choose the latency for you.

## Files and continuous streams

The CLI's normal file render removes the initial processing delay and writes the
complete tail. The output therefore lines up with the input but can be longer.
`--keep-latency` retains the initial delay. An empty input produces no audio frames.

The plug-ins, and the C++ library's engine, produce one output frame for every
input frame. They keep history between calls, even when the host's buffer
length changes. To let the tail play out at the end of a stream, keep feeding
silence for the latency plus the tail.

The CLI can also read and write raw (headerless) audio through pipes. The producer and
consumer must agree on rate, channel count and sample representation, and own any
audio devices or timing. The CLI itself is not an audio-device application.

## Sample rates, channels and level

An IR's sample rate must match the configured processing rate. An IR file
used directly needs one channel per input channel, except that a mono IR
file filters every channel on its own and a four-channel one plays as true
stereo on stereo input ([mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files)). A configuration can route channels any other
way. Convolver does not resample or design a replacement IR automatically.

Floating-point samples normally use -1 to +1 as full scale, but a float WAV can
store larger finite values. Filters and summed routes can raise the level.
Integer output clips values outside its representable range. Use explicit gain
and inspect the result; dither is not a limiter. The [command-line reference](command-line.md#gain-and-attenuation)
explains fixed gain and the two gains Convolver can work out for a filter,
`auto` and `no-clip`; each turns a loud filter down and can turn a quiet one
up.

## How long filters are calculated

The engine sums an IR's first taps directly, so that at Latency 0 it adds no
delay. It divides the rest into blocks that grow from 64 to 16384 frames,
choosing the sizes for each filter, and transforms them with an FFT. Each
size of block is combined with a history of transformed input blocks,
converted back to samples, and added to the output, with the part that
overlaps the next block carried forward. The work of a large block is spread
over the callbacks that follow it, so no single callback carries it all. This
is **non-uniform partitioned overlap-add**: long filters cost far less
processor time than with blocks of one size.

For developers, the [implementation map](../develop/architecture.md#processing-data-flow)
shows where those steps live, and the [FFT guide](../develop/fft-backends.md)
explains transform scaling, backend choices and performance measurements.
