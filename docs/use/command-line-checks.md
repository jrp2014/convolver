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
- `--compare OUTPUT EXPECTED` checks a render, such as a plug-in host's,
  sample for sample against the file it should match, and says why when it
  does not.

Contents: [inspecting and validating configurations](#inspecting-and-validating-configurations) ·
[comparing two files](#comparing-two-files)

## Inspecting and validating configurations

`--inspect` shows what a configuration, IR file or list resolves to without
rendering; `--validate` checks it and prints a one-line result. Both use the
loader's own parser, list selection and limits, decode the selected IRs, and run
the engine's validation and storage accounting. Neither plans FFTs, changes FFTW
wisdom or writes files.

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
