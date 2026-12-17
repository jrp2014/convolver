<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-72

## Changed

- Plug-ins (PERF-72): a project or preset whose Latency differs from the
  one playing prepares its filter once, for the new Latency, instead of
  first for the old one. In the Audio Unit the new Latency also plays and
  is reported as soon as the restore returns, rather than after a second
  preparation. See [Latency and tail](../docs/use/plugin-settings.md#latency-and-tail).

## Done

- [x] **PERF-72 — One preparation for a restore that changes Latency.**
  17 December 2026 ([Latency and tail](../docs/use/plugin-settings.md#latency-and-tail)).
