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
2. **The Audio Unit through Apple's hosting.** The installed unit is made
   out of process and its window asked for as GarageBand does
   (`tests/au/remote_view.swift`, `scripts/smoke/au_host.swift`), and
   worked through accessibility.
3. **Pictures by script.** The run captures the window in each state
   (opened, each view, a mismatch, small and large) by its window number.
   Claude reads the pictures and the accessibility text against the last
   release's and reports differences.
4. **A look list.** A change that alters what a host shows carries a
   "Host look" line in its change fragment; the release's list, ten lines
   at most, is all jrp looks at in a host.
5. **Five minutes for what only a person can do,** when the window
   changed: dragging a file in, VoiceOver, and listening.
6. **A rehearsal before the tag,** on `main`'s nightly candidate, so that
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
| REAPER does a script's commands and renders at a chosen rate | `serve.lua`; in REAPER 7.86 on Linux with the 1.5.0 package its 13 checks pass (28 December 2026) |
| A picture of Convolver's window alone | `screencapture -l` with the number of the window REAPER gains |
| Reading and working the window | The system's accessibility: the Show bar, Gain mode, Choose File… and its dialog |
| Real keys in the Gain box | Key events posted to the front program: Return, Escape, a second Escape |
| REAPER's Undo after a choice in the window | Read and taken through REAPER's scripting |
| A configuration list at three rates | Chosen in the window, since only the window keeps a whole list; then rendered at 48, 96 and 44.1 kHz |
| The Audio Unit as GarageBand hosts it | `au_host.swift`: the window, a file from the installed examples and one from Downloads; on a macOS 26 CI machine its 37 checks pass, and the window refuses the file in Downloads in the words GarageBand's users see (28 December 2026, Audio Unit workflow run 52283536559) |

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
picture while a host has another window open, and a ZIP of named files. `tests/smoke_trial_tests.py` has a
case for each on the trial's side; the rule in `window_tool.swift` that
decides which program is in front runs only on a Mac. Found on the way:
REAPER adds its usual plug-in folders to a path it has not yet added them
to, and scans them, unless its `vstfullstate` setting says it has (8192 on
Linux, 32768 on macOS, seen with REAPER 7.86); with new settings on a Mac
it asks whether to choose a sound device before it runs a script, plays
through the default output once that is answered No, and writes nothing
about sound to its settings; and it floats a plug-in's window one level
above its main window.

## Steps

Each is its own pull request, and the questions leave `mac_smoke.sh` only
when the script that replaces them has passed on jrp's Mac.

1. The trial (this pull request), and its results.
2. The REAPER scenarios in `mac_smoke.sh` in place of parts D to F and H's
   questions that a script can answer.
3. The Audio Unit through Apple's hosting and the pictures, with the
   review of them described in the releasing guide.
4. "Host look" lines in change fragments and the look list.
5. The production gate, host-testing guide and `evidence.py` brought into
   line; the rehearsal on a nightly candidate.
6. The same scenarios for the Linux and Windows packages.

## Decisions

- **28 December 2026.** jrp chose "Trial on the Mac, then build it" over a
  smaller step and over leaving the smoke test as it is: one short trial
  run on his Mac, then the unattended run built in steps, each its own
  pull request.
