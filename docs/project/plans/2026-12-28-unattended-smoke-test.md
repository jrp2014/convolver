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
- **For jrp to look at, not filed:** at 560 by 420 points the plot's
  lowest axis label is cut off (`host-size-small.png`). Seen while the
  trial was built, on the Mac runner and not in his run: the shipped
  `first-use-formats.vstpreset` loads in REAPER as its first entry only,
  where the changelog calls it the whole list as a preset
  (`convolver-preset` writes one entry; only a list given to the window
  is kept whole).

## What step 2 hands to a script

`scripts/smoke/reaper_part.py` runs REAPER as the trial did, once for each
of three parts of `scripts/mac_smoke.sh`, and the smoke test asks only the
questions it leaves:

| Part | A script answers | Left for the person, and why |
| --- | --- | --- |
| B | B1 and B1.window: the previous release loads the echo preset, takes Gain −3 dB, renders as the command-line tool does and saves the project | Nothing |
| C | Nothing | The installer's pages: jrp's word is needed before they are looked at only when they change |
| E | E1's three questions (the version from the Convolver log, the render, Gain) and E2 (Auto (Estimated) against `--gain-db auto`; Bypass against the clip alone) | E3 and its Undo: only Manual chosen in Convolver's window takes over Auto's gain, and Undo of a choice made there is the host's own |
| F | Nothing | The list is chosen with Choose File…, the one click in a real host that the plan keeps for a person, and only the window keeps a whole list |
| H | H.intel (what REAPER says it runs as), H2 for the VST3, and H1 for the Audio Unit where REAPER adds one by script | What REAPER would not do by script in that run |

A finding is a check in `smoke-results.tsv` under the question's key, and
`scripts/release/evidence.py` takes a passed one as the answer. A question
is asked when its finding failed or the script could not try, and a
failed finding stays failed whatever the person answers, so a difference
between the two is looked at before a release.

Part N is the first look list, written by hand until step 4 makes it from
the change fragments: one step for each feature merged since 1.5.0 that
nobody had tried in a real host. Of those, a script checks one today: a
preset of two filters to compare, which REAPER loads, plays and keeps
through a save and a reopening (N.pair). The others are worked in
Convolver's window, so they move to the run's own host in step 3.

## Steps

Each is its own pull request, and the questions leave `mac_smoke.sh` only
when the script that replaces them has passed on jrp's Mac.

1. The trial, and its results (done, 28 December 2026).
2. The REAPER scenarios in `mac_smoke.sh` in place of parts B, E and H's
   questions that a script can answer (in progress). A question is asked
   only when the script could not answer it in that run, so that a
   scripted check that fails or cannot run falls back to the person, and
   nothing is taken on trust before it has passed on jrp's Mac.
3. The window in the run's own host and the pictures, with the review of
   them described in the releasing guide.
4. "Host look" lines in change fragments and the look list.
5. The production gate, host-testing guide and `evidence.py` brought into
   line; the rehearsal on a nightly candidate.
6. The same scenarios for the Linux and Windows packages.

## Decisions

- **28 December 2026.** jrp chose "Trial on the Mac, then build it" over a
  smaller step and over leaving the smoke test as it is: one short trial
  run on his Mac, then the unattended run built in steps, each its own
  pull request.
- **28 December 2026.** After the trial's first run on macOS 27.3.1 jrp
  asked for a way that reduces the need to override system protections
  for Terminal: the trial and the unattended run use no permission to
  control other programs.
