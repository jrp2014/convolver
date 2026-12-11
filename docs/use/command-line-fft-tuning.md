<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# FFTW plan tuning

[Using Convolver](README.md) · [Command-line reference](command-line.md)

For anyone running a `convolver` built with FFTW who wants it to plan its
FFTs once and reuse the result: saving tuned plans ("wisdom") with
`--tune-fft` and loading them with `--fft-wisdom`.

**In short:**

- Only builds that use FFTW can tune plans; `convolver --version` says
  which FFT library a build uses. The tools in the packages use PFFFT on
  Linux and Windows and Accelerate on macOS, and refuse these options.
- Keep wisdom with the CPU, FFTW build and precision it was tuned for, and
  tune again after changing any of them.

This is an optional command-line workflow, not a setup step for the
distributed Mac plug-in, which uses Accelerate. A custom FFTW plug-in build
does not automatically read wisdom files made by this tool.

This applies only to builds that use FFTW (`convolver --version` says which).
A build of only the command-line tools for Linux or Windows uses FFTW by
default. The tools in the Linux and Windows packages use PFFFT, as
the plug-ins built beside them do, and refuse `--tune-fft` and
`--fft-wisdom`; so does a Linux or Windows source build that includes a plug-in. On macOS
the default is Apple's Accelerate, which has no tuned plans; to use them
there, build with `-DCONVOLVER_FFT_BACKEND=FFTW`
([which libraries each build uses](../develop/build.md#which-libraries-each-build-uses)).
An optimized FFTW build supplies SIMD routines; measured planning selects among
them for the transform size actually used. Run this once on the target machine
with a Release binary and little competing CPU activity:

```sh
convolver --tune-fft machine.fftw --block-size 0
convolver --filter room.cfg --input music.wav --output corrected.wav \
  --fft-wisdom machine.fftw
```

Tuning needs no input audio or IR. It prepares the forward and inverse
transforms of every block size the engine uses (128 to 32768 points), so one
file serves every `--block-size`, using `patient`
planning by default; `--fft-plan measure` searches less extensively and
`--fft-plan exhaustive` tries every algorithm FFTW has, which can take much
longer for large blocks. `--fft-time-limit S` bounds each plan's search to S
seconds and keeps the best plan found by then. For example,
`--fft-plan patient --fft-time-limit 30` gives each plan a 30-second budget. A search the limit
cuts short may not be stored as reusable wisdom for that mode; tune without a
limit when the wisdom is for `--fft-wisdom`. The wisdom
destination must be a **new file**; existing files and aliases are never replaced.
Use a different filename when retuning, then replace an older cache deliberately.
A wisdom file tuned by 0.22.41 or an earlier preview, or a source build
before 0.22.62, lacks the
32,768-point plans that filters longer than about 135,000 taps now use (all
but those large enough to keep the smaller blocks), so a run with it refuses
such a filter ("FFTW wisdom has no matching plans for
this block size and planning mode"); run `--tune-fft` again.

Normal rendering defaults to `estimate`, or accepts
`--fft-plan measure|patient|exhaustive` (optionally with `--fft-time-limit`) to
time plans during startup. `--fft-wisdom FILE` imports native single-precision
FFTW wisdom and requires matching plans, with no silent measured fallback. A
missing size or insufficient planning rigor fails before opening the audio
output. Wisdom of one rigor satisfies requests of lower rigor (exhaustive covers
patient, patient covers measure and estimate), not higher. CLI wisdom input is limited to 1 MiB.

Convolver does not automatically save or discover a wisdom file. Use
`--tune-fft FILE` to save one, then pass `--fft-wisdom FILE` on later renders.
Measured planning without a wisdom file is repeated in a fresh CLI process.

For a long-standing FFTW setup, where you regularly reuse the same filters
and settings, tuning once may reduce processing CPU across many sessions.
Wisdom describes transform plans, not the filter coefficients: another
filter using the same transform sizes and execution settings can reuse it.
Saving wisdom avoids repeating the measured search; it does not make a
given measured plan execute faster than that same plan without saving it.
Compare the gain with the one-off tuning time and preparation cost in the
[backend measurements](../develop/fft-measurements.md#backend-and-wisdom-comparison).
For example, in one measurement on an M5 Max, tuning took 1.72 seconds;
saved patient wisdom reduced processing time by a median 3.7% over
FFTW estimation across the tested cases, with little or no gain in some.
Neither measured planning nor saved wisdom guarantees a speedup for every
workload, so estimation remains a reasonable starting point.

Keep wisdom with the CPU, FFTW build and precision it was tuned for.
Retune after changing them; loading successfully is **not** proof that old wisdom
is optimal for a different CPU. The native wisdom format performs FFTW's own
compatibility checks; Convolver does not add a CPU fingerprint. Timing is noisy
and does not guarantee a globally optimal plan. This step does not change the
latency. Accelerate, PFFFT and Ooura reject measured planning, wisdom and time-limit options.
See [FFTW's planning/wisdom explanation](https://fftw.org/fftw3_doc/Words-of-Wisdom_002dSaving-Plans.html).
