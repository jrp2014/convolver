<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# How Convolver processes audio

[Using Convolver](README.md) · [Concepts](concepts.md) · [Limits](limits.md)

For anyone who wants to know how Convolver filters audio, what makes it cost
more or less processor time, and how to make a heavy setup lighter.

**In short:**

- Convolver sums a filter's first taps directly and the rest in blocks that
  grow from 64 to 16384 frames, each transformed with an FFT. That is why it
  can add no delay at all, and still play filters of minutes cheaply.
- It processes in single-precision floating point. Against an independent
  double-precision convolution, the worst difference recorded is about
  −126 dB of the output's peak: a few steps of 24-bit audio.
- The cost grows with the number of filter paths, their length and the
  sample rate. A larger Latency, shorter IRs and shared routes lower it;
  silence after the tail costs almost nothing.
- It never resamples and never keeps time: the host, PipeWire or the program
  feeding a pipe supplies the samples at their pace, and the filter must be
  made for their sample rate.
- To see what a filter costs on your computer, time a command-line render,
  or read your host's performance meter.

## How a filter is split

A long filter played as one FFT would need a transform as long as the
filter, and a delay to match. Convolver splits each IR instead. It sums the
first taps directly, sample by sample, so the output starts with the input.
The rest is covered by stages of blocks: 64 frames, then blocks four times
as large further along the IR (256, 1024, 4096), up to 16384 frames (8192
for a filter so large that the larger blocks would pass the storage
limit). It chooses the sizes for
each filter by counting the work each layout takes.

```mermaid
flowchart LR
    ir["An IR file's taps, from first to last"]
    direct["First taps:<br/>summed directly"]
    small["Next taps:<br/>64-frame blocks"]
    mid["Further on:<br/>256- to 4096-frame blocks"]
    large["The long tail:<br/>16384-frame blocks"]
    ir --> direct
    ir --> small
    ir --> mid
    ir --> large
    direct --> out["Added together:<br/>the filtered output"]
    small --> out
    mid --> out
    large --> out
```

Each stage transforms its blocks of input once, multiplies them with the
matching parts of the IR, transforms back and adds the result to the output.
A large block's work is not done at once: it is spread over the 64-frame
steps that follow it, so no single host buffer carries a whole large block.
This is called **non-uniform partitioned convolution**. Short blocks keep
the delay at zero; long blocks keep the cost of a long tail low.

All of it happens in the thread that calls Convolver: the host's audio
thread in a plug-in, or the command line's only thread. In a plug-in,
loading and preparing a filter, and working out its Gain mode figures,
happen on other threads, never on the audio thread.

## Latency and processor time

With Latency 0, the default, every tap before the first block's result is
due has to be summed directly, which costs the most for each tap, and the
blocks have the least time to spread their work. A larger Latency (the
plug-ins' setting, or `--block-size` on the command line) gives each
block's result longer before it is due, so fewer taps need the direct sum
and small blocks can be computed whole. Latency 256
used about a fifth to a third less processor time for room correction and
crossovers, and up to 18% less for reverbs of 30 seconds and more
([measurements](supported-workloads.md#latency-and-processor-time)). The rest of the
trade-off, such as when a delay is heard, is in
[latency and tail](plugin-settings.md#latency-and-tail).

On the command line the latency is trimmed from the output unless you give
`--keep-latency`, so a larger `--block-size` changes only the speed of a
render and its float rounding; above 32768 frames it no longer saves
anything. Without `--block-size` a file render usually uses 16384 frames
already
([file rendering](command-line.md#file-rendering)).

## Precision

Audio, IRs and every sum are 32-bit floating point (single precision); a
host's 64-bit buffers are converted. Automated tests compare the output with
a double-precision convolution written independently of Convolver:

- The worst difference recorded for the current engine is 3.1e-7 to
  5.2e-7 of the output's peak, about −126 to −130 dB
  ([Linux](../develop/fft-measurements.md#pffft-ooura-and-fftw-on-linux),
  [Mac](../develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon),
  [largest block](../develop/fft-measurements.md#largest-block-on-the-x86-64-runners)).
  One step of 24-bit audio is 1.2e-7 of full scale (−138 dB), so that is
  about three to four steps, far below one step of 16-bit audio.
- Long stress and soak runs stayed within 4e-6, about −108 dB
  ([testing](../develop/testing.md#native-production-tests)).

To measure it on your computer, [run the null test](null-test.md) with the
files in the package.

The FFT library and the CPU's instructions change the last bits of a
sample: two Mac builds with different FFT libraries agreed within 9.5e-7
of the peak, with a typical (RMS) difference of 8.5e-8, about −141 dB
([Mac](../develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)).

## What costs processor time

| What | Effect on the cost |
| --- | --- |
| Filter paths | Each path has its own multiply-adds and inverse transforms, so 8 × 8 matrix routing costs about 64 paths' work |
| IR length | More taps mean more blocks; doubling a long IR costs less than double, because the extra taps go into the largest blocks (a 60-second stereo reverb measured about 1.5 times a 30-second one: [measurements](supported-workloads.md)) |
| Sample rate | A filter of the same duration has twice the taps at twice the rate, and twice the samples arrive each second |
| Input routes | Paths that take exactly the same input routes share one forward transform, so a crossover fed from one input costs less than separate filters |
| Identical IRs | Paths whose IRs hold the same samples, such as a mono IR on every channel, share one prepared copy, which saves memory and preparation time |
| Trailing zeros | Exact zeros at the end of an IR cost nothing: each path is processed only to its last nonzero tap |
| Silence | Once the input has been exactly silent for longer than the tail, Convolver writes silence and does almost no work: 93 to 99% less ([measurements](../develop/fft-measurements.md#idle-after-the-tail)) |
| Tiny numbers | A reverb fading into subnormal numbers, which slow some processors, costs the same whether or not the host flushes them ([measurements](../develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)) |

[What one plug-in can handle](supported-workloads.md) gives the measured
share of a core for twelve common filters, from stereo room correction to a
60-second true-stereo reverb.

## Making a setup lighter

1. **Use a larger Latency** when nothing is monitored live, such as
   playback or a mix: 256 frames (5.3 ms at 48 kHz) is a common choice.
2. **Shorten long IRs.** The last second of a long reverb or a room
   correction is often far below the audio's noise; cut it, with a short
   fade, in an audio editor, and check that you cannot hear the difference.
3. **Share a reverb.** Send several tracks to one instance on an effects
   bus instead of one instance on each
   ([one reverb for several tracks](plugin-settings.md#settings)).
4. **Merge routes, not paths.** Where several inputs go through the same IR
   channel to the same outputs, name them on one path's input route line
   instead of writing a path for each: the inputs are added before the
   filter, which gives the same output for one path's work.
5. **Play at the filter's lowest useful rate.** A 96 kHz filter cost two
   to four times as much as the same filter at 48 kHz
   ([measurements](supported-workloads.md)).
6. **Combine filters in series.** Two instances one after the other cost
   the work of both. `convolver --combine` makes one filter of them, for one
   instance ([combining filters](command-line.md#combining-filters)).

## Measuring on your computer

A command-line render shows how fast your computer runs a filter, without
a host. Render a minute of audio and time it:

```sh
time convolver --filter room.cfg --input music.wav --output out.wav
```

Divide the audio's length by the elapsed time (`real` in bash, `total` in
zsh): a one-minute file
rendered in 0.3 s is 200 times faster than real time, so playing it needs
about 0.5% of one core. Run it again with `--block-size 256` to see what a
larger Latency saves. The figure includes reading and writing the files,
and a plug-in also shares the processor with its host, so use it to compare
filters and settings, not as a promise. In a host, its performance or CPU
meter shows what each plug-in costs while playing.

Each render uses one processor core. To render many files, run several at
once ([file rendering](command-line.md#file-rendering)).

## Sample rates and clocks

Convolver does not keep time and never resamples. It filters the samples
it is given, as fast as it is given them: the host's audio device, PipeWire
or the program writing to a pipe sets the pace. So there is no clock for
Convolver to drift from, and a device's clock settings are the host's
business. What Convolver does check is that the filter was made for the
audio's sample rate and channel counts; a filter that does not fit plays
silence in a plug-in and stops a render with the reason
([a filter for another sample rate](configuration.md#a-filter-for-another-sample-rate)).
A rate that is not a whole number of hertz is not played
([limits](limits.md)).

## FFT libraries

Each build uses one FFT library, named by `convolver --version`: Apple's
Accelerate on macOS, PFFFT in the Linux and Windows packages, and FFTW in a
build of only the command-line tools on Linux or Windows. They give the
same output within the precision above. Only FFTW can tune its plans for
your processor ([FFTW plan tuning](command-line-fft-tuning.md)).
