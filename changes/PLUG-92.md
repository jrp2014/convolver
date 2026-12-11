<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-92

## For contributors

- Host layer (PLUG-92): a single filter and a configuration list share one
  fit check (`fit()`) in `HostFilter::load()` and `HostFilter::activation()`,
  so the two never decide differently, and a list that does not suit the
  host is refused before its entries are analysed; one dry-signal rule,
  `dry_signal_rule()`, takes the host as optional and keeps what holds
  before the host's settings are known (`dry_signal_before_host()` is
  gone). Nothing a user hears, saves or reads changes. See the
  [implementation map](../docs/develop/architecture.md#components-and-source-of-truth).

## Done

- [x] **PLUG-92 — Remove the duplicated rules in the host layer.** 11
  December 2026, PR #607 ([implementation map](../docs/develop/architecture.md#components-and-source-of-truth)).
