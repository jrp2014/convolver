<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-25

## For contributors

- Signing (REL-25): `scripts/maintenance/signing_secrets.py` checks and
  sets the eight secrets of the `macos-signing` environment from the Mac
  that holds the exported identities. `check` imports each `.p12` into a
  throwaway keychain with the typed password and names its Developer ID,
  Team ID and expiry, then lists the environment's secrets, reviewers,
  allowed branches and tags, and repository duplicates; `set` sets the
  secrets with `gh secret set` on standard input, only after every file
  passes and you type `yes`. Run without options, each asks for what it
  needs. Tested with fake `security`, `openssl` and `gh` in
  `tests/signing_secrets_tests.py`. See
  [the macOS signing secrets](../scripts/maintenance/README.md#the-macos-signing-secrets).

## Done

- [x] **REL-25 — Check and set the signing secrets from the Mac.** 29
  November 2026, PR #406
  ([the macOS signing secrets](../scripts/maintenance/README.md#the-macos-signing-secrets)).
