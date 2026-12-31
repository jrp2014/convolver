<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-43

## For contributors

- Tests (TEST-43): the Linux window tests move the pointer away from a
  control only once the window manager has passed the click on. On 31 December
  2026 a release candidate's test timed out waiting for a click on Bypass.
  With Openbox stopped for 0.4 s as the test clicks, that step failed every
  time with both window programs; the Qt one fails so on `main` too.

## Done

- [x] **TEST-43 — Window tests lose a click when the window manager is
  slow.** 31 December 2026
  ([what is tested](../docs/project/plans/2026-12-22-linux-plugin-window.md)).
