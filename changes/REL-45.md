<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-45

## For contributors

- Releases (REL-45): the release's loading-responsiveness qualification
  now also requires each timing run to exit as its records say. A run that
  wrote passing records and then crashed, was stopped by a signal or exited
  with an error no longer qualifies the candidate; the job's error and
  summary name the signal or exit code. A run whose exit matches its
  records (1 for failed, 77 for not qualified or reported only) is
  explained by its records alone. Found by an outside review on
  13 December 2026 with a simulated run that aborted after passing records;
  no published release was affected. See
  [responsiveness qualification](../docs/develop/releasing.md#responsiveness-qualification).

## Done

- [x] **REL-45 — Require a clean exit from each timing run of the
  release's responsiveness qualification.** 13 December 2026
  ([responsiveness qualification](../docs/develop/releasing.md#responsiveness-qualification)).
