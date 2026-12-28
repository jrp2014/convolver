<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Convolver features and performance

[Using Convolver](README.md) · [Measured load](#measured-load) · [What to expect](#what-to-expect)

## Four demonstrations

The examples below cover project recall, filter updates, reverb and
crossovers. Examples 2 and 4 use the plug-in window on macOS or Windows.
On Linux, use the [smaller window](plugin-window.md#on-linux) or the
host's controls.

1. **Reopen a project without the original files.** Choose a
   [configuration list](plugin-filters.md#configuration-lists)
   naming a filter for each sample rate, save the project, move the filter
   folder away and reopen the project. It still plays, and changing its
   sample rate plays the filter made for the new rate, with the plug-in
   window closed. In the maintainer's
   [1.4.53 check](../archive/reviews/2026-12-21-release-evidence-1.4.53.md#host-smoke-test)
   in REAPER on a Mac, a list played its 48 kHz and 96 kHz filters that
   way after its folder was moved, and a list's crossover entry played on a
   six-channel track. Each instance holds up to 64 MiB of filters, and
   Convolver never resamples: at a rate the list has no filter for, it
   plays silence and says why.
2. **Change the design and hear it.** Save a new version of the filter
   from REW, Audiolense, DRC, Octave or Python in place of the file
   Convolver is playing (a script should write it under a temporary name
   and rename it over the old one). While the plug-in window is open,
   **Auto-Reload While Window Is Open** plays it a second or two after the
   file stops changing, once the new filter has heard enough of the music
   to take over without a gap
   ([Convolver's window](plugin-window.md#what-the-window-shows)).
   To choose between two versions, load both and switch between them,
   equally loud ([compare two filters by ear](compare-two-filters.md)).
   The design program stays the place where you shape the filter;
   Convolver plays it, saves the version you settle on in the project and,
   with `convolver --compare`, checks a host's render against the
   command-line tool's.
3. **Play a 30-second reverb.** On the maintainer's Apple M5 Max, a
   30-second stereo reverb took 0.9% of one processor core at 48 kHz in
   64-sample buffers, with no added delay, measured with 0.22.17
   ([measured load](#measured-load)).
   VST® 3 and the Audio Unit tell the host how long the tail is, so an export
   can include all of it
   ([latency and tail](plugin-settings.md#latency-and-tail)).
4. **Build a six-output crossover.** One `.cfg` splits stereo into low,
   mid and high bands for each side, with each driver's gain and delay, in
   a single plug-in instance. The window shows which input feeds which
   output, and a render checks every output against the expected file
   ([check a crossover in a host](check-a-crossover-in-a-host.md)).
   `convolver --combine` puts a room correction and the crossover into one
   filter ([combining filters](command-line.md#combining-filters)).
   On macOS and Windows you can
   [line up the speakers while listening](line-up-speakers.md) and save the
   result as a `.cfg` for another program.

If you share filters with other people, [publish filters for
Convolver](publish-filters.md) shows how to package them so that
one choice plays them at every rate, and how to check the package first.

## Processing and verification

- **Accuracy.** Automated tests on Linux, macOS and Windows
  compare the engine's output with a double-precision convolution written
  independently of it. That catches the faults you would hear: a missing
  channel, a displaced impulse, a wrong gain or a truncated tail. The
  remaining differences are rounding, expected to be inaudible at normal
  playback levels: with each FFT
  library the plug-ins use, the worst difference
  recorded for the current engine is 3.1e-7 to 4.1e-7 of the output's peak,
  about −128 to −130 dB, on Linux and on an Apple M5 Max
  ([Linux](../develop/fft-measurements.md#pffft-ooura-and-fftw-on-linux),
  [Mac](../develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)),
  and within 4e-6 (about −108 dB) in long stress and soak runs
  ([testing](../develop/testing.md#native-production-tests)). Each
  plug-in format gives the command-line tool's samples for the bundled
  examples, and `convolver --compare` checks a host's render against the
  expected file ([check a stereo filter in a host](check-a-stereo-filter.md)).
- **Processor load.** By default Convolver adds no processing delay:
  it sums a filter's first taps directly and spreads the work of its larger
  blocks over the audio buffers in between, so no buffer has to carry a
  large block's work at once
  ([latency and tail](plugin-settings.md#latency-and-tail)). On the
  maintainer's Apple M5 Max a stereo room correction took 0.35% of one processor core
  and a 30-second stereo reverb 0.9%, and on every machine measured the
  slowest buffers stayed far inside their time
  ([measured load](#measured-load)). A Latency of 256 frames
  (5.3 ms at 48 kHz) uses about 20 to 40% less processor time for room
  correction and crossovers, and up to about 20% less for long reverbs,
  when you are not monitoring live. Once the input has been silent for
  longer than the filter's tail, an instance costs 93 to 99% less
  ([idle after the tail](../develop/fft-measurements.md#idle-after-the-tail)).
  A reverb fading into the tiny numbers (subnormals) that slow some
  processors costs the same whether or not the host flushes them
  ([measurements](../develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)).
  Gain mode Auto (Estimated) works out a filter's level when the filter
  loads, never on the audio thread, in under a second even for a
  two-minute true-stereo reverb
  ([settings](plugin-settings.md#settings)).
  In the maintainer's November 2026 measurements on an Apple silicon Mac, each at a
  Latency of 256 frames, the 0.13.0 engine used 15 to 17 times less
  processor time for 30-second filters than the first preview's
  ([measurements](../develop/fft-measurements.md#on-apple-silicon)); and
  with Accelerate, which the Mac plug-ins use, the 0.18.8 engine ran a
  65,536-tap stereo room correction 3.4 times as fast as the 2006
  Convolver did with FFTW
  ([then and now](../develop/fft-measurements.md#performance-then-and-now)).
- **Host compatibility.** Every plug-in format is held to the same lifecycle tests:
  loading before and after the host starts, restoring saved projects,
  replacing and refusing filters, bypass, reset, variable buffer sizes and
  input that is not a finite number
  ([plug-in comparisons](../develop/plugin-testing.md#plug-in-comparisons)).
  A first filter that cannot be loaded plays silence, not your unfiltered
  audio, and a replacement that does not fit leaves the playing filter in
  place. For filters that do not feed every output from its own input, such as
  a 2→6 crossover, Convolver's own bypass fades to silence instead of
  passing unfiltered audio. It [cannot recognise every
  crossover](crossovers-and-bypass.md#what-convolver-cannot-recognise), and a host that takes the plug-in out of the signal
  path can still route audio around it, so check which kind of bypass your
  host's button uses ([bypass](plugin-settings.md#bypass)). Example
  presets and renders from published releases since 0.13.2 are kept, and
  every later build's command-line tool and VST3 plug-in must reproduce
  them within a stated tolerance ([upgrade tests](../../tests/upgrade/README.md)).
- **Filter changes.** Changes are smoothed, with tails preserved
  for settings-only updates: Gain and Mix ramp over 1.3 ms, and a new
  filter takes over without a gap, with a 5.3 ms crossfade, once it has heard
  the music it needs (up to 3 seconds of it); a Latency
  change restarts processing and leaves a gap
  ([replacing a filter](plugin-filters.md#replacing-a-filter)). The host
  is told the exact latency, and Mix delays the dry signal to line up with
  the filtered one ([settings](plugin-settings.md#settings)). In VST3 and
  the Audio Unit, a Status parameter and the Convolver log say why audio is
  silent and what to do
  ([status and log](plugin-status.md)).

Also:

- **Routing for room correction and crossovers.** Convolver reads the
  `.cfg` format of the old Windows Convolver (version 3.0 and later), with
  matrix routing, fractional gains and delays; Roon, JRiver and Audiolense
  use variants of it, though exchanging files with them has not yet been
  tested, and old files may need a few edits
  ([other programs](other-programs.md)). Configuration lists
  select a suitable filter for the host's sample rate and channels,
  preferring an exact channel match ([channels](plugins.md#channels)).
  `convolver --validate` checks a configuration, and `--profile
  portable-paths` warns about common portability problems
  ([check a configuration](other-programs.md#check-a-configuration)).
- **A level that suits each filter.** The Gain mode plays your Gain, a
  noise-based estimate, or the gain at which no input within full scale can
  clip, worked out from the filter's taps ([settings](plugin-settings.md#settings));
  the command-line tool has `--gain-db auto` and `no-clip`
  ([gain](command-line.md#gain-and-attenuation)). A file chosen in the
  plug-in's window that would play
  [far too loud](plugin-settings.md#a-file-that-would-play-far-too-loud) is
  turned down before you hear it.
- **Dither defaults informed by measurement** for the command-line tool's
  integer output ([dither](command-line-formats.md#integer-formats-dither-and-noise-shaping)).
- **Free, on macOS, Windows and Linux:** GPL source, no copy protection or
  account, and the same engine in every format.

Convolver plays the response you give it as it is, so it brings no library
of sampled spaces and no controls that reshape a reverb's decay or tone;
you bring the filter. To try a reverb,
[free impulse responses](free-impulse-responses.md) lists free
collections to download, what their files hold and how to play each.

### Measured load

One plug-in instance's processing, measured on 29 November 2026 (0.22.17)
at 48 kHz with no added delay (Latency 0) in 64-sample audio buffers, a
demanding setting. **Apple M5 Max** is the maintainer's Mac, with Accelerate, the FFT
the Mac plug-ins use. **Test machines** are GitHub's shared servers: Linux
and Windows with 4 virtual processors on AMD EPYC servers, with PFFFT, and
macOS on an Apple M1 virtual machine with 3; each of their figures is the
highest of the three. The slowest buffers are the slowest 1 in 100, as a
share of the buffer's time, over Latency 0 and 256 and buffers of 64 and
512 samples. Preparing is the time to get a loaded filter ready to play.
Memory is what the filter adds while it plays, on the Windows test
machine; it about doubles for a moment while a newly chosen filter
replaces it.

| Filter | Core, Apple M5 Max | Core, test machines | Slowest buffers, test machines | Preparing, test machines | Memory, Windows test machine |
| --- | ---: | ---: | ---: | ---: | ---: |
| Stereo room correction (1.4 s) | 0.35% | 0.5% | 1% | 2 ms | Under 10 MiB |
| 2→6 crossover (1.4 s per output) | 0.75% | 1.4% | 3% | 4 ms | Under 10 MiB |
| 7.1 room correction (1.4 s per channel) | 1.3% | 2.0% | 4% | 7 ms | 9 MiB |
| 30 s stereo reverb | 0.9% | 1.6% | 4% | 26 ms | 54 MiB |
| 30 s true-stereo reverb | 1.6% | 2.8% | 9% | 85 ms | 87 MiB |
| 60 s stereo reverb | 1.4% | 2.6% | 8% | 53 ms | 109 MiB |

Since these measurements, Convolver sums reverbs of 10 s and more in larger
blocks, which cost 16 to 47% less of a core on the Linux and Windows test
machines at 96 kHz; the slowest buffers of a 10 s reverb take a little
longer, still well within their time.

Your computer, host and other plug-ins differ, so treat these as a guide.
[Limits](limits.md#filter-length-channels-and-processor-load)
gives 96 kHz, the larger multichannel filters and what does not fit, and
the [measurements](../develop/fft-measurements.md#again-at-02217-with-pffft)
give every figure.

## What to expect

Typically you compare a few filters while setting up, then leave one
playing for hours with the window closed. Convolver is built for that:

- **Room correction and crossovers.** Load the IR file or `.cfg` that DRC,
  REW or Audiolense wrote, with its routing, gains and per-driver delays, up
  to 16 inputs and 16 outputs in VST3 and the Audio Unit. In tests up to
  8 channels, a correction or crossover with a 1.4-second filter per output
  took at most 2% of one core at 48 kHz (under 6% at 96 kHz), with no added delay
  ([processor load](limits.md#filter-length-channels-and-processor-load)).
  The window (in the Audio Unit, and in VST3 on macOS and Windows; the
  VST3 window on Linux is a [smaller one](plugin-window.md#on-linux)) shows
  the filter that plays, its rate and channels, and which
  input feeds which output. It shows the first four paths and gives
  [details for every output](plugin-window.md), summarising
  unusually long mixes. If a new filter does not fit, the working one
  keeps playing. Check your setup
  with a render ([check a crossover in a host](check-a-crossover-in-a-host.md)),
  and choose the Gain mode **Clip-safe (Static)** if the filter boosts
  ([settings](plugin-settings.md#settings)).
- **Music at each track's own sample rate.** Convolver never resamples, so
  make one filter per rate with your design tool and name them in a
  [configuration list](configuration.md#paths-and-configuration-lists).
  The command-line tool takes the entry for each file's rate. A plug-in
  keeps the whole list in the project and plays the entry for the host's
  rate and channels each time the host starts it, so switching the
  project's rate needs no new choice
  ([configuration lists](plugin-filters.md#configuration-lists)). At a
  rate the list has no entry for, the plug-in plays silence and says why,
  rather than playing the wrong filter
  ([another rate](plugin-filters.md#when-a-filter-does-not-fit)).
- **Reverb on a send.** Choose the reverb's IR file and leave Mix at its
  fully wet default. A stereo file plays as it is on a stereo send, a mono
  file on each channel, and a four-channel file as true stereo (left to
  left, left to right, right to left, right to right); a `.cfg` routes any
  other layout
  ([mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files)). A reverb of up
  to 30 seconds took under 4% of one core at 48 kHz with no added delay,
  and once the input has been silent for longer than the tail, an instance
  costs 93 to 99% less
  ([idle after the tail](../develop/fft-measurements.md#idle-after-the-tail)).
  Choose the Gain mode **Auto (Estimated)**: **Clip-safe (Static)** plays a long reverb far
  more quietly than music needs ([settings](plugin-settings.md#settings)).
  Gain and Mix changes ramp smoothly and keep the decay that is sounding.
  VST3 and the Audio Unit tell the host how long the tail is, so an export
  can include it; with LV2, export with some silence after the audio
  ([latency and tail](plugin-settings.md#latency-and-tail)).

## Host testing

See [host compatibility](../project/host-compatibility.md) for current results and limitations.
The [1.5.0 test record](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#host-smoke-test)
describes the REAPER and GarageBand checks on macOS, including project
recall, filter lists and the Reservoir example.

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
