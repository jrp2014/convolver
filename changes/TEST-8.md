<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-8

## Fixed

- Plug-in window on macOS (TEST-8): a problem's explanation keeps the
  box's padding below it instead of running to the box's bottom border,
  as it did with a refused file at 560 by 640.

## For contributors

- Tests (TEST-8): `usable_everywhere` in `au.editor` and `vst3.editor`
  checks, at each size in `tests/native/usable_sizes.hpp` (560 by 640 to
  3440 by 1440, and 420 by 360 forced), through no filter, a filter,
  Bypass, a refusal (one naming a long hyphenated file) and each workspace,
  and on Windows Waiting for host, that Choose Filter, the whole status
  word, Bypass, the workspace bar, the workspace and playback are in the
  window and the problem's notice shows whole or scrolls; on macOS that
  nothing in the notice reaches its box's edge, on Windows that the screen
  shows the status word as it paints it (VST3-52) and that the message box
  shows its last line, as the box itself wraps it. On Windows it checks the
  long refusal, Bypass and each workspace again at 120, 144, 192 and 240
  dpi through the test adapter's `win::test_dpi`. A control counts only
  when it is shown, inside the window and, on macOS, not clipped by a
  scroll view; a hidden playback control fails. The size forced smaller
  checks only Bypass, so on macOS, where the Audio Unit has no Bypass of
  its own, it checks the view's size alone.
