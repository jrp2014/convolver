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
  energy decay curves, decay times and routing.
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
how much a correction boosts, when the sound arrives and how a reverb's
energy decays.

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
    Impulse: In 1 to Out 3: first arrival at 1.792 ms, negative; peak at 1.833 ms, positive; falls 60 dB below the peak by 1.938 ms.
    Frequency: In 1 to Out 3: from -109.1 dB at 20.1 Hz to -6.0 dB at 20 kHz between 20 Hz and 20 kHz; 6 dB below its highest at 6.2 kHz (1/6-octave smoothing).
    Phase: In 1 to Out 3: group delay 1.833 ms at 1.0 kHz, not shown (too quiet) at 100 Hz, including the first arrival at 1.792 ms.
    Decay: In 1 to Out 3: the response ends 0.104 ms after its peak. No decay times: the decay range is 0 dB and EDT needs 20 dB, T20 35 dB and T30 45 dB.
```

Inputs and outputs are numbered from 1 in these lines, as a listener counts
them; routes, IR channels and the JSON number them from 0, as a `.cfg` does.

What each figure means:

- **Impulse.** The **first arrival** is the first sample within 20 dB of the
  peak, the onset ISO 3382-1 uses. The line gives the first arrival's sign
  and the peak's separately, since a small negative first arrival can lead a
  larger positive peak, as on a high-pass or linear-phase crossover leg; the
  peak's sign is the one that shows an inverted leg. The response **falls 60 dB below the peak** after its
  last sample within 60 dB of it.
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
  whole band and for octave bands from 125 Hz to 8 kHz, in sixth-order
  Butterworth filters. The curve's 0 dB is the band's energy from its first
  arrival (its first sample within 20 dB of its peak before the integration
  limit), the start ISO 3382-1 uses, so silence before the sound does not
  count. Each band's end is one of three kinds:
  - **Noise floor found:** Lundeby's method finds where the decay meets a
    steady noise floor, and the noise is measured after the decay has fallen
    10 dB below it. The curve stops there, and the range runs from the
    loudest 10 ms to the floor.
  - **No noise floor:** the last tenth of the response, up to its last
    sound, is still falling by more than 3 dB. The curve runs to the end, and
    the range runs from the loudest 10 ms to the last 10 ms with sound in it.
  - **Indeterminate:** anything else, such as a tail that rises (a late
    arrival), a decay too fast or too uneven to follow in 10 ms steps, or a
    response cut off while it still decays slowly, which looks like a floor
    but has no noise to measure. The curve runs to the end, and no range is
    given.

  Every band is judged up to the response's last sound: zeros padding a
  measured response say nothing about its floor, and a band filter rings on
  through them. The floor and the
  range are measured from the first sound, so a delay changes neither. The
  line says what the whole band's end is and how far its energy decays,
  then its [decay times](#decay-times).

### Decay times

A reverb's or a room's decay is summed up by how long its energy would
take to fall 60 dB at the rate it falls over part of the curve: the
**early decay time** (EDT) from 0 to −10 dB, **T20** from −5 to −25 dB
and **T30** from −5 to −35 dB. Each is measured for the whole band and
for each octave band, by fitting a straight line to the curve between
those levels.

A fitted line always gives a number, so a time is given only when the
curve supports it. A room correction or a crossover usually gets no
times. With under 20 dB of decay range, the line says so in one sentence,
as in the example above; otherwise it gives the reason for each time. A
gentle low-pass, such as a second-order subwoofer leg, does get one: its
impulse is a short, steady decay of 10 to 20 ms. For a reverb the line
reads:

```text
    Decay: In 1 to Out 1: the energy decays 59 dB to the noise floor, which it meets at 306.38 ms. T30 0.30 s; EDT 0.30 s.
```

The line gives T30, or T20 when T30 is not given, and EDT; the JSON has all
three for every band. A time is given when the curve passes three checks:

| Check | What it asks | Why a time is not given, as the report words it |
| --- | --- | --- |
| Coverage | Is the curve there to measure? It must reach the lower level, and must not fall by more than a tenth of the range (1 dB for EDT, 2 dB for T20, 3 dB for T30) from one sample to the next: a line through a jump measures the jump, not a decay. A strong first arrival above a quieter tail, or a few separate echoes, fail here | `the curve ends before it falls to -35 dB`; `the curve falls 16.6 dB from one sample to the next, and T20 allows 2.0 dB` |
| Linearity | Is it a steady fall? The curve must stay close to the line: a non-linearity of at most 10 per mille, the measure and the limit of ISO 3382-2. A curve with two slopes or a bend fails | `the curve is not a straight fall across T20's range (non-linearity 42 per mille, at most 10)` |
| Reliability | Can the end of the response have shaped it? The decay range must be 20 dB for EDT, 35 dB for T20 and 45 dB for T30, as ISO 3382-1 asks. Where the line ends, the curve must stand 10 dB above what the response's last tenth could add to it, whether that is noise, a cut-off or a fade-out. In an octave band the decay must also be long enough for the band filter to measure: the band's width times the decay time at least 16, a margin over the filter's own ringing | `the decay range is 28 dB and T20 needs 35 dB`; `the response's end is too close to T20's range, so noise or a cut-off there may shape the curve (margin 2.0 dB, 10 dB needed)`; `150.65 ms is too short a decay for the 125 Hz band filter to measure (bandwidth times decay time under 16)` |

The checks run in this order, and the first that fails is the one named:
the decay range, the curve ending early, the step, the end of the
response, linearity, then the band filter. A time that is not given
says nothing about the filter's quality: this curve does not support
that number, and the curve itself is always in the JSON to look at. The
checks are strict, above all for EDT in small rooms, where the first
10 dB is a few strong reflections and not a steady fall, and in the low
octave bands of a short decay, whose curve is uneven. How they were
chosen, and what they gave on measured rooms, is in the
[research record](../archive/test-results/2026-12-20-edge-27-decay-times/README.md).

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
| `pairs[].impulse` | `first_arrival_s`, `first_arrival_frame`, `first_arrival_polarity`, `peak_s`, `peak`, `peak_polarity`, `end_60_db_s`; `start` (the samples from `start_frame`, 5 ms before the first arrival to 50 ms after it) and `envelope_db` (at most 1,000 columns of `envelope_frames_per_column` frames each, the largest sample in dB below the peak) |
| `pairs[].magnitude_db`, `phase_deg`, `group_delay_ms` | One value per cell; `phase_window` is `whole` or `start` |
| `pairs[].decay[]` | One entry for each band analysed, the whole band first: `centre_hz` (null for the whole band), `span_s` (where the curve was integrated to), `decay_db` (400 points from 0 to `span_s`, in dB of the band's energy from its first arrival, so above 0 dB before it), `noise_floor` (`found`, `none` or `indeterminate`, as above), `noise_floor_s` (where the decay meets the floor; null unless it was found) `range_db` (from the loudest 10 ms to the floor or to the last 10 ms with sound; null when the end is indeterminate), and `edt`, `t20` and `t30`, the [decay times](#decay-times) |
| `pairs[].decay[].edt`, `t20`, `t30` | `seconds` (the time, or null when it is not given); `not_given` (null, or `check`, one of `silent`, `range`, `incomplete`, `coverage`, `end`, `linearity` and `band`, with `reason`, the words above); and `fit`, the line that was fitted whether or not its time is given (null when there was nothing to fit): `seconds`, `samples`, `first_db` and `last_db` (the curve at the first and last fitted sample), `largest_step_db`, `nonlinearity_per_mille` and `end_margin_db` |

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
