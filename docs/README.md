<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Convolver documentation

Convolver applies filters you supply to audio. It can correct a loudspeaker's
response, split audio into frequency bands for a crossover, or mix and route
channels. It does not measure a room or design the filters.

A filter is stored as an **impulse response (IR)**: a sequence of numbers, usually
in a WAV file, describing how an input sample affects later output samples.
Convolver applies that response continuously to every input sample.

## Choose a starting point

| I want to… | Start here |
| --- | --- |
| Use Convolver: filter files, use the plug-ins, or filter everything Windows or Linux plays | [Using Convolver](use/README.md) |
| Filter my first file | [Your first filter](use/first-filter.md) |
| Hear the plug-in in a host | [Install](use/install.md), then [your first sound in a host](use/first-sound-in-a-host.md) |
| Write a filter configuration | [Configuration files](use/configuration.md), [configuration examples](use/configuration-examples.md) |
| Use a configuration from Roon, JRiver, Audiolense or the old Windows Convolver | [Other programs](use/other-programs.md) |
| Try a reverb without one of my own | [Free impulse responses to try](use/free-impulse-responses.md) |
| Share filters I made or recorded with other people | [Publish filters for Convolver](use/publish-filters.md) |
| Fix a filter that does not load or play | [Troubleshooting](use/troubleshooting.md) |
| Report a problem or give feedback | [Report a problem](use/report-a-problem.md) |
| Filter the audio of a video with FFmpeg | [FFmpeg pipe example](use/command-line.md#with-ffmpeg); a built-in filter was [planned](project/plans/2026-10-21-ffmpeg-filter.md) and is parked |
| Build Convolver from source, or a plug-in | [Build from source](develop/build.md) |
| Use the C++ libraries in another application | [Library guide](develop/library.md) |
| Find my way around the source, or change it safely | [Repository layout](../CONTRIBUTING.md#repository-layout), the [implementation map](develop/architecture.md), then [contributing](../CONTRIBUTING.md) |
| Understand what the tests establish | [Testing](develop/testing.md), [plug-in tests](develop/plugin-testing.md) |
| Find out why CI ran a job, or why it failed | [CI](develop/ci.md) |
| Find which versions of a host work, what failed and how to work around it | [Host compatibility](project/host-compatibility.md) |
| See what is ready to use, what is still unproven and what blocks the next release | [Status](project/status.md) |
| Check what jrp has already decided | [Decisions](project/decisions.md) |
| Find open work or suggest an improvement | [TODO](../TODO.md) |
| Pick up, hand over or review a piece of work | [Taking on and reviewing work](develop/workflow.md) |
| Edit these documents | [Documentation guide](develop/documentation.md) |
| Learn where Convolver came from | [History](project/history.md) |

## All maintained pages

Pages are grouped by who they are for. The [documentation guide](develop/documentation.md#kinds-of-page)
explains the kinds.

### For people using Convolver

These pages are in `docs/use/` and are shipped in the release packages.

| Page | Kind | What it covers |
| --- | --- | --- |
| [Using Convolver](use/README.md) | How-to | Choosing how to run it; the tools in a package |
| [Concepts](use/concepts.md) | Background | What a filter, an impulse response, a configuration and a preset are and where each comes from; audio terms, latency, tails, files versus streams |
| [How Convolver processes audio](use/processing.md) | Background | Partitioned convolution, latency and processor time, precision, cost and how to lower it, measuring it, sample rates and clocks |
| [What one plug-in can handle](use/supported-workloads.md) | Reference | Twelve common filters measured on named machines: processor time, slowest buffers, preparation, memory and the size of the saved project |
| [Crossovers, Bypass and Mix](use/crossovers-and-bypass.md) | Background | Why unfiltered sound can damage a tweeter, when Bypass and Mix let it through, which crossovers Convolver cannot recognise, and how to stay safe |
| [Convolver features and performance](use/features.md) | Background | Demonstrations, processing load and host checks |
| [Your first filter](use/first-filter.md) | Tutorial | The bundled examples with the command-line tool |
| [Your first sound in a host](use/first-sound-in-a-host.md) | Tutorial | Choosing an example filter in a plug-in host, playing it and saving the project |
| [Check a stereo filter in a host](use/check-a-stereo-filter.md) | Tutorial | Download to checked host render: checksum, install, render, `--compare`, save and reopen, a preset that does not fit |
| [Check a crossover in a host](use/check-a-crossover-in-a-host.md) | Tutorial | The same journey for the 2→6 crossover on a six-channel track |
| [Check file rendering with the command line](use/check-files-with-the-command-line.md) | Tutorial | Download to checked CLI renders of the three examples, and filters refused for another rate or channel count |
| [Test that the output is correct](use/null-test.md) | Tutorial | A null test against an exact reference render, a fault it finds, working out the reference again, and the same test in a host |
| [Install](use/install.md) | How-to | Installers, ZIP packages and source builds for each plug-in format and system |
| [Add Convolver to a track](use/add-to-a-track.md) | How-to | Getting a host to list the plug-in and adding it as an effect: REAPER, Audacity, GarageBand, Logic Pro, Ableton Live, Cubase, FL Studio, Ardour |
| [Use Convolver in Audacity](use/audacity.md) | How-to | Audacity's Default sample rate, Convolver's window or Audacity's preset menu, and checking the export |
| [Plug-in presets](use/presets.md) | How-to | `convolver-preset`: VST3, AU and LV2 presets from one filter, conversion, messages |
| [Equalizer APO export](use/equalizer-apo.md) | How-to | `convolver-equalizer-apo`: system-wide filtering on Windows, how a filter is chosen, installation and troubleshooting |
| [System-wide filtering with PipeWire](use/pipewire.md) | How-to | The LV2 plug-in in PipeWire's `filter-chain` on Linux: the PipeWire version it needs, the configuration, a filter per rate, what it adds over PipeWire's own convolver |
| [Other programs](use/other-programs.md) | How-to | Path portability, what other programs read, configurations from the old Windows Convolver |
| [Compare two filters by ear](use/compare-two-filters.md) | How-to | Comparing up to eight filters, switching from the host, blind tests and keeping a favourite |
| [Line up speakers while listening](use/line-up-speakers.md) | How-to | Muting, soloing, trimming, delaying and inverting each output in the window, and naming the speakers |
| [Configuration examples](use/configuration-examples.md) | How-to | A unit filter, swapping, polarity, time alignment, mono and mid/side mixes, gains above 1, a 2.1 subwoofer feed, a 2 × 2 matrix |
| [Free impulse responses to try](use/free-impulse-responses.md) | How-to | Free reverb collections, what their files hold and how to play each one |
| [Publish filters for Convolver](use/publish-filters.md) | How-to | Packaging a filter collection for other people: a list for every rate, ASCII relative paths, the size limit, `--validate` with `portable-paths`, presets per rate, a `--compare` check for users |
| [Troubleshooting](use/troubleshooting.md) | How-to | Symptoms, causes and fixes for plug-ins, configurations and tools |
| [Report a problem](use/report-a-problem.md) | How-to | What to collect on macOS, Windows and Linux, and the GitHub issue forms for problems and feedback |
| [Command-line reference](use/command-line.md) | Reference | Rendering with `convolver`: gain, output safety, input files, streams and FFmpeg, limits, and the map of the command-line pages |
| [Output formats and dither](use/command-line-formats.md) | Reference | Containers and sample types, FLAC and Ogg, integer output, dither and noise shaping, speaker labels |
| [Inspecting and comparing files](use/command-line-checks.md) | Reference | `--inspect`, `--validate` and `--compare` |
| [FFTW plan tuning](use/command-line-fft-tuning.md) | Reference | Saving and reusing tuned FFT plans in FFTW builds |
| [Configuration files](use/configuration.md) | Reference | `.cfg` and list syntax, routes, paths |
| [How the plug-ins behave](use/plugins.md) | Reference | VST3, AU and LV2: formats, channels, audio, projects from earlier versions, identities, and the map of the plug-in pages |
| [Loading a filter in the plug-ins](use/plugin-filters.md) | Reference | What each way of loading reads, configuration lists, filters that do not fit, replacing a filter |
| [Plug-in settings, latency and bypass](use/plugin-settings.md) | Reference | Choosing a Gain mode, matching loudness, stereo width, wet/dry mix, delay compensation and bypass |
| [Plug-in status and the Convolver log](use/plugin-status.md) | Reference | Each Status and what it means, the log's lines and where the file is |
| [Convolver's window](use/plugin-window.md) | Reference | The Audio Unit's and the macOS and Windows VST3 plug-in's window, part by part, and the smaller VST3 window on Linux |
| [Notes for particular hosts](use/plugin-hosts.md) | Reference | Host controls, channels, files and workarounds |
| [The LV2 plug-in](use/plugin-lv2.md) | Reference | Channel layouts, ports, the Filter parameter, saved sessions |
| [Limits](use/limits.md) | Reference | What Convolver does not do, and what to do instead |
| [Index](use/index-of-terms.md) | Reference | Options, settings, `.cfg` fields, message codes and terms, A to Z, each linked to its page |

### For people building, embedding or changing Convolver (people and agents)

| Page | Kind | What it covers |
| --- | --- | --- |
| [Build from source](develop/build.md) | How-to | Every build: dependencies, presets, FFT backend, Windows, options, VST3, AU and LV2 SDKs, supporting libraries and the preview recipe |
| [Library guide](develop/library.md) | How-to | Using the libraries from another CMake project; the engine API and resource limits |
| [Implementation map](develop/architecture.md) | Background | Source responsibilities, invariants, change-to-test map |
| [Plug-in adapter contract](develop/plugin-contract.md) | Reference | What every plug-in adapter must do: failed loads, restoration, replacement, bypass, settings, threads, format notes |
| [Plug-in diagnostics](develop/plugin-diagnostics.md) | Reference | The failure reasons every adapter keeps, and what the Status, the window's report and the Convolver log say |
| [Plug-in state and preset files](develop/plugin-state-format.md) | Reference | What a plug-in saves in a project, and what each format's preset file holds |
| [Plug-in identities and channel layouts](develop/plugin-identities.md) | Reference | Permanent IDs for every format, what forks must change, discrete and named layouts, old presets |
| [FFT guide](develop/fft-backends.md) | Background | Backend choice, numerical contract, what the benchmarks concluded |
| [FFT and engine measurements](develop/fft-measurements.md) | Background | The headlines of the dated benchmarks (FFT libraries, the engine, compiler flags, startup and reset, the supported workloads), an index of the archived records, the everyday budget and how to measure again |
| [Testing](develop/testing.md) | Reference | What each native, historical, fuzz and release test establishes and its limits, and the Equalizer APO export's tests |
| [Plug-in tests](develop/plugin-testing.md) | Reference | The plug-in comparisons, lifecycle sequences and each format's tests, validators and headless hosts |
| [CI](develop/ci.md) | Reference | Evidence from failed runs, intermittent failures, and which events and changes run which jobs |
| [Load timing](develop/load-timing.md) | Reference | How the load-timing tests measure loading, their limits, verdicts and records |
| [Host testing](develop/host-testing.md) | How-to | Testing in real hosts: the preview smoke test, production qualification, Equalizer APO on a device |
| [Taking on and reviewing work](develop/workflow.md) | How-to | Claiming a TODO item, handoff notes, definition of done, independent review, merge, repository checks |
| [Documentation guide](develop/documentation.md) | Reference | Readers and kinds of page, writing rules, pages agents follow, which page owns each topic, link checks |
| [Source versioning](develop/versioning.md) | Reference | `VERSION`, automatic tags, recovery |
| [Releasing](develop/releasing.md) | How-to | Candidate packages, optional macOS signing, publishing a preview, production gates and licences |
| [macOS signing](develop/macos-signing.md) | How-to | Setting up and renewing Apple's signing credentials: the account and its cost, the Developer ID certificates, the notary key and the protected environment's secrets |

### Status, direction and history

These pages are in `docs/project/`.

| Page | Kind | What it covers |
| --- | --- | --- |
| [Status](project/status.md) | Reference | What users can run now at each evidence level, the next milestone, the checks left, what is measured, compatibility guarantees, what the tests do not establish, direction |
| [Host compatibility](project/host-compatibility.md) | Reference | DAWs, hosts, test harnesses and validators by version, format and platform, with failures, retests and evidence |
| [Decisions](project/decisions.md) | Reference | jrp's decisions, dated, with the page that explains each |
| [What to look at in a host](project/host-look.md) | Reference | What merged since the last release that a person should see once in a real host; the release smoke test asks each entry |
| [Deferred items](project/deferred.md) | Reference | Parked, dormant, specialist and conditional items moved out of TODO |
| [History](project/history.md) | Background | Provenance, historical builds, downstream use |
| [convolverPipe](project/convolverPipe.md) | Reference | The recovered historical streaming tool (Windows only) |

### Moved pages

The pages that moved when the documentation was sorted by reader, on 23
October 2026, are listed with their new paths in
[the archive](archive/README.md#moved-pages), for dated records that still link to
the old ones.

At the top level: [README](../README.md), [TODO](../TODO.md),
[CHANGELOG](../CHANGELOG.md), [contributing](../CONTRIBUTING.md) and [agent rules](../AGENTS.md).

These pages describe the active CMake implementation. The package version is in
[`VERSION`](../VERSION); use `convolver --version` to identify a particular binary.
[Changes](../CHANGELOG.md), [source versioning](develop/versioning.md) and
[status](project/status.md) provide release context.

## Current source versus historical records

- `include/convolver/`, `portable/` and `plugins/` (`vst3/`, `au/`, `lv2/`, `editor/` for the
  macOS window the VST3 and the Audio Unit share, and `window/` for the out-of-process
  Linux VST3 window) are the active implementation. The
  [repository layout](../CONTRIBUTING.md#repository-layout) says what each top-level folder holds.
- `historical/` contains the old Windows applications. You do not need it to learn
  the current API or build the CLI.
- [History](project/history.md) explains recovery, provenance and downstream reuse.
  [Historical website files](historical/convolver-4.4/README.md) are preserved
  unchanged. Their installation instructions and restrictions are not current
  instructions for the portable code.
- [`archive/`](archive/README.md) and `review-2026-10/` (the October 2026 review and recovery
  evidence) contain dated reviews, release records and evidence; `benchmarks/` holds the raw
  measurements behind the [FFT and engine measurements](develop/fft-measurements.md).
  [`project/plans/`](project/plans/) holds design and implementation plans for open work. Plans
  describe intent at the time; use the current guides and source to determine
  what is implemented. [Completed plans](archive/plans/README.md) move to
  `archive/plans/`.

For maintainers and coding agents, [AGENTS.md](../AGENTS.md) supplies repository
rules. The [implementation map](develop/architecture.md#change-and-test-map) connects
changes to source files, invariants and tests without requiring a history lesson.

## Open plans

These dated plans in [`project/plans/`](project/plans/) describe work that is not finished;
open work and the current order are tracked in
[TODO](../TODO.md#execution-priorities). The Media Foundation and FFmpeg
plans are parked.
[Completed and superseded plans](archive/plans/README.md) are archived,
including the plug-in distribution, formats and editor plans, the
first-preview acceptance plan, the load and restore consolidation
and the host-test automation, whose open work is now in the maintained
guides and TODO.

- [Plug-in windows on Windows and Linux](project/plans/2026-11-10-windows-linux-plugin-windows.md):
  what any route needs first (a sound-file reader and the window's
  behaviour in shared code), the routes compared, and the chosen order
  (Windows first, Linux later). The Windows window shipped
  in 0.13.12; its host checks remain, and the Linux window has its own
  plan, below.
- [Playback, plug-ins and window architecture](project/plans/2027-01-02-playback-architecture.md)
  follows the playback fixes through to the adapters, windows and user guide.
- [Check that each host and plug-in state is needed](project/plans/2026-12-06-plug-83-host-state-review.md):
  every state between the hosts and the adapters, why it exists, a first
  verdict, a comparison with open-source convolvers, and the follow-up
  items in order beside the work on filter lists that follow the host's format.
- [Filter banks, an Outputs panel and the filter display](project/plans/2026-12-12-filter-banks-outputs-and-display.md):
  the design, for jrp's approval, of selectable filter banks with
  level-matched and blind comparison (the version before an Auto-Reload
  kept beside the revised one), per-output trim, delay, polarity, mute and
  solo, a display of what a filter does (impulse, frequency, phase, decay
  and routing), and a processing-load line.
- [Simpler first use](project/plans/2026-12-26-simpler-first-use.md): the
  empty window, Response's first view, choosing Manual without a jump in
  level, a filter too loud for the defaults and a quieter Latency.
- [An unattended release smoke test](project/plans/2026-12-28-unattended-smoke-test.md):
  what the Mac smoke test costs and has found, scripts in place of its
  questions, the trial on jrp's Mac and the steps.
- [Match loudness, Width and Report filter delay](project/plans/2026-12-28-loudness-width-and-delay.md):
  three settings for reverbs and linear-phase filters: what each does, how
  they are saved, every surface they reach, their tests and steps.
- [CLAP plug-in support](project/plans/2026-12-21-clap-adapter.md): what a
  fourth adapter would reuse and add, its latency rule, the window,
  packages, tests and host checks, the steps and the decisions for jrp.
- [The Linux plug-in window](project/plans/2026-12-22-linux-plugin-window.md):
  the toolkits compared (Qt 6, GTK 4 and 3, VSTGUI, a web page), how
  other convolvers do it on Linux, choosing a filter there (what hosts
  offer, the file dialog, sandboxes, use without a display), a window
  program beside the plug-in, the trial of it, the steps and their checks,
  and the decisions for jrp.
- [Edges over the leading convolution plug-ins](project/plans/2026-11-06-edges-over-other-convolvers.md):
  what users need from impulse-response reverbs and room correction, what
  BruteFIR's users show and how open-source convolvers work,
  the edges Convolver already has, the ranked edges to build after the first
  walkthrough, and the rules each keeps. The engine that adds no delay
  (0.13.2) and the idle after the tail (0.14.0) are built from it.
- [Media Foundation transform](project/plans/2026-10-21-media-foundation-transform.md)
  (parked): a Windows audio effect for Media Player Legacy, DirectShow players and
  Media Foundation or WinRT applications, with APO and Equalizer APO alternatives
  for system-wide processing. The Equalizer APO route is now the
  [Equalizer APO export](use/equalizer-apo.md).
- [FFmpeg filter](project/plans/2026-10-21-ffmpeg-filter.md)
  (parked): a libavfilter filter; the pipe already works.
