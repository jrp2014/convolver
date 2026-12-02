<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-59

## For contributors

- Host testing (DOC-59): the preview smoke test now says to move aside any
  other Convolver in the other Library folder before the host scans, since
  REAPER loaded a per-user 0.22.27 instead of the 0.22.68 candidate on 2
  December 2026; to answer macOS's microphone question and the host's own
  audio-device, start-up and download screens before the test, and record
  them (jrp); and to listen with the echo and repeat examples on the
  listening clip, which is in the repository and the source archive but not
  the binary package, rather than the identity example. See
  [smoke test for a preview](../docs/develop/host-testing.md#smoke-test-for-a-preview).

## Done

- [x] **DOC-59 — Prepare the host before a preview's smoke test.** 2
  December 2026
  ([smoke test for a preview](../docs/develop/host-testing.md#smoke-test-for-a-preview)).
