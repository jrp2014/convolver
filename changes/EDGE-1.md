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

- **5 December 2026.** When no entry in the accepted list fits the host
  and the list includes a crossover (a retained filter with unequal input
  and output counts), the plug-in stays silent, even with its bypass on
  or Mix set fully dry. This prevents unfiltered audio reaching crossover
  outputs. Keep the list. Tell the user why bypass is silent and which
  sample rate and channel counts would select an entry.

## Decisions: Identities and file formats

- **5 December 2026.** Extend the existing versioned plug-in state for
  ordered portable filter lists. Retain backward compatibility and the
  existing 64 MiB limit, including the 4 KiB reservation for settings and
  name. The exact wire layout remains to be specified and reviewed before
  implementation. See the [portable filter lists plan](../docs/project/plans/2026-12-05-edge-1-portable-filter-lists.md).
