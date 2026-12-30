<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Index

[Using Convolver](README.md)

For anyone looking up an option, a setting, a `.cfg` field, a message code
or a word: where each is explained. The user-guide website also has a
search box; [concepts](concepts.md#vocabulary) defines the audio terms.

**In short:** entries are in alphabetical order, options without their
leading `--`, and each links to the one page that explains it. The
[command-line options](command-line.md#options) and
[`.cfg` fields](configuration.md#fields-and-their-checks) also have tables
of their own.

| Entry | Where |
| --- | --- |
| Aligned copy of a `.cfg` | [Take the alignment to another program](line-up-speakers.md#4-take-the-alignment-to-another-program) |
| Aligning speakers | [Line up speakers while listening](line-up-speakers.md) |
| `all-configurations` | [Inspecting and validating](command-line-checks.md#inspecting-and-validating-configurations) |
| Audio Unit | [Formats](plugins.md#formats), [install](install.md) |
| `auto` gain | [Gain and attenuation](command-line.md#gain-and-attenuation) |
| `bank`, `slot` | [Two or more filters in one preset](presets.md#two-or-more-filters-in-one-preset) |
| Before and Now | [Compare a file before and after an edit](compare-two-filters.md#compare-a-file-before-and-after-an-edit) |
| Blind test | [Choose without knowing which is which](compare-two-filters.md#3-choose-without-knowing-which-is-which) |
| Block size, `block-size` | [File rendering](command-line.md#file-rendering), [latency and processor time](processing.md#latency-and-processor-time) |
| Blocks (partitions) | [How a filter is split](processing.md#how-a-filter-is-split) |
| Bypass | [Bypass](plugin-settings.md#bypass), [with a crossover](crossovers-and-bypass.md) |
| `.cfg` | [Configuration files](configuration.md), [fields](configuration.md#fields-and-their-checks), [examples](configuration-examples.md) |
| Channel counts | [Channels](plugins.md#channels), [limits](command-line.md#limits) |
| Clip-safe Gain mode | [Settings](plugin-settings.md#settings) |
| Clipping | [File rendering](command-line.md#file-rendering), [gain](command-line.md#gain-and-attenuation) |
| Clocks | [Sample rates and clocks](processing.md#sample-rates-and-clocks) |
| `combine`, filters in series | [Combining filters](command-line.md#combining-filters) |
| Compare filters | [Compare two filters by ear](compare-two-filters.md), [more than two](compare-two-filters.md#compare-more-than-two), [two or more in one preset](presets.md#two-or-more-filters-in-one-preset) |
| `compare` | [Comparing two files](command-line-checks.md#comparing-two-files) |
| Configuration list | [Paths and configuration lists](configuration.md#paths-and-configuration-lists), [in a plug-in](plugin-filters.md#configuration-lists) |
| Convolver log | [The Convolver log](plugin-status.md#the-convolver-log) |
| `convolver-doctor` | [Convolver Doctor](report-a-problem.md#convolver-doctor) |
| `convolver-equalizer-apo` | [Equalizer APO export](equalizer-apo.md) |
| `convolver-preset` | [Make a preset](presets.md#make-a-preset) |
| Cross-talk cancellation | [A two-by-two matrix](configuration-examples.md#a-two-by-two-matrix) |
| Crossover | [A crossover example](configuration.md#a-crossover-example), [check a crossover in a host](check-a-crossover-in-a-host.md), [Bypass and Mix with one](crossovers-and-bypass.md) |
| Delays, input and output | [File layout](configuration.md#file-layout), [line up speakers in time](configuration-examples.md#line-up-speakers-in-time), [in the window](line-up-speakers.md#2-set-level-time-and-polarity) |
| Diagnostic codes (`syntax`, `missing-asset` and the rest) | [Inspecting and validating](command-line-checks.md#inspecting-and-validating-configurations), [fields](configuration.md#fields-and-their-checks) |
| `dither`, `dither-seed` | [Dither and noise shaping](command-line-formats.md#integer-formats-dither-and-noise-shaping) |
| Dry and wet | [Settings](plugin-settings.md#settings) (Mix), [which filters have a dry signal](plugin-settings.md#bypass) |
| Equalizer APO | [Equalizer APO export](equalizer-apo.md) |
| Error messages | [Reading Convolver's messages](troubleshooting.md#reading-convolvers-messages), [troubleshooting](troubleshooting.md) |
| Estimated Gain mode | [Settings](plugin-settings.md#settings) |
| Exit status | [Exit status](command-line.md#exit-status) |
| `filter` | [File rendering](command-line.md#file-rendering), [configuration files](configuration.md) |
| FFmpeg | [With FFmpeg](command-line.md#with-ffmpeg) |
| FFT library | [FFT libraries](processing.md#fft-libraries) |
| `fft-plan`, `fft-time-limit`, `fft-wisdom` | [FFTW plan tuning](command-line-fft-tuning.md) |
| Filter Bank, Filter Slot | [Switch from the host, or among more than two](compare-two-filters.md#switch-from-the-host-or-among-more-than-two) |
| FLAC and Ogg | [FLAC and Ogg](command-line-formats.md#flac-and-ogg) |
| Folder of sample rates | [A folder of sample rates](plugin-filters.md#a-folder-of-sample-rates) |
| Gain, `gain-db` | [Gain and attenuation](command-line.md#gain-and-attenuation), [plug-in settings](plugin-settings.md#settings) |
| Gain above 1 in a route | [A gain above 1](configuration-examples.md#a-gain-above-1) |
| Gain mode | [Gain mode](plugin-settings.md#gain-mode), [choosing Manual](plugin-settings.md#choosing-manual-in-the-window) |
| `help`, `version` | [Options](command-line.md#options) |
| Header line | [File layout](configuration.md#file-layout) |
| `input`, input files | [Input files](command-line.md#input-files) |
| Input peak | [In the window](plugin-window.md#input-peak) |
| `input-channels` | [Inspecting and validating](command-line-checks.md#inspecting-and-validating-configurations) |
| `inspect` | [Inspecting and validating](command-line-checks.md#inspecting-and-validating-configurations) |
| IR channel | [File layout](configuration.md#file-layout) |
| IR file | [IR file formats](configuration.md#ir-file-formats), [words Convolver uses](concepts.md#words-convolver-uses) |
| `json`, JSON report | [Inspecting and validating](command-line-checks.md#inspecting-and-validating-configurations) |
| `keep-latency` | [File rendering](command-line.md#file-rendering) |
| Latency | [Latency and tail](plugin-settings.md#latency-and-tail), [latency and processor time](processing.md#latency-and-processor-time) |
| Left and right IR files | [A left and a right file](plugin-filters.md#a-left-and-a-right-file) |
| Limits | [Limits](command-line.md#limits), [what Convolver does not do](limits.md) |
| Linux, the plug-in window on | [On Linux](plugin-window.md#on-linux), [what it needs](install.md#linux) |
| LV2 | [The LV2 plug-in](plugin-lv2.md) |
| Match levels, Match timing | [Switch between two filters](compare-two-filters.md#2-switch-between-them) |
| Match loudness | [Match loudness](plugin-settings.md#match-loudness), [in the window](plugin-window.md#what-the-window-shows) |
| Memory, what a filter takes | [What one plug-in can handle](supported-workloads.md) |
| Mid and side | [Mid and side](configuration-examples.md#mid-and-side) |
| Mix | [Settings](plugin-settings.md#settings) |
| Mono IR file | [Mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files) |
| Mono mix | [Mix stereo to mono](configuration-examples.md#mix-stereo-to-mono) |
| Mute, for one speaker | [Keep a speaker silent](line-up-speakers.md#3-keep-a-speaker-silent) |
| `name` | [Make a preset](presets.md#make-a-preset), [PipeWire configuration](command-line.md#pipewire-configuration), [system-wide filtering](pipewire.md) |
| Names for speakers | [Find each speaker](line-up-speakers.md#1-find-each-speaker) |
| Never play unfiltered sound | [The tick box](crossovers-and-bypass.md#never-play-unfiltered-sound) |
| No filter, comparing with | [Hear what a correction does](compare-two-filters.md#hear-what-a-correction-does) |
| `no-clip` gain | [Gain and attenuation](command-line.md#gain-and-attenuation) |
| `noise-shaping` | [Dither and noise shaping](command-line-formats.md#integer-formats-dither-and-noise-shaping) |
| Null test | [Test that the output is correct](null-test.md) |
| Old Windows Convolver | [Other programs](other-programs.md#configurations-from-the-old-windows-convolver) |
| `output`, output safety | [Output safety](command-line.md#output-safety) |
| `output-channels` | [Paths and configuration lists](configuration.md#paths-and-configuration-lists) |
| `output-format` | [Output formats](command-line-formats.md#output-formats) |
| Paths in a `.cfg` | [File layout](configuration.md#file-layout) |
| Paths to files | [Paths and configuration lists](configuration.md#paths-and-configuration-lists) |
| Performance, processor load | [What costs processor time](processing.md#what-costs-processor-time), [what one plug-in can handle](supported-workloads.md), [the window's Processing time](plugin-window.md#what-the-window-shows) |
| PipeWire, `pipewire-config` | [System-wide filtering with PipeWire](pipewire.md), [PipeWire configuration](command-line.md#pipewire-configuration) |
| Polarity | [Route numbers](configuration.md#route-numbers-combine-a-channel-and-a-gain), [invert one channel's polarity](configuration-examples.md#invert-one-channels-polarity), [in the window](line-up-speakers.md#2-set-level-time-and-polarity) |
| Precision | [Precision](processing.md#precision), [test that the output is correct](null-test.md) |
| Previous and Next | [Stepping through a folder](plugin-filters.md#stepping-through-a-folder) |
| Preset | [Plug-in presets](presets.md), [preset folders](presets.md#preset-folders) |
| `profile`, `portable-paths` | [Check that a configuration will travel](other-programs.md#check-that-a-configuration-will-travel) |
| Projects from earlier versions | [Projects from earlier versions](plugins.md#projects-from-earlier-versions) |
| Raw filter (`.pcm`, `.raw`), `raw-filter-format` | [IR file formats](configuration.md#ir-file-formats) |
| `raw-input`, `raw-format` | [RAW streams](command-line.md#raw-streams) |
| Report filter delay | [Report filter delay](plugin-settings.md#report-filter-delay) |
| `response`, Response tab | [Inspecting and validating](command-line-checks.md#inspecting-and-validating-configurations), [Convolver's window](plugin-window.md) |
| Reverb | [Free impulse responses to try](free-impulse-responses.md), [settings](plugin-settings.md#settings) |
| Route numbers | [Route numbers](configuration.md#route-numbers-combine-a-channel-and-a-gain) |
| `sample-rate` | [Inspecting and validating](command-line-checks.md#inspecting-and-validating-configurations) |
| Sample rate, another | [A filter for another sample rate](configuration.md#a-filter-for-another-sample-rate) |
| Silence after the tail | [What costs processor time](processing.md#what-costs-processor-time) |
| Size of a saved project | [What one plug-in can handle](supported-workloads.md), [size limit](plugin-filters.md#when-a-filter-does-not-fit) |
| Solo | [Find each speaker](line-up-speakers.md#1-find-each-speaker) |
| Speaker mask, `speaker-map` | [Speaker labels](command-line-formats.md#speaker-labels) |
| Speakers beside Response | [In the window](plugin-window.md#speakers-beside-response) |
| Status | [The Status parameter](plugin-status.md#the-status-parameter) |
| Subwoofer | [A subwoofer fed from both sides](configuration-examples.md#a-subwoofer-fed-from-both-sides-21) |
| `syntax-only` | [Inspecting and validating](command-line-checks.md#inspecting-and-validating-configurations) |
| Tail | [Latency and tail](plugin-settings.md#latency-and-tail) |
| `target` | [PipeWire configuration](command-line.md#pipewire-configuration), [system-wide filtering](pipewire.md) |
| Trim, for one speaker | [Set level, time and polarity](line-up-speakers.md#2-set-level-time-and-polarity) |
| True stereo | [Mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files) |
| `tune-fft` | [FFTW plan tuning](command-line-fft-tuning.md) |
| Uncorrected reference | [Hear what a correction does](compare-two-filters.md#hear-what-a-correction-does) |
| Unit filter | [A unit filter](configuration-examples.md#a-unit-filter) |
| UTF-8 file names | [File layout](configuration.md#file-layout) |
| `valid-bits` | [Dither and noise shaping](command-line-formats.md#integer-formats-dither-and-noise-shaping) |
| `validate` | [Inspecting and validating](command-line-checks.md#inspecting-and-validating-configurations) |
| VST® 3 | [Formats](plugins.md#formats), [install](install.md) |
| `warnings-as-errors` | [Inspecting and validating](command-line-checks.md#inspecting-and-validating-configurations) |
| Width | [Width](plugin-settings.md#width) |
| Window | [Convolver's window](plugin-window.md) |

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
