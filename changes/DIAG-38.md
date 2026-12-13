<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-38

## Changed

- Plug-in window (DIAG-38): a problem is no longer shown in green. When an
  Active filter has a message of its own (it plays as silence, its Gain
  mode has no gain for it, or its speaker labels differ from the host's
  bus), the badge shows the orange warning symbol (a filled dot on
  Windows) and the message box is orange. Previously the badge showed a green tick and the box was green.
  See [what the window shows](../docs/use/plugin-window.md#what-the-window-shows).
- Plug-in window (DIAG-38): a filter whose Gain mode has no gain for it
  (its IR values add up beyond the largest float) now explains itself in
  the message box: why it is silent, and in Clip-safe (Static) the gain
  Auto (Estimated) would play, or else to check how the IR files were
  exported. The note under the Gain row now reads "No filtered sound: this
  mode cannot work out a gain from this filter's IR values." in place of
  "Silence: this filter has no figure.", and with no filter loaded it reads
  "Each filter gets its own gain when it loads."
  See [settings](../docs/use/plugin-settings.md#gain-mode).
- Plug-in window (DIAG-38): a refused file's box now gives its cause
  beside the quickest fix, also when the problem is the host's sample rate
  or channels. Once the host's settings have changed since the refusal,
  the box leaves the cause out, since it described the earlier settings,
  and Technical details keep it. On a mono track,
  the fix for a refused file now says "Choose a mono filter for this mono
  track, or put Convolver on a stereo track." (the stereo-track part only
  for a filter that a stereo track takes). A stereo filter kept on a mono
  track now gives "Put Convolver on a stereo track" first in its Fix. It
  used to suggest the host's track or routing settings, which GarageBand
  does not have. See
  [what the window shows](../docs/use/plugin-window.md#what-the-window-shows).
- Plug-in window (DIAG-38): with no filter loaded, the note on where the
  examples are says how to reach them: "For filters to try, click Choose
  Filter and choose Try an Example." On Windows it says to click the arrow
  on Choose Filter, since the button itself opens the file dialog.
- Plug-in window (DIAG-38): the Gain mode tooltip says what each mode
  suits (Auto (Estimated) for reverbs, Clip-safe (Static) for room
  correction and crossovers, but far quieter than music needs on a long
  reverb). It no longer describes how the estimate is computed. The filter
  facts' tooltip names the Host and signal section, which used to be
  called Audio.
- Plug-ins (DIAG-38): the message for a filter whose IRs are all zero or
  too small to play says so in plain words ("every value in its IR files is
  zero, or too small to play"). It now gives the 1.2e-38 threshold in its
  cause, and names an empty or badly scaled export as the usual reason.

## For contributors

- Tests (DIAG-38): `window_warnings` in `tests/native/host_report_tests.cpp`
  covers a silent filter's warning tone and symbol, a filter that plays
  staying green, and the message for a Gain mode with no gain, including
  Clip-safe naming Auto (Estimated). The refusal tests now expect the
  cause in the window, none once the host has changed, and both mono-track
  remedies; `filter_file_tests.cpp` checks a stereo `.cfg` on a mono track.

## Done

- [x] **DIAG-38 — Plain, complete window messages for a new user.** An
  outside walkthrough of the plug-in window, checked against the code. 13
  December 2026, PR #654
  ([Convolver's window](../docs/use/plugin-window.md#what-the-window-shows)).
