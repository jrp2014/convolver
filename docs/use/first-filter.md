<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Your first filter

[Using Convolver](README.md)

For anyone trying the command-line tool for the first time. You will filter
three example recordings that come with Convolver and check the results, then
filter your own file.

**In short:** download a package, run its `convolver` on `examples/first-use/stereo`, and
compare the output with the expected file. Then give it your own IR or `.cfg`
and your own WAV file.

## 1. Get the command-line tool

Download the ZIP archive for your computer from the
[release page](https://github.com/jrp2014/convolver/releases) (the file
ending `macos-arm64.zip`, `macos-x86_64.zip`, `windows-x86_64.zip` or
`linux-x86_64.zip`) and extract it into a new folder. Use the ZIP archive
here even if you installed the
plug-ins with an installer: the commands write their output files into
the folder they run in.
Open Terminal in that folder (on Windows, PowerShell, and use
`.\bin\convolver.exe` in place of `./bin/convolver`; the tools need
Microsoft's Visual C++ runtime, `vc_redist.x64.exe`, which the installer
asks for and many computers already have) and check the tool runs:

```sh
./bin/convolver --version
```

It prints the version. On a Mac, clear an unsigned download's quarantine
first ([unsigned downloads](install.md#unsigned-downloads)). To build the
tool from source instead, see [build from source](../develop/build.md) and
use `./build/convolver` in the commands below.

## 2. Filter the examples

The [first-use examples](../../examples/first-use/README.md) are three small
filters, each with an input recording and the output it should give:

- `mono/`: one IR file used directly, with no configuration;
- `stereo/`: a `.cfg` that filters each side differently, feeds some of the
  left into the right, and delays the right by 1 ms;
- `crossover/`: a `.cfg` that splits stereo into six outputs, low, mid and high
  bands for each side.

Run all three from the package folder:

<!-- first-use-example -->
```sh
./bin/convolver --filter examples/first-use/mono/impulse.wav --input examples/first-use/mono/input.wav --output mono.wav
./bin/convolver --filter examples/first-use/stereo/filter.cfg --input examples/first-use/stereo/input.wav --output stereo.wav
./bin/convolver --filter examples/first-use/crossover/filter.cfg --input examples/first-use/crossover/input.wav --output crossover.wav
```

Each command writes a 32-bit float WAV. Convolver removes its own processing
delay and keeps the whole filter tail, so `stereo.wav` lines up with the input
and matches `examples/first-use/stereo/expected.wav` sample for sample, apart
from rounding differences smaller than 0.00001. Check it:

<!-- first-use-example -->
```sh
./bin/convolver --compare stereo.wav examples/first-use/stereo/expected.wav
```

The last line printed is `Match: no sample differs by more than the limit
(0.0001 of the expected peak, -80 dB, or two 16-bit steps).`
The inputs are white noise at half full scale: turn the volume down before you
listen.

## 3. Look inside a configuration

Ask Convolver what a configuration does without filtering anything:

<!-- first-use-example -->
```sh
./bin/convolver --validate examples/first-use/crossover/filter.cfg
./bin/convolver --inspect examples/first-use/stereo/filter.cfg
```

`--validate` prints one line saying whether the file can be used. `--inspect`
lists the routes, delays, IRs, latency and tail. The example `.cfg` files are
commented line by line; [configuration files](configuration.md) explains every
field.

## 4. Filter your own file

With a multichannel IR, each IR channel filters the matching input channel:

```sh
./bin/convolver --filter impulse.wav --input music.wav --output corrected.wav
```

With a configuration, and 24-bit output:

```sh
./bin/convolver --filter room.cfg --input music.wav --output corrected.wav --output-format wav-pcm24
```

The input's sample rate and channel count must match the filter, except
that a mono IR file filters every channel and a four-channel one plays as
true stereo on stereo input ([mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files)). If they do not match, the message lists
each candidate filter and what differs.

## If it did not work

- **"cannot find" an IR:** paths in a `.cfg` are relative to the `.cfg`
  file's folder. Check the spelling, including upper and lower case.
- **The output is too loud or clips:** lower it with `--gain-db -6`, or
  let Convolver work out the gain: `--gain-db no-clip` lowers it until no
  input within full scale can clip, and `--gain-db auto` estimates a
  gain that suits music, such as through a reverb
  ([gain](command-line.md#gain-and-attenuation)).
- Anything else: [troubleshooting](troubleshooting.md).

Next: to check a package's tool from download to output, see
[check file rendering with the command line](check-files-with-the-command-line.md);
every option is in the [command-line reference](command-line.md); to use
the same filter in a DAW, see [install](install.md).
