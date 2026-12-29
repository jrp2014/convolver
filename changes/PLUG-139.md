<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-139

## For contributors

- Plug-ins (PLUG-139): on macOS the triangles of Technical details, More
  about this filter and Decay times by band carry their names in the
  window's own accessibility tree, which the release smoke test keeps. A
  program outside was already given them, as another program's accessibility
  query on a CI Mac showed (VoiceOver itself was not run): a control's view
  and its cell each have a label, and only the view's was set. See
  [the adapter contract](../docs/develop/plugin-contract.md).

## Done

- [x] **PLUG-139 — The triangles' names in the accessibility list.**
  29 December 2026, PR #957
  ([the adapter contract](../docs/develop/plugin-contract.md)).
