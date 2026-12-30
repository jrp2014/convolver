<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# What to look at in a host at the next release

[Documentation index](../README.md) · [Status](status.md) · [TODO](../../TODO.md)

For whoever runs the release smoke test, and for anyone whose change alters
what a plug-in host shows. This is the list of what merged since the last
release that a person should see once in a real host. The
[smoke test](../develop/host-testing.md#smoke-test-for-a-release) reads it
from the commit it tests and asks each entry in its part L.

**In short:** a change's own pull request never edits this page. It says
what to look at in a **Host look** section of its
[change fragment](../../changes/README.md#the-form), and folding moves the
entry here. The release-notes pull request brings the list to ten entries
at most, the common journeys first, and the pull request that records
the published version takes out what the tester answered ok
([releasing](../develop/releasing.md#the-look-list)).

## To look at

Each entry starts with its TODO ID and ends with the question the tester
answers ok, fail or skip. It is plain text, as a terminal shows it. An
entry that begins with its ID and `Deeper check NAME:` has the smoke test
work the [deeper check](../develop/host-testing.md#the-deeper-checks) of
that name, with its own steps and questions, in place of asking the entry.

- PLUG-136: In REAPER, with the echo playing, drop a filter for another
  sample rate on Convolver's window, then make the window lower until it
  says to scroll down for the plot. Can you scroll to the whole plot, with
  its title and all its labels clear of the fades at the edges?
- EDGE-4: In REAPER, with the echo playing, choose Compare With Another Filter
  in Convolver's Choose Filter menu and pick a second filter. Then press UI in
  the plug-in's bar for REAPER's own controls, move Filter Slot from A to B and
  back while listening, and press UI again. Did the sound change each time
  without a gap, and does Convolver's window show the filter you hear?
