<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Inspecting and comparing files

[Using Convolver](README.md) · [Command-line reference](command-line.md)

For anyone checking a filter or a render with `convolver` without
listening: what a configuration resolves to, whether it is valid, and
whether a render matches the file it should.

**In short:**

- `--inspect` shows what a configuration, IR file or list resolves to,
  without rendering; `--validate` checks it and prints a one-line result.
  `--json` gives a machine-readable report.
- `--inspect FILTER --response` adds what the filter does from each input
  to each output: its impulse, frequency response, phase, group delay,
  decay times and routing.
- `--compare OUTPUT EXPECTED` checks a render, such as a plug-in host's,
  sample for sample against the file it should match, and says why when it
  does not.

Contents: [inspecting and validating configurations](#inspecting-and-validating-configurations) ·
[what a filter does](#what-a-filter-does) ·
[comparing two files](#comparing-two-files)

## Inspecting and validating configurations

`--inspect` shows what a configuration, IR file or list resolves to without
rendering; `--validate` checks it and prints a one-line result. Both use the
loader's own parser, list selection and limits, decode the selected IRs, and run
the engine's validation and storage accounting. Neither plans FFTs, changes FFTW
wisdom or writes files, and without `--response` neither transforms the
filter.

```sh
convolver --inspect room.cfg
convolver --inspect filters.txt --sample-rate 48000 --input-channels 2 --json
convolver --validate room.cfg --block-size 256
convolver --validate filters.txt --all-configurations --json
convolver --inspect room.cfg --syntax-only --json
```

- Selection matches rendering: the first list entry matching `--sample-rate`,
  `--input-channels` and `--output-channels` (or the first entry with none);
  only when none matches, the first entry that plays on each input channel
  or as true stereo ([mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files)).
  The report lists each visited file and why it was skipped, for example
  `rate-and-output-mismatch`, and names a default routing in its text and as
  `layout` in JSON: `as-written`, `each-channel` or `true-stereo`.
  Unselected entries' IR files are not opened.
- `--all-configurations` validates every leaf of a list, continues after a failed
  entry, and fails if any entry fails. It cannot be combined with selectors.
  Each entry is decoded and prepared as a render would, so one check stops,
  with a `limit` error saying the check is incomplete, before the next entry
  once the entries checked have decoded 1 Gi IR samples in all (16 renders
  at the largest filter), or before an entry that would take the filter
  paths reported past 16,384 or their routes past 131,072. The sample limit
  counts decoding work added up over the entries, not memory in use at
  once, and the entry that crosses it is still checked in full. Check a list
  that large in parts; a single configuration with more routes than that
  can still be inspected without `--all-configurations`.
- `--syntax-only` reads one configuration file's text, checks grammar, routes and
  delays and resolves references lexically, without opening IRs. Coefficient,
  latency, tail and storage fields are null, and the result says so.
- `--profile portable-paths` adds warnings for references that work here but
  will not survive copying to another machine; the default profile is
  `convolver`. See [profiles](other-programs.md#check-that-a-configuration-will-travel).
- `--json` prints one UTF-8 JSON document (report schema 1) on stdout, also when
  validation fails. Diagnostics are also printed to stderr. New keys may be
  added within schema 1; removing or changing the meaning of one raises it.
- `convolver --inspect --help` lists every inspection option.
- Exit status: 0 valid, 1 invalid, unreadable or unable to write the report,
  2 invalid usage.
  `--warnings-as-errors` makes warnings fail.

A report gives, per inspected configuration, the rate, channel counts and raw
channel mask; declared delay tokens and milliseconds beside effective frames;
ordered routes with their source tokens and effective channel/gain (`-0` is
channel 0, gain -1); each IR's spelling, line, resolved path, channel, rate and
decoded length, and for a headerless raw filter the sample type it was read as
(`raw_format`, for example `f32le`; null for other IRs and for IRs that were
not opened). Partitions per path and the largest FFT describe the stages the
engine prepares after trimming trailing zero taps. The FIR/delay tail uses the
declared IR length and is reported separately from latency.
`accounted_buffer_bytes` gives the storage charged against the engine limit.
It includes declared zero padding and counts shared input history, and the
spectra of paths that use the same filter, once per path.
It excludes FFT plan internals, allocator overhead and file decoding buffers. Diagnostics carry a `code`,
severity, message, file, line, column and the chain of enclosing list entries.
Resolved paths are machine-specific; source spellings are kept as written.

A script should test the `code`, not the message, whose wording can change.
The error codes are:

| Code | The problem |
| --- | --- |
| `syntax` | The text is not a valid configuration or list, a file is neither text nor a sound file, or a plug-in preset (`.vstpreset` or `.aupreset`) was given as the filter |
| `syntax-only-scope` | `--syntax-only` was given an IR file or a list, which it does not check |
| `unreadable` | The filter given, or a list entry, is not there or cannot be read (permissions, a read error) |
| `missing-asset` | An IR file named by a configuration is not there, or is `-` |
| `unreadable-asset` | An IR file is there, and starts like a sound file or is named by a configuration, but cannot be read: damaged, in a format or layout this Convolver does not read, a folder, or a file the system does not let it read |
| `damaged-asset` | An IR file opened but its samples could not be read: cut short, a sample that is not a number, or a raw filter that is not a whole number of samples |
| `empty-ir` | An IR file holds no samples |
| `ir-channel` | A path names a channel its IR file does not have |
| `rate-mismatch` | An IR file's sample rate is not the configuration's |
| `nonportable-path` | A Windows drive, UNC or `\`-rooted path on macOS or Linux |
| `not-utf8` | A file name in a configuration or list is not UTF-8 text (saved in a Windows code page, most likely) and no file has exactly that name |
| `cycle` | A list includes itself |
| `no-match` | No entry suits the requested rate and channels |
| `limit` | A size or count limit was reached |
| `engine` | The audio engine refused the filter |

A code can still be corrected to describe a case more accurately; the
release notes say when.

[Other programs](other-programs.md) lists the `portable-paths` profile's
warnings and what is known about other programs that read the format. The same
report is available to C++ programs ([library guide](../develop/library.md#inspecting-configurations)).

## What a filter does

`--response` adds to `--inspect` what the filter does to the sound from each
input to each output it reaches. It is for checking a room correction, a
crossover or a reverb before you listen: where a crossover's legs meet,
how much a correction boosts, when the sound arrives and how long a reverb
lasts.

```sh
convolver --inspect room.cfg --response
convolver --inspect hall.wav --input-channels 2 --response --json
```

Each **pair** is one input and one output: every path between them added
together, with its route gains and signs, and the input's and the output's
delays. That is what you hear from that input at that output, so a
crossover leg that two paths feed is one pair. The analysis describes the
filter as designed, with its routing and nothing after it: a plug-in's
Gain, Mix and other settings are not part of a filter file. Silence is
reported as silence. At most 64 pairs are analysed; any more are counted.

The text report adds, under each configuration, the routing (each pair's
paths with their file, channel, gain and delay) and four lines a pair. For
`examples/first-use/crossover/filter.cfg`:

```text
  response (the filter as designed, with its routing gains and delays and nothing after it):
    6 pairs from 6 routes:
    In 1 to Out 1: path 1 (crossover.wav channel 0)
    In 1 to Out 2: path 2 (crossover.wav channel 1)
    In 1 to Out 3: path 3 (crossover.wav channel 2), -6.0 dB; delayed 0.500 ms (24 samples)
    ...
    Impulse: In 1 to Out 3: first arrival at 1.792 ms, positive; peak at 1.833 ms; falls 60 dB below the peak by 1.938 ms.
    Frequency: In 1 to Out 3: from -109.1 dB at 20.1 Hz to -6.0 dB at 20 kHz between 20 Hz and 20 kHz; 6 dB below its highest at 6.2 kHz (1/6-octave smoothing).
    Phase: In 1 to Out 3: group delay 1.833 ms at 1.0 kHz, not shown (too quiet) at 100 Hz, including the first arrival at 1.792 ms.
    Decay: In 1 to Out 3: reverberation time not measurable (the response ends 1.375 ms after its peak).
```

Inputs and outputs are numbered from 1 in these lines, as a listener counts
them; routes, IR channels and the JSON number them from 0, as a `.cfg` does.

What each figure means:

- **Impulse.** The **first arrival** is the first sample within 20 dB of the
  peak, the onset ISO 3382-1 uses; its polarity is the peak's sign. The
  response **falls 60 dB below the peak** after its last sample within 60 dB
  of it.
- **Frequency.** The level in dB in cells 1/48 octave wide from 10 Hz to
  half the sample rate. A cell's level is the average power of the response
  at the cell's frequencies: the frequencies of a fine transform of the whole
  response inside the cell when there are at least four, otherwise four
  frequencies evenly spread across it, evaluated directly. So a long
  reverb's fine detail is averaged, not sampled. The text describes the
  level with 1/6-octave smoothing between 20 Hz and 20 kHz.
- **Phase and group delay.** The phase is taken after removing the first
  arrival's delay. The group delay includes it, and is left out (null in
  JSON) where the level is more than 40 dB below its highest. When the
  decay lasts longer than 0.5 s after the first arrival, both come from 5 ms
  before to 50 ms after the first arrival, since a diffuse tail's phase is
  noise.
- **Decay.** The energy decay curve (Schroeder's backward integral), for the
  whole band and for octave bands from 125 Hz to 8 kHz, with ISO 3382-1's
  decay times. The curve's 0 dB is the band's energy from its first arrival
  (its first sample within 20 dB of its peak before the integration limit),
  so silence before the sound does not count: EDT is fitted from 0 to -10 dB, T20 from -5 to -25 dB, T30 from
  -5 to -35 dB. The curve is integrated to where the response meets its
  noise floor, found by Lundeby's method; a response that ends in silence
  or is still decaying at its end is integrated to its end. The floor and
  the range are measured from the first sound, so a delay changes no decay
  measure. Each time is measured by a least-squares line through the
  curve between its two levels, and kept only when three checks pass:
  - **reliability**: the decay spans enough above the floor (20 dB for
    EDT, 35 dB for T20 and 45 dB for T30), and in an octave band the
    bandwidth times the time is at least 16;
  - **coverage**: the curve's samples reach at least half of ten equal
    steps of the range, so a curve that jumps across most of it (sparse
    taps, or a first arrival that carries most of the energy) or sits on
    a plateau in it gives no time;
  - **linearity**: the samples lie close to a falling straight line (r²
    at least 0.98), so a curve that is flat and then drops, or bends from
    one slope to another, gives no time.

  A missing time keeps its curve, and JSON names the check it failed.
  When the whole band has no T20 or T30, the line gives T20's reason. A
  first arrival 7 dB above a steady tail keeps T20 and T30 but not EDT,
  whose range is mostly the jump. The octave bands use sixth-order
  Butterworth filters; the bandwidth-times-time rule keeps a band from
  measuring its own filter's ringing. Short filters such as most room
  corrections and crossovers have no measurable reverberation time, and
  the line says why.

With `--json`, each configuration inspected in detail gains a `response`
object. It is null when the configuration's coefficients were not verified,
or when an error anywhere in the report makes it invalid (with
`--all-configurations`, one failed entry): an invalid report keeps no
filter to analyse, and the text report says which.

| Key | What it holds |
| --- | --- |
| `includes` | What the analysis includes, in words |
| `sample_rate`, `cells.edges_hz` | The rate, and the edges of the 1/48-octave cells, from 10 Hz to half the rate |
| `routing` | The routing lines of the text report |
| `pairs_left_out` | Pairs beyond the 64 analysed |
| `pairs[].input`, `output`, `delay_frames`, `frames`, `transform_frames`, `silent` | The pair (numbered from 0), its delay, its length, the transform's length, and whether every sample is zero |
| `pairs[].summary` | The text report's `impulse`, `frequency`, `phase` and `decay` lines |
| `pairs[].paths[]` | Each path in the pair: `path` (its index in the configuration's `paths`), `gain` (input route gain times output route gain, sign included) and, when the pair has more than one path, its own `magnitude_db`, also when the paths cancel and the pair is silent |
| `pairs[].impulse` | `first_arrival_s`, `first_arrival_frame`, `peak_s`, `peak`, `polarity`, `end_60_db_s`; `start` (the samples from `start_frame`, 5 ms before the first arrival to 50 ms after it) and `envelope_db` (at most 1,000 columns of `envelope_frames_per_column` frames each, the largest sample in dB below the peak) |
| `pairs[].magnitude_db`, `phase_deg`, `group_delay_ms` | One value per cell; `phase_window` is `whole` or `start` |
| `pairs[].decay[]` | One entry for each band analysed, the whole band first: `centre_hz` (null for the whole band), `span_s` (where the curve was integrated to), `decay_db` (400 points from 0 to `span_s`, in dB of the band's energy from its first arrival, so above 0 dB before it), `edt_s`, `t20_s`, `t30_s` (null when not measurable), `range_db` (how far the decay falls above the floor or before the end), `noise_floor`, and `edt_issue`, `t20_issue` and `t30_issue`: null when the time is given, otherwise the check it failed: `range` (too little decay above the floor or before the end), `end` (the curve ends before the lower level), `coverage`, `linearity` or `band` (bandwidth times time below 16) |

A value that does not exist, such as the level of silence, is `null`. The
analysis reads every sample and transforms each pair, so it takes longer
and uses more memory than plain inspection: on a 4-core cloud machine, a
fraction of a second for stereo room correction, about 4.5 s for an 8 × 8
matrix of 131,072-tap filters at 96 kHz, and about 7 s and 235 MiB for a
60 s true-stereo reverb at 96 kHz
([measurements](../archive/test-results/2026-12-20-edge-2-response-cost/README.md)).

## Comparing two files

`--compare` checks a rendered file against the file it should match, sample
for sample. It is how the user guides check a plug-in host's render of an
example's `input.wav` against its `expected.wav`
([check a stereo filter in a host](check-a-stereo-filter.md)).

```sh
convolver --compare host-render.wav examples/first-use/stereo/expected.wav
```

- Both files must have the same sample rate and channel count; otherwise
  Convolver says which differs and stops. Any format Convolver reads works,
  so a 16-bit render can be compared with a float expected file.
- It prints both files' rate, channels and length, then the largest sample
  difference: its size, in decibels relative to the expected file's peak, and
  the channel and frame where it is. Frames one file lacks count as silence,
  so a render with a longer silent tail still matches.
- The files match when no sample differs by more than 0.0001 times the
  expected peak (-80 dB), or by two 16-bit steps (0.000061) when that is
  larger. That allows for single-precision rounding and 16-bit dither; a
  wrong filter, route or level differs by far more. A nonzero difference
  within the limit is printed with the words "within the limit", and the
  files match. When the difference is at least 120 dB below both full scale
  and the expected peak, it is expected to be inaudible at normal playback
  levels.
- When they differ, a further line names the likely cause: silent or empty
  output (often a filter that did not load), output that would match if it
  started earlier (a host that did not make up for a plug-in's latency),
  output that ends before the filter's tail does, output at another level
  (with the difference in decibels), or output with its polarity reversed.
  A verdict can name two causes: output that starts late, is at another
  level or has its polarity reversed, and also ends before the expected
  file's sound does, says both, since fixing only the first would still
  leave the files different.
- Convolver reads both files a block at a time to find the largest
  difference, so files of any length can be compared, and for files on
  disk a rate or channel mismatch is found from the headers before any
  samples are read (the lengths it then shows are those the files declare,
  or none for a file whose header gives no length). Silent or empty output is told so at any
  length. For any other cause, it reads both files again whole, holding at
  most 67,108,864 samples of each, counting every channel, or about 11 minutes
  39 seconds of stereo or 2 minutes 55 seconds of 8 channels at 48 kHz.
  Keep both files unchanged. If a rate, channel count or length changes
  between reads, Convolver stops the diagnosis.
  For longer files it says it cannot look for a cause; compare a shorter
  excerpt of both to find one. A file from a pipe or device cannot be read
  twice, so when either file is one, each is read whole in turn, the output
  first, within that limit, before anything is compared, and the lengths
  shown are those read; two pipes that one program writes in turn
  therefore work.
- Exit status: 0 the files match, 1 they differ, a file cannot be read or the
  report cannot be written, 2 invalid usage. `convolver --compare --help` summarises it.
