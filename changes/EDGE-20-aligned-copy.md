<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-20, Save Aligned Copy

## Added

- Plug-ins on macOS and Windows (EDGE-20): **Save Aligned Copy…** in the
  Choose Filter menu writes the trims, delays and polarities set in Speakers
  into a new `.cfg` beside the original, for a player or another project. It
  never replaces a file. **Use the Copy** goes on with it here at the same
  sound: the settings go back to neutral, and Gain stays as loud, in Manual. See
  [take the alignment to another program](../docs/use/line-up-speakers.md#4-take-the-alignment-to-another-program).
- Plug-ins (EDGE-20): a `.cfg` that is such a copy of the filter playing is
  recognised when you choose it later too, so its alignment does not apply
  twice. Where it cannot take over at the same sound, it is refused with what
  to do first.

## Fixed

- VST3 plug-in on Windows (EDGE-20): a file dialog of Convolver's window, such
  as **Choose File…**'s, now closes with the window. When a host closed the
  window under it, the dialog stayed on the screen.

## For contributors

- EDGE-20: `native.aligned_copy` checks the copy's text, that it sounds as the
  settings did, and every refusal; `aligned_copy()` in both windows' tests
  saves and uses one.
