<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-71

## Changed

- Guides (DOC-71): the README, the documentation index, the user guides
  and the release notes no longer name the project's internal work items,
  in their words or in their links. They say "GitHub's test machines"
  rather than "CI machines", "a test build" rather than "a candidate",
  "the maintainer's Mac" rather than a name, and describe where the VST3
  plug-in keeps a filter's name without the format's internal term
  ([Convolver's window](../docs/use/plugin-window.md#in-vst3)).

## For contributors

- Checks (DOC-71): the
  [repository checks](../docs/develop/workflow.md#automated-checks) reject
  a TODO ID on a page for users (`README.md`, `docs/README.md` and
  `docs/use/`), including in lower case in a link's anchor. Four headings in contributors' pages that user
  guides link to drop their IDs, and keep their old anchors for older
  links: [backend and wisdom comparison](../docs/develop/fft-measurements.md#backend-and-wisdom-comparison),
  [32-bit Windows](../docs/develop/load-timing.md#32-bit-windows),
  [a host's playback start](../docs/develop/load-timing.md#a-hosts-playback-start)
  and [plug-in comparisons](../docs/develop/plugin-testing.md#plug-in-comparisons).

## Done

- [x] **DOC-71 — Keep internal work-item IDs and project jargon out of the
  user guides.** 4 December 2026, PR #520, from jrp's request to clean them up
  ([writing rules](../docs/develop/documentation.md#writing-rules)).
