<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Test that the output is correct

[Using Convolver](README.md) · [How precise Convolver is](processing.md#precision)

For anyone who wants proof that Convolver's output is right, and not just that
it sounds right.

**In short:** every package holds a recording, a 3-second reverb and the exact
output the one should give through the other. Render the recording, then run
`./bin/convolver --compare null-test.wav examples/null-test/expected.wav`. The
difference is about −130 dB, the rounding of 32-bit audio. The expected output
was not made with Convolver, and you can work it out again yourself.

A **null test** takes one recording away from another and looks at what is
left. If the two are the same, nothing is: they null. Here one of them is
Convolver's render, and the other is what the arithmetic of convolution says
the render should be.

Commands are for macOS and Linux, run in Terminal from the extracted package
folder; on Windows, use PowerShell and `.\bin\convolver.exe`. After an
installation, [copy the tools and examples](check-a-stereo-filter.md#with-the-installer-macos-and-windows)
into a folder of your own first.

## 1. Run the test

Filter the recording with the reverb, and compare the result with the expected
output:

<!-- executable-example -->
```sh
./bin/convolver --filter examples/null-test/reverb.wav --input examples/null-test/input.wav --output null-test.wav
```

<!-- executable-example -->
```sh
./bin/convolver --compare null-test.wav examples/null-test/expected.wav
```

The first command says that the four-channel IR file plays as true stereo. The
second prints both files' rate, channels and length, then the largest
difference and the verdict:

```text
Largest difference: 1.34e-07 (-130.69 dB relative to the expected peak of 0.459), channel 1, frame 28336 (590.33 ms), within the limit. This difference is expected to be inaudible at normal playback levels.
Match: no sample differs by more than the limit (0.0001 of the expected peak, -80 dB, or two 16-bit steps).
```

Read the largest difference, not only the verdict: the limit for `Match` also
leaves room for a host's 16-bit render. Yours may differ in its last digits,
since processors and FFT libraries round differently, but should be near
−130 dB. One step of 24-bit audio is −138 dB below full scale.

That render works in large blocks, as file renders do. The plug-ins add no
delay by default, and split the filter into blocks from 64 to 16384 samples
([how a filter is split](processing.md#how-a-filter-is-split)). To test that
too:

<!-- executable-example -->
```sh
./bin/convolver --filter examples/null-test/reverb.wav --input examples/null-test/input.wav --output null-test-blocks.wav --block-size 0
```

<!-- executable-example -->
```sh
./bin/convolver --compare null-test-blocks.wav examples/null-test/expected.wav
```

## 2. See it find a fault

A test that cannot fail proves nothing. Render again a hundredth of a decibel
too quiet, far less than anyone can hear:

<!-- executable-example -->
```sh
./bin/convolver --filter examples/null-test/reverb.wav --input examples/null-test/input.wav --output too-quiet.wav --gain-db -0.01
```

<!-- refused-example -->
```sh
./bin/convolver --compare too-quiet.wav examples/null-test/expected.wav
```

The difference rises to −58.78 dB, and the comparison fails and says why:

```text
The output would match at a different level: it is -0.01 dB relative to the
expected file.
```

A render one sample late, or with its two channels swapped, gives a far
larger difference.

## 3. Work out the expected output yourself

The expected output owes nothing to Convolver. A short Python script,
`examples/null-test/reference.py`, made it from the other two files: it holds
every sample as a whole number, so each product and each sum of the
convolution is exact, and rounds once, when it stores a sample as 32-bit
float. It uses no FFT library and none of Convolver's code. With Python 3.8 or
later, do the sums again:

```sh
python3 examples/null-test/reference.py
```

After a few seconds it says that `expected.wav` is the exact convolution of
the other two files, and that every sample is the same. On Windows the command
may be `python` or `py`. You can also make the expected output with any other
program that convolves in double precision, and compare that.

## 4. Test the plug-in in your host

1. Set the project to 48000 Hz, and put `examples/null-test/input.wav` at the
   start of a new stereo track, with no fades.
2. Add Convolver to the track and choose `examples/null-test/reverb.wav`. Its
   window says it plays as true stereo. Leave every setting at its default.
3. Render the whole project to `host-null-test.wav` in this folder: 48000 Hz,
   stereo, 32-bit float, no normalising or dither, with a tail of at least
   3 seconds.
4. Compare the render:

   ```sh
   ./bin/convolver --compare host-null-test.wav examples/null-test/expected.wav
   ```

Turn the volume down first: the recording is noise.
[Check a stereo filter in a host](check-a-stereo-filter.md#3-render-the-example-in-the-host)
has the same steps in more detail, with what each kind of `Different` means.

## If something went wrong

- **`cannot open sound file` or `cannot read this file`:** run the commands from the package folder, and
  check that `examples/null-test/` holds three WAV files. In a copy of the
  source, `python3 examples/null-test/reference.py --write null-test` makes
  them in a folder called `null-test`.
- **`Different` in step 1:** that should not happen. Please
  [report it](report-a-problem.md) with the whole output of both commands.
- **`Different` in step 4:** the line after it gives the likely cause, most
  often another gain, a fade or a late start in the host.
- Anything else: [troubleshooting](troubleshooting.md).

## What the test shows

- **It covers** all the arithmetic a filter meets: the taps summed directly
  and each size of block, on four paths with four different responses, over a
  recording longer than the largest block.
- **It does not cover** your own filter file or configuration.
  [Inspect it](command-line-checks.md#inspecting-and-validating-configurations)
  to see what Convolver reads from it.
- **More filters** with expected outputs, a six-output crossover among them,
  are in [check file rendering](check-files-with-the-command-line.md).

Each package runs the commands of steps 1 and 2 before it is released.
Convolver's own tests compare many more filters, at every setting, with a
double-precision convolution written independently of it
([precision](processing.md#precision)).
