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
- Evidence (ROBUST-1), 12 December 2026, a 4-CPU Linux cloud machine: a
  30-minute campaign of `fuzz_host_transitions` ran 140,971 inputs from
  the four seeds (coverage 5200 to 6101) and the other five targets ran
  600 seconds each (169 thousand to 5.0 million inputs), with no failure.
  `convolver_transition_stress --seconds 30 --seed 7` in a Release build
  made about 4,700 loads at each block size with none refused; callbacks
  took a median 1.2 µs, 99.9th percentile 35 µs at 64 frames and 7.6 and
  236 µs at 512, and the worst at each size 5.7 and 6.8 ms. The worst are
  of the order of the longest callbacks already measured on these machines
  for long filters at full history (8 to 12 ms for 30 seconds,
  [subnormal numbers](../docs/develop/architecture.md#subnormal-numbers)),
  which the test reports but does not judge; HOST-17 part 1 judges them.

## Done

- [x] **ROBUST-1 — Longer fuzz and transition stress.** 12 December 2026
  ([native production tests](../docs/develop/testing.md#native-production-tests),
  [the fuzz guide](../tests/fuzz/README.md)).
