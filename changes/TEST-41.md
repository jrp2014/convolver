<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-41

## For contributors

- Tests (TEST-41): each test of `native.stream` has 45 seconds of its own
  before it prints every thread's stack and stops. All 39 shared them, and
  took as long together on a loaded Mac with sanitizers. The log now names
  each test as it starts.

## Done

- [x] **TEST-41 — A time limit for each stream test.** 30 December 2026, PR #971
  ([testing](../docs/develop/testing.md#native-production-tests)).
