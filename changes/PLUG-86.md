<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-86

## For contributors

- Host layer (PLUG-86): the status, the log's wording and the audio side's
  held fault signal now derive from one precedence, `host_status_value()`.
  `HostFaultReport` carries the status and answers `held()` and `waits()`;
  `HostFilter::load()`, `fail_request()`, `fail_activation()` and the new
  `confirm()` hold the playing processor's fault signal themselves, so the
  VST3 and AU adapters no longer do it after each call. `failure()`,
  `shown_failure()` and `rejection()` stay separate records, for the
  reasons the [PLUG-83 plan](../docs/project/plans/2026-12-06-plug-83-host-state-review.md#plug-86-outcome)
  gives. LV2-12 asks whether LV2's status port should gain Mismatch.

## Done

- [x] **PLUG-86 — The status, log and audio side from one derivation.**
  7 December 2026: one precedence drives the status, the log and the held
  fault signal; the calls that change a failure hold the signal, PR #583
  ([PLUG-83 plan](../docs/project/plans/2026-12-06-plug-83-host-state-review.md#plug-86-outcome)).
