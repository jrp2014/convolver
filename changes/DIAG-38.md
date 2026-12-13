<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-38

## For contributors

- Plug-in tests (DIAG-38): the VST3 adapter test of Audacity 4.0.2's order
  for its window's copy now checks that, while a filter chosen before
  playback waits after the copy's start at 44.1 kHz, the note under Mix and
  Bypass's help say nothing of a mismatch, and that the note says the
  filter does not suit the host once playback at the project's rate
  confirms it. With 1.2.19's rule, which called every kept, unsuited filter
  a mismatch, the test fails with the message jrp saw in Audacity on
  13 December 2026; DIAG-34 (pull request #624, after 1.2.19) had already
  fixed the rule.

## Done

- [x] **DIAG-38 — The Mix note while a chosen filter waits for the host.**
  13 December 2026: the contradiction jrp saw on 1.2.19 was the rule
  DIAG-34 had since fixed; a test replaying Audacity's order now covers it
  ([status messages](../docs/use/plugin-status.md)).
