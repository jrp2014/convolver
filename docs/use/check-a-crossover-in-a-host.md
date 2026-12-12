<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Check a crossover in a host

[Using Convolver](README.md) · [Check a stereo filter in a host](check-a-stereo-filter.md)

For anyone who has downloaded a package and wants to see, from start to
finish, that the Convolver plug-in can split stereo into six outputs in their
host, as a three-way crossover does. You will render the 2→6 crossover example
through the plug-in, check the result with a command, save and reopen the
project, and see what happens when a filter does not fit.

**In short:** install Convolver and make a working folder as for the
[stereo check](check-a-stereo-filter.md), put the VST® 3 plug-in on a six-channel track
at 48000 Hz with 2 inputs and 6 outputs, choose
`examples/first-use/crossover/filter.cfg` in its window, render
`input.wav` through it as a six-channel file, and run
`./bin/convolver --compare host-crossover.wav examples/first-use/crossover/expected.wav`.
It should print `Match`. The filter must survive saving and reopening, and a
filter for another rate or channel count must leave it playing.

**Status:** these steps have not yet been followed in a host from start to finish. How a host gives an effect more
outputs than inputs differs most between hosts, so the routing steps below
are the most likely to differ from what you see. In REAPER 7.85 on macOS
the VST3 plug-in gets 6 inputs and 6 outputs on a six-channel track; it
plays the crossover from inputs 1 and 2 and ignores the rest. On 7 November
2026 the crossover played there with a test build, its render matched
the expected output, and it survived saving, quitting and reopening, and FX
Offline then Online
([record](../archive/reviews/2026-11-07-reaper-crossover-retest.md)). The
Audio Unit steps have not yet been tried. The
[status page](../project/status.md) says what is ready.

The steps name REAPER, whose menus they were written for.
Hosts that run effects only in mono or stereo, such as GarageBand and
Audacity, cannot run this example. Commands are for macOS and Linux, run in
Terminal from your working folder (step 1); on Windows, use PowerShell and
`.\bin\convolver.exe`.

## 1. Install Convolver

Follow step 1 of
[check a stereo filter in a host](check-a-stereo-filter.md#1-install-convolver):
install Convolver with the installer and copy its tools and examples into a
working folder, or (on Linux, or instead of the installer) extract the ZIP
archive and copy `Convolver.vst3` into your plug-in folder; then rescan the
host's plug-ins.

## 2. See the expected result with the command-line tool

Render the example with `convolver` itself and compare it with the expected
output:

<!-- executable-example -->
```sh
./bin/convolver --filter examples/first-use/crossover/filter.cfg --input examples/first-use/crossover/input.wav --output cli-crossover.wav
```

<!-- executable-example -->
```sh
./bin/convolver --compare cli-crossover.wav examples/first-use/crossover/expected.wav
```

The second command reports both files as `48000 Hz, 6 channels, 4249 frames`
and ends with `Match: no sample differs by more than the limit (0.0001 of the
expected peak, -80 dB, or two 16-bit steps).`

The filter takes left and right in and gives six outputs: 1 left low, 2 left
mid, 3 left high, 4 right low, 5 right mid and 6 right high. The high bands
are 6 dB lower and 0.5 ms later, so a swapped, missing or misrouted output
would not match. `examples/first-use/crossover/` holds the filter
(`filter.cfg` and `crossover.wav`), `input.wav`, `expected.wav` and
`first-use-crossover.vstpreset`, a preset made from the filter. Its bands
show routing; they are not a crossover ready for real speakers.

## 3. Render the example in the host

1. Set the project and the audio device to 48000 Hz (REAPER: *File › Project
   settings*).
2. Insert a new track and give it six channels (REAPER: the track's
   **Route** button, then *Track channels: 6*). Insert
   `examples/first-use/crossover/input.wav` at the very start of the project,
   with no fade in or out (REAPER: *Item properties*, both fades 0).
3. Add Convolver to the track as an effect. On macOS and Windows its window
   opens and shows the status; on Linux the host shows its generic controls,
   with a read-only **Status**.
4. Load the filter: in Convolver's window, choose **Choose Filter** >
   **Choose File…** and pick
   `examples/first-use/crossover/filter.cfg`. Without the window (Linux),
   load `examples/first-use/crossover/first-use-crossover.vstpreset` from
   the host's preset menu instead (REAPER: the **+** button beside the
   preset menu, then the item that imports a VST preset file). Status reads
   `Filter loaded: 48000 Hz, 2 in, 6 out.`, or on a track that gives the
   plug-in six inputs, `Filter loaded: 48000 Hz, 2 in, 6 out; plug-in inputs
   3-6 ignored.` Convolver then reads inputs 1 and 2, so put the stereo
   source there.

   If Status instead reads Mismatch, `Silent, waiting for 2 in, 6 out: the
   host has 2 in, 2 out. Details in the Convolver log.` (or other counts
   for the host), the host has not given Convolver at least 2 inputs and exactly
   6 outputs. Check the track's channel count and the
   plug-in's routing (REAPER: the button at the top right of the effect
   window that shows the plug-in's inputs and outputs); the
   [Convolver log](plugin-status.md#the-convolver-log) records each
   layout the host offered.
5. Leave the track's volume, pan and the master at their defaults, and render
   the track offline to `host-crossover.wav` in your working folder: 48000 Hz,
   six channels, 32-bit float WAV, no normalising or dither, with a tail of at
   least 100 ms (REAPER: *File › Render*, *Source: Selected tracks (stems)*
   with the track selected, *Bounds: Entire project*, *Channels: 6*, tick
   *Tail*). Rendering the master instead keeps only the channels the master
   has.
6. Compare the render with the expected output:

   ```sh
   ./bin/convolver --compare host-crossover.wav examples/first-use/crossover/expected.wav
   ```

   It prints `Match`. If it prints `Different`, the line after it says why:
   another channel count means the render did not keep all six channels;
   output that is late means the host did not make up for the plug-in's
   latency (none at the default, 0 frames); output that ends too soon needs a longer tail; another
   level means a volume, pan or gain setting changed it.

## 4. Save and reopen

Save the project, quit the host, open the project again and render a second
time to `host-crossover-reopened.wav`. Comparing it with `expected.wav` again
prints `Match`: the project kept the filter and its six outputs.

## 5. Load a filter that does not fit

Choose each of these in turn in Convolver's window while the project plays,
the way you chose the crossover's `filter.cfg`. (Without the window, on
Linux, you load each folder's `.vstpreset` from the host's preset menu
instead, and a preset is kept whatever it is made for: the crossover stops,
Status reads Mismatch and the outputs are silent. Load the crossover's
preset again before step 3.)

1. `examples/first-use/stereo/filter.cfg`, a filter with 2 inputs and 2
   outputs. The crossover keeps playing, and Status reads `Load failed,
   previous filter kept: the filter has 2 in, 2 out, the host 2 in, 6 out.
   Details in the Convolver log.` (the host's own counts, such as `6 in,
   6 out`, where it gives more inputs).
2. `examples/echo-44100-stereo/filter.cfg`, made for 44100 Hz. The crossover
   keeps playing, and Status reads `Load failed, previous filter kept: the
   filter is for 44100 Hz, the host runs at 48000 Hz. Details in the
   Convolver log.`
3. Render again and compare: still `Match`. To recover from a filter that
   does not fit, load the crossover from step 4 of section 3 again, or a
   filter made for your host's rate and the host's 2 inputs and 6 outputs.

## With the Audio Unit (macOS)

REAPER also loads Audio Units. Install `Components/Convolver.component` as
[install](install.md) says and insert Convolver's Audio Unit in step 3 in
place of the VST3 plug-in. It has the same window, so the steps are the
same: after **Choose File…** the window reads `filter.cfg`, Active, and its
**Host and signal** section 48000 Hz, `2 in → 6 out`, and the render and comparison are as above.
If the host gives it more than 2 inputs, it reads inputs 1 and 2 as in
step 4. Its preset menu takes `.aupreset` files rather than `.vstpreset`;
`convolver-preset` makes one from `filter.cfg`
([plug-in presets](presets.md)).

## If something went wrong

- The host does not list Convolver, or the plug-in plays silence:
  [troubleshooting](troubleshooting.md).
- `--compare` refuses a file at another rate or channel count: render at
  48000 Hz with six channels. Its options are under
  [comparing two files](command-line-checks.md#comparing-two-files).
- How the plug-in takes its channels: [channels](plugins.md#channels).

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
