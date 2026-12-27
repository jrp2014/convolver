<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-64

## Fixed

- Plug-ins (ROBUST-64): a line written to the Convolver log while the host was
  shutting down could read memory already freed. The log now works until the
  process has ended.
- Audio Unit (ROBUST-64): Status is updated at once when Mix reaches or leaves
  0%, as it already was at 100%.
- LV2 plug-in (ROBUST-64): restoring a project whose saved filter path has the
  wrong type now tells the host so, instead of reporting an unknown error.
- Command line (ROBUST-64): a sound file that cannot be opened is explained in
  the same words as in the plug-ins, and a folder given in its place is named
  as one.
- Packaged guides (ROBUST-64): the PowerShell example that writes a RAW filter
  ([configuration examples](../docs/use/configuration-examples.md)) no longer
  has part of its command turned into a link.
- User guides (ROBUST-64): correct the short names VST3 hosts show for Gain
  mode and Latency, the command line's default latency and its number of modes.

## For contributors

- Core and windows (ROBUST-64): guards against states no user is known to have
  met: Response analysis at sample rates of 20 Hz or below and for a filter
  whose identity is 0, a failed `decode_response()` changing its caller's
  identity, host sample rates outside an integer's range, an export for
  Equalizer APO with no filters, a control destroyed as it takes the focus in
  the Windows editor, and handles left open after a failed start in the Linux
  window program.
- Tooling and workflows (ROBUST-64): validate macOS `Developer ID Application`
  certificates with the `codesigning` policy, end `caffeinate` and REAPER when
  `scripts/reaper_check.py` is interrupted, keep `tests/plugins/ardour_build.py`
  working on Python 3.8, read nested fences, comments and quoted text correctly
  in the repository checks, build everything the `check` target's tests need,
  and stop heavy workflow steps when a run is cancelled.
- Documentation (ROBUST-64): bring the
  [implementation map](../docs/develop/architecture.md),
  [adapter contract](../docs/develop/plugin-contract.md),
  [diagnostics](../docs/develop/plugin-diagnostics.md),
  [plug-in testing](../docs/develop/plugin-testing.md) and
  [history](../docs/project/history.md) up to date with the code.

## Done

- [x] **ROBUST-64 — Fix the faults found by the audit of v1.4.123.** 27 December
  2026, PR #905 ([implementation map](../docs/develop/architecture.md)).
