<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-26

## Fixed

- Stream (ROBUST-26): `convolver-stream` no longer hangs on macOS when its
  input ends soon after it starts. The pump stopped the control thread by
  shutting the control socket down, which macOS can miss while the thread
  is entering `recv()`, and then waited for that thread for ever. On a
  loaded GitHub macOS runner 25 of 3,600 early exits hung that way;
  `native.stream` `test_partial_frame` did once in CI on 22 December 2026.
  The control thread now waits in `poll()` for the socket and for a pipe
  the pump closes, so it never blocks in `recv()` or `send()`, and the
  same 3,600 exits all ended. A controller that sends requests without
  reading the replies no longer delays the exit either. As before, the
  controller sees the channel close as soon as the stream ends, even while
  a `load` waits on file I/O; the player then exits once that read
  returns. Audio is unchanged.

## Done

- [x] **ROBUST-26 — End the stream player however soon its input ends.**
  22 December 2026, PR #779: the control thread waits on a stop pipe as
  well as the socket, as a missed `shutdown()` left it blocked on macOS
  ([stream pump](../portable/stream_main.cpp)).
