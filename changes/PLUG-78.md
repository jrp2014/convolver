<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-78

## Changed

- Plug-ins (PLUG-78): A refused file or preset is identified at Choose Filter. Each window keeps the status of its own filter. The host Status parameter still reports the failed load.

## Done

- [x] **PLUG-78 — Show the retained filter’s playback status.** PR #438.

## Decisions: Plug-in behaviour

- **29 November 2026.** The badge beside the filter name describes playback.
  A refused choice belongs beside Choose Filter in the instance that received it.
