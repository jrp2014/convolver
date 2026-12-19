<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Convolver features and performance

[Back to Convolver](../../README.md)

## Four demonstrations

The examples below cover project recall, filter updates, reverb and
crossovers. Examples 2 and 4 use the plug-in window on macOS or Windows.
On Linux, use the host's controls.

1. **Reopen a project without the original files.** Choose a
   [configuration list](../use/plugin-filters.md#configuration-lists)
   naming a filter for each sample rate, save the project, move the filter
   folder away and reopen the project. It still plays, and changing its
   sample rate plays the filter made for the new rate, with the plug-in
   window closed. In the maintainer's
   [1.4.14 check](../archive/reviews/2026-12-19-release-evidence-1.4.14.md#host-smoke-test)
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
   file stops changing, crossfading as any new filter does
   ([Convolver's window](../use/plugin-window.md#what-the-window-shows)).
   The design program stays the place where you shape the filter;
   Convolver plays it, saves the version you settle on in the project and,
   with `convolver --compare`, checks a host's render against the
   command-line tool's.
3. **Play a 30-second reverb.** On the maintainer's Apple M5 Max, a
   30-second stereo reverb took 0.9% of one processor core at 48 kHz in
   64-sample buffers, with no added delay, measured with 0.22.17
   ([measured load](#measured-load)).
   VST3 and the Audio Unit tell the host how long the tail is, so an export
   can include all of it
   ([latency and tail](../use/plugin-settings.md#latency-and-tail)).
4. **Build a six-output crossover.** One `.cfg` splits stereo into low,
   mid and high bands for each side, with each driver's gain and delay, in
   a single plug-in instance. The window shows which input feeds which
   output, and a render checks every output against the expected file
   ([check a crossover in a host](../use/check-a-crossover-in-a-host.md)).

If you share filters with other people, [publish filters for
Convolver](../use/publish-filters.md) shows how to package them so that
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
  ([Linux](./fft-measurements.md#pffft-ooura-and-fftw-on-linux),
  [Mac](./fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)),
  and within 4e-6 (about −108 dB) in long stress and soak runs
  ([testing](./testing.md#native-production-tests)). Each
  plug-in format gives the command-line tool's samples for the bundled
  examples, and `convolver --compare` checks a host's render against the
  expected file ([check a stereo filter in a host](../use/check-a-stereo-filter.md)).
- **Processor load.** By default Convolver adds no processing delay:
  it sums a filter's first taps directly and spreads the work of its larger
  blocks over the audio buffers in between, so no buffer has to carry a
  large block's work at once
  ([latency and tail](../use/plugin-settings.md#latency-and-tail)). On the
  maintainer's Apple M5 Max a stereo room correction took 0.35% of one processor core
  and a 30-second stereo reverb 0.9%, and on every machine measured the
  slowest buffers stayed far inside their time
  ([measured load](#measured-load)). A Latency of 256 frames
  (5.3 ms at 48 kHz) uses about 20 to 40% less processor time for room
  correction and crossovers, and up to about 20% less for long reverbs,
  when you are not monitoring live. Once the input has been silent for
  longer than the filter's tail, an instance costs 93 to 99% less
  ([idle after the tail](./fft-measurements.md#idle-after-the-tail)).
  A reverb fading into the tiny numbers (subnormals) that slow some
  processors costs the same whether or not the host flushes them
  ([measurements](./fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)).
  Gain mode Auto (Estimated) works out a filter's level when the filter
  loads, never on the audio thread, in under a second even for a
  two-minute true-stereo reverb
  ([settings](../use/plugin-settings.md#settings)).
  In the maintainer's November 2026 measurements on an Apple silicon Mac, each at a
  Latency of 256 frames, the 0.13.0 engine used 15 to 17 times less
  processor time for 30-second filters than the first preview's
  ([measurements](./fft-measurements.md#on-apple-silicon)); and
  with Accelerate, which the Mac plug-ins use, the 0.18.8 engine ran a
  65,536-tap stereo room correction 3.4 times as fast as the 2006
  Convolver did with FFTW
  ([then and now](./fft-measurements.md#performance-then-and-now)).
- **Host compatibility.** Every plug-in format is held to the same lifecycle tests:
  loading before and after the host starts, restoring saved projects,
  replacing and refusing filters, bypass, reset, variable buffer sizes and
  input that is not a finite number
  ([plug-in comparisons](./plugin-testing.md#plug-in-comparisons)).
  A first filter that cannot be loaded plays silence, not your unfiltered
  audio, and a replacement that does not fit leaves the playing filter in
  place. For filters with different input and output counts, such as a
  2→6 crossover, Convolver's own bypass fades to silence instead of
  passing unfiltered audio; a host that takes the plug-in out of the signal
  path can still route audio around it, so check which kind of bypass your
  host's button uses ([bypass](../use/plugin-settings.md#bypass)). Example
  presets and renders from published releases since 0.13.2 are kept, and
  every later build's command-line tool and VST3 plug-in must reproduce
  them within a stated tolerance ([upgrade tests](../../tests/upgrade/README.md)).
- **Filter changes.** Changes are smoothed, with tails preserved
  for settings-only updates: Gain and Mix ramp over 1.3 ms, and a new
  filter crossfades in over 5.3 ms, starting with fresh history; a Latency
  change restarts processing and leaves a gap
  ([replacing a filter](../use/plugin-filters.md#replacing-a-filter)). The host
  is told the exact latency, and Mix delays the dry signal to line up with
  the filtered one ([settings](../use/plugin-settings.md#settings)). In VST3 and
  the Audio Unit, a Status parameter and the Convolver log say why audio is
  silent and what to do
  ([status and log](../use/plugin-status.md)).

Also:

- **Routing for room correction and crossovers.** Convolver reads the
  `.cfg` format of the old Windows Convolver (version 3.0 and later), with
  matrix routing, fractional gains and delays; Roon, JRiver and Audiolense
  use variants of it, though exchanging files with them has not yet been
  tested, and old files may need a few edits
  ([other programs](../use/other-programs.md)). Configuration lists
  select a suitable filter for the host's sample rate and channels,
  preferring an exact channel match ([channels](../use/plugins.md#channels)).
  `convolver --validate` checks a configuration, and `--profile
  portable-paths` warns about common portability problems
  ([check a configuration](../use/other-programs.md#check-a-configuration)).
- **A level that suits each filter.** The Gain mode plays your Gain, a
  noise-based estimate, or the gain at which no input within full scale can
  clip, worked out from the filter's taps ([settings](../use/plugin-settings.md#settings));
  the command-line tool has `--gain-db auto` and `no-clip`
  ([gain](../use/command-line.md#gain-and-attenuation)).
- **Dither defaults informed by measurement** for the command-line tool's
  integer output ([dither](../use/command-line-formats.md#integer-formats-dither-and-noise-shaping)).
- **Free, on macOS, Windows and Linux:** GPL source, no copy protection or
  account, and the same engine in every format.

Convolver plays the response you give it as it is, so it brings no library
of sampled spaces and no controls that reshape a reverb's decay or tone;
you bring the filter. To try a reverb,
[free impulse responses](../use/free-impulse-responses.md) lists free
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
[Limits](../use/limits.md#filter-length-channels-and-processor-load)
gives 96 kHz, the larger multichannel filters and what does not fit, and
the [measurements](./fft-measurements.md#again-at-02217-with-pffft)
give every figure.

## What to expect

Typically you compare a few filters while setting up, then leave one
playing for hours with the window closed. Convolver is built for that:

- **Room correction and crossovers.** Load the IR file or `.cfg` that DRC,
  REW or Audiolense wrote, with its routing, gains and per-driver delays, up
  to 16 inputs and 16 outputs in VST3 and the Audio Unit. In tests up to
  8 channels, a correction or crossover with a 1.4-second filter per output
  took at most 2% of one core at 48 kHz (under 6% at 96 kHz), with no added delay
  ([processor load](../use/limits.md#filter-length-channels-and-processor-load)).
  The window (in the Audio Unit, and in VST3 on macOS and Windows) shows
  the filter that plays, its rate and channels, and which
  input feeds which output. It shows the first four paths and gives
  [details for every output](../use/plugin-window.md), summarising
  unusually long mixes. If a new filter does not fit, the working one
  keeps playing. Check your setup
  with a render ([check a crossover in a host](../use/check-a-crossover-in-a-host.md)),
  and choose the Gain mode **Clip-safe (Static)** if the filter boosts
  ([settings](../use/plugin-settings.md#settings)).
- **Music at each track's own sample rate.** Convolver never resamples, so
  make one filter per rate with your design tool and name them in a
  [configuration list](../use/configuration.md#paths-and-configuration-lists).
  The command-line tool takes the entry for each file's rate. A plug-in
  keeps the whole list in the project and plays the entry for the host's
  rate and channels each time the host starts it, so switching the
  project's rate needs no new choice
  ([configuration lists](../use/plugin-filters.md#configuration-lists)). At a
  rate the list has no entry for, the plug-in plays silence and says why,
  rather than playing the wrong filter
  ([another rate](../use/plugin-filters.md#when-a-filter-does-not-fit)).
- **Reverb on a send.** Choose the reverb's IR file and leave Mix at its
  fully wet default. A stereo file plays as it is on a stereo send, a mono
  file on each channel, and a four-channel file as true stereo (left to
  left, left to right, right to left, right to right); a `.cfg` routes any
  other layout
  ([mono and true-stereo IR files](../use/configuration.md#mono-and-true-stereo-ir-files)). A reverb of up
  to 30 seconds took under 4% of one core at 48 kHz with no added delay,
  and once the input has been silent for longer than the tail, an instance
  costs 93 to 99% less
  ([idle after the tail](./fft-measurements.md#idle-after-the-tail)).
  Choose the Gain mode **Auto (Estimated)**: **Clip-safe (Static)** plays a long reverb far
  more quietly than music needs ([settings](../use/plugin-settings.md#settings)).
  Gain and Mix changes ramp smoothly and keep the decay that is sounding.
  VST3 and the Audio Unit tell the host how long the tail is, so an export
  can include it; with LV2, export with some silence after the audio
  ([latency and tail](../use/plugin-settings.md#latency-and-tail)).

<a id="preview-status"></a>

## Host checks for 1.4.14

[1.4.14](https://github.com/jrp2014/convolver/releases/tag/v1.4.14) was published on 19 December 2026 after 1.3.22 and the 1.3.32 preview; treat it
as a beta. It takes up to 16 channels in VST3 and the Audio Unit, and adds
16-channel and Ambisonic LV2 layouts. Installed from its signed Mac
installers, the VST3 rendered, saved and reopened the stereo example as
expected in REAPER, natively and under Rosetta on Apple silicon, reopened a
project saved with 1.3.32 after the upgrade, played a configuration list's filter for each
sample rate and channel count, and saved and reopened a project holding
the 30-second Reservoir example, saving in under a second and reopening
in about two; the Audio Unit
played the echo, and none when bypassed, in GarageBand, saved and reopened
Reservoir there too, and its meter showed the echo in REAPER under
Rosetta.
All of this was measured rather than listened to. GarageBand never lets a
plug-in read the Downloads or Desktop folder, a
[known limitation](https://github.com/jrp2014/convolver/releases/tag/v1.4.14) of 1.4.14. Earlier versions have
also been tried in Audacity.
Nobody has yet
tried the Windows window, the 32-bit Windows package or the packaged LV2
plug-in in a host, listened
for clicks during live changes, or followed these guides as an independent
user. The [status page](../project/status.md) says what each check found
and on which version, and the [changelog](../../CHANGELOG.md) what each version
changed. Processing is single precision; [limits](../use/limits.md)
lists what Convolver does not do.
