<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Convolver

Convolver is a free, open-source audio plug-in for room correction,
loudspeaker crossovers and convolution reverb. Load an impulse response
in your audio application, or use the same filter on files and live audio
streams from the command line.

**[Download Convolver 1.6.19 (beta)](https://github.com/jrp2014/convolver/releases/tag/v1.6.19)**
· [Installation](https://github.com/jrp2014/convolver/blob/v1.6.19/docs/use/install.md)
· [User guide](https://jrp2014.github.io/convolver/)
· [All releases](https://github.com/jrp2014/convolver/releases)

VST® 3 on Windows, macOS and Linux · Audio Unit on macOS · LV2 on Linux

**Host testing.** Tests include REAPER, GarageBand and Audacity on macOS,
foobar2000 in a Windows virtual machine and Qtractor in a Linux virtual
machine. See [tested versions and limitations](docs/project/host-compatibility.md).

<img src="docs/use/images/window-reaper-stereo.jpg" alt="Convolver 1.4.53's window in REAPER on macOS playing the configuration list echo-48k-repeat-96k.txt at 48000 Hz: on the top line Choose Filter, the list's name, Active with a green tick, and Bypass; under it 2 in to 2 out, 48000 Hz, 900.0 ms long; Show: Speakers selected, with Peak −24.1 dBFS on Out 1 in 11 s; no samples over full scale, and Clear Peaks; Out 1, Front left, fed by In 1, and Out 2, Front right, fed by In 2, each at −24.8 dBFS now, peak −24.1 dBFS; then Gain Manual at 0 dB, Mix at 100% wet, and Latency 0 frames with no added delay" width="560">

The screenshot shows 1.4.53 in REAPER, playing a configuration list. Later
versions add Response and Reverb views to the bar under the filter's name.
On Linux the window is [smaller](docs/use/plugin-window.md#on-linux).

<a id="what-sets-it-apart"></a>

## Plug-in features

- **Room correction.** Load a filter you made in REW, Audiolense or DRC.
  Convolver applies the correction. You need a separate tool to measure
  your room and design the filter.
- **Crossovers.** Split stereo into low, mid and high bands for each speaker
  in one plug-in instance. Set the routing, gain and delay for each driver
  in a [configuration file](docs/use/configuration.md). VST3 and Audio Unit
  support up to 16 inputs and 16 outputs. LV2 offers
  [fixed layouts](docs/use/plugin-lv2.md#lv2-channel-layouts). Before you
  connect a tweeter, read
  [what Bypass, Mix and Width do](docs/use/crossovers-and-bypass.md).
- **Reverb.** Load a mono, stereo or four-channel true stereo impulse response.
  Try **Reservoir** to hear a 30-second reverb on a stereo track. From
  1.7, [Match loudness](docs/use/plugin-settings.md#match-loudness) plays
  reverbs recorded at different levels about as loud as your track, and
  [Width](docs/use/plugin-settings.md#width) makes them narrower or wider.
- **Live updates.** Turn on **Auto-Reload While Window Is Open** and save
  changes in your filter design program. Convolver changes to the new filter
  without a gap, on macOS and Windows, and keeps the one before so you can
  [compare the two](docs/use/compare-two-filters.md#compare-a-file-before-and-after-an-edit).
- **Portable projects.** Save up to 64 MiB of filters per instance with your
  project. A [configuration list](docs/use/plugin-filters.md#configuration-lists)
  lets Convolver pick the right filter when you change sample rates.

<a id="what-to-expect"></a>
Convolver adds no processing latency by default. The filter itself can
introduce [delay](docs/use/plugin-settings.md#latency-and-tail).

## Quick start

1. [Install the plug-in](https://github.com/jrp2014/convolver/blob/v1.6.19/docs/use/install.md) and add Convolver to a stereo
   track in your audio application.
2. On macOS or Windows, select **Choose Filter → Try an Example → Echo**.
   On Linux, [choose the example's file, load a preset or use the LV2 file chooser](docs/use/first-sound-in-a-host.md#on-linux).
3. Play a short sound. You should hear three progressively quieter repeats.

<a id="filters-and-where-they-come-from"></a>
To use your own filter, choose **Choose Filter → Choose File…** and open
an impulse response (such as a WAV file), a `.cfg` file or a configuration
list. Match the project sample rate to the filter. Convolver never resamples.

<a id="start-here"></a>
[First steps in a host](docs/use/first-sound-in-a-host.md) ·
[Where to get filters](docs/use/concepts.md#where-each-comes-from) ·
[Troubleshooting](docs/use/troubleshooting.md)

## Command-line tools

<a id="try-it"></a>
Extract the ZIP for your system and open a terminal in the extracted folder.
On Windows, [install the Visual C++ runtime](https://github.com/jrp2014/convolver/blob/v1.6.19/docs/use/install.md#windows) and use
`.\bin\convolver.exe` in PowerShell. Try the bundled stereo
example and check the result against the reference recording.

```sh
./bin/convolver --filter examples/first-use/stereo/filter.cfg --input examples/first-use/stereo/input.wav --output stereo.wav
./bin/convolver --compare stereo.wav examples/first-use/stereo/expected.wav
```

The last line should start with `Match:`. You can also compare a render from
your audio application with one made by the command-line tool.

### Filter a stream

This shell pipeline uses FFmpeg to feed 48 kHz stereo audio to Convolver and
writes a 32-bit float WAV file. Use a 48 kHz stereo filter for `room.cfg`.

```sh
ffmpeg -i music.flac -f f32le -ar 48000 -ac 2 - |
  ./bin/convolver --filter room.cfg --input - --raw-input 48000 2 --output - --output-format raw-float |
  ffmpeg -f f32le -ar 48000 -ac 2 -i - -c:a pcm_f32le corrected.wav
```

Only audio goes to standard output. Messages go to standard error.
See [raw streams and FFmpeg](docs/use/command-line.md#raw-streams) for other formats.

Use [`--inspect` and `--validate`](docs/use/command-line-checks.md) to check
routing and files before rendering. Add `--json` for scripts.
[`convolver-preset`](docs/use/presets.md) creates plug-in presets.
For system-wide playback, use [`convolver-equalizer-apo`](docs/use/equalizer-apo.md)
on Windows or [`convolver --pipewire-config`](docs/use/pipewire.md) on Linux.

[First command-line filter](docs/use/first-filter.md) · [Full command reference](docs/use/command-line.md)

### From source

The [build guide](docs/develop/build.md) lists dependencies for each platform.
To build the tools and optional benchmarks on Linux or macOS, run these
commands from the source directory.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCONVOLVER_BUILD_BENCHMARKS=ON
cmake --build build --parallel "$(getconf _NPROCESSORS_ONLN)"
```

Check the build with the same stereo example.

<!-- first-use-example -->
```sh
./build/convolver --filter examples/first-use/stereo/filter.cfg --input examples/first-use/stereo/input.wav --output stereo.wav
```

### Benchmarking

Run the low-latency stereo test (case 2) for five seconds.

```sh
./build/convolver_benchmark 2 5
```

The CSV report includes setup time and processing time per frame.
[Benchmark cases](tests/native/benchmark.cpp) cover short filters, long
impulse responses and multichannel routing.

<a id="measured-load"></a>
In a [test on an Apple M5 Max](docs/use/features.md#measured-load),
a 30-second stereo reverb used 0.54% of one core at 48 kHz with 64-frame
buffers (Convolver 1.5.12). [What one plug-in can handle](docs/use/supported-workloads.md)
gives twelve filters on four machines, and
[a null test](docs/use/null-test.md) lets you check that the output is correct.

<a id="four-demonstrations"></a>
[Four demonstrations](docs/use/features.md#four-demonstrations) ·
[Performance measurements](docs/develop/fft-measurements.md)

## About this project

<a id="repository"></a>
<a id="preview-status"></a>
<a id="status"></a>
[Documentation](docs/README.md) · [C++20 library](docs/develop/library.md) ·
[Repository layout](CONTRIBUTING.md#repository-layout) · [History](docs/project/history.md) ·
[Project status](docs/project/status.md) · [Contributing](CONTRIBUTING.md) ·
[Questions](https://github.com/jrp2014/convolver/discussions/categories/q-a)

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
