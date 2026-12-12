<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-94

## Fixed

- Plug-ins (PLUG-94): the window points to **Try an Example** with no
  filter loaded only when its Choose Filter menu lists the examples, so a
  build without them no longer names a menu item it lacks; copied
  diagnostics, which cannot see the menu, no longer name it. A Try an
  Example list, which never changes inside the plug-in, is no longer
  watched: Reload and Auto-Reload are dimmed while one plays, the window no
  longer says "Reloads when echo.txt changes.", and it no longer checks
  the example's files every second. Found in two external reviews of
  12 December 2026. See
  [Convolver's window](../docs/use/plugin-window.md#what-the-window-shows).

## For contributors

- Build (PLUG-94): `check` and `convolver_vst3_suite` depend on
  `convolver_try_examples`, which `release.stage` installs as
  `examples/try`; on Linux no bundle copy built it first, so a build of
  only those targets could fail to install.
- Tests (PLUG-94): `native.window_model` checks the note with and without
  examples and that a bundled example is followed as no file; the
  `vst3.editor` tests check that an example has no Reload or watch note.

## Done

- [x] **PLUG-94 — Match Try an Example's hint and Reload to the menu.**
  12 December 2026
  ([Convolver's window](../docs/use/plugin-window.md#what-the-window-shows)).
