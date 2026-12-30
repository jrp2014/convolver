<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-31

## For contributors

- Releasing (HOST-31): the Mac release smoke test is now a short walk:
  the scripts, eight steps by hand in the installer, REAPER and
  GarageBand, and the look list. What a script found in REAPER stands
  for a person's answer, and the script leaves a REAPER project ready
  for the first step by hand. An ok for a step in a host is taken only
  where the Convolver log shows that the host ran the release under
  test; otherwise it is recorded as not observed. The version GarageBand
  loaded and the sample rates are read from that log and no longer
  asked. `CONVOLVER_SMOKE=extended` still asks every question that no
  script or log answers (with `CONVOLVER_SMOKE_SCRIPT_STANDS=no`, those
  the script answers too), and the core and window walks are gone. See
  [choose the run](../docs/develop/host-testing.md#choose-the-run).
- Releasing (HOST-31): what takes longer in a host (VoiceOver,
  keyboard-only use, the window dragged and resized, the Speakers panel,
  lists at other rates, the crossover, Reservoir, Manual after
  Estimated, and each feature too new to have passed in a host) is now
  a named deeper check, worked only in a release whose look list names
  it. A change that alters what one covers writes its **Host look**
  entry as `ID: Deeper check NAME: what changed. Question?`. See
  [the deeper checks](../docs/develop/host-testing.md#the-deeper-checks).
- Releasing (HOST-31): the release evidence records how each host test
  was made (`method`: `script`, `hand` or `script-and-hand`), and the
  release notes say "by script", "by hand" or "by script and by hand"
  after each test in place of calling every one "Tested by hand". The
  evidence report lists what was read from the Convolver log and every
  ok that was not taken. See
  [drafting the release evidence](../docs/develop/releasing.md#drafting-the-release-evidence).

## Decisions: Releases

- **29 December 2026.** The Mac smoke test by hand is a short list at
  every release, with the deeper checks only when what they cover
  changed. Shown that the smoke test of 1.6.19 had recorded all 78
  questions as ok though most were not tried, jrp chose "Short list,
  deeper when changed" over the deeper checks at every release and over
  keeping every question: "Eight steps and the look list at each
  release. VoiceOver, keyboard use, dragging and the like are asked only
  when their code changed. The scripts' findings in REAPER count." In
  every choice the answers are checked against the Convolver log and
  the release notes say how each host was tested. GarageBand and the
  installer stay in every release, and the whole list of questions
  stays as the extended walk. How a change says that a deeper check's
  code changed (its Host look entry names the check) and which checks
  are asked once first (those no person has yet answered ok in a host)
  are the builder's reading of that choice, not part of it. See
  [choose the run](../docs/develop/host-testing.md#choose-the-run).

## Host look

- HOST-1: Deeper check window-layout: the window made small, moved to
  the bottom of the screen and resized has not been worked whole in
  REAPER and GarageBand in any release, and its dragging and scrolling
  steps were skipped in 1.5.0. Does the window stay whole, on the screen
  and at the size you gave it, also in a new instance after the host
  restarts?
- HOST-1: Deeper check keyboard: keyboard-only use of the window has no
  passing record in a real host. Does the focus show, reach every
  control and never stick, and does the plot's menu take its keys?
- HOST-1: Deeper check voiceover: VoiceOver has no passing record in a
  real host, and comparing two filters, the blind test and Speakers
  beside Response have added controls since 1.5.0. Does VoiceOver name
  and speak every control?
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
