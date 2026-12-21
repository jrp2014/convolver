<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-25

## For contributors

- Stream (ROBUST-25): `scripts/stream_player.py` prints the browser
  address only once the control server's thread has started, inside the
  block that shuts the server down. Before, a Ctrl-C as soon as the address
  appeared could land while the thread started; the server closed under it
  and the thread printed a `ValueError` traceback. `native.stream`
  `test_stop_controller` failed that way on the Intel Mac candidate of the
  21 December 2026 overnight run (incident #754).

## Done

- [x] **ROBUST-25 — Stop the stream player cleanly on an early Ctrl-C.**
  21 December 2026, PR #755: the address is printed after the control
  server starts, so an interrupt once it appears always shuts the server
  down first
  ([stream player](../scripts/stream_player.py)).
