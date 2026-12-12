<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Publish filters for Convolver

[Using Convolver](README.md) · [Configuration files](configuration.md) ·
[Plug-in presets](presets.md)

For anyone who shares impulse responses with other people: room
corrections, loudspeaker or crossover filters, cabinets, measured spaces or
experimental reverbs. You will package a collection so that Convolver plays
it in one step at every sample rate you made it for, check the package with
the command-line tool before you publish it, and give your users a way to
check their own setup.

**In short:**

- Put the IR files for every sample rate in one folder with a
  [configuration list](configuration.md#paths-and-configuration-lists)
  naming them. A user chooses the list once; the plug-in keeps every entry
  in the project and plays the one for the host's rate and channels, even
  after the folder has gone.
- Use paths relative to the list, and file names in plain ASCII letters,
  digits, `-` and `_`, spelled exactly as they are on disk.
- One command checks the whole package and fails if it would not travel:
  `convolver --validate LIST --all-configurations --profile portable-paths --warnings-as-errors`.
- Add plug-in presets, made with `convolver-preset`, for hosts where the
  plug-in has no window, and a test input with its expected render so users
  can check their host with `convolver --compare`.
- Keep the whole collection under the plug-in's limit of about 16.7 million
  samples, counted over the IR files of every entry, since a project saves
  all of them.

Contents: [lay out the package](#lay-out-the-package) ·
[check the package](#check-the-package) ·
[add presets](#add-presets-for-hosts-without-a-window) ·
[add a check for your users](#add-a-check-for-your-users) ·
[tell users how to load it](#tell-users-how-to-load-it)

The commands below run in the folder of the collection you are packaging.
`convolver` and `convolver-preset` are in the `bin/` folder of the ZIP
package for your computer ([tools in a package](README.md#tools-in-a-package)):
give each its full path, or add that folder to your `PATH`.

## Lay out the package

A stereo reverb made at three rates, for example:

```text
Example-Hall/
  README.txt            what it is, its rates and channels, its licence
  hall.txt              the configuration list users choose
  hall-44100.wav
  hall-48000.wav
  hall-96000.wav
  presets/              optional, for hosts without Convolver's window
  check/                optional, a test input and its expected render
```

`hall.txt` names one filter per line, each read from the list's own folder:

```text
hall-44100.wav
hall-48000.wav
hall-96000.wav
```

- **One filter per rate.** Convolver never resamples, so a rate the list
  has no entry for plays silence and says why. Design or export each rate
  from your source; for a recorded reverb,
  [a filter for another sample rate](configuration.md#a-filter-for-another-sample-rate)
  shows how to convert one at the same loudness.
- **Channels.** A stereo IR file plays left to left and right to right, a
  mono file on each channel, and a four-channel file as true stereo
  ([mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files)).
  Anything else, such as a crossover's routes, gains and per-driver delays,
  goes in a [`.cfg`](configuration.md) that the list names instead of the
  IR file. A list can hold entries for several channel layouts too; at
  each rate the first entry that suits the track plays.
- **Sample format.** Use WAV, at 16 or 24 bits or as 32-bit float: every
  Convolver package reads it, while the packaged tools and the Linux and
  Windows plug-ins read no FLAC or Ogg files
  ([IR file formats](configuration.md#ir-file-formats)). A project stores
  the samples as 32-bit floats whatever the file holds, so a narrower file
  makes the download smaller, not the projects. Use 32-bit float for a
  filter whose quiet tail or exact gain needs more than 16 bits.
- **Size.** A plug-in saves every IR file the list names in the project,
  at most 16,776,192 samples counted over all of them
  ([size limit](plugin-filters.md#when-a-filter-does-not-fit)). Add up
  frames × channels for each file: the three 2-second stereo files above
  come to about 0.75 million. A list too large for that is refused when it
  is chosen; publish a list per rate instead, or shorten the responses'
  silent ends.

## Check the package

From the package folder:

```sh
convolver --validate hall.txt --all-configurations --profile portable-paths --warnings-as-errors
```

It prints `valid: hall.txt` and exits with status 0 when every entry loads
and every reference will survive being copied to another computer.
Otherwise it names each problem with its file and line and exits with
status 1, so a script or CI job can run it before every upload. The
[`portable-paths` warnings](other-programs.md#check-that-a-configuration-will-travel)
catch an absolute path, a path that leaves the folder, and a name whose
letter case differs from the file's, which works on macOS and Windows but
not on Linux.

To see which entry a host at a given rate and channel count would play:

```sh
convolver --inspect hall.txt --sample-rate 96000 --input-channels 2
```

The report's `Selection:` line names the entry (`hall-96000.wav`) and the
lines under it say why each other entry was skipped. Add `--json` for a
script ([inspecting and validating](command-line-checks.md#inspecting-and-validating-configurations)).

## Add presets for hosts without a window

Most users choose the list itself, and need no preset. On Linux the
plug-ins have no window, and some LV2 hosts have no file chooser, so a
user there loads a preset instead ([plug-in presets](presets.md)). A preset holds one entry,
so make one for each rate:

```sh
mkdir presets
for rate in 44100 48000 96000; do convolver-preset --sample-rate "$rate" --input-channels 2 --name "Example Hall $rate" hall.txt "presets/hall-$rate.vstpreset" "presets/hall-$rate.aupreset" "presets/hall-$rate.preset.lv2"; done
```

Each line of output names a preset it wrote. Every output must be a new
path: delete `presets/` first to make them again. The PowerShell form, and
where each host looks for presets, are in [plug-in presets](presets.md).

## Add a check for your users

Ship a short test input with the render Convolver makes of it, so a user
can prove that their host plays your filter as intended. A click shows the
whole response: make `click-48000.wav`, a 48 kHz WAV with your filter's
input channels, holding one sample at half full scale at the start of each
channel and then silence for longer than the filter's tail. Then:

```sh
mkdir check
convolver --filter hall.txt --input click-48000.wav --output check/expected-48000.wav
```

Put `click-48000.wav` in `check/` too. A user renders the click through
Convolver in their host at 48 kHz, exports the result and compares it:

```sh
convolver --compare host-render.wav check/expected-48000.wav
```

It prints `Match` when no sample differs by more than 0.0001 of the peak
([comparing two files](command-line-checks.md#comparing-two-files));
otherwise it gives the largest difference and the channel and time where it
is. [Check a stereo filter in a host](check-a-stereo-filter.md) walks a
user through the same check with Convolver's own example.

## Tell users how to load it

In your README, give these steps:

1. Add Convolver to a track with as many channels as the filter has outputs
   ([add Convolver to a track](add-to-a-track.md)).
2. In Convolver's window, choose **Choose Filter** > **Choose File…** and
   pick `hall.txt`. On Linux, load a preset from `presets/` with the host's
   preset menu, or `hall.txt` with the LV2 plug-in's file chooser.
3. Save the project. It keeps the whole collection, so it plays at every
   rate you made, on another computer too, without the files.

The window's **Technical details** name the entry that plays. If the track
is silent, the window and [Status](plugin-status.md) say why: most often a
host rate the list has no entry for, or a track with the wrong number of
channels ([when a filter does not fit](plugin-filters.md#when-a-filter-does-not-fit)).
