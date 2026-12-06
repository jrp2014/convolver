<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-72

## For contributors

- Plug-ins (PLUG-72): `HostFilter` keeps its state as one value: what it
  holds (nothing, a failed first load or an accepted filter), how the last
  start left it (playing, kept unsuited or not started) and whether a
  chosen file awaits validation. Its predicates (`plays_suiting()`,
  `kept_unsuited()`, `waits_for_settings()`, `awaiting()`, `waiting()`,
  `failure_shown()`, `failure()`, `shown_failure()`, `failed()`) read that
  value, and a filter kept unsuited or awaiting validation cannot be
  recorded without a filter. The failure records stay apart from it. No
  change in behaviour: the host and adapter tests pass unchanged.

## Done

- [x] **PLUG-72 — `HostFilter`'s state as one value.** 6 December 2026.
