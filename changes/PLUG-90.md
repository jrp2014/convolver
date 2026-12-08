<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-90

## For contributors

- Plug-ins (PLUG-90): one instance core for VST3 and the Audio Unit,
  `HostInstance` in `portable/host_instance.hpp`. It holds the filter, the
  playing processor, the host settling and the log lines, and takes the
  steps each adapter wrote out by hand: a start and stop, a request
  installed or refused, faults explained, and a new Latency or Gain mode.
  The adapters keep only their SDK's calls, threads and notifications, so a
  fix to one of those steps lands once. LV2, whose configuration is fixed
  and whose host has its own log, shares the log-line builder only. No
  change to sound, saved state or identities. Small changes in order:
  in the Audio Unit's Latency work, faults found while showing a new bypass
  are now logged after the Latency and Gain-mode lines of the same run, not
  before them, and a new Gain mode announces the status change even when
  its line ran out of memory; a failed Audio Unit state save now writes the fault lines
  queued with it; VST3's deactivation records the stop before it drops the
  processor, and publishes latency and tail after a failed start too.
- Tests (PLUG-90): `native.host_instance` drives the core in the order the
  formats call it: a start and stop, an accepted and a refused request, a
  start that cannot build its processor, and faults explained once. Of
  the formats' own suites, only `vst3.adapter`'s log-race test changed: it
  holds the shared queue's writing step (`HostLines::writing_for_tests`)
  instead of the processor's own. A start that fails with an exception
  other than running out of memory has no case here yet.

## Done

- [x] **PLUG-90 — One instance core for the plug-in formats.** 8 December
  2026, PR #591 ([architecture](../docs/develop/architecture.md#components-and-source-of-truth)).
