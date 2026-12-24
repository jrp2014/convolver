<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-27

## For contributors

- VST3 CI (HOST-27): the x64 Windows job opens the x64 build in the 64-bit
  VSTHost 1.58, as the Win32 job does with the 32-bit one, and requires the
  session and a stereo start in that process's Convolver log
  (`tests/vst3/vsthost.ps1 -Architecture x64`). Its archive's SHA-256 is in
  `tests/vst3/vsthost-x64.sha256`. On 23 December 2026 it loaded and
  started at 44.1 kHz in stereo with no exception, after a user's report
  that the 64-bit VSTHost raised one.

## Done

- [x] **HOST-27 — The 64-bit VSTHost in CI.** 23 December 2026, PR #789
  ([VST3 tests](../docs/develop/plugin-testing.md#vst3-tests)).
