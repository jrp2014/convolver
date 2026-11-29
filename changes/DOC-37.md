<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-37

## Fixed

- Documentation (DOC-37): step 6 of
  [check a stereo filter in a host](../docs/use/check-a-stereo-filter.md)
  now refuses the 2→6 first-use crossover; the mono echo it named plays on
  each channel of a stereo track since 0.18.29, so it replaced the stereo
  filter instead of being refused. The plug-in guide no longer says that a
  `.vstpreset` opened in the Audio Unit loses its settings (only presets
  `convolver-preset` converts to another format do), describes the Windows
  window's orange status ring and gives the eight filters whose gain
  figures are kept ([plug-ins](../docs/use/plugins.md#settings)); it adds a
  table of which Gain mode suits which filter. The command-line guide says
  that the Mac plug-ins read FLAC IR files, and that the tools in the
  Linux and Windows packages use PFFFT and so cannot tune FFTW plans
  ([FLAC and Ogg](../docs/use/command-line.md#flac-and-ogg),
  [FFTW plan tuning](../docs/use/command-line.md#fftw-plan-tuning)). The
  PipeWire guide lists the `gain_mode` control
  ([PipeWire](../docs/use/pipewire.md#choose-a-filter-for-each-rate)), and
  troubleshooting adds three causes of silence: a fractional host rate, a
  filter whose taps are all too small to play, and a filter with no gain
  figure ([a plug-in plays silence](../docs/use/troubleshooting.md#a-plug-in-plays-silence)).

## Done

- [x] **DOC-37 — Wrong and stale statements in the user guides.**
  29 November 2026, PR #413, from john's documentation review of 0.22.16
  ([plug-ins](../docs/use/plugins.md#settings)).
