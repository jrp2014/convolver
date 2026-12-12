<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-1

## For contributors

- Tests (ROBUST-1): a sixth libFuzzer harness, `fuzz_host_transitions`,
  drives filter changes and the controls around them in any order through
  the layer every plug-in format shares: filters built from the input
  loaded and published while audio plays, restores of the filter that
  plays, callbacks of 1 frame to the block with any input, resets, bypass,
  Gain, Mix, Gain mode, mutes and collections, at every Latency. Every
  callback must succeed, every output sample be finite, and the output be
  exactly silent from a reset until input arrives. Its seeds replay on
  every compiler (`fuzz.replay.host_transitions`), CI's campaigns run it
  with the other five, and inputs it finds go in
  `tests/fuzz/regressions/host_transitions/`. See
  [the fuzz guide](../tests/fuzz/README.md).
- Tests (ROBUST-1): `native.transition_stress` loads filters of 1 tap to
  5 s repeatedly from a control thread while an audio thread plays at 64
  and 512 frames under an allocation guard, changing bypass, Gain, Mix and
  Gain mode and resetting; every output must be finite and within the
  filters' bound, and each block size's callback times are reported. See
  [native production tests](../docs/develop/testing.md#native-production-tests).

## Done

- [x] **ROBUST-1 — Longer fuzz and transition stress.** 12 December 2026
  ([native production tests](../docs/develop/testing.md#native-production-tests),
  [the fuzz guide](../tests/fuzz/README.md)).
