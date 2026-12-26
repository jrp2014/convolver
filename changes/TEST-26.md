<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-26

## For contributors

- The Audio Unit tests share the steps they repeated (TEST-26): reading and
  setting a parameter, reading the window's report and the Status value in
  `tests/au/au_host.hpp`; opening the window's view, putting it in an
  off-screen host window and checking its opening size in `au.editor`.
  `au.adapter`'s `render_requires_initialization` is gone, since
  `refused_renders_logged` makes the same check first, and so are a few checks
  that could not fail.

## Done

- [x] **TEST-26 — Remove the repeated steps in the Audio Unit tests.**
  26 December 2026, from the codebase audit of v1.4.82
  ([Audio Unit tests](../docs/develop/plugin-testing.md#audio-unit-tests)).
