<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-3

## For contributors

- Releases (REL-3): the Mac smoke test captures three windows for the user
  guides into `screenshots/`: the installer's Destination Select (part C),
  Convolver's window in REAPER playing with its Output meters (part F) and
  a file refused for its sample rate (part I), each named after the Mac
  image it replaces. A skipped or refused capture never fails the test. See
  [smoke test for a release](../docs/develop/host-testing.md#smoke-test-for-a-release).

## Decisions: Releases

- **13 December 2026.** The release after 1.2.19 is published with the
  checks still outstanding listed in its notes as not verified, rather than
  held for them. Testers are recruited separately, in this order: an
  independent Windows user following the installation guide from scratch; a
  Windows VST3 user checking the window, keyboard operation and display
  scaling; and a Linux user checking Jalv, Carla and PipeWire with real
  audio hardware; the independent walkthrough would give the most useful new
  evidence. The guides' Mac screenshots are retaken during this candidate's
  smoke test (the REAPER window with the Output section, a refused filter,
  the installer's Destination Select); the GarageBand images stay, and
  photography never holds up a release. The REL-4 posts wait for this
  release and invite Windows and Linux testers. After publication,
  development concentrates on Option E and filter banks; PERF-68 stays
  parked, with no further general restructuring unless a concrete defect
  warrants it. See
  [releasing](../docs/develop/releasing.md#after-publishing-make-it-findable).
