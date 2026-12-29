<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-37

## For contributors

- Tests (TEST-37): `native.response_worker` counts the analyses of two
  compared filters once both are done. It counted as soon as the playing
  filter's was ready, which is also when the other's starts, so on the macOS
  runner of 29 December 2026 the other, a one-sample filter, was finished
  first and the overnight run failed with "in one go: 2". The test still fails
  if the playing filter's analysis is cancelled for the other's or
  the other's is done first. The plug-ins are unchanged.

## Done

- [x] **TEST-37 — Count the Response analyses once both are done.**
  29 December 2026 (#952).
