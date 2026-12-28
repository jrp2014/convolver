<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Configuration files

[Using Convolver](README.md) · [Command-line reference](command-line.md)

For anyone writing or editing a configuration: the `.cfg` and configuration list
formats, line by line.

A configuration describes how to route and filter audio. It does not contain
the IR samples themselves: it names the IR files holding them. Keep the
configuration and those files together when moving a setup to another computer.
This page describes how today's Convolver reads it; where the old Windows
Convolver read a file differently, [other programs](other-programs.md#configurations-from-the-old-windows-convolver) says so.

**In short:**

- For a simple per-channel filter, pass an IR file directly: one with a
  channel per input channel, a mono file, which filters every channel, or a
  four-channel true-stereo file on stereo audio
  ([mono and true-stereo IR files](#mono-and-true-stereo-ir-files)). Use a
  `.cfg` file for any other routing, mixing or delays, and for a separate
  mono file per channel ([one IR file per channel](#one-ir-file-per-channel)).
- A `.cfg` file is a header line, a line of input delays, a line of output
  delays, then four lines per path: IR file, IR channel, input routes, output
  routes. Channels count from zero.
- A route number's integer part is the channel and its fractional part is the
  gain, so `1.25` is channel 1 at gain 0.25, and `-0` is channel 0 inverted.
- Paths are relative to the file that names them. Use relative paths so a setup
  can be copied to another computer; Windows drive paths fail on macOS/Linux.
- A configuration list names several configurations; the first that matches the input's
  sample rate and channel count is used, so one list can hold the filters for
  several sample rates and channel counts. Check any file with `--validate`
  or `--inspect`.

## The simplest filter: an IR file

Pass an IR file directly to `--filter` to filter each input channel with
the matching IR channel. Input and IR must have the same sample rate, and the
IR file one channel per input channel, except for the two layouts in
[mono and true-stereo IR files](#mono-and-true-stereo-ir-files). Use a `.cfg`
file for cross-channel routing or delays.

## A stereo example

Save the following as `room.cfg`, beside a two-channel `room.wav` at 48 kHz:

```text
// sample rate, input channels, output channels, hexadecimal speaker mask
48000 2 2 3
// input delays in milliseconds
0 0
// output delays in milliseconds
0 0
// path 1: IR file, IR channel, input routes, output routes
room.wav
0
0
0
// path 2
room.wav
1
1
1
```

This filters input 0 with IR channel 0 and sends it to output 0. The second path
does the same for channel 1. To give both channels the same response from a
mono file, write the same two paths with IR channel `0` in each, as the mono
file used directly does; written out, each channel can have its own delay or
gain. One path with both inputs would mix them to mono first.

Check and render it with:

```sh
convolver --validate room.cfg
convolver --inspect room.cfg
convolver --filter room.cfg --input music.wav --output corrected.wav
```

These examples assume `convolver` is on PATH. From your own build, use its
path instead, such as `./build/convolver`.

## One IR file per channel

Room-correction programs often write each channel's filter as its own mono
file, such as `left.wav` and `right.wav`. Choosing `left.wav` on its own
would play the left correction on both channels, because a mono IR file
filters every channel ([mono and true-stereo IR files](#mono-and-true-stereo-ir-files)).
Name both in a `.cfg` beside them instead:

```text
// sample rate, input channels, output channels, hexadecimal speaker mask
48000 2 2 3
// input delays in milliseconds
0 0
// output delays in milliseconds
0 0
// left: IR file, IR channel, input routes, output routes
left.wav
0
0
0
// right
right.wav
0
1
1
```

Each file's only channel is channel `0`. Make one such `.cfg` for each
sample rate you play at, and name them in a
[configuration list](#paths-and-configuration-lists) to let Convolver pick
the one for the audio's rate.

## A crossover example

A crossover is a `.cfg` that splits its inputs into bands, usually with more
outputs than inputs. The package's
[first-use crossover](../../examples/first-use/crossover/filter.cfg) splits
stereo into six outputs, low, mid and high bands for each side, with one
path for each output; the tweeters' outputs are delayed by 0.5 ms and their
routes `2.5` and `5.5` play at gain 0.5
([route numbers](#route-numbers-combine-a-channel-and-a-gain)):

```mermaid
flowchart TB
    inL["Input 0 (left)"]
    inR["Input 1 (right)"]
    inL -->|IR channel 0| o0["Output 0<br/>left low"]
    inL -->|IR channel 1| o1["Output 1<br/>left mid"]
    inL -->|"IR channel 2<br/>route 2.5: gain 0.5"| o2["Output 2<br/>left high, +0.5 ms"]
    inR -->|IR channel 3| o3["Output 3<br/>right low"]
    inR -->|IR channel 4| o4["Output 4<br/>right mid"]
    inR -->|"IR channel 5<br/>route 5.5: gain 0.5"| o5["Output 5<br/>right high, +0.5 ms"]
```

Its bands only show the routing; they are not a crossover for real
speakers. In a plug-in it needs a track with six output channels.
Convolver's own Bypass then silences every output, but a host's own off or
offline switch can send full-range audio to the tweeters
([crossovers, Bypass and Mix](crossovers-and-bypass.md)).

<a id="reverb-responses"></a>

## Mono and true-stereo IR files

An IR file used directly needs one channel per input channel, with two
exceptions, which play without a `.cfg`:

- **A mono IR file on audio with two or more channels** filters each
  channel on its own with the same response, as if the file were repeated
  for each channel. Nothing is mixed: left stays left. A `.cfg` with one
  input and one output does the same, its delays and gains repeated for each
  channel.
- **A four-channel IR file on stereo audio** plays as true stereo. A
  true-stereo response is a space measured from two sources to two
  microphones, so each input reaches both outputs. Its four channels,
  numbered 0 to 3 as a `.cfg` numbers them, are left to left (0), left to
  right (1), right to left (2) and right to right (3). Convolver feeds the
  left input through channels 0 and 1, the right input through channels 2
  and 3, and adds them on each output.

Convolver uses these routings only where the counts leave one sensible
reading:

- **A mono file on several channels** can only be repeated: mixing the
  channels to mono first would lose the stereo image.
- **A four-channel file on two channels** has no other way to use all four
  channels. The order is the common one for true-stereo IR files, the one
  IR.lv2's `convert4chan` writes. On four channels the file filters each channel, as
  any IR file does.
- **An exact match comes first**, across a whole
  [configuration list](#paths-and-configuration-lists) too: a list naming
  `mono.wav` before `stereo.wav` plays `stereo.wav` on stereo audio and
  `mono.wav` on mono audio.
- **Convolver says when it uses one.** The command line prints a line such
  as `convolver: the four-channel IR file plays as true stereo: left to
  left, left to right, right to left, right to right`, `--inspect` reports
  it as the entry's `layout`, and the plug-ins' Status and Routing line say
  so ([Convolver's window](plugin-window.md)).

**Not every four-channel file is true stereo.** Check the reverb's own
documentation:

- **Quad or 4.0 surround** (front left, front right, back left, back right)
  would play as true stereo on a stereo track and sound wrong. Use it on a
  four-channel track. Convolver cannot tell the two apart from the file:
  many programs, FFmpeg among them, label every four-channel WAV as quad.
- **Ambisonics B-format** (W, X, Y and Z) has to be decoded for speakers. A
  WAV, RF64 or Wave64 file marked as B-format, as `.amb` files are, is
  refused on stereo audio, with the reason. An unmarked one, such as an
  AmbiX file, cannot be told apart, so do not use it directly; a `.cfg`
  can [play its W channel as a mono reverb](free-impulse-responses.md#play-a-b-format-file-as-a-mono-reverb).
- **True stereo in another order** needs a `.cfg` (below). True stereo as two
  stereo files loads as it is in the plug-ins' window on macOS and Windows
  ([a left and a right file](plugin-filters.md#a-left-and-a-right-file));
  elsewhere it needs a `.cfg` too.

A four-channel true-stereo file on stereo audio plays these four paths,
which add up on each output:

```mermaid
flowchart LR
    L["Left input"]
    R["Right input"]
    c0["IR channel 0<br/>left to left"]
    c1["IR channel 1<br/>left to right"]
    c2["IR channel 2<br/>right to left"]
    c3["IR channel 3<br/>right to right"]
    OL["Left output<br/>(sum of two paths)"]
    OR["Right output<br/>(sum of two paths)"]
    L --> c0 --> OL
    L --> c1 --> OR
    R --> c2 --> OL
    R --> c3 --> OR
```

**A `.cfg` with the audio's channel counts plays as written**, so it
overrides these routings (only a `.cfg` with one input and one output is
spread over the channels). This
one plays a true-stereo `hall.wav` at 48 kHz (the first line's rate must be
the file's) exactly as the file used directly plays:

```text
// sample rate, input channels, output channels, speaker mask
48000 2 2 3
// input delays in milliseconds
0 0
// output delays in milliseconds
0 0
// left to left
hall.wav
0
0
0
// left to right
hall.wav
1
0
1
// right to left
hall.wav
2
1
0
// right to right
hall.wav
3
1
1
```

If the reverb's order is left to left, right to left, left to right, right
to right, swap the IR channel numbers `1` and `2`: the line under
`hall.wav` in the left-to-right path becomes `2`, and in the right-to-left
path `1`; the input and output lines stay as they are. A reverb that comes
as two stereo files, one for each input side, needs the same four paths in a
`.cfg`:
name the left input's file on the first two and the right input's file on
the last two, each with IR channels `0` and `1`.

Convolver 4.4, the 2006 Windows version, refused an IR file whose channel
count differed from the audio's, so a mono or true-stereo reverb needed a
`.cfg` there. Those `.cfg` files play as before.

## File layout

Ignore blank lines and text from `//` to the end of a line. The remaining lines are:

| Line | Contents |
| --- | --- |
| 1 | Sample rate in Hz, input channel count, output channel count, hexadecimal output speaker mask |
| 2 | One input delay in milliseconds per input channel |
| 3 | One output delay in milliseconds per output channel |
| Next four lines, repeated for each path | IR filename; zero-based IR channel; input routes; output routes |

There must be at least one path. The IR filename occupies the whole line, so
spaces in a name need no quotes. Quotes would become part of the name. `//`
starts a comment even on a filename line. Use a dot for decimal numbers.
UTF-8 text, a UTF-8 byte-order mark, and LF or CRLF line endings are accepted.
A file name that is not UTF-8, in a configuration or a list, stops with an
error (`not-utf8`) when that file is needed, naming its line and the byte that
is wrong, shown as `\xFC`, for example; an IR of a list entry that is not
chosen need not exist, as usual. Such a file was most likely saved in a Windows code page
such as Windows-1252, as older versions of Notepad and the original Windows
Convolver did; save it again as UTF-8. Convolver does not guess the code page.
On Linux a file whose name has exactly those bytes still loads; macOS and
Windows can't hold such a name.

Delays must be nonnegative. Milliseconds are converted using the parser's
single-precision arithmetic, then truncated to whole frames, not rounded.
For example, at 44.1 kHz, `0.5` ms is 22.05 frames, so it plays as 22. Inspection shows both the original
value and the effective frame count. Different paths may use IRs of different
lengths, but each IR must have the configuration's sample rate.

The speaker mask is metadata, not a routing instruction. `0` means unspecified;
`3` labels front left/right and `3F` labels six WAVE channels. The CLI writes
those labels only with `--speaker-map cfg`, and never reorders samples to
match them. See [speaker labels](command-line-formats.md#speaker-labels).

### Fields and their checks

Each field, what it accepts, and what Convolver reports when it is wrong.
The message names the file and, where it can, the line and column, and `--validate` or
`--inspect` shows it without rendering; the code in brackets is the one a
[JSON report](command-line-checks.md#inspecting-and-validating-configurations)
gives.

| Field | Accepts | When it is wrong |
| --- | --- | --- |
| Sample rate (line 1) | A whole number of Hz, 1 to 768000 | `syntax`: 0, negative, above 768000, or a number with a fraction ([see below](#telling-a-list-from-a-cfg)) |
| Input and output channel counts (line 1) | Whole numbers, 1 to 256 | `syntax`: out of range or 0 |
| Speaker mask (line 1) | Hexadecimal, up to 8 digits, with or without `0x`; `0` for none | `syntax`: not hexadecimal, or a header without all four values |
| Input delays (line 2) | One number of milliseconds per input channel, 0 or more | `syntax`: the wrong count of values, a negative delay, a comma for the decimal point, or more than 16777216 frames at the configuration's rate |
| Output delays (line 3) | One per output channel, as line 2 | As line 2 |
| IR file (first line of a path) | The whole line, spaces included; relative to the `.cfg` (the real file, when it is opened through a link) | `missing-asset`, `unreadable-asset`, `damaged-asset`, `empty-ir`, or `rate-mismatch` when its rate is not line 1's |
| IR channel (second line) | One whole number, 0 to 255, below the file's channel count | `syntax` for more than one value; `ir-channel` for a channel the file does not have |
| Input routes (third line) | 1 to 4096 route numbers, each below the input count | `syntax`: more than 4096, a channel the header does not declare, or text that is not a number |
| Output routes (fourth line) | As the input routes, below the output count | As the input routes |
| The paths | 1 to 4096, four lines each | `syntax`: none, more than 4096, or the last one short of its four lines |

Blank lines are skipped, so a line cannot be left empty: a missing route
line makes the lines after it shift into the wrong fields, and the message
is about the field that shifted.

Two mistakes get messages of their own. A file whose second line is a file
name, not delays, is reported as a configuration from before Convolver 3.0,
with the two delay lines to add. A plug-in preset (`.vstpreset` or
`.aupreset`) given as a filter is named as one.

<a id="telling-a-list-from-a-cfg"></a>

Convolver tells a `.cfg` from a configuration list by the first word of its
first line, after comments: a word of only digits and the signs `+` and `-`
makes a `.cfg`, and anything else a list. One exception: a first line that
can only be a header with a fractional sample rate, such as `48000.5 2 2 3`
(a number with a decimal point, two whole channel counts and a hexadecimal
mask) followed by a line of delays, is reported as a `.cfg` whose sample
rate must be a whole number. Any other first line that is not a number is
read as the first entry of a list.

<a id="filter-files"></a>

## IR file formats

An IR file can be any sound file libsndfile reads, such as WAV, RF64, W64,
AIFF, CAF, FLAC or Ogg Vorbis. Its sample rate must be the configuration's:
for audio at several rates, make an IR file or `.cfg` for each and name them
in a [configuration list](#paths-and-configuration-lists). The
[packages](install.md#what-a-package-contains)' tools and
their Linux and Windows plug-ins read no FLAC or Ogg files (the Mac plug-ins
read FLAC); [FLAC and Ogg](command-line-formats.md#flac-and-ogg) says how to work
around that.
A WAV file that was cut short is refused;
[input files](command-line.md#input-files) says what is checked, and which
file from an interrupted write cannot be told from a whole one.
A filter that starts like a WAV, RF64, BW64, W64, RIFX, AIFF, CAF, AU, FLAC or
Ogg file but cannot be read is reported with the reader's own reason, such as a
truncated chunk or too many channels.

A filename ending in `.pcm` or `.raw` (in any letter case) is a raw filter,
unless the file's content is a sound file: one that libsndfile recognises, or
one that starts like a WAV, RF64, BW64, W64, RIFX, AIFF, CAF, AU, FLAC or Ogg
file. A WAV
or AU file named `.pcm` is still read through its header, and a header that
cannot be read is reported as an error rather than read as samples. Two
libsndfile signatures are too short to tell from sample data, so a file
starting with either is a raw filter: a bare MPEG audio frame (an MP3 without
an ID3 tag) and an Akai MPC 2000 sample. A raw filter is a headerless file of mono samples. Convolver reads
it as little-endian 32-bit float (`f32le`), the type
[DRC](https://drc-fir.sourceforge.net/) and BruteFIR write by default, and says
so: rendering prints a line such as
`convolver: raw filter 'left.pcm' read as mono f32le at 48000 Hz`, and
`--inspect` shows `raw mono f32le` beside the path (`raw_format` in JSON).

For raw filters in another sample type, give the command line
`--raw-filter-format` with one of the [RAW stream](command-line.md#raw-streams)
names, for example `--raw-filter-format s24le` or `f64le`; `--inspect` takes it
too. It applies to every raw filter in the configuration. The plug-ins and
`convolver-preset` have no such setting and always read `f32le` (the preset
tool says so for each raw filter), so for them convert raw filters in other
types to WAV first, for example
`sox -t raw -r 48000 -c 1 -e signed -b 24 -L left.pcm left.wav`.

Raw filters have no header to state a sample rate, so they take the
configuration's rate; their IR channel must be `0`. A raw file whose size is
not a whole number of samples of the chosen type is reported as damaged, and the
message names the type. Other programs that read `.cfg` files expect sound
files, so `--inspect --profile portable-paths` warns about raw filters
(`raw-filter`). With `--syntax-only` it opens no IR file, so that warning
goes by the name alone and says so.

## Route numbers combine a channel and a gain

Each input/output route line contains one or more space-separated numbers.
Channels start at zero. The absolute integer part selects the channel; the
fractional part supplies the gain, with the sign preserved. An integer has
unit gain with that sign.

| Token | Channel | Gain |
| --- | ---: | ---: |
| `0` | 0 | +1 |
| `1` | 1 | +1 |
| `0.5` | 0 | +0.5 |
| `1.25` | 1 | +0.25 |
| `-1.25` | 1 | -0.25 |
| `-0` | 0 | -1 |

In particular, `1.25` does **not** mean a gain of 1.25. Input routes are summed
before the path's filter; output routes multiply and add that filtered signal.
Repeated routes are legal and add again. Several paths may add to one output.
Preserve route order and signed zero when generating configurations.

## Paths and configuration lists

Relative IR filenames are resolved beside their `.cfg` file. List entries are
resolved beside the list containing them, not the working directory. `/`, `\`
and mixed separators work in relative references. Native absolute paths work
on their own platform; Windows drive/UNC paths are not mapped onto macOS/Linux.
Prefer relative paths and match the stored spelling and letter case exactly.

A `.cfg` or list reached through a symbolic link is read as if it were opened
directly: its relative names are resolved beside the file the link leads to,
never beside the link, at every level of a list. So a link such as
`~/current.cfg` pointing at `~/filters/room.cfg` plays `~/filters/room.wav`,
whatever is beside the link. Some LV2 hosts, such as Carla, hand the plug-in
such a link to the file you chose, so this keeps those filters working.

A configuration list is a text file containing one configuration, IR file or
nested list filename per nonblank line. As in a `.cfg`, text from `//` to
the end of a line is a comment, and each entry is the whole line, spaces
included:

```text
filters/room-44100.cfg
filters/room-48000.cfg
```

A list is how one filter file covers audio in several formats: give an entry
for each sample rate and channel count you play, and Convolver uses the one
that matches. The command line chooses the entry for each input file, so
files in different formats need no other filter. A plug-in keeps the whole
list and plays the entry for the host's rate and channels each time the host
starts it, so a change of rate or channels needs no new choice
([configuration lists in a plug-in](plugin-filters.md#configuration-lists)).

Rendering selects the first entry matching the input sample rate and channel
count. `--output-channels N` adds an output-count constraint. Inspection and
`convolver-preset` accept explicit rate/input/output selectors; with none, they
select the first entry. Lists are searched in order, including nested lists;
a list that includes itself, directly or through another list, is an error,
as is a chain of more than 16 files from the outermost list to the filter
chosen (so at most 15 lists), or a list that visits more than 4096 entries
before choosing.
A malformed visited entry can fail selection; a list is not a fallback that
silently skips broken configurations. Unselected configurations' IR files are
not opened: one that is missing, or a name that cannot be followed such as a
symbolic link loop, stops nothing until its entry is chosen.
`--all-configurations` instead diagnoses errors and continues to later
entries.

## A filter for another sample rate

A filter plays only at the sample rate it was made for: Convolver never
resamples it. To play at another rate, give that rate a filter of its own and
keep the filters for every rate you use in one
[configuration list](#paths-and-configuration-lists); the plug-in then plays
the one for the host's rate, and the command line the one for the input's.

- **Room correction or a crossover:** export the filter again from the
  design program at the new rate: a program such as DRC, REW or Audiolense
  designs the filter for the rate it is given, which is more accurate than
  converting one made for another rate.
- **A reverb recorded at one rate:** convert a copy with a resampler, and
  multiply it by the old rate divided by the new one, so that it is as loud
  as the original. A resampler keeps each sample's level, but a filter's
  loudness is the sum of its samples, and the copy has more or fewer of
  them: from 48 to 96 kHz multiply by 0.5 (-6.02 dB), from 48 to 44.1 kHz by
  1.088 (+0.74 dB). Write the copy as 32-bit float so the change of level
  cannot clip. With FFmpeg, for example:

  ```sh
  ffmpeg -i hall-48000.wav -af "aresample=96000,volume=48000/96000" -c:a pcm_f32le hall-96000.wav
  ffmpeg -i hall-48000.wav -af "aresample=44100,volume=48000/44100" -c:a pcm_f32le hall-44100.wav
  ```

  A copy made at a higher rate has nothing above half the original rate (24
  kHz for a 48 kHz original), and one made at a lower rate loses what was
  above half its own rate. For a `.cfg`, copy the file, change its sample
  rate and IR names, and keep its delays: they are in milliseconds, so they
  hold at the new rate, rounded down to whole samples.

In the plug-ins' window on macOS and Windows, put the copies in a folder of
their own and [load the folder](plugin-filters.md#a-folder-of-sample-rates).
For the command line, LV2 and Linux, list them together:

```text
hall-44100.wav
hall-48000.wav
hall-96000.wav
```

## More examples

[Configuration examples](configuration-examples.md) has short recipes:
swapping channels, inverting polarity, lining up speakers in time, mono and
mid/side mixes, a gain above 1, a subwoofer fed from both sides and a
2 × 2 matrix.

## Problems and compatibility

[Troubleshooting](troubleshooting.md#filters-and-configurations) lists the
common errors and their fixes. [Inspection options and JSON output](command-line-checks.md#inspecting-and-validating-configurations)
include syntax-only checks and warning policy. Resource limits are in the
[command-line reference](command-line.md#limits).

The format is used by other audio programs, but their accepted subsets differ;
see [other programs](other-programs.md) before assuming a configuration is
interchangeable. The original [4.4 specification](../historical/convolver-4.4/config.html)
and [examples](../historical/convolver-4.4/configegs.html) are historical
references.
