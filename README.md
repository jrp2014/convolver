<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Convolver

**Play the filter you intended.**

A free, open-source convolution plug-in and command-line tool for room
correction, loudspeaker crossovers, convolution reverb and experimental
audio: the open reference player for impulse responses.

Load your own impulse responses, from a short room correction to a
30-second acoustic space. Apply a multichannel filter, such as a crossover
from two inputs to six outputs, in one instance. Hear a filter change as
you design it. Save the filters inside your project and take them to
another computer. Then check that what played is what you made.

No account. No copy protection. No added processing latency by default.

**Formats:** VST® 3 · Audio Unit · LV2 · command line · C++ library

Convolver applies finite impulse response (FIR) filters made by tools such
as DRC, REW or Audiolense, or a reverb's impulse response; it does not
measure your room or design filters. It runs on macOS, Linux and Windows
as:

- a **command-line tool** that filters sound files (WAV, RF64, W64, AIFF and
  CAF, and FLAC with a libsndfile built with it) or raw audio streams;
- **plug-ins** for audio programs: VST3 (Windows, macOS, Linux), Audio Unit
  (macOS), both with up to 16 inputs and 16 outputs, and LV2 (Linux) with
  [fixed layouts](docs/use/plugin-lv2.md#lv2-channel-layouts) up to 16 in and 16 out;
- an **Equalizer APO export**, for filtering everything Windows plays;
- a **C++20 library** you can build into your own program.

**Download:** [Convolver 1.3.22 for macOS, Windows and Linux](https://github.com/jrp2014/convolver/releases/tag/v1.3.22),
the latest release ([every release](https://github.com/jrp2014/convolver/releases)).

## Four demonstrations

Each links the guide to follow and, where there is one, the record of the
last time it was checked. Demonstrations 2 and 4 use Convolver's window,
which the Audio Unit and the VST3 plug-in on macOS and Windows have; on
Linux the plug-ins use the host's own controls.

1. **Lose the original files.** Choose a
   [configuration list](docs/use/plugin-filters.md#configuration-lists)
   naming a filter for each sample rate, save the project, move the filter
   folder away and reopen the project. It still plays, and changing its
   sample rate plays the filter made for the new rate, with the plug-in
   window closed. In the maintainer's
   [1.3.22 check](docs/archive/reviews/2026-12-13-release-evidence-1.3.22.md#host-smoke-test)
   in REAPER on a Mac, a list played its 48 kHz and 96 kHz filters that
   way after its folder was moved, and a list's crossover entry played on a
   six-channel track. A project holds up to 64 MiB of filters, and
   Convolver never resamples: at a rate the list has no filter for, it
   plays silence and says why.
2. **Change the design and hear it.** Save a new version of the filter
   from REW, Audiolense, DRC, Octave or Python in place of the file
   Convolver is playing (a script should write it under a temporary name
   and rename it over the old one). While the plug-in window is open,
   **Auto-Reload While Window Is Open** plays it a second or two after the
   file stops changing, crossfading as any new filter does
   ([Convolver's window](docs/use/plugin-window.md#what-the-window-shows)).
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
   ([latency and tail](docs/use/plugin-settings.md#latency-and-tail)).
4. **Build a six-output crossover.** One `.cfg` splits stereo into low,
   mid and high bands for each side, with each driver's gain and delay, in
   a single plug-in instance. The window shows which input feeds which
   output, and a render checks every output against the expected file
   ([check a crossover in a host](docs/use/check-a-crossover-in-a-host.md)).

If you share filters with other people, [publish filters for
Convolver](docs/use/publish-filters.md) shows how to package them so that
one choice plays them at every rate, and how to check the package first.

## Quick start

1. **Download** the file for your computer from the
   [release page](https://github.com/jrp2014/convolver/releases/tag/v1.3.22):
   - a Mac with Apple silicon (**Apple menu > About This Mac** shows
     **Chip**, such as Apple M1): the file ending `macos-arm64.pkg`; an
     Intel Mac (it shows **Processor**): `macos-x86_64.pkg`;
   - Windows: the file ending `windows-x86_64-unsigned-setup.exe`, unless
     your host is a [32-bit program](https://github.com/jrp2014/convolver/blob/v1.3.22/docs/use/install.md#32-bit-windows-hosts), which needs
     the file ending `windows-x86-unsigned-setup.exe`;
   - Linux: the file ending `linux-x86_64.zip`, which has no installer
     ([install on Linux](https://github.com/jrp2014/convolver/blob/v1.3.22/docs/use/install.md#linux)).
2. **Install.** On Windows, first install the
   [Microsoft Visual C++ v14 Redistributable](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist)
   that matches the download, which many computers already have:
   `vc_redist.x64.exe` for the x64 installer, `vc_redist.x86.exe` for the
   32-bit one, even on a computer that has the x64 runtime. Each installer
   stops and says so when its runtime is missing. Open the installer and
   keep its choices. The Mac installers are signed and notarized. The
   Windows installer is unsigned, so Windows may say it protected your PC:
   choose **More info**, then **Run anyway**
   ([install the plug-ins](https://github.com/jrp2014/convolver/blob/v1.3.22/docs/use/install.md), the guide for this download).
3. **Play an example.** Open your plug-in host, such as REAPER or
   GarageBand, let it find new plug-ins, and add Convolver to a stereo
   track. In Convolver's window choose **Choose Filter** >
   **Try an Example** > **Echo**
   ([try an example](docs/use/first-sound-in-a-host.md#try-an-example)).
   Play: each sound comes back three times, fading.

[Your first sound in a host](docs/use/first-sound-in-a-host.md) continues
from there. On Linux, where the plug-ins have no window, it uses a preset
or the LV2 plug-in's file chooser instead.

| | macOS | Windows | Linux |
| --- | --- | --- | --- |
| Download | Apple silicon and Intel, macOS 15 or later | x64, Windows 11, and a [32-bit package](docs/use/install.md#32-bit-windows-hosts) for 32-bit hosts; needs the [Microsoft Visual C++ v14 (2015–2022) Redistributable](https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist) | x86-64, glibc 2.35 or later (Ubuntu 22.04 or later) |
| Plug-ins | VST3 and Audio Unit | VST3 | VST3 and LV2 |
| Plug-in window | Yes, in both | Yes | No: the host's own controls |
| Command-line tools | Yes | Yes | Yes |
| Filtering everything the computer plays | No | Through [Equalizer APO](docs/use/equalizer-apo.md) | Through [PipeWire](docs/use/pipewire.md) |
| Hosts a person has tried | REAPER, Audacity and GarageBand | None yet | None yet; Ardour runs in the automated tests |

<img src="docs/use/images/window-reaper-stereo.jpg" alt="Convolver 1.3.22's window in REAPER on macOS playing the configuration list echo-48k-repeat-96k.txt at 48000 Hz, whose entry for that rate is the stereo echo: Active, Sample rate 48000 Hz, Channels 2 in to 2 out, Reloads when echo-48k-repeat-96k.txt changes, Host audio settings 48000 Hz, 2 in to 2 out, matching the filter, and in the Output section a peak of −24.1 dBFS on Out 1 with no samples over full scale and each output's level now" width="560">

The screenshot shows 1.3.22 in REAPER, playing a configuration list.

## Start here

| I want to… | Read |
| --- | --- |
| Use Convolver | [Using Convolver](docs/use/README.md), then [your first filter](docs/use/first-filter.md); every guide is also on the [user-guide website](https://jrp2014.github.io/convolver/), with search |
| Download Convolver (macOS, Windows, Linux) | [1.3.22 release](https://github.com/jrp2014/convolver/releases/tag/v1.3.22), or [every release](https://github.com/jrp2014/convolver/releases) |
| Use the plug-ins | [Install](docs/use/install.md) and [your first sound in a host](docs/use/first-sound-in-a-host.md) |
| Share filters I made or recorded with other people | [Publish filters for Convolver](docs/use/publish-filters.md) |
| Build it, embed it or change it | [Build from source](docs/develop/build.md), [library guide](docs/develop/library.md), [implementation map](docs/develop/architecture.md), [contributing](CONTRIBUTING.md) |
| Ask a question about setting up or using it | [Q&A in Discussions](https://github.com/jrp2014/convolver/discussions/categories/q-a) |
| Find any page | [Documentation index](docs/README.md) |
| See what is ready, decided or planned | [Status](docs/project/status.md), [decisions](docs/project/decisions.md), [TODO](TODO.md), [changelog](CHANGELOG.md) |

## Filters and where they come from

A filter is an IR file (one impulse response per channel, in a sound file
such as WAV), a Convolver **`.cfg`** configuration describing filters and
routes, or a configuration list naming several of them. An impulse response
is how a room, a loudspeaker or an equalizer answers a single click, and a
FIR filter is such a response stored as a list of numbers, so the two terms
describe the same thing; a `.cfg` combines several FIR filters with routes
and delays. The download includes example filters to try. A plug-in host's
preset or project keeps a copy of the filter. Usually you choose the IR
file, `.cfg` or configuration list itself, and need a preset only where the
plug-in has no file chooser, as with the VST3 plug-in on Linux
([plug-in presets](docs/use/presets.md)). [Concepts](docs/use/concepts.md#where-each-comes-from)
explains these words and where each kind of file comes from.

## Try it

The command-line tool is quickest to try from the ZIP package for your
computer, on the same release page, which needs no installer: extract it,
open Terminal in its folder (on Windows, PowerShell, with
`.\bin\convolver.exe`) and filter one of the bundled examples, then check
the result:

```sh
./bin/convolver --filter examples/first-use/stereo/filter.cfg --input examples/first-use/stereo/input.wav --output stereo.wav
./bin/convolver --compare stereo.wav examples/first-use/stereo/expected.wav
```

The second command prints `Match`. On Windows the tools need the same
Visual C++ runtime as the installer (step 2 of the quick start). If macOS refuses to run the tool from
a download its release notes call unsigned, see
[unsigned downloads](docs/use/install.md#unsigned-downloads).
[Your first filter](docs/use/first-filter.md) continues from here, and
[your first sound in a host](docs/use/first-sound-in-a-host.md) puts the
plug-in in a host.

### From source

With CMake 3.20 or later, a C++20 compiler, libsndfile, Python 3.8 or later
and, except on macOS, which uses its own Accelerate framework, single-precision
FFTW (`brew install cmake libsndfile`, or
`sudo apt-get install cmake g++ python3 libfftw3-dev libsndfile1-dev`):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Then filter one of the bundled examples:

<!-- first-use-example -->
```sh
./build/convolver --filter examples/first-use/stereo/filter.cfg --input examples/first-use/stereo/input.wav --output stereo.wav
```

`stereo.wav` should match `examples/first-use/stereo/expected.wav`. If the build
stops, [build from source](docs/develop/build.md#when-a-build-fails) explains
the usual causes; Windows builds use vcpkg ([Windows](docs/develop/build.md#windows)).

## What sets it apart

Convolver's niche is playing an impulse response exactly as its maker
intended, reliably, efficiently and wherever it is needed: a room
correction, a crossover or a reverb, with no colouring of its own.
Convolution itself is a well-known technique; the effort here has gone into
making it accurate, light on the system, robust and unsurprising, and into
letting you check that it is. Each point links to the guide, test or measurement
behind it, and [status](#status) says what has not yet been
tried.

- **Accurate, and checkable.** Automated tests on Linux, macOS and Windows
  compare the engine's output with a double-precision convolution written
  independently of it. That catches the faults you would hear: a missing
  channel, a displaced impulse, a wrong gain or a truncated tail. The
  remaining differences are rounding, expected to be inaudible at normal
  playback levels: with each FFT
  library the plug-ins use, the worst difference
  recorded for the current engine is 3.1e-7 to 4.1e-7 of the output's peak,
  about −128 to −130 dB, on Linux and on an Apple M5 Max
  ([Linux](docs/develop/fft-measurements.md#pffft-ooura-and-fftw-on-linux),
  [Mac](docs/develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)),
  and within 4e-6 (about −108 dB) in long stress and soak runs
  ([testing](docs/develop/testing.md#native-production-tests)). Each
  plug-in format gives the command-line tool's samples for the bundled
  examples, and `convolver --compare` checks a host's render against the
  expected file ([check a stereo filter in a host](docs/use/check-a-stereo-filter.md)).
- **Light on the system.** By default Convolver adds no processing delay:
  it sums a filter's first taps directly and spreads the work of its larger
  blocks over the audio buffers in between, so no buffer has to carry a
  large block's work at once
  ([latency and tail](docs/use/plugin-settings.md#latency-and-tail)). On the
  maintainer's Apple M5 Max a stereo room correction took 0.35% of one processor core
  and a 30-second stereo reverb 0.9%, and on every machine measured the
  slowest buffers stayed far inside their time
  ([measured load](#measured-load)). A Latency of 256 frames
  (5.3 ms at 48 kHz) uses about 20 to 40% less processor time for room
  correction and crossovers, and up to about 20% less for long reverbs,
  when you are not monitoring live. Once the input has been silent for
  longer than the filter's tail, an instance costs 93 to 99% less
  ([idle after the tail](docs/develop/fft-measurements.md#idle-after-the-tail)).
  A reverb fading into the tiny numbers (subnormals) that slow some
  processors costs the same whether or not the host flushes them
  ([measurements](docs/develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)).
  Gain mode Auto (Estimated) works out a filter's level when the filter
  loads, never on the audio thread, in under a second even for a
  two-minute true-stereo reverb
  ([settings](docs/use/plugin-settings.md#settings)).
  In the maintainer's November 2026 measurements on an Apple silicon Mac, each at a
  Latency of 256 frames, the 0.13.0 engine used 15 to 17 times less
  processor time for 30-second filters than the first preview's
  ([measurements](docs/develop/fft-measurements.md#on-apple-silicon)); and
  with Accelerate, which the Mac plug-ins use, the 0.18.8 engine ran a
  65,536-tap stereo room correction 3.4 times as fast as the 2006
  Convolver did with FFTW
  ([then and now](docs/develop/fft-measurements.md#performance-then-and-now)).
- **Robust.** Every plug-in format is held to the same lifecycle tests:
  loading before and after the host starts, restoring saved projects,
  replacing and refusing filters, bypass, reset, variable buffer sizes and
  input that is not a finite number
  ([plug-in comparisons](docs/develop/plugin-testing.md#plug-in-comparisons)).
  A first filter that cannot be loaded plays silence, not your unfiltered
  audio, and a replacement that does not fit leaves the playing filter in
  place. For filters with different input and output counts, such as a
  2→6 crossover, Convolver's own bypass fades to silence instead of
  passing unfiltered audio; a host that takes the plug-in out of the signal
  path can still route audio around it, so check which kind of bypass your
  host's button uses ([bypass](docs/use/plugin-settings.md#bypass)). Example
  presets and renders from published releases since 0.13.2 are kept, and
  every later build's command-line tool and VST3 plug-in must reproduce
  them within a stated tolerance ([upgrade tests](tests/upgrade/README.md)).
- **Behaves as you'd expect.** Changes are smoothed, with tails preserved
  for settings-only updates: Gain and Mix ramp over 1.3 ms, and a new
  filter crossfades in over 5.3 ms, starting with fresh history; a Latency
  change restarts processing and leaves a gap
  ([replacing a filter](docs/use/plugin-filters.md#replacing-a-filter)). The host
  is told the exact latency, and Mix delays the dry signal to line up with
  the filtered one ([settings](docs/use/plugin-settings.md#settings)). In VST3 and
  the Audio Unit, a Status parameter and the Convolver log say why audio is
  silent and what to do
  ([status and log](docs/use/plugin-status.md)).

Also:

- **Routing for room correction and crossovers.** Convolver reads the
  `.cfg` format of the old Windows Convolver (version 3.0 and later), with
  matrix routing, fractional gains and delays; Roon, JRiver and Audiolense
  use variants of it, though exchanging files with them has not yet been
  tested, and old files may need a few edits
  ([other programs](docs/use/other-programs.md)). Configuration lists
  select a suitable filter for the host's sample rate and channels,
  preferring an exact channel match ([channels](docs/use/plugins.md#channels)).
  `convolver --validate` checks a configuration, and `--profile
  portable-paths` warns about common portability problems
  ([check a configuration](docs/use/other-programs.md#check-a-configuration)).
- **A level that suits each filter.** The Gain mode plays your Gain, a
  noise-based estimate, or the gain at which no input within full scale can
  clip, worked out from the filter's taps ([settings](docs/use/plugin-settings.md#settings));
  the command-line tool has `--gain-db auto` and `no-clip`
  ([gain](docs/use/command-line.md#gain-and-attenuation)).
- **Dither defaults informed by measurement** for the command-line tool's
  integer output ([dither](docs/use/command-line-formats.md#integer-formats-dither-and-noise-shaping)).
- **Free, on macOS, Windows and Linux:** GPL source, no copy protection or
  account, and the same engine in every format.

Convolver plays the response you give it as it is, so it brings no library
of sampled spaces and no controls that reshape a reverb's decay or tone;
you bring the filter. To try a reverb,
[free impulse responses](docs/use/free-impulse-responses.md) lists free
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
[Limits](docs/use/limits.md#filter-length-channels-and-processor-load)
gives 96 kHz, the larger multichannel filters and what does not fit, and
the [measurements](docs/develop/fft-measurements.md#again-at-02217-with-pffft)
give every figure.

## What to expect

Typically you compare a few filters while setting up, then leave one
playing for hours with the window closed. Convolver is built for that:

- **Room correction and crossovers.** Load the IR file or `.cfg` that DRC,
  REW or Audiolense wrote, with its routing, gains and per-driver delays, up
  to 16 inputs and 16 outputs in VST3 and the Audio Unit. In tests up to
  8 channels, a correction or crossover with a 1.4-second filter per output
  took at most 2% of one core at 48 kHz (under 6% at 96 kHz), with no added delay
  ([processor load](docs/use/limits.md#filter-length-channels-and-processor-load)).
  The window (in the Audio Unit, and in VST3 on macOS and Windows) shows
  the filter that plays, its rate and channels, and which
  input feeds which output. It shows the first four paths and gives
  [details for every output](docs/use/plugin-window.md), summarising
  unusually long mixes. If a new filter does not fit, the working one
  keeps playing. Check your setup
  with a render ([check a crossover in a host](docs/use/check-a-crossover-in-a-host.md)),
  and choose the Gain mode **Clip-safe (Static)** if the filter boosts
  ([settings](docs/use/plugin-settings.md#settings)).
- **Music at each track's own sample rate.** Convolver never resamples, so
  make one filter per rate with your design tool and name them in a
  [configuration list](docs/use/configuration.md#paths-and-configuration-lists).
  The command-line tool takes the entry for each file's rate. A plug-in
  keeps the whole list in the project and plays the entry for the host's
  rate and channels each time the host starts it, so switching the
  project's rate needs no new choice
  ([configuration lists](docs/use/plugin-filters.md#configuration-lists)). At a
  rate the list has no entry for, the plug-in plays silence and says why,
  rather than playing the wrong filter
  ([another rate](docs/use/plugin-filters.md#when-a-filter-does-not-fit)).
- **Reverb on a send.** Choose the reverb's IR file and leave Mix at its
  fully wet default. A stereo file plays as it is on a stereo send, a mono
  file on each channel, and a four-channel file as true stereo (left to
  left, left to right, right to left, right to right); a `.cfg` routes any
  other layout
  ([mono and true-stereo IR files](docs/use/configuration.md#mono-and-true-stereo-ir-files)). A reverb of up
  to 30 seconds took under 4% of one core at 48 kHz with no added delay,
  and once the input has been silent for longer than the tail, an instance
  costs 93 to 99% less
  ([idle after the tail](docs/develop/fft-measurements.md#idle-after-the-tail)).
  Choose the Gain mode **Auto (Estimated)**: **Clip-safe (Static)** plays a long reverb far
  more quietly than music needs ([settings](docs/use/plugin-settings.md#settings)).
  Gain and Mix changes ramp smoothly and keep the decay that is sounding.
  VST3 and the Audio Unit tell the host how long the tail is, so an export
  can include it; with LV2, export with some silence after the audio
  ([latency and tail](docs/use/plugin-settings.md#latency-and-tail)).

<a id="preview-status"></a>

## Status

[1.3.22](https://github.com/jrp2014/convolver/releases/tag/v1.3.22) is the latest release,
after 1.2.19; treat it as a beta. A
[1.3.32 preview](https://github.com/jrp2014/convolver/releases/tag/v1.3.32)
(17 December 2026) adds up to 16 channels in VST3 and the Audio Unit; it was
checked only automatically, without the Mac smoke test. Installed from its signed Mac
installers, the VST3 rendered, saved and reopened the stereo example as
expected in REAPER, natively and under Rosetta on Apple silicon, reopened a
project saved with 1.2.19, played a configuration list's filter for each
sample rate and channel count, and saved and reopened a project holding
the 30-second Reservoir example in under two seconds; the Audio Unit
played the echo, and none when bypassed, in GarageBand, saved and reopened
Reservoir there too, and its meter showed the echo in REAPER under
Rosetta.
All of this was measured rather than listened to. GarageBand never lets a
plug-in read the Downloads or Desktop folder, a
[known limitation](https://github.com/jrp2014/convolver/releases/tag/v1.3.22) of 1.3.22. Earlier versions have
also been tried in Audacity.
Nobody has yet
tried the Windows window, the 32-bit Windows package or the packaged LV2
plug-in in a host, listened
for clicks during live changes, or followed these guides as an independent
user. The [status page](docs/project/status.md) says what each check found
and on which version, and the [changelog](CHANGELOG.md) what each version
changed. Processing is single precision; [limits](docs/use/limits.md)
lists what Convolver does not do.

## Repository

| Directory | What it contains |
| --- | --- |
| [`include/convolver/`](include/convolver/) | C++ headers: the installed library's (engine, I/O, inspection) and two the source build keeps to itself (`host.hpp`, the plug-ins' host layer, and `advice.hpp`) |
| [`portable/`](portable/) | Engine, FFT backends, file I/O, configuration loader and the tools |
| [`plugins/`](plugins/) | One folder per plug-in format ([`vst3/`](plugins/vst3/), [`au/`](plugins/au/), [`lv2/`](plugins/lv2/)), and the macOS window they share ([`editor/`](plugins/editor/)) |
| [`tests/`](tests/) | Native, plug-in, package, compatibility and historical tests |
| [`docs/`](docs/README.md) | Guides by reader ([`use/`](docs/use/README.md), [`develop/`](docs/develop/), [`project/`](docs/project/)) and dated records ([`archive/`](docs/archive/)) |
| [`examples/`](examples/) | First-use filters with expected output |
| [`cmake/`](cmake/), [`packaging/`](packaging/), [`scripts/`](scripts/) | Build helpers, release packaging, and release and repository checks |
| [`changes/`](changes/README.md) | Each open or recently merged pull request's entries for the changelog, TODO and decisions, until they are folded in |
| [`historical/`](historical/) | The preserved 2005–2006 Windows implementation; not built |

## About this project

Convolver began in 2005 as Windows applications by JRP (a Windows Media Player
plug-in, a DirectShow filter, a VST 2 plug-in and command-line tools), released
on [SourceForge](https://sourceforge.net/projects/convolver/) up to version 4.4.
The [original website](https://convolver.sourceforge.net/) describes those
applications, not this portable version. [History](docs/project/history.md)
explains where the code came from and
[how the two differ](docs/project/history.md#how-the-portable-version-differs).

## Licence

Convolver's source code is under the GNU General Public License, version 2 or
(at your option) any later version; see [COPYING](COPYING). The command-line
tools, the Audio Unit, the LV2 plug-in and the VST3 plug-in on Windows and
Linux are distributed under version 3 or later, because libraries they are
built with include Apache-2.0 code
([which, and why](docs/use/install.md#licences)). If you distribute a modified
plug-in build, first give it its own identities
([how](docs/develop/plugin-identities.md#if-you-distribute-a-modified-build)).

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="docs/use/images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
