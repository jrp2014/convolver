<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# First-use examples

Three small filters to try the command-line renderer on, each with an input
and the output it should produce, and a configuration list that holds a
filter for each of three formats. The three filters drive every plug-in
adapter's comparison tests, so a filter sounds the same in the CLI, VST3, LV2
and AU.

| Folder | Filter | What it shows |
| --- | --- | --- |
| `mono/` | `impulse.wav`, a mono IR used directly | The simplest filter: one IR file, no configuration |
| `stereo/` | `filter.cfg` with the two-channel `room.wav` | A different response per side, left fed into the right output at gain 0.5, and the right output delayed by 1 ms |
| `crossover/` | `filter.cfg` with the six-channel `crossover.wav` | Stereo in, six outputs out (2→6): low, mid and high bands per side, tweeters 6 dB lower and 0.5 ms later |
| `formats/` | `formats.txt`, a configuration list of `stereo-96000.cfg`, the stereo filter and the crossover | One filter file for three formats: the stereo filter at 48 kHz, the same echoes at 96 kHz, and the crossover when there are six outputs |

Each folder also holds `input.wav` (4096 frames of white noise per input
channel, 85 ms at 48 kHz and 43 ms at 96 kHz, peaking at half full scale, so
turn the volume down before listening) and `expected.wav`, the result of
filtering that input with a direct double-precision convolution, the
project's reference for correctness. In `formats/` they are at 96 kHz.

## Try them

Build the CLI first ([everyday build](../../docs/develop/build.md#everyday-build)), then,
from the repository root:

<!-- first-use-example -->
```sh
./build/convolver --filter examples/first-use/mono/impulse.wav --input examples/first-use/mono/input.wav --output mono.wav
./build/convolver --filter examples/first-use/stereo/filter.cfg --input examples/first-use/stereo/input.wav --output stereo.wav
./build/convolver --filter examples/first-use/crossover/filter.cfg --input examples/first-use/crossover/input.wav --output crossover.wav
```

Each command writes a 32-bit float WAV with the processing delay removed and
the whole filter tail kept, so `mono.wav` matches `mono/expected.wav` sample for
sample, to within about 1e-7 (single-precision arithmetic). To see how a
configuration is read before rendering with it:

<!-- first-use-example -->
```sh
./build/convolver --validate examples/first-use/crossover/filter.cfg
./build/convolver --inspect examples/first-use/stereo/filter.cfg
```

## One list for several formats

`formats/formats.txt` names three filters, one per line, each resolved beside
the list:

```text
stereo-96000.cfg
../stereo/filter.cfg
../crossover/filter.cfg
```

Convolver plays the entry made for the audio's sample rate and channels.
Through the list, the stereo input gives the stereo filter's output, the
96 kHz input gives the 96 kHz copy's, and the crossover's input gives the
crossover's when six outputs are asked for (`--output-channels 6`; without
it, the stereo filter, listed before the crossover, plays at 48 kHz
stereo):

<!-- first-use-example -->
```sh
./build/convolver --filter examples/first-use/formats/formats.txt --input examples/first-use/stereo/input.wav --output formats-stereo.wav
./build/convolver --filter examples/first-use/formats/formats.txt --input examples/first-use/formats/input.wav --output formats-96000.wav
./build/convolver --filter examples/first-use/formats/formats.txt --input examples/first-use/crossover/input.wav --output-channels 6 --output formats-crossover.wav
```

So `formats-stereo.wav` matches `stereo/expected.wav`, `formats-96000.wav`
matches `formats/expected.wav` and `formats-crossover.wav` matches
`crossover/expected.wav`. In a plug-in, choose `formats.txt` once: the
plug-in keeps the whole list and plays the entry for the host's sample rate
and channels each time the host starts it
([configuration lists in a plug-in](../../docs/use/plugin-filters.md#configuration-lists)).

## Reading the files

The `.cfg` files are commented line by line; the
[configuration reference](../../docs/use/configuration.md) explains every field. The
crossover's bands are deliberately simple near-Gaussian filters that add back
to the original signal: they show routing, not a crossover ready for real
speakers.

## How these files are checked

The `examples.first_use` test runs the commands above exactly as written, with
the CLI that was just built, and compares every output with the
`expected.wav` beside its input (at most 1e-5 apart). The plug-in tests then load the three filters through each
plug-in format and require output identical to the same renders with
`--block-size 0` (the plug-ins' default Latency), once the
plug-in's latency is allowed for (none at the default Latency of 0 frames), and within 1e-5 of the reference;
see [plug-in comparisons](../../docs/develop/plugin-testing.md#plug-in-comparisons).
`examples.fixtures` checks that the files here are exactly what the generator
writes.

## Provenance and licence

Every file here is synthetic, written by
[`tests/plugins/fixtures.py`](../../tests/plugins/fixtures.py) from integer
arithmetic and a fixed-seed generator, without recorded or third-party audio.
They were written for this project and are licensed GPL-2.0-or-later, like the
rest of Convolver. To regenerate them after changing the generator:

```sh
python3 tests/plugins/fixtures.py write examples/first-use
```
