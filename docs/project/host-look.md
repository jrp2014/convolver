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

- EDGE-4: In REAPER, with the echo playing, choose Compare With Another Filter
  in Convolver's Choose Filter menu and pick a filter, then Add Filter to
  Compare and pick a third. Below the filter that does not play, press Compare
  with, choose the one picked first, then press Play. Press UI in the plug-in's
  bar for REAPER's own controls, move Filter Slot to another letter and press UI
  again. Did the echo play on until you pressed Play, did each change come
  without a gap, and does the window show the filter you hear?
- EDGE-14, EDGE-26: In REAPER, with the echo playing a stereo sound, choose
  reverb.wav from the release's examples/null-test folder, click Reverb in the
  Show bar and tick Match loudness. Does it play about as loud as with Bypass?
  Drag Width from 0% to 200% and back to As recorded. Does the reverb go from
  the middle to wider than before without a click? Untick Match loudness. Does
  it keep the level you heard and say what Gain is now?
- PLUG-136, EDGE-13: In REAPER, with the echo playing, drop a filter for another
  sample rate on Convolver's window, then make the window lower until it
  says to scroll down for the plot. Can you scroll to the whole plot, with
  its title and all its labels clear of the fades at the edges, and is the
  Latency row whole, with its new box, Report filter's delay?
- EDGE-19: Deeper check folder-steps: Next and Previous beside Choose
  Filter, which step through a folder's filters, are new in 1.6.19 and
  untried in a real host. Does each step play the next filter of the
  folder without a gap?
- EDGE-19: Deeper check left-right-pair: a left and a right file chosen
  together are new in 1.6.19 and untried in a real host. Do the two
  files load as one stereo filter?
- EDGE-19: Deeper check folder-of-rates: Choose Folder of Rates is new
  in 1.6.19 and untried in a real host. Does a folder of one filter at
  several sample rates load as a list, with the entry for the host's
  rate playing?
- EDGE-4: Deeper check before-now: Before and Now, which keep the
  version before beside a filter saved again, are new in 1.6.19 and
  untried in a real host. Do Before and Now appear and switch, and does
  Keep Now keep the new version playing?
- EDGE-20: Deeper check aligned-copy: Save Aligned Copy is new in
  1.6.19 and untried in a real host. Does the copy it saves play as the
  filter did with its trim?
- EDGE-2: Deeper check speakers-beside: Speakers beside Response and
  the input's peak are new in 1.6.19 and untried in a real host. Do
  Speakers and Response stay side by side in a wide window, and does
  the input's peak warn over full scale?
- HOST-1: Deeper check window-layout: the window made small, moved to
  the bottom of the screen and resized has not been worked whole in
  REAPER and GarageBand in any release, and its dragging and scrolling
  steps were skipped in 1.5.0. Does the window stay whole, on the screen
  and at the size you gave it, also in a new instance after the host
  restarts?
