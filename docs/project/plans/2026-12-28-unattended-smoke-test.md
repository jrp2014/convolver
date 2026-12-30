<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# An unattended release smoke test

For jrp, who runs the Mac smoke test of every release, and for whoever
builds HOST-31. Written on 28 December 2026 from the record of 1.5.0's
smoke run and the twelve release records before it. jrp chose on
28 December 2026 to try the method on his Mac once and then build it in
steps ([decision](#decisions)).

**In short:** The Mac smoke test of 1.5.0 took 58 minutes and 69 typed answers, and the questions it repeats at every release have found no fault since 1.0.0. Faults came from things seen for the first time in a real host. So scripts do what scripts can measure, a person looks only at what changed, and the script stays `scripts/mac_smoke.sh`.

## What a run costs and what it has found

The 1.5.0 run (extended, 27 December 2026) made 31 automatic checks and
asked 69 questions; all passed or were skipped.

| Kind of answer | Count | A script can measure it |
| --- | --- | --- |
| Sound, saved state and Status in REAPER (eight of them under Rosetta) | 32 | Yes: REAPER's scripting renders, saves, reopens and reads parameters |
| Pictures and sizes of the window | 8 | The capture, yes; the judgement stays with a reader |
| Keys in the Gain box | 8 | Yes, with real key events |
| Sound and state in GarageBand | 7 | Through Apple's own hosting, which GarageBand uses, not GarageBand itself |
| The installer's pages | 1 | No |
| The log, asked twice | 1 | Yes |
| Keyboard-only use, VoiceOver, dragging, placement | 12 | No; skipped in the last three runs |

Across the twelve Mac smoke records from 1.0.0 to 1.5.0, the questions
asked at every release found nothing after the scripted REAPER check found
ROBUST-16. What the runs did find came from four places: a window or view
seen in a real host for the first time, GarageBand hosting the Audio Unit
in another process (AU-22, AU-26, AU-28), keys passing through REAPER
(PLUG-115) and the installer's pages (REL-43). Two tags were abandoned
after signing because of such finds.

## Design

1. **The run asks nothing.** `scripts/mac_smoke.sh` installs as now, then
   drives REAPER with a script instead of questions: one REAPER process
   runs `scripts/reaper/serve.lua`, which does a command at a time for the
   script outside (insert, load, render at a rate, save, reopen, read
   parameters and Status, Undo). Each render is compared with the
   command-line tool's, as `scripts/reaper_check.py` does today.
2. **The window worked from inside a host of the run's own.** The
   installed Audio Unit is made through Apple's hosting in a small host
   (`scripts/smoke/trial_host.m`), in that host's own process, where its
   window can be read and worked without any permission: the views, a
   dropped filter, keys in the Gain box, a list at each rate. The same
   unit is also made out of process, as GarageBand does
   (`tests/au/remote_view.swift`), to see its window come up.
3. **No permission to control other programs.** The run sends no key to
   another program and presses nothing in one, so it needs neither
   Accessibility nor, from macOS 27.3, System & App Protection Override,
   which overrides the system's protections for everything run in
   Terminal. jrp asked for this when the trial first ran on macOS 27.3.1
   (28 December 2026). What it gives up is a click on Convolver's window
   while REAPER or GarageBand hosts it; that stays with the person.
4. **Pictures by script.** The host draws its own window in each state
   (opened, each view, a mismatch, small and large), and the window in
   REAPER is captured by its window number where Terminal may take
   pictures of other programs. Claude reads the pictures and the
   accessibility text against the last release's and reports differences.
5. **A look list.** A change that alters what a host shows carries a
   "Host look" line in its change fragment; the release's list, ten lines
   at most, is all jrp looks at in a host.
6. **Five minutes for what only a person can do,** when the window
   changed: a click and Choose File… in a real host, VoiceOver, and
   listening.
7. **A rehearsal before the tag,** on `main`'s nightly candidate, so that
   a fault is found before signing.

Project rule 4 stays: every release has jrp's Mac smoke through
`scripts/mac_smoke.sh`. What would change, and needs jrp's word when the
step that changes it is proposed: GarageBand itself and the installer's
pages would be looked at when they changed instead of at every release.

## The trial

`scripts/smoke_trial.sh` runs once on jrp's Mac and asks nothing
([host testing](../../develop/host-testing.md#trial-of-an-unattended-run)).
It shows whether each mechanism the design rests on works there:

| What | How the trial tries it |
| --- | --- |
| REAPER does a script's commands and renders at a chosen rate | `serve.lua`, with settings of REAPER's own that name the sound devices, so that it asks nothing on a first start |
| A picture of Convolver's window in REAPER | `screencapture -l` with the number of the window REAPER gains, where Terminal already may take pictures |
| Reading and working the window | `trial_host.m`, from inside its own process: the Show bar, Gain mode, a filter dropped on the window, and what accessibility says of each state |
| Keys in the Gain box | Key events through the host's own event queue: Return, then Escape |
| A configuration list at three rates | Dropped on the window, since only the window keeps a whole list; then the host run at 48, 96 and 44.1 kHz |
| The Audio Unit as GarageBand hosts it | The same host with the unit out of process: the window comes up and is pictured |

Whether an unsigned nightly candidate installs and loads is left to the
first rehearsal, so that the trial installs nothing.

An outside review of the first version (28 December 2026) found that it
could remove a folder in Downloads it had not made, put files that were
not its own in the ZIP when given an existing folder, go on asking a
REAPER that had stopped answering, and that it ran in REAPER's ordinary
settings; an independent review of the fixes found that a filter chosen
in the window changed Convolver's own Recent Filters list, and a second
that a file dialog which opened late could be in a picture and that REAPER
leaves the sound device at the last rate it rendered at. The trial now
keeps the rules in
[what it leaves alone](../../develop/host-testing.md#trial-of-an-unattended-run),
and the unattended run inherits them: a folder of its own making,
settings of REAPER's own with only the installed plug-in in view,
Convolver's own lists and the sound devices' sample rates put back, keys
only to the program in front, a stop without a further command or key when
a host stops answering or a file dialog does not open or stays open, no
picture while a host has another window open, and a ZIP of named files.

jrp's first run of that version (28 December 2026, macOS 27.3.1) stopped
at its permission check, having run nothing: macOS 27.3 no longer offers
ordinary programs its Accessibility list, and what the trial asked for
is there called System & App Protection Override. jrp asked for a way
that does not override the system's protections for Terminal. The trial
now uses no such permission (design, 2 and 3): the rules about keys and
file dialogs went with the keys, the trial itself writes nothing outside
its folder, and a host that gives no answer is stopped and sent nothing
more. `tests/smoke_trial_tests.py` has a case for each rule a stand-in
can show. Its first rehearsal on a Mac runner whose permission to control
other programs had been taken away (run 52403114766) passed 66 checks
and failed one, a fault of the trial's: REAPER, now told which sound
device to use, kept the device's 96 kHz for a project a script had set
to 48 kHz, where before it had opened the device at 48 kHz. The trial now
has REAPER ask the device for the project's rate. The independent review
of that version found that Control-C from a terminal could leave the
sound device at REAPER's rate (the program that copies the output to the
log died first, and a line that could not be printed ended the putting
back); that Convolver stops refreshing a window nobody can see, so that a
covered window would have been read as old text; and that macOS 27 acts
on some keys only in the program in front. All three are fixed, and the
first two have a case in the tests. Found on the way:
REAPER adds its usual plug-in folders to a path it has not yet added them
to, and scans them, unless its `vstfullstate` setting says it has (8192 on
Linux, 32768 on macOS, seen with REAPER 7.86); with new settings on a Mac
it asks whether to choose a sound device before it runs a script, unless
its settings hold a block size and a name for the input and the output
device (`coreaudiobs`, `coreaudioindevnew`, `coreaudiooutdevnew`, read
from REAPER 7.86's own program); and it floats a plug-in's window one
level above its main window.

### What the trial showed

jrp ran it on 28 December 2026 (macOS 27.3.1, Apple silicon, REAPER 7.86,
Convolver 1.5.0, tools from commit 6dcbafa, no permission given to
Terminal). It took one minute after its downloads: 66 checks passed, none
failed, and three were skipped, the pictures of other programs' windows,
since Terminal may not record the screen there. Two rehearsals of the
same commit's method on a macOS 26 runner without the permission to
control other programs (runs 52407919948 and 52410207304) passed all 69,
pictures included.

| Mechanism | On jrp's Mac |
| --- | --- |
| REAPER does a script's commands with settings of its own | Yes. It asked nothing and listed only the installed `Convolver.vst3`. His own settings were not looked at: `-cfgfile` keeps REAPER out of them |
| Renders measured against `bin/convolver` | The 48 kHz echo and the six-output crossover matched to -124 and -120 dB of the peak; silent in a 96 kHz render; the same samples again at 48 kHz and from the reopened project |
| The window read and worked without a permission | Yes, in the trial's own host: three views, a dropped filter, Return and Escape in the Gain box, Gain mode, a list at 48, 96 and 44.1 kHz, 12 pictures and 7 accessibility texts |
| The window in REAPER pictured | Not tried there (no Screen Recording for Terminal); taken on the runner |
| What it leaves alone | Recent Filters put back; the sound output stayed at 48 kHz; REAPER's folder for recordings set inside its own settings (Documents was not looked at there; on the runner no `REAPER Media` appeared); no Audio fault in the 46 new log lines |

What the steps take from it:

- **The host must not come to the front.** Observed: on his Mac it was
  the front program and its window the key window by the time the keys
  were typed (`host.keys.sight`), where on the runner it never was.
  Suspected, not shown: that macOS 27 brings a regular application to
  the front as it starts (nothing was recorded at its start, and a click
  on the window would do the same). It is now an accessory application,
  which is not shown yet to stay behind on macOS 27: on the runner it
  did, and so did the regular one. Step 3's host says with its first
  line whether it is in front, and its first run on his Mac shows that
  and whether macOS 27 then acts on keys sent by way of the window or
  needs them handed straight to the box. The runner needs only the first
  way, and both work there.
- **Two lines from the system, kept as seen.** The host's standard error
  held `sandbox_extension_consume failed: 1 (Operation not permitted)`
  twice, in the run with the unit in process. Both dropped files loaded,
  and the cause was not looked for.
- **The host does not play.** It starts the unit and pulls no sound, so
  the window says "Waiting for host" where a playing host has it say
  what plays or why it is silent (the 44.1 kHz filter at 48 kHz, the list
  at 44.1 kHz). Step 3's host renders blocks, so that Status, the meters
  and the mismatch texts are the ones a person sees.
- **Pictures by the host itself are enough to review.** They show the
  window as drawn, in his dark appearance and at his display's scale,
  with no permission. They carried no background of their own, so light
  text read wrongly in a viewer that puts white behind it; the host now
  draws the window's background first.
- **REAPER's Undo after a parameter set by a script** is not a check:
  REAPER added no step for it there, and on the runner it offered the
  step of the preset loaded before. Undo of what a person does in the
  window stays with the person, since a script cannot do that in
  REAPER's window without the permission.
- **Two faults of Convolver, filed on 29 December 2026:** at 560 by 420
  points the plot's lowest axis label is cut off (`host-size-small.png`;
  PLUG-134). Seen while the trial was built, on the Mac runner and not in
  his run: the shipped `first-use-formats.vstpreset` loads in REAPER as its
  first entry only, where the changelog calls it the whole list as a preset
  (`convolver-preset` writes one entry; only a list given to the window
  is kept whole; PLUG-135).

## What step 2 hands to a script

`scripts/smoke/reaper_part.py` runs REAPER as the trial did, once for each
of three parts of `scripts/mac_smoke.sh`. Once its answers stand for a
person's, the smoke test asks only the questions it leaves; until then it
asks them all and records both:

| Part | A script answers | Left for the person, and why |
| --- | --- | --- |
| B | B1 and B1.window: the previous release loads the echo preset, takes Gain −3 dB, renders as the command-line tool does and saves the project | Nothing |
| C | Nothing | The installer's pages: jrp's word is needed before they are looked at only when they change |
| E | E1's three questions (the version from the Convolver log, the render, Gain) and E2 (Auto (Estimated) against `--gain-db auto`; Convolver's Bypass parameter on against the clip itself, and off again against the filtered render) | E3 and its Undo: only Manual chosen in Convolver's window takes over Auto's gain, and Undo of a choice made there is the host's own |
| F | Nothing | The list is chosen with Choose File…, the one click in a real host that the plan keeps for a person, and only the window keeps a whole list |
| H | H.intel (what REAPER says it runs as), H2 for the VST3, and H1 for the Audio Unit, whose filter goes in through the track's saved state | What REAPER would not do by script in that run |

A finding is a check in `smoke-results.tsv` under the question's key.
Once the script's answers stand, `scripts/release/evidence.py` takes a
passed one as the answer, and a question is asked only when its finding
failed or the script could not try. A failed finding is a failed check
in either case, whatever the person answers, so a difference between the
two is looked at before a release.

Part N is the first look list, written by hand until step 4 makes it from
the change fragments: one step for each feature merged since 1.5.0 that
nobody had tried in a real host. Of those, a script checks one today: a
preset of two filters to compare, which REAPER loads, plays and keeps
through a save and a reopening (N.pair). The others are worked in
Convolver's window, so they move to the run's own host in step 3.

### What the rehearsals of step 2 showed

On macOS 26 runners with REAPER 7.86 (29 December 2026), from the
published 1.5.0 to main's 1.6.6 candidates, with no permission to control
other programs. None of it has run on jrp's Mac yet: the next release's
smoke test is its first run there, and every question is asked beside it.

- **The whole smoke test, every question skipped** (run 52426853921). The
  script's findings for parts B and E all passed: the project saved with
  1.5.0, the version, echo and gain after the upgrade, Auto (Estimated)
  and Bypass, and the preset of two filters through a save and a
  reopening. The smoke test asked the questions the script leaves and
  none it had answered. The sound output, set to 96 kHz beforehand, was
  put back after the part that found it there.
- **REAPER's Intel build asks for an administrator when it first starts
  on a Mac.** Observed: under Rosetta neither `reaper_check.py` nor the
  script got an answer, and REAPER's start-up log ended at "Initializing
  ReWire". Shown by `sample` in run 52432964584: its main thread waited
  in `doRewireDeviceInstall`, inside `AuthorizationCopyRights`. REAPER
  7.86's Intel build links its ReWire device into
  `/Library/Application Support/Propellerhead Software/ReWire` at start
  and asks for an administrator when it cannot write there. With that
  folder writable (run 52435581851) it ran the script. A Mac where REAPER
  has run under Rosetta before, as jrp's has in two smoke tests, has the
  link. Where it stalls, the script stops REAPER after 90 seconds and the
  smoke test asks part H's questions.
- **The Audio Unit by script.** REAPER adds `AU: Convolver` by name once
  its list of effects has been shown, which the script does. It takes no
  `.aupreset` by `TrackFX_SetPreset` (run 52432964584: false, and Status
  stayed No filter), so the script puts the preset's property list into
  the track's saved state and has REAPER take that back, as a reopened
  project would. REAPER keeps an Audio Unit's state there as base64: 48
  bytes of its own, the list's length in four bytes, the list as XML, and
  a little more. Status then reads Active, the Audio Unit's word where
  the VST3 writes a sentence. A state of another shape, or one that loads
  no filter, leaves the Audio Unit's questions for the person.
- **Part H under Rosetta** (run 52438346360, twice in the run): REAPER
  says it runs as `OSX64`; the VST3 and the Audio Unit each give the
  version, load from the installed bundle, start at 48 kHz and render the
  echo as the command-line tool does; the VST3 says it is built for
  64-bit x86; and the Audio Unit bypassed gives the clip alone (by the
  bypass check of that day, which the independent review replaced). Before
  that, two runs had no Convolver among REAPER's Audio Units under
  Rosetta (52436546055, 52437353107), and `auval` under Rosetta did not
  find the component for a minute after the Intel installer: those
  rehearsals had left out the restart of `AudioComponentRegistrar` that
  `mac_smoke.sh` does after each installer.
- **What the independent review changed.** The Audio Unit has no Bypass
  parameter of its own, so the first bypass check had compared REAPER's
  switch with itself and could not fail. Bypass is now judged against
  the clip itself, a file from outside REAPER: by Convolver's Bypass
  parameter for the VST3 and by REAPER's bypass of the effect for the
  Audio Unit. The review also asked that the first run on jrp's Mac be
  beside his answers and not in place of them, which is what
  `SCRIPT_STANDS` is for.
- **The whole smoke test in both modes, after the review** (run
  52448851759, one runner for each mode, every question skipped). All 17
  findings of the three parts passed in each, part H's nine inside
  `mac_smoke.sh` under Rosetta with the ReWire folder writable. The
  bypassed renders of the VST3 and of the Audio Unit differed from the
  clip by 0, and the filtered ones differed from it. Beside the person,
  all 67 questions were asked and the script kept a project of its own;
  with its answers standing, 53 were asked, the 14 left out being B1,
  B1.window, E1 and its version and window, E2, H.intel and H1's and
  H2's. The only failed checks were Gatekeeper's two, on candidates that
  are not signed. The sound output, at 96 kHz beforehand, was put back
  after part B, and stood at 48 kHz again when part E began. The cause
  was not shown; the REAPER check of part D, which runs with REAPER's
  ordinary settings at 48 kHz, is the likely one, and it is not new.
- **A rehearsal must feed its answers from a file.** The REAPER that the
  smoke test leaves open for the person inherits the script's input and
  output, and a pipe it holds open kept two runs from ending
  (52426853921, 52444650182) after the smoke test itself had finished.

## What step 3 adds

`scripts/smoke/window_part.py` runs the trial's host,
`scripts/smoke/trial_host.m`, as part W of `scripts/mac_smoke.sh`, once
the new release is installed. The host now plays: it feeds the listening
clip to the unit in blocks of 512 frames on a thread of its own and opens
no sound device, so Status, the meters and a refusal read as they do while
music plays, and it renders the clip through the unit to a file for
comparison with the command-line tool. It also switches between Light and
Dark and opens Technical details.

| What a person did | What the script does in the host of its own |
| --- | --- |
| Read the version in Details | The version from the Convolver log's line for that host, and that the unit was loaded from the installed component |
| Heard the echo and watched the meter | The echo dropped on the window, Status and the levels while it plays, and the render against the command-line tool's |
| Typed in the Gain box (Q4) | −12 and Return, then −3 and Escape, by keys through the host's own event queue; the render at −12 dB against `--gain-db -12`, and at 0 dB again |
| Saw a file refused (the capture in part F) | The 44.1 kHz echo dropped at 48 kHz: the window says it could not load it and what still plays, and the render is still the echo's |
| Sent captures of Response, Speakers, Technical details and the refusal in Dark (M2) | A picture of each, in Light and in Dark, with no filter, small and large, and of the list at 48, 96 and 44.1 kHz: 16 in all |
| Nothing | What accessibility says of eight states, compared with the last release's by `scripts/smoke/window_compare.py` |

No question leaves the smoke test in this step: the questions of the
window are about REAPER and GarageBand, where a click, the host's keys
and Undo are the host's own. A failed finding is a failed check. The
pictures and the text go into `window-look.zip`, and the review of them
is in the
[releasing guide](../../develop/releasing.md#the-window-by-script):
the text is compared with what `tests/smoke/window-text.txt` keeps from
the last release, and the pictures are read.

### What the rehearsals of step 3 showed

On macOS 26 runners (29 December 2026) with main's 1.6.6 candidates and
no permission to control other programs. None of it has run on jrp's Mac
yet.

- **A render block's input block did not reach the unit.** Observed (run
  52466986199): with the unit made by `AUAudioUnit` and rendered through
  its render block with an input block, Convolver's log said "The last
  render it refused had no input connected" and the window showed Audio
  fault. The unit is a version 2 component, which Apple's bridge wraps;
  where in the bridge or in the host's use of it the input was lost was
  not shown. The host now does what the Audio Unit's own tests do: it
  makes the unit with `AVAudioUnit`, sets a render callback on its
  input and calls `AudioUnitRender`, and no block was refused (run
  52468359072).
- **Every finding passed** in that run, in 34 seconds: the four renders
  differed from the command-line tool's by 4.1e-08 at most, −124 dB of
  the peak,
  Return and Escape worked by the first way with the host not in front,
  and the refusal read "Could not load “echo-44100-stereo/filter.cfg”.
  Still playing “echo-48000-stereo/filter.cfg”."
- **The whole smoke test with part W** (run 52469331901, every question
  skipped): 78 findings of the window passed and were counted in one
  check, all 67 questions were asked, the 17 findings of step 2 passed
  as before, and the only failed checks were Gatekeeper's two on
  candidates that are not signed. It took under three minutes
  unanswered.
- **A window opens at the size its last user left.** Observed: 560 by
  578 points on a runner where no host had shown the window, 560 by 584
  after the smoke test's REAPER parts, and 1489 by 988 on jrp's Mac in
  the trial. Pictures are compared from release to release, so the
  script now sets 560 by 580 before the first one. (The size it leaves
  is kept beside the host's own log since the review, not with the
  person's settings.)
- **The large size is as large as the screen allows:** 1400 by 900 was
  asked for and the runner's screen gave 1400 by 642 and 648; jrp's gave
  1400 by 900 in the trial.
- **Two runs of the window on one Mac say the same,** once what changes
  at every run is left out (runs 52472100657 and 52473718359: the smoke
  test's run against a second one straight after it; 80 findings passed
  in each). Two things had to be left out that the first comparison
  showed. The host cut a long text at 400 characters, which fell inside
  Technical details' figures and would fall elsewhere on a Mac with
  longer folder names; it now keeps 4,000. And in one second run the
  window carried Convolver's notice that it had run late, on a runner
  that was busy: the comparison leaves that notice and every scroll bar
  out, and names the states that showed the notice. The text of the
  first of those runs is what `tests/smoke/window-text.txt` starts with.
- **What the independent review changed.** Four findings could not
  fail: sound was judged by a pattern that took "silence;" for a level,
  and Technical details, the sizes, Light and Dark and the Show bar by
  the fact that a command had been sent. Each now judges what the window
  then was, and the script's last finding says that it reached its end:
  the smoke test counts the window as looked at only with that finding
  and a clean exit, where before two passes and a crash had counted. The
  review also found that an interruption while the host closed could
  leave Convolver's own lists changed, and that the host's lines in the
  Convolver log would have satisfied part J's check that a host wrote
  there. The host is now given a Convolver log of its own
  (`CONVOLVER_LOG`), and Convolver keeps its lists and the Response
  view's choices beside its log: none of the person's is read or
  written, the window opens as a new installation's does, and the unit's
  own log is searched for Audio fault. The comparison no longer leaves
  out the FFT backend, the processor or a run with no blocks measured,
  and keeps nothing from a run that ended early. A rehearsal of these
  changes (run 52481392954, the whole smoke test on a macOS 26 runner):
  89 findings passed and the script reached its end; the unit wrote its
  log and its Recent Filters list in the work folder; neither the
  Convolver log that part J collects nor the runner's own held a line of
  this host; and a second run straight after said the same in all eight
  states. The text kept in `tests/smoke/window-text.txt` is that run's.
- **Seen in the pictures and the text, not judged here:** with the list
  at 44.1 kHz, where the window says no entry fits, the plot at 560 by
  580 points is a strip some 40 points high with "Largest cut" written
  over an axis label, and "Reloads when … changes." is shortened in its
  middle (`window-list-44100.png`, run 52472100657). The picture beside
  Status is named "selected" to accessibility, and the one in a refusal
  "error". The triangle that opens Technical details has no name in the
  text the host reads, and its caption stands beside it as text of its
  own; whether VoiceOver reads it so was not tried.

## What step 4 adds

- **A Host look section in a change fragment.** A change that alters what
  a plug-in host shows, and that no script or test shows in a real host,
  says what a person should see once: one journey, starting with its TODO
  ID and ending with the question the tester answers, in plain text.
  `scripts/fold_changes.py --check`, which the Git hook runs, refuses an
  entry the smoke test could not ask.
- **One page for the release.** Folding gathers the entries, in the order
  their pull requests merged, on
  [what to look at in a host](../host-look.md). The release-notes pull
  request puts the common journeys first and keeps the list to ten
  entries; the pull request that records the published version takes out
  what the tag held ([releasing](../../develop/releasing.md#the-look-list)).
- **Part L of the smoke test.** `scripts/mac_smoke.sh` fetches that page
  from the commit under test and, in the window and extended runs, asks
  each entry straight after part N, with REAPER as it stands. Answers are
  recorded as L1, L2 and so on with the entry's own words, which is how
  the evidence shows them.
- **What does not change.** Part N keeps its eight steps for what merged
  before the list existed, and every other question is asked as before.
  The design's aim, that the look list is all jrp looks at in a host,
  needs the scripts of steps 2 and 3 to have passed on his Mac and his
  word; this step only gives new changes their place.

## What step 5 adds

- **The evidence record reads what the scripts wrote.**
  `scripts/release/evidence.py` sets every finding of the script in REAPER
  beside the tester's answer to the same question and names the ones that
  differ, which is what jrp reads before the script's answers may stand;
  it reports the window by script with the review left to write, and
  lists the look list's answers with the entries that leave the page
  ([drafting the release evidence](../../develop/releasing.md#drafting-the-release-evidence)).
  A window part that left no pictures, and a look list that was not asked
  in a run that should have asked it, are missing evidence.
- **A rehearsal on a CI Mac.** `scripts/smoke/rehearsal.py` runs
  `mac_smoke.sh` itself, unchanged, on a CI run's unsigned Mac packages
  with stand-ins for the tester and for signing, and judges what it
  recorded. The candidates workflow runs it every night that tests
  `main`, without REAPER since step 6 (jrp first chose REAPER every
  night, then kept the night to the window alone), and when started by
  hand with `rehearse_smoke`, where `reaper` installs REAPER
  ([rehearsal on a CI Mac](../../develop/host-testing.md#rehearsal-on-a-ci-mac)).
  A release-notes pull request names the rehearsal that passed on what
  the tag will hold.
- **What does not change.** The production gate asks what it asked: the
  smoke test on the signed files, with the tester's answers, and a
  rehearsal is no evidence. `mac_smoke.sh` is as it was, and every
  question is still asked.

### What the rehearsals of step 5 showed

On macOS 26 runners, 29 December 2026:

- **Pull request 957's packages** (its candidates run 52504854733,
  version 1.6.11), by the method of steps 2 and 3, before that pull
  request merged, since it changes the window the script reads (run
  52516640230): the smoke test reached its end; 45 automatic checks
  passed and the two Gatekeeper checks failed, as they do for unsigned
  packages; every finding of the script in REAPER passed, and so did the
  window's 89. Against the text kept from the last release the window
  differed in eight states, each time by what that pull request means to
  change: the status pictures no longer in the accessibility text, and
  names on the three disclosure triangles.

## What step 6 adds

The Mac packages have a tester; the Linux and Windows packages have
none, so there the scripts stand alone and nothing is asked of anyone.

- **The Linux package's upgrade in REAPER.**
  `scripts/smoke/package_upgrade.py` does what the install guide tells a
  Linux user to do, in a home folder of its own, and has REAPER play each
  step with the scenarios of step 2: the published release copied into
  `~/.vst3` saves a project, the package's bundle takes its place and
  opens it, and the version, the sound against the command-line tool's
  render, Gain, the estimated gain, bypass and a preset of two filters
  are checked as on a Mac.
- **The Windows x64 package's upgrade in REAPER.** The same script and
  scenarios, with the installers a Windows user runs: the published
  release's installer, run without questions, then the package's own
  over it. It installs for the whole machine, so it runs only in GitHub
  Actions. Three things had to change for REAPER on Windows: its
  settings name the "Dummy Audio" device (without a device it asks for
  one and runs no script), its own two VST3 folders are switched off so
  that only the bundle under test is found, and the scripts' answer
  files are replaced in two moves, since Windows does not rename onto a
  file that exists.
- **The window from the installed bundle.** On Linux a program inside
  the bundle draws the window. A new part of `reaper_part.py` has REAPER
  show the window and checks that one such program runs from the
  installed bundle under that REAPER, stays, and ends when the window is
  closed; a picture of the screen is kept for a person.
- **Where it runs.** The candidates workflow plays it on a run's own
  Linux and Windows packages, one job for each, only when a rehearsal
  with REAPER is started by hand, as jrp chose; not at night
  ([the Linux and Windows packages in REAPER](../../develop/host-testing.md#the-linux-and-windows-packages-in-reaper)).
  It is a check by script, not a test in a named host by a person, so
  what the release notes say of Linux and Windows is unchanged.
- **Left out.** The Win32 package and Windows on Arm, REAPER's window on
  Windows (the build's window test covers what it shows), and LV2 in
  REAPER.

### What the runs of step 6 showed

- **In a cloud session, 29 December 2026**, REAPER 7.86 for Linux under
  Xvfb on Ubuntu 24.04 with Qt 6.4.2, from the published 1.4.99 package
  to the published 1.5.0 package: every finding passed (the echo at
  -3 dB against the command-line tool, the version of each from the
  installed bundle, Gain kept, the estimated gain and bypass,
  `convolver-window-qt6` running from the installed bundle and ending
  with the window), except the preset of two filters, which 1.5.0's
  preset tool cannot write and the run rightly counted as a needed
  finding that was skipped. The three REAPER sessions took 20 seconds.
  The picture showed Convolver's window with the echo's name, Active and
  its settings, beside REAPER's own notice of its evaluation licence,
  which stops no script.
- **The Windows script under Wine 9.0 in the same session**, with Python
  3.12 for Windows, REAPER 7.86 for Windows unpacked from its installer,
  and the published 1.4.99 and 1.5.0 Windows x64 plug-ins and tools:
  the same findings passed, each plug-in giving its version from
  `C:\Program Files\Common Files\VST3\Convolver.vst3`, and the preset of
  two filters was skipped for the same reason. Convolver's installers
  were not run there (Wine in that session could not run them), so
  stand-ins copied each published bundle into place; the installers'
  own step first runs on a Windows runner. Wine made no link either, so
  REAPER was shown the folder the bundle is installed in; REAPER finding
  the plug-in through a link, as on a Mac and on Linux, is also first
  tried on a Windows runner.
- **On GitHub's runners, 29 December 2026** (candidates run
  52617887357, started by hand on the step's branch with REAPER; Ubuntu
  24.04 and Windows Server 2025 images, the newest REAPER from its
  download page): both packages went from the published 1.5.0 to the
  run's own 1.6.19 with every finding passing, the preset of two
  filters included, in 12 seconds on Linux and 18 on Windows. On
  Windows Convolver's own installers ran without questions, 1.5.0 and
  then 1.6.19 over it, REAPER unpacked by 7-Zip ran with no sound
  device, and it found the plug-in through the link in its own
  settings folder, each version read from the plug-in's log. On Linux
  `convolver-window-qt6` ran from the installed bundle and ended with
  the window; the picture showed Convolver's window with the echo's
  name, Active, 2 in and 2 out at 48000 Hz and its settings, beside
  REAPER's notice of its evaluation licence. Seen in the picture and
  not judged here: an empty band between the window's top line and its
  Gain row. The Mac rehearsal with REAPER passed in the same run with
  the scripts as this step changed them (17 findings by script in
  REAPER, the window's 89).

## What step 7 adds

The first run of steps 2 to 5 on jrp's Mac was the smoke test of 1.6.19
(29 December 2026). The scripts worked there: all 49 automatic checks
passed, every finding by script in REAPER, and all 89 of the window. The
questions did not: the run recorded all 78 as ok though most were not
tried, and its Convolver log showed that REAPER had run only for the
scripts and that GarageBand had not been opened. The release rested on
the scripts and five steps worked by hand afterwards
([its record](../../archive/reviews/2026-12-29-release-evidence-1.6.19.md)).
Step 7 makes that the form of every release:

- **A short walk.** Eight steps by hand, in the places where the earlier
  records found faults that no script had: the installer's pages, a list
  heard and the window seen in REAPER, keys passing through REAPER to
  the Gain box, the window and the project reopened, and in GarageBand,
  which hosts the Audio Unit in a process of Apple's, the window's first
  size, the echo and bypass, the Gain box and the refusal of a file in
  Downloads. They keep the keys their questions had, so that the release
  evidence and the gate read them as before. The script leaves a REAPER
  project ready for the first of them.
- **The scripts' findings stand** for a person's answers
  (`SCRIPT_STANDS`), as step 2 planned once they had run on jrp's Mac.
- **The Convolver log decides whether a step was worked.** An ok for a
  step in a host is taken only where the log has a line from the release
  under test in that host since the part began; otherwise it is recorded
  as a skip that says "not observed". The version GarageBand loaded and
  the sample rates are read from the log, not asked.
- **Deeper checks by name.** The questions that take longer (VoiceOver,
  keyboard-only use, the window dragged and resized, the Speakers panel,
  lists at other rates, the crossover, Reservoir, Manual after
  Estimated) and part N's steps for the newest features each have a
  name, and are worked only where an entry of the look list names one;
  the extended walk works them all.
- **How "when changed" is decided.** jrp's choice was that a deeper
  check is asked only when its code changed. A rule by source file was
  tried against the last two releases and would have asked everything
  both times: every file of the Mac window, the Audio Unit's view and
  the list loader changed in 1.4.99 to 1.5.0 and again in 1.5.0 to
  1.6.19. So the change itself says it: its fragment's Host look entry
  names the check, which the workflow guide asks of whoever alters what
  a check covers, and the independent review can hold a change to that.
  This is the builder's reading of the choice, not jrp's words, and is
  his to change.
- **What has no passing record is asked once.** The fragment of this
  step puts nine such checks on the look list: the window's layout,
  keyboard-only use and VoiceOver, which no release has passed whole in
  a host, and six of the features new in 1.6.19. Each leaves the list
  when it is answered ok.
- **The method in the evidence and the notes.** Each host test's
  evidence says whether a script, a person or both made it, and the
  release notes say so after each test.

Left out on purpose: measuring the sound from captured system output in
place of asking what was heard, as jrp's report for 1.6.19 did. It needs
a trial on his Mac first and would be a later step.

## Steps

Each is its own pull request, and the questions leave `mac_smoke.sh` only
when the script that replaces them has passed on jrp's Mac.

1. The trial, and its results (done, 28 December 2026).
2. The REAPER scenarios in `mac_smoke.sh` for the questions of parts B,
   E and H that a script can answer (built and rehearsed on Mac
   runners, 29 December 2026). Until the script has run once on jrp's
   Mac and agreed with his answers, every question is asked and the
   results hold both (`SCRIPT_STANDS=no`); that run is the next
   release's smoke test. Letting its answers stand is then a change jrp
   agrees: a question whose finding passed is no longer asked, and one
   that failed or could not run falls back to the person.
3. The window in the run's own host and the pictures, with the review of
   them described in the releasing guide (built and rehearsed on Mac
   runners, 29 December 2026; its first run on jrp's Mac is the next
   release's smoke test). No question leaves the smoke test for it.
4. "Host look" lines in change fragments and the look list (built, 29
   December 2026). The smoke test asks the list beside part N; nothing
   leaves the smoke test for it.
5. The production gate, host-testing guide and `evidence.py` brought into
   line; the rehearsal on a nightly candidate (built and rehearsed on Mac
   runners, 29 December 2026). No question leaves the smoke test for it.
6. The same scenarios for the Linux and Windows packages. The upgrade
   of the Linux x86-64 and the Windows x64 package in REAPER, on Linux
   with Convolver's window from the installed bundle, is built
   (29 December 2026) and is a job of the candidates workflow that runs
   when a rehearsal with REAPER is started by hand; no tester is
   involved, so nothing leaves a smoke test for it.
7. The short walk (built 29 December 2026, after the scripts passed on
   jrp's Mac in the smoke test of 1.6.19): the scripts' findings stand,
   eight steps by hand and the look list at every release, each ok
   checked against the Convolver log, and the deeper checks worked only
   where the look list names one. No step is deleted: the extended
   walk still works them all, asking what no script or log answers
   (four questions, the version GarageBand loaded and three sample
   rates, are now read from the Convolver log in every walk, and
   `CONVOLVER_SMOKE_SCRIPT_STANDS=no` asks what the script answers as
   well). Its first run on jrp's Mac is the next release's smoke test.

## Decisions

- **28 December 2026.** jrp chose "Trial on the Mac, then build it" over a
  smaller step and over leaving the smoke test as it is: one short trial
  run on his Mac, then the unattended run built in steps, each its own
  pull request.
- **28 December 2026.** After the trial's first run on macOS 27.3.1 jrp
  asked for a way that reduces the need to override system protections
  for Terminal: the trial and the unattended run use no permission to
  control other programs.
- **29 December 2026.** Asked whether REAPER's evaluation copy may run
  on the Linux and Windows CI machines by hand only, every night as on
  the Mac, or not at all, jrp chose by hand only: "Start with manual
  rehearsals on Linux and Windows", which avoids "nightly
  evaluation-copy downloads and potential licensing concerns", and
  "Revisit nightly runs once reliability and licensing are
  established." Asked then whether the Mac's rehearsal, which uses the
  same evaluation copy, should be by hand too, he answered "retain
  nightly window-only rehearsals on the Mac": the night's rehearsal
  stays and plays the window alone, and REAPER runs on the Mac, as on
  the other machines, only in a rehearsal started by hand. This
  replaces his "REAPER every night" of earlier that day.
- **29 December 2026.** Shown what the smoke test of 1.6.19 had recorded,
  jrp chose "Short list, deeper when changed" over the deeper checks at
  every release and over keeping every question: "Eight steps and the
  look list at each release. VoiceOver, keyboard use, dragging and the
  like are asked only when their code changed. The scripts' findings in
  REAPER count." In every choice the answers are checked against the
  Convolver log and the release notes say how each host was tested.
