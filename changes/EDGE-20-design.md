<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-20, design

## For contributors

- Plans (EDGE-20): the Outputs panel has
  [a plan of its own](../docs/project/plans/2026-12-26-outputs-panel.md):
  speaker safety for each control, the signal path, what a change of filter
  does, saving, Linux, tests and steps.

## Decisions: Plug-in behaviour

- **26 December 2026.** In the Outputs panel, Trim only cuts, from −24 to
  0 dB, and no calculated gain counts it, so a trim never makes a speaker
  louder and never moves another. Output settings stay with their output
  number when a filter's routing changes, with a prominent notice, because
  withholding them on a reload could lift a protective mute or attenuation.
  These replace the trim range, the layout rule and the trim's part in
  Clip-safe of 12 December 2026. See
  [speaker safety](../docs/project/plans/2026-12-26-outputs-panel.md#speaker-safety)
  and
  [when the filter changes](../docs/project/plans/2026-12-26-outputs-panel.md#when-the-filter-changes).
- **26 December 2026.** The rest of the Outputs panel's design. A preset or
  undo that holds no output settings leaves the present ones alone, with a
  prominent notice: a protective mute comes before an exact undo. Solo lasts
  until it is cleared or the project reopens, exports included, with a warning
  in every view. **Save Aligned Copy…** is the panel's last step; it never
  overwrites the original or applies an alignment twice. When the copy takes
  over, Gain mode becomes Manual and every loaded filter keeps the gain it was
  playing at, or the change is refused. Output delays are whole samples, and
  EDGE-9 is deferred. See
  [the plan](../docs/project/plans/2026-12-26-outputs-panel.md#jrps-choices).
