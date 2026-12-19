<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-53

## For contributors

- Scripts and tests (REL-53): every Python text file read or written under
  `scripts/` and `tests/` names UTF-8, so Windows no longer reads release
  notes, manifests and fixtures as cp1252; 329 calls had named no
  encoding. A [repository rule](../docs/develop/workflow.md#automated-checks)
  now refuses a `read_text`, `write_text` or text-mode `open` without one,
  which ruff's `unspecified-encoding` rule cannot do: it is a preview rule
  and sees only `Path` objects it can name. Output read from a subprocess
  keeps the platform's encoding, as the tools write in it.

## Done

- [x] **REL-53 — Name the encoding of every text file the Python reads or
  writes.** 19 December 2026, PR #PRNUM
  ([automated checks](../docs/develop/workflow.md#automated-checks)).
