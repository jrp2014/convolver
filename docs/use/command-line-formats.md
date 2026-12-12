<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Output formats and dither

[Using Convolver](README.md) · [Command-line reference](command-line.md)

For anyone choosing what `convolver` writes: the file and sample types,
FLAC and Ogg, how integer output is dithered and noise-shaped, and speaker
labels.

**In short:**

- The output's extension picks the file type: `.flac` is 24-bit FLAC,
  `.caf` 32-bit float CAF, and `.wav` or an unknown extension 32-bit float
  WAV. `--output-format CONTAINER-TYPE`, such as `flac-pcm24` or
  `rf64-float`, chooses any other pair.
- The tools in a package cannot read or write FLAC or Ogg: their libsndfile
  is built without those codecs. `convolver --version` says whether FLAC is
  there.
- Integer output below 20 bits gets triangular dither unless you give
  `--dither none`; from 20 bits it is plainly rounded, which is already
  inaudible. Convolver says when a dither or noise-shaping choice is
  pointless or clearly beaten at the sample rate.
- `--speaker-map cfg` labels WAV and RF64 output with the configuration's
  speakers.

Contents: [output formats](#output-formats) · [FLAC and Ogg](#flac-and-ogg) ·
[integer formats, dither and noise shaping](#integer-formats-dither-and-noise-shaping) ·
[speaker labels](#speaker-labels)

## Output formats

`--output-format CONTAINER-TYPE` picks the file type and the sample type, for
example `flac-pcm24` or `rf64-float`. Without it, the output's extension picks
them:

| Extension | Written as |
| --- | --- |
| `.wav`, `.wave` | `wav-float` |
| `.rf64` | `rf64-float` |
| `.w64` | `w64-float` |
| `.aif`, `.aiff`, `.aifc` | `aiff-float` (written as AIFF-C) |
| `.caf` | `caf-float` |
| `.flac` | `flac-pcm24` (FLAC has no float type) |
| `.raw`, `.pcm` | `raw-float` |
| any other, or none | `wav-float` |

Case does not matter. A `.flac` output is integer output, so unlike float it is
rounded and clips samples beyond full scale, with a warning ([file rendering](command-line.md#file-rendering));
`--gain-db no-clip` allows for the rounding (see [gain](command-line.md#gain-and-attenuation)).
When `--output-format` names another file type than the extension, the file is
written as `--output-format` says, with a warning; an RF64 file named `.wav` is
not warned about, as RF64 files often are.

| Container | Use it for | Sample types |
| --- | --- | --- |
| `wav` | Ordinary WAV, up to 4 GiB | `pcm8`, `pcm16`, `pcm24`, `pcm32`, `float`, `double` |
| `rf64`, `w64` | WAV-style files larger than 4 GiB | the same |
| `aiff` | Apple and older Mac software, up to 4 GiB | the same |
| `caf` | Core Audio Format, no size limit | the same |
| `flac` | Lossless compression, about half the size | `pcm8`, `pcm16`, `pcm24` |
| `raw` | Headerless little-endian samples, for pipes | `pcm16`, `pcm24`, `pcm32`, `float`, `double` |

`float` is 32-bit and `double` 64-bit IEEE floating point. 8-bit PCM is
unsigned in `wav`, `rf64` and `w64`, as those formats define it, and signed in
`aiff`, `caf` and `flac`. An unsupported pair, such as `flac-float`, is
rejected before any file is created. Speaker labels (`--speaker-map`) need a
`wav-` or `rf64-` format, and `--valid-bits` below the container size a
`wav-` format, because only WAVE_FORMAT_EXTENSIBLE carries them here. Standard output (`--output -`)
needs a `raw-` format, since no file header can be completed on a pipe.

FLAC output needs a libsndfile built with FLAC; see [FLAC and Ogg](#flac-and-ogg).

## FLAC and Ogg

The [packages](install.md#what-a-package-contains) contain a libsndfile built
without its optional codec libraries (libFLAC, libogg, libvorbis and libopus),
and will stay that way, to keep the packages free of extra dependencies. So
the tools in a package, `convolver` included, and the Linux and Windows
plug-ins cannot read FLAC or Ogg files (as input or as IRs). The Mac
plug-ins read the files chosen in their window with macOS's own
AudioToolbox, which reads FLAC IR files. `convolver --version` says whether the libsndfile in use has FLAC
(it ends with `(no FLAC output: built without FLAC)` otherwise), and without it a `flac-` output format, an output named `.flac`, or a FLAC
input or IR, is refused with a message before any file is created.

To work with FLAC anyway, do one of these:

- **Convert at the edges.** Decode FLAC to WAV first and encode the result
  afterwards, with the reference [`flac`](https://xiph.org/flac/) tool, SoX or
  FFmpeg:

  ```sh
  flac --decode music.flac -o music.wav
  convolver --filter room.cfg --input music.wav --output corrected.wav --output-format wav-pcm24
  flac --best corrected.wav -o corrected.flac
  ```

  Or stream through a pipe, so no intermediate files are written (the `-ar`
  and `-ac` values must match the configuration, as in
  [RAW streams](command-line.md#raw-streams)):

  ```sh
  ffmpeg -i music.flac -f f32le -ar 48000 -ac 2 - \
    | convolver --filter room.cfg --input - --raw-input 48000 2 --output - --output-format raw-float \
    | ffmpeg -f f32le -ar 48000 -ac 2 -i - -c:a flac -sample_fmt s32 corrected.flac
  ```

  FIR filters in FLAC are converted once with `flac --decode`, and the `.cfg`
  then names the `.wav` instead of the `.flac`; the Linux and Windows
  plug-ins need this too.
- **Build Convolver against a libsndfile that has FLAC.** The libsndfile
  packages of Linux distributions (`libsndfile1-dev` on Debian and Ubuntu),
  Homebrew (`libsndfile`) and vcpkg (`libsndfile` with its default features)
  include FLAC and Ogg. [Build from source](../develop/build.md) with one of
  them (with vcpkg, install `libsndfile` rather than the `libsndfile[core]`
  the Windows build commands use, which leaves the codecs out), then check that `convolver --version` no longer says `no FLAC output`.

## Integer formats, dither and noise shaping

Every integer sample type is quantized by Convolver in the same way, whatever
the container; `wav-pcm8`, `wav-pcm16`, `wav-pcm24` and `wav-pcm32` are the
examples below.

Convolver converts to every integer format itself: with B significant bits,
each sample is scaled by 2^(B-1), offset by the dither (in LSBs, least
significant bits) and the noise-shaping feedback, rounded to the nearest
integer (ties toward +infinity) and clipped to [-2^(B-1), 2^(B-1) - 1]. PCM24
and PCM32 output before version 0.4 used libsndfile's conversion, which can
differ by at most one LSB.

Whether dither and noise shaping can be heard depends on the number of
significant bits B (the container's, or `--valid-bits`):

| Significant bits | Default | Why |
| --- | --- | --- |
| Fewer than 20 (pcm8, pcm16, `--valid-bits` 17 to 19) | `--dither triangular` | Without dither, fades, reverb tails and quiet passages are rounded into distortion that follows the signal. At 16 bits that distortion, or the hiss that replaces it, reaches the threshold of hearing with peaks at about 105 dB SPL |
| 20 or more (pcm24, pcm32, `--valid-bits` 20 or more) | `--dither none` | Plain rounding stays about 8 dB or more below the threshold of hearing with peaks at 120 dB SPL (measured at 44.1 to 96 kHz), so dither and shaping only add noise. From float, 32-bit rounding is exact above -48 dBFS |

`--dither` selects `triangular` (independent TPDF, error power 1/4 LSB² at
every signal level), `triangular-highpass` (the historical engine's
"Triangular": per-channel difference of successive uniform values, the same
amplitude with a high-pass spectrum, so a little less audible) or `none`.
`--dither none` below 20 bits draws a warning, and dither or shaping given
from 20 bits draws a warning that it is pointless; both are still applied.
`--dither-seed N` (default 0) seeds the generator, and says so when there is
no dither to seed. The same seed, input and channel count give
byte-identical samples regardless of buffering, on the same build and CPU,
with the default FFT planning or the same FFTW wisdom file:
`--fft-plan measure`, `patient` or `exhaustive` without wisdom can choose a
different plan each run, whose rounding differs. On x86-64, CPUs with and without AVX2
and FMA use different processing code, whose output differs at
float-rounding level (below -120 dBFS), so a dithered or integer render can
differ in its lowest bit between such machines
([measurements](../develop/fft-backends.md#avx2-kernels-chosen-at-run-time)).
Convolver does not promise identical metadata: float and double WAV and
AIFF files record the time they were written, so two such files can differ
in that field alone. Float and double formats refuse `--valid-bits` and
any dither or noise shaping but `none`; `--dither-seed` changes nothing
there.

`--noise-shaping` selects one of the historical engine's error-feedback
shapers: `simple` (first order), `third-order`, `ninth-order` or `none`
(default). Each subtracts a fixed combination of the channel's previous
quantization errors before rounding, so the error spectrum is the rounding
error filtered by 1 - Σ c_k z^-k. This moves noise to frequencies where
hearing is less sensitive, at the cost of more total noise. Because the
coefficients are fixed, the best shaper depends on the sample rate. The
fed-back error is taken before clipping, so overload cannot make a shaper run
away (the historical code could wrap). Shaping stays off by default because
it raises the total and high-frequency noise, which matters if the file is
processed further.

Convolver compares your choice with the others at the output sample rate.
When another choice keeps the noise at least 3 dB further below the
threshold of hearing, it prints that choice; with the defaults it adds it to
the note saying that dither was added. The best choices measured:

| Sample rate | Best choice | Less audible than plain triangular dither |
| --- | --- | --- |
| 8 to 16 kHz | `--dither triangular` (the default) | 0 dB; shaping makes noise worse at these rates |
| 22.05 kHz | `--dither triangular-highpass --noise-shaping third-order` | 2.9 dB, just short of the 3 dB needed to be suggested |
| 32 kHz | `--dither triangular --noise-shaping third-order` | 5 dB |
| 44.1 and 48 kHz | `--dither triangular-highpass --noise-shaping ninth-order` | 17 to 18 dB |
| 64 kHz | `--dither triangular-highpass --noise-shaping ninth-order` | 17 dB |
| 88.2 kHz and above | `--dither triangular-highpass --noise-shaping simple` | 15 to 29 dB |

Three of the historical engine's choices are no longer offered, because
another always does better, and naming them is an error that says why:
`rectangular` dither leaves noise that rises and falls with the signal (noise
modulation), which triangular dither removes for 1.8 dB more noise;
`second-order` shaping gives the same result as `third-order` (within 1 dB);
and `sony-sbm` is at least 3 dB more audible than another choice. Both were
measured with either dither at every rate in the table above, 8 to 384 kHz. The C++ library still offers all of them.

### How the advice was measured

Convolver's own quantizer was run on a busy test signal at 8 to 384 kHz, and
its error was compared with the threshold of hearing in quiet (ISO 226:2003)
in each auditory filter band from 25 Hz to 18 kHz. With full scale at 120 dB
SPL, the margin in the worst band decides how audible a choice is; only the
differences between choices are used, and they are the same at every bit
depth. The model is strict: a silent room or headphones, no masking by the
music. Fades were checked with a 4-LSB tone, and real sources were found to
dither themselves once their own noise reaches about 0.4 LSB. These results
agree with Lipshitz, Wannamaker and Vanderkooy, "Quantization and Dither: A
Theoretical Survey" (J. Audio Eng. Soc. 40(5), 1992), and with Meyer and
Moran, "Audibility of a CD-Standard A/D/A Loop Inserted into High-Resolution
Audio Playback" (J. Audio Eng. Soc. 55(9), 2007), who heard 16-bit noise only
at 10 to 20 dB above normal gain in quiet passages.

`--valid-bits N` quantizes to N significant bits (8 up to the container size)
and stores them left-justified with the low bits zero, in a
WAVE_FORMAT_EXTENSIBLE header that declares N as `wValidBitsPerSample`, for
example 20 valid bits in `wav-pcm24` or 24 in `wav-pcm32`, as the historical
engine offered. Dither and shaping then act at that resolution.

## Speaker labels

WAV and RF64 output have no speaker labels unless requested. A valid-bit override may
also require an extensible header, independently of labels.
`--speaker-map cfg` labels the output channels with the configuration's hex
channel mask (the fourth header value) by writing a WAVE_FORMAT_EXTENSIBLE header:

```sh
convolver --filter surround.cfg --input music.wav --output out.wav --speaker-map cfg
```

- The mask uses the WAVE speaker bits (`0x1` front left, `0x2` front right,
  `0x4` centre, `0x8` LFE, `0x10`/`0x20` back left/right, `0x200`/`0x400` side
  left/right, up to `0x20000` top back right). Output channel N takes the Nth set
  bit counting from bit 0, as WAVE defines, so `3F` labels six channels as
  FL FR FC LFE BL BR. Samples are never reordered: put the paths' outputs in that
  order in the configuration.
- The mask must name exactly as many speakers as there are output channels, and
  only bits 0 to 17 are accepted. Convolver also checks that libsndfile accepts
  the map for the chosen format. If either check fails, the render stops before
  it creates an output file or overwrites an existing one.
- A mask of 0 (and any IR file used directly, which has no mask) means unspecified:
  the CLI says so on stderr and writes the plain header, which for `rf64-`
  output is libsndfile's default (below).
- Only `wav-` and `rf64-` formats carry the labels, both in a
  WAVE_FORMAT_EXTENSIBLE header; any other container stops the render before
  the output is created. libsndfile, which writes the files, cannot store
  labels in W64 or FLAC. In CAF and AIFF it can store only Apple's channel
  layouts, whose "surround" speakers are neither WAVE's back nor side
  speakers (FFmpeg reads `3F` written there as 5.1 with side speakers), so
  the labels would change meaning.
- Unlabelled `rf64-` output with more than two channels still gets
  libsndfile's default header, which may declare a mask of its own; use
  `--speaker-map cfg` when the labels matter.
- After writing, the CLI reads the finished header back and fails if the labels
  are not exactly the requested mask, so a sound-file library that cannot write
  them is reported rather than silently ignored.
