<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-56

## For contributors

- The native host lifecycle tests start processors through the same call as
  the adapters. The host tests share message checks, and the Response tests
  reuse the mono filter and invalid-input checks. The exit test uses a
  single smart pointer to release the analysis instance after the library
  closes (ROBUST-56).

## Done

- [x] **ROBUST-56 — Simplify the native host and Response tests.**
  26 December 2026 ([native tests](../docs/develop/testing.md#native-production-tests)).
