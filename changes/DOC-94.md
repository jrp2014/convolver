<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-94

## Changed

- Guides (DOC-94): plainer user guides, from the same review. The two
  kinds of bypass are told apart (Convolver's own Bypass, and switching the
  effect off in the host), and Gain mode has its own section instead of a
  219-word table cell ([settings](../docs/use/plugin-settings.md#gain-mode));
  the batch example is safe for file names with spaces
  ([command-line reference](../docs/use/command-line.md#file-rendering));
  the PipeWire settings are a table with every value
  ([PipeWire](../docs/use/pipewire.md#settings-in-the-node)); the guides'
  home and the install page link to the releases page; and the website's
  **Get started** puts the first sound in a host before the first command
  line filter. Internal names (the saved "state", `Quantizer`, the CRT
  reader, CPU kernels, `auval` in the window page), test dates, a CI run
  link and links to files a package does not ship are gone from the user
  guides; the example folders' READMEs link their generators in the
  source repository, since packages do not ship them, and name every
  example folder.
- Guides (DOC-94): a table of which settings a host can automate and how
  each change sounds, Bypass and Status included, with when Gain and Mix
  changes land within the host's blocks in each format, checked against
  each format's code ([automation](../docs/use/plugin-settings.md#automation)).

## Done

- [x] **DOC-94 — Make the user guides plainer and keep repository detail out of them.**
  12 December 2026 ([settings](../docs/use/plugin-settings.md#gain-mode),
  [using Convolver](../docs/use/README.md)).
