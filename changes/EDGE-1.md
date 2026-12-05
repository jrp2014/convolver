<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-1

## Decisions: Plug-in behaviour

- **5 December 2026.** A plug-in user chooses a filter list once; Convolver
  selects the appropriate filter as the host changes sample rate or channel
  counts, and saves the complete usable list with the project. No new
  user-facing settings or modes. Refuse incomplete or oversized lists as a
  whole with a clear explanation, keeping the previous filter; choosing an
  individual configuration remains an explicit recovery route. Implement
  after 1.0. See the [portable filter lists plan](../docs/project/plans/2026-12-05-edge-1-portable-filter-lists.md).

## Decisions: Identities and file formats

- **5 December 2026.** Extend the existing versioned plug-in state for
  ordered portable filter lists. Retain backward compatibility and the
  existing 64 MiB limit, including the 4 KiB reservation for settings and
  name. The exact wire layout remains to be specified and reviewed before
  implementation. See the [portable filter lists plan](../docs/project/plans/2026-12-05-edge-1-portable-filter-lists.md).
