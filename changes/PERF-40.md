<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-40

## Changed

- Loading (PERF-40): a WAV filter, whether chosen directly or named in a
  `.cfg` or list, is opened twice instead of four times, and a sound file
  given to `--input` or `--compare` twice instead of three times: once to
  read its header and once to decode it. What is read, and what is refused,
  is unchanged.

## For contributors

- Sound files (PERF-40): `inspect_header()` in `portable/sound_files.cpp`
  reads a file's header with one open and one walk over its chunks, and
  gives what `validate_wave()`, `extensible_wave64_float()` and
  `ambisonic_b_format()` each found before; both readers (`io.cpp` and
  `audio_toolbox.cpp`) inspect a file once as they open it. One RIFF chunk
  walker remains, `walk_riff()`, which also serves the writer's check of
  the extensible fields libsndfile wrote (`declared_extensible()`, moved
  from `io.cpp`). `validate_wave()` and `ambisonic_b_format()` remain for
  the tests, built on the inspection. `native.io` now also checks two
  damaged B-format files libsndfile still reads (an RF64 format chunk whose
  size runs past the end of the file, and a WAV whose RIFF size ends before
  its format chunk), whose marking must still keep them from playing as
  true stereo.

## Done

- [x] **PERF-40 — Read each sound file's header once.** 1 December 2026
  ([implementation map](../docs/develop/architecture.md)).
