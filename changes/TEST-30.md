<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-30

## For contributors

- `native.stream` (TEST-12, TEST-30): `stream_player.py` looks up every half
  second while it waits for `convolver-stream`, so a Ctrl-C sent to the
  script alone always ends it. Python notes a SIGINT that another thread
  takes, or that comes just before the wait begins, but the wait went on.
  The test had timed out on macOS on 26 December 2026, and again on 27
  December with Ctrl-C blocked in the other threads, which the script no
  longer needs. From a terminal, Ctrl-C also reaches `convolver-stream`,
  which ends, so it was seen only in the test.

## Done

- [x] **TEST-30 — End `stream_player.py` on every Ctrl-C.** 27 December 2026
  ([intermittent failures](../docs/develop/ci.md#intermittent-failures)).
