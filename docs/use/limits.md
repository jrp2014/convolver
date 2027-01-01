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
Room correction for up to 8 channels and reverbs of up to 60 s took about 8%
of one processor core or less on every machine measured; a full 8 × 8 matrix
at 96 kHz took too much on some ([processor load](#filter-length-channels-and-processor-load)).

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
| Recognise every crossover, so that Bypass, Mix and Width never send bass to a tweeter | With any filter that protects a speaker driver, tick **Never play unfiltered sound**, or keep Bypass off, Mix at 100% and Width at 100% ([crossovers, Bypass and Mix](crossovers-and-bypass.md)) |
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

[What one plug-in can handle](supported-workloads.md) gives the processor
time, memory and saved size of twelve common filters, measured on four named
machines. Room correction and crossovers for up to 8 speakers, and reverbs of
up to 60 seconds, took about 8% of one core or less. The figures are budgets
for planning, not a promise that playback never stops
([the longest single buffer](supported-workloads.md#the-longest-single-buffer)).
Two filters at 96 kHz did not fit everywhere:

- A **full 8 × 8 matrix** of 1.4 s filters took more than a quarter of a
  processor core on three of the four machines. Latency 256 was enough on
  two of them.
- A **60-second true-stereo reverb** is
  [too large to save in a project](plugin-filters.md#when-a-filter-does-not-fit).
  The [command-line tool](command-line.md) plays it.

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
