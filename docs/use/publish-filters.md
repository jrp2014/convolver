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
  digits, `-` and `_`, spelled exactly as they are on disk, avoiding the
  names Windows reserves (`CON`, `NUL`, `COM1` and the like, with or
  without an extension, as in `nul.wav`).
- One command checks that every entry loads and that no path is tied to
  your computer:
  `convolver --validate LIST --all-configurations --profile portable-paths --warnings-as-errors`.
- Add plug-in presets, made with `convolver-preset`, for hosts where the
  plug-in has no window, and a test input with its expected render so users
  can check their host with `convolver --compare`.
- Keep the whole collection under the plug-in's limit of just under 16.8
  million samples, counted over the IR files of every entry, since a
  project saves all of them.

Contents: [lay out the package](#lay-out-the-package) ·
[check the package](#check-the-package) ·
[add presets](#add-presets-for-hosts-without-a-window) ·
[add a check for your users](#add-a-check-for-your-users) ·
[tell users how to load it](#tell-users-how-to-load-it)

The commands below run in the folder of the collection you are packaging.
`convolver` and `convolver-preset` are in the `bin/` folder of the ZIP
package for your computer ([tools in a package](README.md#tools-in-a-package)),
or of the installed `Application Support/Convolver` folder on a Mac and
`C:\Program Files\Convolver` on Windows ([install](install.md)): give each
its full path, or add that folder to your `PATH`.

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
  IR file. A list can hold entries for several channel layouts too: at
  each rate, an entry made for the track's channels plays before one that
  only fits them ([channels](plugins.md#channels)).
- **Sample format.** Use WAV, at 16 or 24 bits or as 32-bit float: every
  Convolver package reads it, while the packaged tools and the Linux and
  Windows plug-ins read no FLAC or Ogg files
  ([IR file formats](configuration.md#ir-file-formats)). A project stores
  samples that come from 16-bit or 24-bit WAV files packed at that width
  when they round-trip exactly, and as 32-bit floats otherwise, so a narrower
  file makes both the download and saved projects smaller. Use 32-bit float
  for a filter whose quiet tail or exact gain needs more than 16 bits.
- **Size.** A plug-in saves the IR files of every entry the list keeps in
  the project, just under 16,776,192 samples counted over all of them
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

It prints `valid: hall.txt` and exits with status 0 when every entry
loads and no reference uses an absolute path, leaves the folder, differs
in letter case from the file's name (which works on macOS and Windows but
not on Linux) or contains one of the characters `< > : " | ? *`, which
Windows cannot store. Otherwise it names each
problem with its file and line and exits with status 1, so a script or CI
job can run it before every upload
([`portable-paths` warnings](other-programs.md#check-that-a-configuration-will-travel)).
It checks paths only: it does not check that names are plain ASCII or
avoid Windows' reserved names, so keep to those yourself.

To see which entry a host at a given rate and channel count would play:

```sh
convolver --inspect hall.txt --sample-rate 96000 --input-channels 2
```

The report's `Selection:` line names the entry (`hall-96000.wav`) and the
lines under it say why each other entry was skipped. Add `--json` for a
script ([inspecting and validating](command-line-checks.md#inspecting-and-validating-configurations)).

## Add presets for hosts without a window

Most users choose the list itself, and need no preset. A user whose
plug-in shows no window loads a preset instead
([plug-in presets](presets.md)): the LV2 plug-in has none, some LV2 hosts
have no file chooser either, and on Linux the window needs Qt 6 or GTK 4
on the computer. A preset holds one entry, so make one for each rate:

```sh
mkdir presets
for rate in 44100 48000 96000; do convolver-preset --sample-rate "$rate" --input-channels 2 --name "Example Hall $rate" hall.txt "presets/hall-$rate.vstpreset" "presets/hall-$rate.aupreset" "presets/hall-$rate.preset.lv2"; done
```

In PowerShell:

```powershell
mkdir presets
foreach ($rate in 44100, 48000, 96000) { convolver-preset.exe --sample-rate $rate --input-channels 2 --name "Example Hall $rate" hall.txt "presets/hall-$rate.vstpreset" "presets/hall-$rate.aupreset" "presets/hall-$rate.preset.lv2" }
```

Each line of output names a preset it wrote. Every output must be a new
path: delete `presets/` first to make them again.

## Add a check for your users

Ship a short test input with the render Convolver makes of it, so a user
can prove that their host plays your filter as intended. Clicks show the
whole response: make `click-48000.wav`, a 48 kHz WAV with your filter's
input channels, holding one sample at half full scale on the first channel
at the start, then one on the second channel after a gap longer than the
filter's tail, and so on, with silence after the last for longer than the
tail. A click on one input at a time shows swapped inputs or wrong
cross-feeds, which identical clicks on every input would hide. Then:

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
   pick `hall.txt`. With LV2, or on Linux when Convolver's window has neither
   Qt 6 nor GTK 4, choose `hall.txt` with the LV2 plug-in's file chooser, or
   install the preset for your rate from `presets/` and load it from the
   host's preset menu
   ([load a preset in a host](presets.md#load-it-in-a-host)).
3. Save the project. With `hall.txt` chosen it keeps the whole
   collection, so it plays at every rate you made, on another computer too,
   without the files; a preset plays only at its own rate.

The window's **Technical details** name the entry that plays. If the track
is silent, the window, [Status](plugin-status.md) or, for LV2, the host's
log says why: most often a host rate the list has no entry for, or a track
with the wrong number of channels
([when a filter does not fit](plugin-filters.md#when-a-filter-does-not-fit)).
