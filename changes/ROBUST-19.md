<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-19

## Changed

- VST3 (ROBUST-19): a problem line that repeats the last line logged under
  another request number, such as the same refusal or the same restored
  failed load, is left out of the Convolver log, as the Audio Unit already
  did, so a host that retries the same preset does not push the useful
  lines out of Copy diagnostics. The line that says what a request loaded
  is no longer logged when it repeats the last line exactly, which needs
  the same request number; a note under a new number is still logged each
  time.

## For contributors

- Plug-ins (ROBUST-19): log lines are built by the logging call itself,
  from a string or a callable (`detail::log_text()`, `HostLines`), which
  drops a line that cannot be built because memory ran out. The adapters'
  call sites lose most of their own try blocks (VST3's processor from 23 to
  8, the Audio Unit's three sources from 28 to 19, LV2's from 35 to 25), and
  new code cannot forget the guard. VST3 and the Audio Unit queue lines under a leaf lock
  and write them after the control lock is released; CI-87's ordering
  (a call that returns has its own lines in the file) moved with it.
- Tests (ROBUST-19): `native.host_instance` fails every allocation while
  lines are built and queued, and checks that logging returns, drops the
  line and goes on.

## Done

- [x] **ROBUST-19 — One never-throwing log path.** 8 December 2026, PR #591
  ([plug-in diagnostics](../docs/develop/plugin-diagnostics.md#status-and-log)).
