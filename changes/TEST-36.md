<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-36

## For contributors

- Tests (TEST-36): `fuzz_host_transitions` restores the state Convolver saved,
  as a host does, with the loudness and delay it worked out for a pair of
  filters. It restored the state as first given, so every restore measured
  both filters again, and an overnight input with dozens of restores passed
  the 2-second limit. That input is now a regression input; under the
  sanitizers it takes 0.2 s instead of 6.6
  ([overnight fuzzing](../docs/develop/testing.md#overnight-fuzzing)).

## Done

- [x] **TEST-36 — Restore what was saved in the host transitions fuzzer.**
  28 December 2026
  ([overnight fuzzing](../docs/develop/testing.md#overnight-fuzzing)).
