<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Command-line reference

[Using Convolver](README.md) · [Concepts](concepts.md) · [Configuration files](configuration.md)

Use `convolver` to process a file, filter a stream or check a recording.
The examples below assume `convolver` is on your path. If you are using the
ZIP download, see [your first filter](first-filter.md).

| Task | Command |
| --- | --- |
| [Render a file](#file-rendering) | `convolver --filter room.cfg --input music.wav --output corrected.wav` |
| [Check files and routing](command-line-checks.md) | `convolver --inspect room.cfg` |
| [Validate in a script](command-line-checks.md) | `convolver --validate room.cfg --json` |
| [Compare two renders](command-line-checks.md#comparing-two-files) | `convolver --compare render.wav reference.wav` |
| [Combine filters into one](#combining-filters) | `convolver --combine room.cfg crossover.cfg --output both.cfg` |
| [Set up a Linux audio device](#pipewire-configuration) | `convolver --pipewire-config room.cfg` |

For a [pipe](#raw-streams), use `-` for standard input or output. Supply
the input sample rate and channel count. [FFmpeg](#with-ffmpeg) can
decode the source and encode the result.

File renders keep the filter tail and remove processing latency. Convolver
never resamples. Check the [gain](#gain-and-attenuation) before writing
integer audio. Neither automatic gain setting limits peaks during playback.

## Pages about the command line

| Page | What it covers |
| --- | --- |
| This page | Every option and exit status, rendering a file, gain, output safety, input files, RAW streams and FFmpeg, combining filters, PipeWire configuration, limits |
| [Output formats and dither](command-line-formats.md) | Every container and sample type, FLAC and Ogg, integer output with dither and noise shaping, speaker labels |
| [Inspecting and comparing files](command-line-checks.md) | `--inspect` and `--validate` for a configuration, `--compare` for a render |
| [FFTW plan tuning](command-line-fft-tuning.md) | Saving and reusing tuned FFT plans in FFTW builds |

Contents: [file rendering](#file-rendering) ·
[gain](#gain-and-attenuation) · [output safety](#output-safety) ·
[input files](#input-files) · [RAW streams](#raw-streams) and
[FFmpeg](#with-ffmpeg) · [combining filters](#combining-filters) ·
[PipeWire configuration](#pipewire-configuration) ·
[every option](#options) · [exit status](#exit-status) · [limits](#limits)

The examples assume `convolver` is on your `PATH`; from a source build, use
`./build/convolver`. `convolver --version` names the FFT library it was built
with and which of the processor's vector instructions it uses, and `convolver --help` (or `-h`) lists every option.

## File rendering

```sh
convolver --filter room.cfg --input music.wav --output corrected.wav
convolver --filter impulse.wav --input music.wav --output corrected.wav --block-size 128 --gain-db -6 --output-format wav-pcm24
```

Each run renders one file on one processor core. To render a folder of files
on every core, run several at once, for example eight at a time (names with
spaces are safe):

```sh
mkdir -p out
find . -maxdepth 1 -name '*.wav' -print0 |
  xargs -0 -P 8 -I{} convolver --filter room.cfg --input {} --output out/{}
```

The filter may be an IR file, a [configuration](configuration.md) (`.cfg`), or a
configuration list. An IR file used directly maps each IR channel to the
corresponding input and output. A filter with one input and one output (a
mono IR file, for example) filters each input channel on its own, and a
four-channel IR file on stereo input plays as true stereo; a line on stderr
says so ([mono and true-stereo IR files](configuration.md#mono-and-true-stereo-ir-files)). Lists select the first entry matching input rate and channel
count, and only if none does, the first that one of those routings fits. `--output-channels N` adds the
requirement of N output channels; a single configuration or IR file that has a
different count is rejected (an IR file has as many outputs as inputs). There is no resampling or
nearest-rate substitution.

`--block-size` is the engine's latency in frames, from 0 to 1048576.
`--block-size 0` gives the plug-ins' output at their default Latency, 0,
sample for sample. Without `--block-size`, a file render uses 16384 frames,
which was 1.2 to 3.1 times faster in the measured renders (filters of 65
taps to 30 s; the gain depends on the filter and the computer) and differs
from Latency 0 only by float rounding
([measurements](../develop/fft-measurements.md#command-line-renders)). That
rounding is about as small as the input's own float rounding: 127 to 130 dB
below the output's peak for the measured reverbs, but closer to the peak of
an output that the filter makes much quieter than its input (87 dB below it
for a 4,096-tap moving average fed a 12 kHz tone, whose output peak is 52 dB
below the input's). It
stays at 0 for a filter of at most 64 taps (not counting trailing zeros),
such as a gain, delay or routing alone, where 0 is exact; for a filter set
that fits in memory only at 0; with `--fft-plan` other than estimate or with
`--fft-wisdom`, where 16384 would be slower or the wisdom may lack its
plans; and for a pipe, so that output starts at once (`-`, or a path
naming one, such as `/dev/stdin` or a named pipe; Windows recognises only
`-`). It is not the historical partition count, and it does
not set the transform size: the engine sums a filter's first
taps directly and divides the rest into blocks of 64 to 16384 frames whatever
the latency (at most 8192 for a filter so large that the larger blocks would
pass the storage limit), so any value works with every FFT backend. A larger latency can
use somewhat less processor time; above 32768 frames (16384 with the smaller
blocks) it only adds delay. The
CLI trims the leading latency by default and always drains the complete
FIR/routing tail. `--keep-latency` keeps the latency `--block-size` asked
for, for callers that need the untrimmed stream; without `--block-size` it
keeps none. No input frames means no
output audio frames. Gain is a finite decibel value; finite float output can
exceed unity. Integer output clips to its representable range.

After a render in which any sample went beyond full scale, a warning on
stderr says so, with the number of samples clipped in each affected channel
and that channel's peak in dBFS, and suggests `--gain-db no-clip` or how far
to lower `--gain-db`. When no sample went beyond full scale and only
rounding, dither or noise shaping took one over, it says that instead. A float output keeps samples above full scale, so it
gets a note instead, since a later conversion to integer samples will clip
them. With `--gain-db no-clip`, float output keeps the bound alone, so the
convolution's float rounding can take full-scale input a hair over full
scale (about 1.0000001 for a filter of 9,600 taps of 1.0 under full-scale
DC). Up to 2^−16 over, the note says the overshoot can be that rounding and
need not mean the input went beyond full scale, and suggests 0.001 dB more
attenuation. For larger overshoots Convolver only reports input overload
if it measured a sample above full scale in the input. A clean render
prints no clipping warning. A sample of
exactly +1.0 is above the largest representable positive integer sample, which
is one step short of full scale ([integer formats](command-line-formats.md#integer-formats-dither-and-noise-shaping)). Without dither or noise shaping +1.0
always clips and −1.0 never does; dither and noise shaping can take some +1.0
samples down within range and some −1.0 samples below the lowest value. So
leave headroom for quantization.

### Gain and attenuation

`--gain-db NUMBER` applies a fixed decibel gain. Negative values attenuate;
positive values amplify. Two offline estimates are also available:

- `--gain-db auto` estimates the peak response to uniform noise in [-1, 1)
  on every input, over ten filter lengths (at least 65,536 frames), from the
  filter's taps and spectrum, without filtering any noise. It applies
  `-20 log10(peak)`. The figure is within about half a decibel of the
  typical peak of real noise runs for most filters, and above it (a
  quieter gain) for sharp resonances: about 1.2 dB for one that rings for
  a quarter of a second, and up to 2 dB for a pure tone; a single run's
  own peak varies by up to about 2 dB from one run to the next. This estimates a useful level but does not
  bound peaks in arbitrary programme material.
- `--gain-db no-clip` chooses a fixed gain for input samples between −1 and +1.
  For each output, combine the paths from each input and sum the absolute
  values of the resulting taps. The largest output sum gives the peak
  bound. The gain is `-20 log10(bound)`, or 0 dB for a zero bound.
  Integer output also reserves room for [rounding, dither and noise shaping](command-line-formats.md#integer-formats-dither-and-noise-shaping).

When paths almost cancel, a small rounding error can be louder than the
signal left over. Convolver combines paths before processing an output
when their separate levels add up to more than 64 times the remaining
level (about 36 dB of cancellation). It also combines long sums when
rounding alone could use up the available headroom. If splitting a
shared filter into individual channel pairs would cost more
storage than the original routing allows, Convolver keeps the paths
separate and allows for their full levels. Auto and no-clip then turn
down by the same number of decibels. Convolver reports the extra
headroom on stderr. The filter file stays unchanged.

**If you expect silence**, check the result with a low manual gain first.
Decimal route gains such as 0.1, 0.2 and −0.3 add to zero on paper.
Stored as 32-bit floats, they leave a tiny signal that either automatic
mode can raise to full scale. For an exact null, use identical paths
with equal and opposite gains.

The plug-ins' Gain mode offers the same two figures:
[Estimated](plugin-settings.md#settings) is `auto` and Clip-safe is `no-clip`
(without the integer-output allowance, as a plug-in's output is float);
Manual is a fixed `--gain-db`.

Both report the chosen gain on stderr, as `no-clip gain` or `optimum gain`
(the noise estimate) in decibels, with every digit needed to give the same
figure back to `--gain-db` and get the same samples. A negative figure
attenuates and a positive one amplifies, as for `--gain-db`. `auto` takes
under a second before rendering, even for a two-minute true-stereo
filter; `no-clip` only adds up the taps. Both stop with an
error, before rendering, when the filter's coefficients are too large for
single precision (the noise or the bound peaks beyond the largest float);
check how the IR files are scaled. `auto` decides that from the
filter's level alone, the same with every FFT library and plan, and never
refuses a filter that `no-clip` accepts. The noise estimate follows
the old Windows Convolver's "optimum attenuation" method, which filtered
the noise itself.

A filter that plays as silence, because every tap of its IRs is zero or
below the smallest normal float (about 1.2e-38, which processing reads as
zero), is used as asked with a warning when it loads, and neither option
gives it a figure: the gain stays at 0 dB.

Neither option is a limiter: the bound holds for input within full scale, so
louder input can still clip. With `no-clip` and float output, the input that
reaches the bound comes out within full scale, up to the float rounding of the
convolution (largest samples of 0.99999994 and about 1.0000001 in the tests). Integer output needs
slightly more room, because rounding, dither and noise shaping add to each
sample. It never clips while every sample stays within ±(1 − H / 2^(B−1)),
where B is the number of significant bits (`--valid-bits`, or the sample
type's) and H = (1 + S)(½ + D) + ½ steps. D is the largest dither value: 0
with `--dither none` and 1 with either triangular dither. S is the sum of the
shaper's coefficient magnitudes: 0 without shaping, 1 for `simple`, 2.13 for
`third-order` and 22.6 for `ninth-order`.

For integer output `no-clip` reserves the headroom in the table and
another 2^−16 of the level (0.00013 dB) for float rounding. With input
within full scale, Convolver also checks the actual samples before
conversion. If a sample would leave too little headroom, the render
stops. Discard the incomplete file, render to `wav-float` to check the
peak and set a lower numeric gain.

The report gives the headroom, for example
`no-clip gain -3.5314949508258078 dB (peak bound
1.5000, including 0.0097 dB of headroom for 16-bit output with dither and
noise shaping)` for a filter whose taps add up to 1.5 in `wav-pcm16` with
`--noise-shaping ninth-order`. A numeric `--gain-db` is applied exactly as given.

| Dither and shaping | H (steps) | At 16 bits | At 8 bits |
| --- | --- | --- | --- |
| None | 1 | 0.0003 dB | 0.07 dB |
| Triangular | 2 | 0.0005 dB | 0.14 dB |
| Triangular, `third-order` | 5.2 | 0.0014 dB | 0.36 dB |
| Triangular, `ninth-order` | 36 | 0.0095 dB | 2.9 dB |

At 24 bits every case needs less than 0.0001 dB. H is a safe bound, not the
exact limit: its last half step is margin, so that a sample exactly at the
bound does not clip either. Without dither or shaping the exact limit is that
half step: a sample from 1 − 2^−B up rounds to 2^(B−1) and clips by one step,
since the largest positive integer is one step short of full scale, while −1
does not clip.

### Output safety

Output paths must differ from the input, the configuration or list and the IR files it names,
including filesystem aliases and paths such as `/dev/stdin` that lead to
them. In a list that means every entry and every file the entries name,
not only the entry that plays, since the others play at other rates and
channel counts. A regular file redirected to stdin is protected
from being opened as output by the CLI. Shell redirection itself happens before
the program starts: never redirect stdout onto an input, configuration or IR file.
An existing output file is replaced without asking, as command-line tools on
macOS and Linux usually do; `convolver-preset` and `convolver-equalizer-apo`
write only to new paths. On Windows, none of the three tools can write a
file whose full path is over 259 characters or create a folder whose full
path is over 247, unless the path starts with `\\?\`; when that is why a
write fails, the message gives the path's length instead of asking you to
check the folder's permissions.
Failures return a nonzero exit code and a diagnostic
on stderr: `convolver: error:` and the problem, then indented `Cause:`, `Fix:`
and `Note:` lines ([reading Convolver's messages](troubleshooting.md#reading-convolvers-messages)). Writing is not transactional: after a failure once the output is
open (an unreadable or invalid input sample, an overflow, a write error), the
CLI says that the output is incomplete, and the file holds only the audio
written before the failure. An invalid input sample (not a number, or
infinite) is reported with its file, time, frame and channel (frames count
from 0, channels from 1); an overflow with its time, frame and channel in the
output, and what to lower. For headerless input the message names the sample
type it was read as, since a wrong `--raw-format` is the usual cause.

For output that can exceed 4 GiB, use an `rf64`, `w64`, `caf`, `flac` or `raw`
format; `wav` and `aiff` stop with an error at their limit.

### Input files

The input, and every IR file, can be any sound file the installed libsndfile
reads; which codecs that includes depends on how libsndfile was built.

An ordinary WAV file is checked more strictly than libsndfile checks it,
because libsndfile takes a WAV that was cut short for a shorter one. Convolver
reads the sizes in the file's header and in each of its chunks (its named
parts, such as the format and the audio data), and refuses the file when a
chunk runs past the size the header gives or past the end of the file, or
when the samples end inside a frame. The plug-ins check the WAV files they
load in the same way.

Two layouts that break the format's rules are still read, because other
programs both write and read them.

In the first, the last chunk has an odd number of bytes and the padding byte
that should follow it is missing. Python's `wave` module writes mono 24-bit
files this way when the number of frames is odd. The file is whole, and is
read whole. If the header counts a padding byte that the file does not have,
the file was cut short, and it is refused.

In the second, the sizes were never filled in (they say `0xFFFFFFFF`), and
the file is read to its end. FFmpeg leaves the sizes so when it writes a WAV
to a pipe (`-f wav -`), because it cannot go back to the header. It leaves
the same header when it is stopped before it finishes writing a file, and
Convolver cannot tell the two apart: a file from an interrupted write is
read as if it were complete, with the audio that reached it. Only PCM or
float audio that stops inside a frame is refused. A filter loaded from such
a file is shorter than the one intended, with no message, so if a write may
have been interrupted, compare the frames that `--inspect` reports with the
length you expect, or write the file again. Standard input given as
`--input -` takes only [RAW streams](#raw-streams); a WAV from a pipe can
instead be named by a path, as described below.

One file without sizes is refused: one of 4 GiB or more. A WAV header cannot
give a size that large, so nothing says where the audio ends, and libsndfile
would read the first 4 GiB and stop. Write the audio to a file in a format
for long audio, such as RF64 or W64, or send it as a RAW stream. Wherever the
file is used, as `--input`, as the filter or as an IR file named in a
configuration, here or in a plug-in, the message says so.

Convolver reads 32- and 64-bit float Wave64 files with extensible headers
directly. For extensible A-law or µ-law, convert the file to WAV first. This
holds for `--input`, filters and IR files, here and in the plug-ins. A Wave64
file read from a named pipe (FIFO) cannot have its header checked first, so
one with PCM (integer) samples is refused there: save it to a file, or send
RAW audio on standard input instead. Float, A-law and µ-law Wave64 files with
ordinary headers are read from a named pipe as usual.

Other containers, including RF64, get libsndfile's own checks; Convolver does
not validate every codec libsndfile supports.

On macOS and Linux, the input and the filter can come from a pipe named by a
path, such as the shell's `<(command)`, `/dev/stdin` fed by a pipe, or a
named pipe. A filter from a pipe is read whole into a temporary file in
`TMPDIR` (or `/tmp`), loaded from there and removed once it is loaded, so
any IR file libsndfile reads, a configuration and a configuration list all
work as they would from a file. Relative file names in a configuration or
list from a pipe are looked for beside that temporary file, so they must be
full paths; a relative name is refused, and the message says that the pipe
is the reason. A file redirected to `/dev/stdin` is read as that file, so a
configuration given so finds its IR files beside it; `--compare` and
`convolver-preset` read such a file the same way. The input is read as it
arrives, so it must be in a format libsndfile reads from the start without
going back in the file: WAV, including FFmpeg's `-f wav -` with unfilled
sizes, or AIFF. Another format, such as FLAC, is refused, and the message
says that the pipe is the reason: save the input to a file, have the command
write WAV, or send [RAW samples](#raw-streams) to `--input -`. A WAV input
from a pipe cannot be checked for a cut-short end as a file is: the audio
that arrives is filtered. `--inspect` and `--validate` read a filter from a
pipe only when it is a WAV or AIFF IR file that needs no default routing;
for anything else they add a note that the pipe may be the reason, and the
filter can be saved to a file to inspect.

## RAW streams

Standard streams carry headerless samples, interleaved by frame, so no header
needs rewriting on a non-seekable pipe. The input's rate and channel count are
given with `--raw-input`; its sample type is little-endian 32-bit float unless
`--raw-format` says otherwise:

```sh
producer | convolver --filter room.cfg --input - --raw-input 48000 2 --output - --output-format raw-float | consumer
```

On Windows, pipe audio in Command Prompt (`cmd`) or PowerShell 7.4 or
later. Windows PowerShell 5.1, the one Windows includes, and earlier
PowerShell 7 versions pass what one program writes to the next as text,
which corrupts audio; use a file there instead.

Headerless `.pcm` and `.raw` filters in a configuration are a separate
choice, `--raw-filter-format`, with the same names; see
[IR file formats](configuration.md#ir-file-formats).

`--raw-format` needs `--raw-input`, since a file with a header states its own
sample type. It takes the names FFmpeg and SoX use: `f32le` (default), `f64le`,
`s16le`, `s24le` and `s32le`, or the same ending in `be` for big-endian.
Integers are scaled by 2^-(bits-1), so `s16le` 16384 is 0.5. On output, the
`raw-` formats write little-endian `pcm16`, `pcm24`, `pcm32`, `float` or
`double` (see [output formats](command-line-formats.md#output-formats)); integer output is quantized
and can be dithered like any other integer format. For example, 16-bit
samples from SoX:

```sh
sox in.flac -t raw -e signed -b 16 -L - \
  | convolver --filter room.cfg --input - --raw-input 48000 2 --raw-format s16le \
      --output out.wav --output-format wav-pcm24
```

`--raw-input RATE CHANNELS` also works on a RAW file. The output rate and channel
count come from the selected configuration. No diagnostics are written to binary
stdout during rendering. Incomplete RAW frames, nonfinite samples, broken pipes,
short writes and detected finalization failures are errors. On Windows too,
the end of a pipe ends the input normally, and audio that arrives in small,
uneven pieces is put back together into whole frames, so none is lost.

### With FFmpeg

FFmpeg can decode an audio track, pass it through Convolver and remux it with
the original video. This example uses a 48 kHz configuration with two inputs
and two outputs, processing the first audio track and retaining the first
video track:

```sh
ffmpeg -i movie.mkv -map 0:a:0 -f f32le -ar 48000 -ac 2 - \
  | convolver --filter room.cfg --input - --raw-input 48000 2 \
      --output - --output-format raw-float \
  | ffmpeg -i movie.mkv -f f32le -ar 48000 -ac 2 -i - \
      -map 0:v:0 -map 1:a:0 -c:v copy -c:a flac movie-corrected.mkv
```

The raw pipe carries one audio stream. Change `0:a:0` to `0:a:1` to select the
second audio track; do not use `0:a`, which selects all audio tracks. Other
audio/video tracks, subtitles and attachments are omitted by this example.
See FFmpeg's [stream-selection rules](https://ffmpeg.org/ffmpeg.html#Stream-selection).

Both `-ar` values and the rate in `--raw-input` must match the configuration's
rate. The first `-ac` and the channel count in `--raw-input` must match its
**input** count; the receiving FFmpeg's `-ac` must match its **output** count.
For a 2-in/6-out configuration, keep the first `-ac 2` and `--raw-input 48000 2`,
but change the receiving command to `-ac 6`. RAW carries no channel labels;
ensure its assumed channel order matches the configuration's routes.

The new audio keeps the filter tail, so it can run past the video; add
`-shortest` to cut it. It starts at time zero, so check sync for files whose
audio starts late. FFmpeg has no built-in Convolver filter; this pipe is the way
to use the two together.

## Combining filters

Convolver plays one filter at a time. When the sound should go through two
or more in turn, such as a room correction and then a crossover,
`--combine` writes one new filter that does the work of them all:

```sh
convolver --combine room.cfg crossover.cfg --output both.cfg
```

Name the filters in the order the sound goes through them. The command
writes `both.cfg` and, beside it, `both.wav` with the combined impulse
responses. Keep the two together; the plug-ins, the other command-line
tools and other programs that read `.cfg` files use them like any other
filter. The filters you combined are only read, and neither new file may
exist already, so nothing is replaced. If a file cannot be written, neither
is kept.

- **What fits together.** Each filter must be for the same sample rate, and
  must have as many inputs as the one before it has outputs: a filter with
  two inputs and two outputs can go before a crossover with two inputs and
  six outputs. Filters that do not fit are refused before anything is
  written, and the message names the two and their channels or rates.
  Convolver never resamples.
- **Lists.** From a [configuration list](configuration.md#paths-and-configuration-lists),
  `--sample-rate` chooses the entry for one rate; without it, the first
  filter's first entry sets the rate. Run the command once for each rate you
  play and list the new files in a configuration list of your own.
- **IR files.** A mono IR file named alone filters every channel the filter
  before it gives, and a four-channel file after a stereo filter is read as
  [true stereo](configuration.md#mono-and-true-stereo-ir-files). When the
  first filter is such a file, say how many channels it filters with
  `--input-channels 2`. Without it, a mono file is taken as one channel in
  and out, and a four-channel file as four.
- **Gains and delays.** Every route gain is worked into the new IR file, so
  the routes in the new `.cfg` have a gain of 1. So is every delay except
  the last filter's output delays, which stay in the new `.cfg`, where you
  can still read and change them. The last filter's speaker mask is kept.
- **Accuracy.** The filters are combined in double precision and saved as
  32-bit float. The result is what the filters give one after the other to
  within that rounding.
- **Size.** The new IRs are about as long as the combined filters' IRs and
  delays added together, and every input that reaches an output has a path
  of its own. A result past the [limits](#limits) is refused. The new IR file
  counts once for each path there, so a matrix with 8 inputs and 8 outputs
  can have IRs of up to 16,384 samples, and a true-stereo filter of up to
  4,194,304. A result that would be silent is refused too.

A room correction combined with a crossover is still a crossover: read
[bypass and crossovers](crossovers-and-bypass.md) before you play it
through separate drivers.

## PipeWire configuration

`convolver --pipewire-config FILTER` prints the configuration that makes
PipeWire run the Convolver LV2 plug-in with FILTER as a sound device.
[Save the configuration](pipewire.md#add-the-room-correction-device)
in `~/.config/pipewire/pipewire.conf.d/`
as a `.conf` file. Then [restart PipeWire](pipewire.md#start-the-device)
and [route the desktop or one program through the new output](pipewire.md#choose-which-programs-to-filter).

The command checks FILTER as `--validate` does at PipeWire's rate and
writes nothing when it cannot be played. Its options are under
[writing a PipeWire configuration](#options).

## Options

`convolver` runs in one of seven modes, chosen by its options:

```text
convolver --filter FILTER --input FILE --output FILE [options]
convolver --inspect FILTER [options]
convolver --validate FILTER [options]
convolver --pipewire-config FILTER [options]
convolver --compare OUTPUT EXPECTED
convolver --combine FILTER FILTER... --output NEW.cfg [options]
convolver --tune-fft NEW_WISDOM_FILE [--fft-plan MODE] [--fft-time-limit S]
```

`--compare` and `--combine` must come first. Otherwise the options may come in any order,
and each takes the value that follows it; a rendering or inspection option
given twice keeps its last value, except `--inspect` and `--validate`, of
which only one may be given, and only without `--pipewire-config`. An
unknown option, a missing value or a value out of range stops with the
reason, and nothing is written.

**Rendering** (`--filter`, `--input` and `--output` are required):

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--filter FILTER` | An IR file, a `.cfg` or a configuration list | Required | The filter ([configuration files](configuration.md)) |
| `--input FILE` | A sound file, or `-` for [RAW samples](#raw-streams) on standard input | Required | The audio to filter ([input files](#input-files)) |
| `--output FILE` | A path, or `-` for RAW samples on standard output, which needs a `raw-` `--output-format` | Required | Where the result goes; an existing file is replaced ([output safety](#output-safety)) |
| `--block-size N` | 0 to 1048576 frames | 16384, or 0 for a filter of at most 64 taps | The engine's latency, which a larger value trades for less processor time; 0 matches the plug-ins sample for sample ([file rendering](#file-rendering)) |
| `--keep-latency` | None | Off | Keep the `--block-size` latency instead of trimming it |
| `--gain-db DB` | Decibels, `auto` or `no-clip` | 0 | Output gain, or one Convolver works out ([gain](#gain-and-attenuation)) |
| `--output-format F` | `CONTAINER-TYPE`, such as `wav-pcm24` | From the output's name: `.flac` is `flac-pcm24`, any other known extension float, an unknown one `wav-float` | Container and sample type ([output formats](command-line-formats.md#output-formats)) |
| `--dither D` | `triangular`, `triangular-highpass` or `none` | `triangular` below 20 significant bits, `none` from 20 | Integer output only ([dither](command-line-formats.md#integer-formats-dither-and-noise-shaping)) |
| `--dither-seed N` | A whole number, 0 or more | 0 | Seed for the dither, so a render can be repeated exactly |
| `--noise-shaping S` | `none`, `simple`, `third-order` or `ninth-order` | `none` | Integer output only ([dither](command-line-formats.md#integer-formats-dither-and-noise-shaping)) |
| `--valid-bits N` | 8 to the container's bits | The container's | Integer output only: quantize to N bits, stored left-justified |
| `--speaker-map cfg` | `cfg` | Off | Label WAV or RF64 channels with the configuration's speaker mask ([speaker labels](command-line-formats.md#speaker-labels)) |
| `--output-channels N` | 1 to 256 | Any | From a list, choose an entry with N outputs ([lists](configuration.md#paths-and-configuration-lists)) |
| `--raw-input RATE CHANNELS` | 1 to 768000 Hz, 1 to 256 channels | None | Read headerless input of this rate and channel count ([RAW streams](#raw-streams)) |
| `--raw-format F` | `f32le`, `f64le`, `s16le`, `s24le`, `s32le`, or the same ending in `be` | `f32le` | Sample type of `--raw-input`; needs it |
| `--raw-filter-format F` | As `--raw-format` | `f32le` | Sample type of headerless `.pcm` and `.raw` filters ([IR file formats](configuration.md#ir-file-formats)) |
| `--fft-plan MODE` | `estimate`, `measure`, `patient` or `exhaustive` | `estimate` | How FFTW chooses its plans ([FFTW plan tuning](command-line-fft-tuning.md)) |
| `--fft-time-limit S` | Seconds, above 0 and at most 86400 | None | Bound each plan search; needs a `--fft-plan` other than `estimate` |
| `--fft-wisdom FILE` | A file `--tune-fft` saved | None | Load tuned plans, and stop if a plan it needs is missing |

**Inspecting and validating** (`--inspect FILTER` or `--validate FILTER`;
`convolver --inspect --help` lists these):

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--sample-rate HZ` | 1 to 768000 | Any | Choose a list entry as a render at this rate would |
| `--input-channels N` | 1 to 256 | Any | Choose a list entry as a render with N input channels would |
| `--output-channels N` | 1 to 256 | Any | Choose a list entry with N outputs |
| `--block-size N` | 0 to 1048576 frames | 0 | The latency used for the reported latency, tail and storage |
| `--all-configurations` | None | Off | Check every entry of a list; not with the three selectors above |
| `--syntax-only` | None | Off | Check one `.cfg`'s text without opening its IR files |
| `--response` | None | Off | Compute each pair's frequency response, phase, group delay and decay times (`--inspect` only, not with `--syntax-only`; [inspecting](command-line-checks.md#inspecting-and-validating-configurations)) |
| `--profile P` | `convolver` or `portable-paths` | `convolver` | Add warnings for paths that will not travel ([profiles](other-programs.md#check-that-a-configuration-will-travel)) |
| `--raw-filter-format F` | As `--raw-format` | `f32le` | As for rendering |
| `--warnings-as-errors` | None | Off | Fail when any warning is reported |
| `--json` | None | Off | Print one JSON report on standard output ([inspecting](command-line-checks.md#inspecting-and-validating-configurations)) |

**Writing a PipeWire configuration** (`--pipewire-config FILTER`; a
headerless `.pcm` or `.raw` filter is read as `f32le`, as the plug-in reads
it, so `--raw-filter-format` is refused):

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--name TEXT` | Text, not empty | Convolver and the filter's file name | The device's name in the sound settings |
| `--target NODE` | A PipeWire `node.name` | The default output | The device the filtered sound goes to |
| `--sample-rate HZ` | 1 to 768000 | 48000 | The rate PipeWire runs at, to check the filter and choose a list's entry |
| `--input-channels N`, `--output-channels N` | 1 to 256 | Any | Choose a list's entry, as for `--inspect` |

**Comparing** takes no options: `convolver --compare OUTPUT EXPECTED`
([comparing two files](command-line-checks.md#comparing-two-files)).

**Combining** (`--combine FILTER FILTER...`, two filters or more;
[combining filters](#combining-filters)):

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--output NEW.cfg` | A path ending in `.cfg` | Required | The new filter; its IR file gets the same name ending in `.wav`. Neither may exist yet |
| `--sample-rate HZ` | 1 to 768000 | The first filter's first entry | Choose the entry for this rate from a list |
| `--input-channels N` | 1 to 256 | Any | Choose the first filter's entry with N inputs, or say how many channels an IR file given first filters |
| `--raw-filter-format F` | As `--raw-format` | `f32le` | As for rendering |

**Tuning** (`--tune-fft NEW_WISDOM_FILE`) takes only `--block-size`,
`--fft-plan` (`measure`, `patient` or `exhaustive`; default `patient`) and
`--fft-time-limit`, and never replaces a file ([FFTW plan tuning](command-line-fft-tuning.md)).

The FFT options work only in builds that use FFTW. Other builds, which
include the tools in the packages, refuse `--tune-fft`, `--fft-wisdom` and
any `--fft-plan` other than `estimate`, and say why.

`--help` (or `-h`) and `--version` print and exit with status 0. The other
tools in a package have options of their own:
[`convolver-preset`](presets.md#make-a-preset) takes `--sample-rate`,
`--input-channels` and `--output-channels` to choose a list entry,
`--whole-list` to keep them all, `--bank` and `--slot` to make a preset
of up to eight filters to compare, and `--name`;
[`convolver-equalizer-apo`](equalizer-apo.md#make-the-export) takes none;
and on Windows, [`convolver-doctor`](report-a-problem.md#convolver-doctor)
gathers plug-in diagnostics into one report.

## Exit status

Every Convolver command-line tool, in every mode, exits with one of three
statuses:

| Status | Meaning |
| --- | --- |
| `0` | Success: the render, combined filter, preset, export or PipeWire configuration is written, the configuration is valid, or the compared files match |
| `1` | An operational failure: a file that cannot be read or written, an invalid filter configuration, a render error, an output that already exists, a filter no LV2 plug-in plays under `--pipewire-config` (nothing is written), or files that differ under `--compare` |
| `2` | Incorrect command-line usage: a missing argument, an unknown option, an option value the tool does not take, or options that cannot be used together |

Status 2 means the command line itself is wrong, whatever the files hold;
status 1 means the command was understood and the work failed. In every
mode of `convolver` a mistake on the command line names what is wrong and
what to give instead, without the list of options, which `--help` after the
mode prints (`convolver --inspect --help`, `convolver --compare --help`,
`convolver --combine --help`).

Every failure prints its reason on standard error
([reading Convolver's messages](troubleshooting.md#reading-convolvers-messages)).
A render that fails after it has started writing leaves an incomplete
output file ([output safety](#output-safety)).

## Limits

Every limit but the output file's size is checked before rendering starts,
and a filter or option past one is refused with a message that names the
limit. See [limits](limits.md) for what Convolver cannot do.
VST® 3 and the Audio Unit take up to 16 inputs and 16 outputs. LV2 has
[fixed layouts](plugin-lv2.md#lv2-channel-layouts) up to 16 in and 16 out.
See [when a filter does not fit](plugin-filters.md#when-a-filter-does-not-fit)
for the size a project can hold.

| What | Limit |
| --- | --- |
| Channels, in or out | 1 to 256 |
| Sample rate | 1 to 768000 Hz, a whole number |
| Latency (`--block-size`) | 0 to 1048576 frames |
| Filter paths in one `.cfg` | 4096 |
| Channels on one route line | 1 to 4096 |
| IR channel of a path | 0 to 255 |
| One delay | 16777216 frames (about 349 s at 48 kHz) |
| The delays on one delay line of a `.cfg`, added up | 67108864 frames |
| IR samples of one configuration, over all its paths | 67108864 (a file named by several paths counts once for each) |
| Storage the engine prepares for one filter | 268435456 floats (1 GiB) |
| One `.cfg` or list file | 1 MiB |
| All the text one filter reads, over a list and its entries | 16 MiB |
| Lists inside lists | 16 files from the outermost list to the filter, so at most 15 lists |
| List entries visited to choose one | 4096 |
| `--all-configurations` in one check | 1 Gi IR samples decoded, 16384 paths, 131072 routes |
| WAV and AIFF output | 4 GiB; use RF64, W64, CAF, FLAC or raw beyond that |
| FFTW wisdom file | 1 MiB |

Programs that use Convolver as a library meet the same limits
([library guide](../develop/library.md#resource-limits)).

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
