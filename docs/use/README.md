<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Using Convolver

[Download Convolver](https://github.com/jrp2014/convolver/releases/latest) ·
[Install](install.md) · [Troubleshooting](troubleshooting.md) ·
[A to Z](index-of-terms.md)

**New to Convolver?** [Try the built-in echo](first-sound-in-a-host.md)
or [filter a recording from the command line](first-filter.md).
Both examples come with Convolver.

On the website, use the tabs on the [installation page](install.md) to choose your system.
The guide remembers your choice for file locations and troubleshooting.
You can switch systems on any page with tabs.

Use the same filters in the plug-ins and command-line tools. Open a WAV
impulse response for reverb or room correction. Use a [configuration
file](configuration.md) for a crossover, or a [list](plugin-filters.md#configuration-lists)
to switch filters with the sample rate. Convolver applies filters you
[make or obtain elsewhere](concepts.md#where-each-comes-from).

**Status.** Tests include macOS and virtual machines running Windows or
Linux. Check the [tested versions and limitations](../project/host-compatibility.md)
for your host and plug-in format.

[Examples and performance measurements](features.md)

## Choose how to run it

| I want to… | Start with | Then |
| --- | --- | --- |
| Filter sound files (WAV, AIFF, CAF and others), or a stream through a pipe | [Your first filter](first-filter.md) | [Check file rendering with the command line](check-files-with-the-command-line.md), [command-line reference](command-line.md) |
| Filter audio in a DAW or other plug-in host | [Install](install.md), then [your first sound in a host](first-sound-in-a-host.md) | [Check a stereo filter in a host](check-a-stereo-filter.md), [check a crossover in a host](check-a-crossover-in-a-host.md), [plug-in presets](presets.md), [how the plug-ins behave](plugins.md) |
| Compare filters on a track | [Switch between two](compare-two-filters.md#1-add-the-second-filter) | [Compare more than two](compare-two-filters.md#compare-more-than-two), [switch from the host](compare-two-filters.md#switch-from-the-host-or-among-more-than-two) |
| Filter everything Windows plays | [Equalizer APO export](equalizer-apo.md) | |
| Filter one program or the whole Linux desktop | [Install](install.md), then [system-wide filtering with PipeWire](pipewire.md) | |
| Use a filter made for Roon, JRiver, Audiolense or the old Windows Convolver | [Other programs](other-programs.md) | [Configuration files](configuration.md) |
| Share filters I made or recorded with other people | [Publish filters for Convolver](publish-filters.md) | [Configuration files](configuration.md), [plug-in presets](presets.md) |
| Try a reverb without one of my own | [Free impulse responses to try](free-impulse-responses.md) | [Mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files) |

## Common setups

Three common jobs. Each goes through the same
steps as [your first sound in a host](first-sound-in-a-host.md), with your
own filter in place of the example.

| Job | Your filter | In the host | Read |
| --- | --- | --- | --- |
| Stereo room correction from REW, DRC or another design program | Its stereo IR file; or, for one mono file per channel (`left.wav`, `right.wav`), a short `.cfg` naming both | A stereo track or bus at the filter's rate, Gain mode **Clip-safe (Static)** | [One IR file per channel](configuration.md#one-ir-file-per-channel), [which Gain mode](plugin-settings.md#settings), [line up tracks](plugin-settings.md#report-filter-delay) |
| Convolution reverb on a send | The reverb's IR file: stereo, mono (on each channel) or four-channel true stereo | An aux or send track, Mix at its 100% default, Gain mode **Auto (Estimated)** | [Match loudness](plugin-settings.md#match-loudness) and [Width](plugin-settings.md#width), [free impulse responses](free-impulse-responses.md), [mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files) |
| Active crossover, such as 2 inputs to 6 outputs | A `.cfg` from your design program, with its routes and per-driver delays | A track with as many channels as the filter has outputs, Gain mode **Clip-safe (Static)**; tick **Never play unfiltered sound** and check the host bypass with the amplifiers off | [Check a crossover in a host](check-a-crossover-in-a-host.md), [protect your tweeters](crossovers-and-bypass.md), [line up the speakers](line-up-speakers.md), [channels](plugins.md#channels) |

## All pages for users

To get started you need only one tutorial: [your first filter](first-filter.md)
for the command-line tool or [your first sound in a host](first-sound-in-a-host.md)
for the plug-ins. The three **Check** pages verify a setup or a download
exactly, by comparing a render with the expected output; use them when
you need that proof.

| Page | Kind | What it covers |
| --- | --- | --- |
| [Concepts](concepts.md) | Background | What a filter, an impulse response, a configuration and a preset are and where each comes from; audio terms, latency, tails, files versus streams |
| [Features and performance measurements](features.md) | Background | Overview of what Convolver does, accuracy, processor load and measured examples |
| [How Convolver processes audio](processing.md) | Background | How a filter is split into blocks, precision, what costs processor time and how to lower it, measuring it on your computer, clocks |
| [Crossovers, Bypass and Mix](crossovers-and-bypass.md) | Background | Why unfiltered sound can damage a tweeter, when Bypass and Mix let it through, which crossovers Convolver cannot recognise, and how to stay safe |
| [Your first filter](first-filter.md) | Tutorial | The bundled example filters with the command-line tool |
| [Your first sound in a host](first-sound-in-a-host.md) | Tutorial | Choosing an example filter in a plug-in host, playing it and saving the project |
| [Check a stereo filter in a host](check-a-stereo-filter.md) | Tutorial | From download to a host render checked against the expected output |
| [Check a crossover in a host](check-a-crossover-in-a-host.md) | Tutorial | The same for a filter with 2 inputs and 6 outputs |
| [Check file rendering with the command line](check-files-with-the-command-line.md) | Tutorial | From download to rendered files checked against the expected output, and a filter that does not fit |
| [Test that the output is correct](null-test.md) | Tutorial | Comparing a render with the exact answer, which you can work out again yourself |
| [Install](install.md) | How-to | A package or your own build, for every plug-in format and system |
| [Add Convolver to a track](add-to-a-track.md) | How-to | Getting a host to list the plug-in and adding it as an effect, with steps for common hosts |
| [Use Convolver in Audacity](audacity.md) | How-to | Audacity's rate, choosing a filter or preset there, and checking the export |
| [Plug-in presets](presets.md) | How-to | Optional: turning a filter into a preset, and where hosts look for presets |
| [Equalizer APO export](equalizer-apo.md) | How-to | System-wide filtering on Windows |
| [System-wide filtering with PipeWire](pipewire.md) | How-to | System-wide filtering on Linux, through the LV2 plug-in |
| [Other programs](other-programs.md) | How-to | Configurations for Roon, JRiver, Audiolense and the old Windows Convolver |
| [Compare two filters by ear](compare-two-filters.md) | How-to | Comparing up to eight filters, switching from the host, blind tests and keeping a favourite |
| [Line up speakers while listening](line-up-speakers.md) | How-to | Muting, soloing, trimming, delaying and inverting each output in the window, and naming the speakers |
| [Configuration examples](configuration-examples.md) | How-to | Recipes for routing, polarity, delays, mixing, mid/side, a subwoofer feed and a 2 × 2 matrix |
| [Free impulse responses to try](free-impulse-responses.md) | How-to | Free reverb collections, what their files hold and how to play each one |
| [Publish filters for Convolver](publish-filters.md) | How-to | Packaging a collection of filters for other people: one list for every rate, presets, and checks before publishing |
| [Troubleshooting](troubleshooting.md) | How-to | Symptoms, causes and fixes |
| [Report a problem](report-a-problem.md) | How-to | What to send when something goes wrong, or to say how it went |
| [Command-line reference](command-line.md) | Reference | Rendering with `convolver`, gain, input files and streams, combining filters, and the map of the command-line pages |
| [Output formats and dither](command-line-formats.md) | Reference | File and sample types, FLAC, dither and speaker labels |
| [Inspecting and comparing files](command-line-checks.md) | Reference | Checking a configuration or a render without listening |
| [FFTW plan tuning](command-line-fft-tuning.md) | Reference | Tuned FFT plans in FFTW builds |
| [Configuration files](configuration.md) | Reference | The `.cfg` and list formats |
| [How the plug-ins behave](plugins.md) | Reference | The formats (VST® 3, Audio Unit and LV2), channels and audio, projects from earlier versions, and the map of the plug-in pages |
| [Loading a filter in the plug-ins](plugin-filters.md) | Reference | What each way of loading reads, configuration lists, and what plays when a filter does not fit |
| [Plug-in settings, latency and bypass](plugin-settings.md) | Reference | Choosing a Gain mode, matching loudness, stereo width, wet/dry mix, delay compensation and bypass |
| [Plug-in status and the Convolver log](plugin-status.md) | Reference | What each Status means, and where the log is |
| [Convolver's window](plugin-window.md) | Reference | Each part of the window in the Audio Unit and in the VST3 plug-in on macOS and Windows, and the smaller VST3 window on Linux |
| [Notes for particular hosts](plugin-hosts.md) | Reference | Host controls, channels, files and workarounds |
| [What one plug-in can handle](supported-workloads.md) | Reference | Processor time, memory and saved size of twelve common filters, on named machines |
| [The LV2 plug-in](plugin-lv2.md) | Reference | Its channel layouts, ports and Filter parameter |
| [Limits](limits.md) | Reference | What Convolver does not do |
| [Index](index-of-terms.md) | Reference | Every option, setting, `.cfg` field, message code and term, and the page that explains it |

To build Convolver yourself, see [build from source](../develop/build.md).

<a id="tools-in-a-preview-package"></a>

## Tools in a package

A package holds the VST3 plug-in, on macOS the Audio Unit too, on
Linux the LV2 plug-in too, three tools in `bin/` (on Windows also
[Convolver Doctor](report-a-problem.md#convolver-doctor)), example filters and their presets in
`examples/`, with the [first-use examples](first-filter.md#2-filter-the-examples)
and presets made from them in `examples/first-use/` and the plug-in
window's [Try an Example](first-sound-in-a-host.md#try-an-example) filters
[in a shared folder or inside the Windows plug-in](first-sound-in-a-host.md#where-the-examples-are), these pages in
`docs/use/` and licence notices in `licenses/`.
Check the package's SHA-256 checksum against the one published with it before
installing ([install](install.md)).

Run the tools from the extracted package folder. On Windows add `.exe`
(`./bin/convolver-preset.exe` in PowerShell). `convolver-preset` and
`convolver-equalizer-apo` never replace an existing file or folder;
`convolver` replaces an existing output file without asking
([output safety](command-line.md#output-safety)), except when it
[combines filters](command-line.md#combining-filters). All three print `--help`.

### convolver

Filters files and streams, compares a render with the output it should
give, and combines filters in series into one ([command-line reference](command-line.md)):

<!-- executable-example -->

```sh
./bin/convolver --filter examples/first-use/mono/impulse.wav --input examples/first-use/mono/input.wav --output mono.wav
```

### convolver-preset

Makes a plug-in preset from an IR, a `.cfg` or a configuration list
([plug-in presets](presets.md)):

<!-- executable-example -->

```sh
./bin/convolver-preset examples/echo-48000-stereo/filter.cfg echo.vstpreset
```

### convolver-equalizer-apo

Exports the same inputs for Equalizer APO on Windows. It runs on every system,
so you can make the export on a Mac and copy the folder to Windows
([Equalizer APO export](equalizer-apo.md)):

<!-- executable-example -->

```sh
./bin/convolver-equalizer-apo examples/echo-48000-stereo/filter.cfg room
```

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
