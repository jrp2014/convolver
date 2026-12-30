<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Troubleshooting

[Using Convolver](README.md)

**[No sound?](#a-plug-in-plays-silence)** Check the loaded filter, the
project sample rate and the track's channels. If a new filter failed to
load, **Still playing** identifies the previous filter you can hear.

Contents: [reading Convolver's messages](#reading-convolvers-messages) ·
[the host does not list Convolver](#the-host-does-not-list-convolver) ·
[a plug-in plays silence](#a-plug-in-plays-silence) ·
[a plug-in refuses a filter, or the output clips](#a-plug-in-refuses-a-filter-or-the-output-clips) ·
[filters and configurations](#filters-and-configurations) ·
[a tool will not write its output](#a-tool-will-not-write-its-output) ·
[Equalizer APO](#equalizer-apo) · [PipeWire](#pipewire) ·
[report a problem](#report-a-problem)

## Reading Convolver's messages

Every message names the problem first, then its cause and the fix, each on
its own line (the [plug-in window](plugin-window.md) shows the
same parts, and the [Convolver log](plugin-status.md#the-convolver-log)
keeps them on one line):

```text
convolver: error: room.cfg:4:1: IR file 'irs/left.wav' not found
  Cause: There is no file at /Users/me/Filters/irs/left.wav. IR file names are relative to the folder that holds room.cfg.
  Fix: Correct the name on line 4, or put the IR file in that folder.
  Note: Letter case counts on Linux and on case-sensitive macOS volumes.
```

- **The problem** names the file and line (`room.cfg:4:1:`), the value or
  the setting.
- **Cause** says why; **Fix** says what to do, the most likely fix first.
- **Note**, when there is one, gives the limit behind it: Convolver never
  resamples, a host gives a mono track one channel, a library this build
  lacks.

A command-line tool that fails exits with status 1, or 2 when the command
line itself is wrong ([exit status](command-line.md#exit-status)). `convolver-preset`
and `convolver-equalizer-apo` then keep nothing from the run; when
`convolver` fails after it has started writing, its Note says the output is
incomplete.

## The host does not list Convolver

| Cause | Fix |
| --- | --- |
| The bundle is in a folder the host does not scan, or only part of it was copied | Copy the whole bundle to a [plug-in folder](install.md#where-each-plug-in-goes) and rescan |
| macOS quarantined the downloaded, unsigned bundle | Clear the quarantine for the Convolver bundle only ([unsigned downloads](install.md#unsigned-downloads)) |
| The package is for another processor or system | Use the package for your processor (Intel or Apple silicon, x64 or 64-bit Arm) and system; on Windows, the `windows-x86` package for a 32-bit host and the x64 one otherwise ([32-bit hosts](install.md#32-bit-windows-hosts)) |
| A runtime library is missing (Windows) | Install the Microsoft Visual C++ 2015–2022 runtime: x64, or x86 for the 32-bit package |
| The Audio Unit was not noticed | Run `killall -9 AudioComponentRegistrar`, then `auval -v aufx Conv CONV` |

The host's scan log names the reason. Follow the host's rescan steps
([in common hosts](add-to-a-track.md#in-some-common-hosts)) after the
fix. Do not turn off the system's security checks.

If the host lists an older version than the one you installed, an older
copy is in your own account's plug-in folder, which hosts search first.
Keep one copy ([replace or remove](install.md#replace-or-remove)); the
installers move such a copy for you when you install for all users
([macOS](install.md#older-copies-on-macos), [Windows](install.md#windows)).
If it lists the 2006 Windows Convolver (`convolverVST.dll`, a VST® 2
plug-in), that is a different plug-in: insert Convolver from the host's
VST3 plug-ins, `Convolver.vst3`
([from the 2006 Windows Convolver](install.md#from-the-2006-windows-convolver)).

## A plug-in plays silence

1. **Check the filter.** Look at **Status**. If no filter is loaded,
   choose a file or load a preset.
2. **Compare sample rates.** A 48 kHz filter needs a 48 kHz project.
   Change the project rate or choose a filter for the current rate.
3. **Check the track routing.** A stereo-to-six-channel crossover needs
   two inputs and six outputs. A stereo track alone does not provide them.

**Crossover safety.** Convolver can mute the outputs to protect your
speakers. The host's own bypass can send full-range audio to individual
drivers, and so can Convolver's Bypass and Mix with a crossover it [cannot
recognise](crossovers-and-bypass.md#what-convolver-cannot-recognise). Don't use them,
unless [Never play unfiltered sound](crossovers-and-bypass.md#never-play-unfiltered-sound)
is ticked, while checking the [routing](plugin-settings.md#bypass).

<details markdown="1">
<summary>Other causes, channel exceptions and log messages</summary>

| Cause | Fix |
| --- | --- |
| The filter's sample rate differs from the host's | Set the host to the filter's rate, or choose a filter made for the host's rate; Convolver does not resample |
| The track has fewer inputs than the filter, or a different number of outputs | Use a track or bus with at least the filter's inputs and exactly its outputs, or choose a filter that matches the track. A mono filter plays on each channel of a track with as many outputs as inputs, and a four-channel IR file as true stereo on a stereo one ([mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files)) |
| A project was opened at another rate or layout | Set the host back to the rate and layout the filter was made for, and the filter returns (LV2: reopen the session at them); saving in between keeps the filter ([details](plugin-filters.md#when-a-filter-does-not-fit)) |
| No filter is loaded, and the input and output counts differ (a crossover, for example) | Choose a filter in Convolver's window, or load a preset |
| The project was saved after its first filter failed | Choose or load a matching filter |
| Bypass is on, and the filter's input and output counts differ or it does not feed every output from its own input | Switch bypass off ([bypass](plugin-settings.md#bypass)) |
| Bypass is on, or no filter is loaded, and **Never play unfiltered sound** is ticked | Switch bypass off or choose a filter ([that box](crossovers-and-bypass.md#never-play-unfiltered-sound)) |
| Only some speakers are silent: one is muted, or another is soloed | In Convolver's window on macOS or Windows choose **Show: Speakers**, untick **Mute** or press **Clear Solo** ([line up speakers](line-up-speakers.md)). Its window on Linux says which: **Reset All Alignment…** there unmutes every speaker, and clears their trims, delays and polarities too. For a solo on Linux, or where Convolver has no window, load the filter in a new instance |
| Bypass is on (or Mix below 100%) after a load failed and no earlier filter is kept, or with a kept filter that does not suit the host (Mismatch), such as a filter at the wrong rate | Fix the load as above, or set the host to the filter's rate and channels. Bypass passes nothing here on purpose: a crossover must never send full-range audio, and a mismatch should not hide behind Mix. The host's own effect bypass still passes the track ([bypass](plugin-settings.md#bypass)) |
| The host runs at a rate that is not a whole number of hertz, such as a video project's pull-down rate of about 47952.048 Hz (VST3) | Set the project or audio device to a whole-number rate: filters are made for whole numbers of hertz ([rates that are not a whole number](plugin-filters.md#when-a-filter-does-not-fit)) |
| The window says “The filter produces no sound” or Status says “The filter plays as silence” | Every tap of the filter's IRs is zero or too small to play (below about 1.2e-38). Check that the `.cfg` names the right IR files, and how they were exported or scaled |
| A reverb is almost silent in Gain mode Clip-safe | Clip-safe turns a filter down by its worst case, which for a long reverb can be 30 to 40 dB below what music needs; the note under the Gain row says so. Choose Auto (Estimated), or Manual with a Gain a few decibels below Estimated's gain ([settings](plugin-settings.md#settings)) |
| Gain mode changed to Auto when you chose a file | The file would have played more than 12 dB too loud at a Gain of 0 dB, so Convolver turned it down; the note under the Gain row says by how much. Choose Manual to set the level yourself, starting from the gain that plays ([a file that would play far too loud](plugin-settings.md#a-file-that-would-play-far-too-loud)) |
| Choosing Manual changed your Gain | In Convolver's window Manual takes over the gain that Auto or Clip-safe was playing, so the level does not jump. The note under the Gain row gives your earlier Gain: type it in the box to have it back, or use the host's own Gain mode control, which leaves Gain alone ([choosing Manual](plugin-settings.md#choosing-manual-in-the-window)) |
| Status is Silent and says "Silent: the Gain mode has no gain for this filter." | Gain mode is Estimated or Clip-safe, and the filter's taps are so large that no gain can be worked out for it; Convolver's window says so in an orange box. Check how the IR files were exported or scaled, and export them again at a sensible level. In Clip-safe, the box names Auto (Estimated) when that mode has a gain for the filter ([settings](plugin-settings.md#settings)) |
| The filter plays but some channels are missing, and Status ends "plug-in inputs … ignored" | The track gives more inputs than the filter reads: it reads the first ones only. Put the source on those inputs ([channels](plugins.md#channels)) |
| Status says "Filter loaded" but the output is silent | The [Convolver log](plugin-status.md#the-convolver-log) (the host's log for LV2) says whether the host sent audio while Convolver was not running, and in VST3 whether it gave Convolver no input or nowhere to write its output, and how often, once the host saves the project or stops the plug-in, or while Convolver's VST3 or Audio Unit window is open. Check the track's routing and Convolver's pins; report audio sent while Convolver was not running to the host's developers |

To see why, read the message in [Convolver's window](plugin-window.md)
(the Audio Unit and the VST3 plug-in) or the plug-in's **Status**
parameter in the host's generic plug-in window or parameter list (VST3 and
Audio Unit), then the
[Convolver log](plugin-status.md#the-convolver-log), which says what
differs and what to change. The LV2 plug-in shows Mismatch or Load failed on its `status`
output and writes the reason to the host's log.

<img src="images/window-rate-mismatch.jpg" alt="Convolver 1.4.53 in REAPER shows Mismatch for echo-48k-repeat-96k.txt. The host runs at 44100 Hz with two inputs and two outputs. The orange box says No entry in the list fits 44100 Hz with 2 inputs and 2 outputs. Convolver plays silence. This track can use 48000 or 96000 Hz, and its Fix is to set the host's project or audio device to 48000 Hz to play echo-48000-stereo/filter.cfg. Details shows Host sample rate 44100 Hz, flagged: the filter is for 48000 or 96000 Hz." width="560">

At 44.1 kHz neither entry in this list fits the project. Convolver keeps
the list and plays silence. Set the project and audio device to 48 or
96 kHz to use the matching entry.

For **Audio fault**, check the log for the cause and number of occurrences.

- Output too large — lower the input level or the filter gain.
- Invalid samples — check the source and preceding plug-ins.
- Unexpected buffer size or channels — report the issue to the host developer.

The warning clears when you load a filter or the host restarts the plug-in.

</details>

## A plug-in refuses a filter, or the output clips

| Symptom | Fix |
| --- | --- |
| GarageBand refuses a file in Downloads or on the Desktop, and the window asks for a copy in Music | GarageBand never lets a plug-in read those folders. Copy the filter's folder, with every IR file its `.cfg` names, into your Music folder and choose the copy ([GarageBand](plugin-hosts.md#garageband)) |
| A filter is refused as too large to save with the project | A project holds at most 64 MiB of filter, about 2.9 minutes of a stereo filter at 48 kHz. Shorten the impulse responses, or render with the [command-line tool](command-line.md) ([size limit](plugin-filters.md#when-a-filter-does-not-fit)) |
| A project grows by about 63 MiB | Each instance playing the **Reservoir** example saves all four rates of its 30-second filter in the project. Use another example, or your own reverb, where the project's size matters |
| The window's Peak line under Speakers is orange: samples went over full scale | Choose Gain mode Clip-safe (Static), or set a lower Gain in Manual, then press **Clear Peaks**. If the line under it, **Input peak**, is orange too, the sound is over full scale before it reaches Convolver: lower the level coming into the plug-in ([the input's peak](plugin-window.md#input-peak)) |
| On Linux, the plug-in's window says that Convolver's window cannot be shown, or the host shows its own sliders | The window needs Qt 6 or GTK 4 on the computer ([Linux](install.md#linux)), and the [Convolver log](plugin-status.md#the-convolver-log) says why it did not open. After installing one, restart the host. The LV2 plug-in has no window |
| **Reload** is dimmed after reopening a project | A reopened project holds the filter, not the file, so there is nothing to read again until you choose the file once more ([Convolver's window](plugin-window.md#what-the-window-shows)) |

## Filters and configurations

| Symptom | Next step |
| --- | --- |
| Rate or channel mismatch | Read the error: it lists each candidate filter and what differs. Choose the matching configuration or generate the right IR |
| Cannot find an IR | Check its name relative to the configuration, including upper and lower case; run `convolver --inspect FILE.cfg --profile portable-paths`, which also warns about names that work only on some systems |
| A Windows drive path fails on a Mac or Linux | Copy the IRs beside the configuration and replace the drive path with a relative path |
| An old configuration is rejected for missing delays | Add input and output delay lines ([old Windows configurations](other-programs.md#configurations-from-the-old-windows-convolver)) |
| The output is too loud | Check summed routes and lower the [gain](command-line.md#gain-and-attenuation); integer output clips |
| Unsure which list entry was used | In a plug-in, read the List entry line under the window's Technical details, or the loaded line in the Convolver log ([configuration lists](plugin-filters.md#configuration-lists)). On the command line, run `--inspect` with the same rate and channel options and read which entries it skipped and why |

## A tool will not write its output

`convolver-preset` and `convolver-equalizer-apo` never replace an existing file
or folder. Choose a new output name, or remove the old one. A failed run prints
the cause and leaves nothing behind. [Preset messages](presets.md#messages)
explains each `convolver-preset` message. A render with `convolver` does
replace an existing output file, without asking
([output safety](command-line.md#output-safety)).

## Equalizer APO

See [Equalizer APO troubleshooting](equalizer-apo.md#troubleshooting).

## PipeWire

See [PipeWire troubleshooting](pipewire.md#troubleshooting).

## Report a problem

If none of this helps, or Convolver did something it should not, open an
issue: [report a problem](report-a-problem.md) says what to collect on each
system and how to send it. To ask how to do something, use
[Q&A](https://github.com/jrp2014/convolver/discussions/categories/q-a) in the project's GitHub Discussions.

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
