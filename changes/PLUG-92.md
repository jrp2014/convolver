<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-92

## For contributors

- Host layer (PLUG-92): one rule for the dry signal, before and after the
  host's settings are known (`dry_signal_rule()` takes the host as
  optional; `dry_signal_before_host()` is gone); the status beside a
  refused request's name follows `host_status_value()`'s one ordering; a
  single filter and a configuration list share one fit check in
  `HostFilter::load()` and one path in `HostFilter::activation()`, so a
  refused list is no longer analysed first. See the
  [implementation map](../docs/develop/architecture.md).

## Done

- [x] **PLUG-92 — Remove the duplicated rules in the host layer.** 11
  December 2026 ([implementation map](../docs/develop/architecture.md)).
