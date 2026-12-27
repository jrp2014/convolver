<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Limits

[Using Convolver](README.md)

For anyone deciding whether Convolver fits a job: what it does not do, and what
to use or do instead.

**In short:** Convolver applies filters you already have, at the sample rate
and channel counts they were made for. It does not design filters, resample
or play audio to a device by itself. Its LV2 plug-in has no window, and
its VST® 3 plug-in's window on Linux is a smaller one than on macOS and
Windows. Windows packages are unsigned. The release notes
identify signed and notarized Mac downloads. For any other Mac download, follow the
[unsigned installation instructions](install.md#unsigned-downloads).
Measured on three shared machines, Convolver's processing, run as its
plug-ins run it, kept up with room to spare with room correction for up to
8 channels, stereo reverbs up to 60 s and true-stereo reverbs up to 60 s at
48 kHz or 30 s at 96 kHz; a full 8 × 8 matrix at 96 kHz did on Linux and
Windows but not on the virtual Mac
([processor load](#filter-length-channels-and-processor-load)).

| Convolver does not… | Instead |
| --- | --- |
| Measure a room or design filters | Make the filter with a tool such as DRC, REW or Audiolense, then load it |
| Resample a filter, or adapt its channel count | Make the filter at your audio's sample rate, or keep one per rate in a [configuration list](configuration.md#paths-and-configuration-lists) ([a filter for another sample rate](configuration.md#a-filter-for-another-sample-rate)); a mono IR file plays on every channel and a four-channel one as true stereo on two ([mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files)); a `.cfg` routes channels any other way |
| Play to or record from an audio device | Use a plug-in host, a pipe between programs ([RAW streams](command-line.md#raw-streams)), on Windows [Equalizer APO](equalizer-apo.md) or, for playback on Linux, [PipeWire](pipewire.md) |
| Filter everything a computer plays, by itself | On Windows, export to [Equalizer APO](equalizer-apo.md); on Linux, run the LV2 plug-in in [PipeWire](pipewire.md). Convolver has no such route on macOS: run the Audio Unit or VST® 3 plug-in in the program that plays the audio |
| Show a window in LV2, or Response, Details and the controls for one speaker in the VST3 plug-in's window on Linux (it has [a smaller window](plugin-window.md#on-linux) there; the whole one is [on macOS and Windows](plugin-window.md), in VST3 and the Audio Unit) | In LV2, use the host's controls for the settings and Status, and load a [preset](presets.md) to choose a filter, or use the host's file chooser where it shows one ([LV2 filter files](plugin-lv2.md#lv2-filter-files)). On Linux, read the [Convolver log](plugin-status.md#the-convolver-log) and [inspect the filter](command-line-checks.md#what-a-filter-does) with the command line; [change a speaker's settings](line-up-speakers.md) on macOS or Windows |
| Show the VST3 plug-in's window on a Linux computer with neither Qt 6 nor GTK 4 | Install one ([Linux](install.md#linux)), or use the host's controls and load a [preset](presets.md) to choose a filter |
| Handle more than 16 channels in a plug-in, or more than one input bus or output bus (such as a side-chain input) | Use the [command-line tool](command-line.md), which takes up to 256 channels |
| Load a filter of more than about 16.8 million samples, counted over all its impulse responses, in a plug-in, which must save it in the project or preset (64 MiB: about 2.9 minutes of a stereo filter at 48 kHz) | Shorten the impulse responses, whose ends are usually near silence, or use the [command-line tool](command-line.md), which reads filters of up to 67,108,864 samples ([size limit](plugin-filters.md#when-a-filter-does-not-fit)) |
| Play at a rate that is not a whole number of hertz, such as a video project's pull-down rate of about 47952.048 Hz | Set the project or audio device to a whole-number rate: the VST3 plug-in plays silence at such a rate, and the Audio Unit and LV2 plug-ins refuse it ([rates that are not a whole number](plugin-filters.md#when-a-filter-does-not-fit)) |
| Turn a four-channel IR file into true stereo when it was chosen in VST3 or the Audio Unit before the host started the plug-in with two channels | Choose the file again once the host plays through the stereo track: until then it is read as four channels and plays silence, and the Convolver log says to choose it again ([when a filter does not fit](plugin-filters.md#when-a-filter-does-not-fit), [true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files)) |
| Recognise every crossover, so that Bypass and Mix never send full-range sound to a tweeter | With any filter that protects a speaker driver, keep Bypass off and Mix at 100% ([crossovers, Bypass and Mix](crossovers-and-bypass.md)) |
| Offer Gain mode or Latency for automation | Set them before playing; Gain and Mix can be automated without clicks. LV2 hosts built on JUCE automate Latency anyway, with a gap at each change ([settings](plugin-settings.md#settings)) |
| Report its tail to LV2 hosts | Render with a little silence after the audio: a host that stops processing at the end of a region may cut the tail off ([latency and tail](plugin-settings.md#latency-and-tail)) |
| Offer every channel layout in LV2 | Use one of the [LV2 layouts](plugin-lv2.md#lv2-channel-layouts), or the VST® 3 or Audio Unit plug-in |
| Open projects saved with the old Windows VST 2 plug-in | Load a preset made from the same `.cfg` |
| Limit peaks | Lower the [gain](command-line.md#gain-and-attenuation) yourself; float output can exceed full scale, and integer output clips |
| Read FLAC or Ogg files in the tools in a package, or in the Linux and Windows plug-ins | Convert them to WAV first; the Mac plug-ins read FLAC IR files ([FLAC and Ogg](command-line-formats.md#flac-and-ogg)) |
| Write lossy formats such as MP3 or Ogg Vorbis | Write one of the [output formats](command-line-formats.md#output-formats) and convert it with another tool |
| Write output files all-or-nothing | Check the exit status: after a failure the output file may be incomplete |
| Run in a plug-in host at double precision | Processing is single precision; 64-bit host buffers are converted |
| Reach audio that ASIO or WASAPI exclusive mode sends on Windows | Use shared mode with [Equalizer APO](equalizer-apo.md), or a plug-in in the player |
| Support every host | Check [host compatibility](../project/host-compatibility.md) for your version and plug-in format |

Some configurations from other programs, or from the old Windows Convolver,
need small changes first; see [other programs](other-programs.md).

## Filter length, channels and processor load

How much one plug-in instance handles was measured on 29 November 2026
(0.22.17) on three shared machines, GitHub's test runners: Linux and
Windows with 4 virtual processors on AMD EPYC servers, with PFFFT, the FFT their plug-ins use,
and macOS on an Apple M1 virtual machine with 3 virtual processors, with Accelerate,
the Mac plug-ins' FFT. A test program ran Convolver's processing as its
plug-ins run it, without a host or the plug-in format's own small share of
each buffer, in buffers of 64 and 512 frames at Latency 0 and 256
([measurements](../develop/fft-measurements.md#again-at-02217-with-pffft)).
The maintainer's Apple M5 Max measured the same filters with Accelerate on the same
day
([measurements](../develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)).

Each figure below is the highest of the three runners: the share of one
processor core in 64-frame buffers at Latency 0, the default; the slowest 1
in 100 buffers, as a share of the buffer's time, over all four settings;
the time to prepare the filter after loading it; and the memory it adds on
the Windows runner, while playing and while a newly chosen filter replaces
it. Room correction
and crossovers use 1.4 s filters (65,536 taps at 48 kHz), one per output.

| Filter | Core at 48 kHz | Core at 96 kHz | Core on the M5 Max, 48 kHz | Slowest 1 in 100 buffers, 48 kHz | Preparing, 48 kHz | Memory, 48 kHz: playing (replacing) |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Stereo room correction | 0.5% | 1.2% | 0.35% | 1% | 2 ms | Under 10 MiB |
| 2→6 crossover (3-way stereo) | 1.4% | 2.9% | 0.75% | 3% | 4 ms | Under 10 MiB (10 MiB) |
| 7.1 room correction | 2.0% | 5.0% | 1.3% | 4% | 7 ms | 9 MiB (20 MiB) |
| Full 8 × 8 matrix (64 filters) | 9.9% | 30%, too much for the virtual Mac ([below](#a-full-matrix-at-96-khz)) | 6.4% | 13% | 30 ms | 51 MiB (104 MiB) |
| 10 s stereo reverb | 0.9% | 2.4% | 0.5% | 3% | 15 ms | 17 MiB (37 MiB) |
| 30 s stereo reverb | 1.6% | 5.3% | 0.9% | 4% | 26 ms | 54 MiB (110 MiB) |
| 30 s true-stereo reverb | 2.8% | 10% | 1.6% | 9% | 85 ms | 87 MiB (176 MiB) |
| 60 s stereo reverb | 2.6% | 9.9% | 1.4% | 8% | 53 ms | 109 MiB (220 MiB) |
| 60 s true-stereo reverb | 5.1% | Too large to save in a project ([size limit](plugin-filters.md#when-a-filter-does-not-fit)): command line only | Not measured | 11% | 86 ms | 175 MiB (352 MiB) |
| 10 s 7.1 reverb | 3.1% | 9.4% | 2.0% | 5% | 42 ms | 74 MiB (150 MiB) |

The reverb rows predate the larger blocks that Convolver uses for long
reverbs from 0.22.68, which cost 16 to 47% less on reverbs of 10 to 60 s at 96 kHz on the Linux
and Windows runners, with a 10 s reverb's slowest buffers a little slower
([measurements](../develop/fft-measurements.md#largest-block-on-the-x86-64-runners)).

At 96 kHz the slowest buffers took at most 20% of their time, preparation
up to about 0.1 s and memory about twice as much, except the full matrix.
While a filter is prepared the host can pause
([loading a filter](plugin-filters.md#loading-a-filter)). Your computer and host
differ from these machines, and the host and its other plug-ins share the
processor.

### A full matrix at 96 kHz

A full 8 × 8 matrix of 1.4 s filters at 96 kHz used up to 24% of a core on
the Linux and Windows runners, with the slowest 1 in 100 buffers at up to
34% of their time; on the virtual Mac up to 30%, and 57%. The project's
measure of a supported workload is at most a quarter of a core with those
buffers under half their time, so the virtual Mac was over it; the M5 Max
used 16%. Leave other work for that core, or use a larger Latency, which
cut the matrix's cost by a sixth to over a third at Latency 256.

### Latency and processor time

Latency 0 adds no delay. Latency 256 used about 20 to 40% less processor
time for room correction and crossovers, and up to about 20% less for long
reverbs, whose cost is mostly in their tail
([latency and tail](plugin-settings.md#latency-and-tail)).

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
