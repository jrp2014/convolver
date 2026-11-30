<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-58

## For contributors

- Documentation (DOC-58): the checks left, TODO and COMPAT-1 use the signed
  0.22.33 as their baseline. The status page's check 6 keeps only the newest
  preview's candidate runs; the earlier ones moved to the
  [archive](../docs/archive/releases/2026-11-30-candidate-runs.md). The macOS
  signing plan is now the maintained
  [macOS signing](../docs/develop/macos-signing.md) guide for setting up and
  renewing the credentials, since signed previews are built from it.

## Done

- [x] **DOC-58 — Superseded records cleared after the signed previews.**
  30 November 2026, PR #457, from jrp's request to clear superseded material
  ([status: checks left](../docs/project/status.md#checks-left-before-publication)).

## Decisions: Releases

- **30 November 2026.** The signed 0.22.33 replaces the published 0.19.21
  as the baseline for the checks left and COMPAT-1's REAPER project: they
  run on its exact files (jrp: "yes"). Results recorded on earlier builds
  stay as records of those builds, and 0.13.2's to 0.22.10's kept files
  stay in COMPAT-1; this supersedes the 28 November choice of 0.19.21,
  which moved to the
  [superseded decisions](../docs/archive/releases/2026-11-20-superseded-decisions.md).
  REL-3's walkthrough already starts with the newest published package.
  See [Status: checks left](../docs/project/status.md#checks-left-before-publication),
  [TODO](../TODO.md#execution-priorities).
