<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# The null test's files

A recording, a reverb and the exact output the one should give through the
other, for checking that Convolver's output is correct. The
[null test guide](https://jrp2014.github.io/convolver/null-test/) says how to
run it.

| File | What it holds |
| --- | --- |
| `input.wav` | One second of white noise, different on each side: 48 kHz, stereo, 16-bit, peaking at −12 dBFS |
| `reverb.wav` | A 3-second true-stereo response that fades by 30 dB: 48 kHz, four channels (left to left, left to right, right to left, right to right), 24-bit |
| `expected.wav` | The output: 48 kHz, stereo, 32-bit float |
| `reference.py` | The Python script that made all three. It works the output out with whole numbers, so nothing is rounded until each sample is stored |

The noise is loud for its level: turn the volume down before listening.

`python3 reference.py` works the output out again from the first two files
and checks that `expected.wav` holds it. In the source repository the folder
holds only this page and the script, and the build makes the rest;
`python3 examples/null-test/reference.py --write FOLDER` makes them by hand.

Everything here is synthetic, authored by jrp and licensed GPL-2.0-or-later.
No recorded or third-party audio is used.
