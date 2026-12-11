<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-82

## Changed

- Guides (DOC-82): the plug-in guide is split by task. [How the plug-ins
  behave](../docs/use/plugins.md) keeps the formats, channels, audio and
  older projects and lists the other pages: [loading a
  filter](../docs/use/plugin-filters.md), [settings, latency and
  bypass](../docs/use/plugin-settings.md), [status and the Convolver
  log](../docs/use/plugin-status.md), [notes for particular
  hosts](../docs/use/plugin-hosts.md) and [the LV2
  plug-in](../docs/use/plugin-lv2.md).
- Guides (DOC-82): the [command-line reference](../docs/use/command-line.md)
  keeps rendering, gain, input files, streams and limits; [output formats
  and dither](../docs/use/command-line-formats.md), [inspecting and
  comparing files](../docs/use/command-line-checks.md) and [FFTW plan
  tuning](../docs/use/command-line-fft-tuning.md) have pages of their own.
  On every split page the wording is unchanged apart from its opening
  summary, and each section keeps its heading.

## For contributors

- Repository checks (DOC-82): a tool's options may be described on any
  page of its split reference; `TOOL_GUIDES` in
  `scripts/check_repository.py` lists them all.

## Done

- [x] **DOC-82 — Split the long user reference pages by task.**
  10 December 2026 ([how the plug-ins behave](../docs/use/plugins.md)).
