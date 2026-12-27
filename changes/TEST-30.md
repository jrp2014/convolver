<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-30

## For contributors

- `native.stream` (TEST-12, TEST-30): `stream_player.py` looks up every half
  second while it waits for `convolver-stream`, so a Ctrl-C sent to the
  script alone ends it even when another thread takes the signal or it
  comes just before the wait begins. Python notes such a SIGINT, but the
  wait went on. The test timed out on macOS on 26 December 2026 for the
  first reason. It did so again on the 27th with Ctrl-C blocked in the
  other threads, most likely for the second: a SIGINT sent at that moment
  hung the script every time on Linux, but the log of the macOS run does
  not show where it waited. The script no longer blocks the signal, and
  the test prints every thread's stack if it times out again. From a
  terminal, Ctrl-C also reaches `convolver-stream`, which ends, so this was
  seen only in the test.

## Done

- [x] **TEST-30 — End `stream_player.py` on every Ctrl-C.** 27 December 2026
  ([intermittent failures](../docs/develop/ci.md#intermittent-failures)).
