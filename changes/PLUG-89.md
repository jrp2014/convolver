<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-89

## For contributors

- Plug-in adapters (PLUG-89): VST3's processor reads whether it is active
  from `HostSettling::active()` instead of its own copy; LV2's `closing`
  is folded into `stopping`, and its Latency and Gain mode requests share
  one `WorkerSetting` and one function that asks the worker. The flags
  that stay (LV2's `working` and `fault_report_queued`, the Audio Unit's
  `reset_requested_` and `applied_gain_mode_`) say why in the code, as the
  [PLUG-83 plan](../docs/project/plans/2026-12-06-plug-83-host-state-review.md#plug-89-outcome)
  records. Nothing users hear or see changes.

## Done

- [x] **PLUG-89 — The adapters' own flags against the shared records.**
  7 December 2026: two duplicates merged and two copies of the worker
  request shared; each flag that stays says why; adapter tests unchanged,
  PR #583 ([PLUG-83 plan](../docs/project/plans/2026-12-06-plug-83-host-state-review.md#plug-89-outcome)).
