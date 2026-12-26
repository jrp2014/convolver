<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-49

## Fixed

- **Status after a refused file** (ROBUST-49): when a kept filter did not suit
  the host, another file was then refused and the host's audio settings were no
  longer known, the Status line at a Mix below 100% said "Load failed, no
  filter plays" where every other view says the plug-in is silent. It now says
  "Silent" too.

## For contributors

- The portable library loses code that could never run and logic written more
  than once (ROBUST-49). The plug-in core no longer handles a filter that
  failed to load and then "plays the dry signal", which cannot happen; the
  refusals about a fractional sample rate, the settings a message names and
  the lines about a loaded filter are each written in one place. The four FFT
  backends share the rule for their scratch buffers, and joining sentences,
  lists, channel counts and minus signs is done by one function each. No other
  message, and no sound or saved file, changes.

## Done

- [x] **ROBUST-49 — Remove dead and repeated code in the portable library.**
  26 December 2026, from the codebase audit of v1.4.82
  ([components](../docs/develop/architecture.md)).
