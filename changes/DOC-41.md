<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-41

## For contributors

- `TODO.md` records jrp's review of 0.22.17 before the first signed preview
  as new items and extends existing ones: PLUG-75 (an estimate that stops
  before it prepares a long filter), DIAG-18 (`--compare` naming a short
  render beside a level or polarity difference), HOST-17 (five host checks
  drawn from what reverb users report) and DOC-42 (one wet instance on an
  aux bus for a shared room), with PLUG-76 (Choose Filter under the filter's
  facts, messages only when there is something to say) and PLUG-77 (the gap
  under Mix) asked for the same day. PERF-35 and PERF-29 gain the review's
  measurements, what to share and keep private, and their benchmarks
  (PERF-29 also names PERF-43's FFT tables), and EDGE-1 points to HOST-17.
  None blocks the signed preview.

## Done

- [x] **DOC-41 — Record the review of 0.22.17 as TODO items.** 29 November
  2026, PR #419, from jrp's review before the first signed preview.

## Decisions: Plug-in behaviour

- **29 November 2026.** The window puts Choose Filter on its own row
  directly under the filter's facts, aligned with the filter's name, with
  the one-line reload (watch) note beside it, and shows a refusal or warning
  immediately below it, only when the report has something to say; no space
  is reserved for a message and the slot no longer keeps the height of the
  tallest message shown. This replaces the steady window height chosen on 26
  November 2026 (PLUG-52). The filter's name and status keep the full width,
  the labelled filter facts and the host's values stay (decision of 6
  November 2026), and ordinary bypass with a dry signal needs little beyond
  the checked box and Bypassed, while a bypass with silent outputs says so
  (jrp: "That puts the action next to the filter it replaces and keeps it in
  the same place when someone needs to try another file"). See PLUG-76 in
  [TODO](../TODO.md).
