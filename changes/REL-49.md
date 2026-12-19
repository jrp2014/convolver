<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-49

## For contributors

- Releases (REL-49): `scripts/release/start.py start vX.Y.Z` checks a tag
  (no unfolded fragments, no newer tag, no runs yet), names other tags'
  candidate runs still open, and starts the candidates, the six required
  workflows and the workloads budget; `start.py status vX.Y.Z` shows them in
  one table with the signing approval, and, once a draft exists, checks
  just before Publish that the required runs still passed and every draft
  file has the candidate's SHA-256. Nothing merges to `main` between the
  notes pull request and signing. See
  [publishing](../docs/develop/releasing.md#publishing-an-unsigned-preview).

## Done

- [x] **REL-49 — Start and follow a release's runs with one command.**
  19 December 2026, PR #712
  ([publishing](../docs/develop/releasing.md#publishing-an-unsigned-preview)).
