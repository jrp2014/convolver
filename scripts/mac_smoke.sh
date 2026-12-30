#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Guided smoke test of a signed release candidate on a Mac, including the window checks
# (docs/develop/releasing.md#production-gates),
# on the files each installer installed:
#   VST3 and Audio Unit on Apple silicon (REAPER, GarageBand), and
#   VST3 and Audio Unit from the Intel package under Rosetta (REAPER),
# plus a project saved with the previous release reopened, and a
# configuration list that follows the host's sample rate.
# See docs/develop/host-testing.md#smoke-test-for-a-release; HOST-15
# replaced the per-release scripts kept outside the repository with this one.
#
# Finish each host before changing installer. The test filters are
# the packaged echo (each sound back 3 times, 0.3 s apart: a falling
# staircase on the meter) and repeat (each sound back once, 0.25 s later:
# a double hit), so a switch between them is clear by ear and on the meter.
# In parts B, E and H a script first does in REAPER what the questions ask
# for (scripts/smoke/reaper_part.py, HOST-31): REAPER starts by itself with
# settings of its own, and each finding is recorded as a check under the
# question's key. A question whose finding passed is not asked; one whose
# finding failed, or that the script could not try, is (SCRIPT_STANDS below).
# Automatic checks print PASS or FAIL; manual steps pause and ask what you
# saw, in Convolver's window: the badge beside the filter's name (Active,
# Mismatch, Load failed), the facts under it, and Technical details; the
# host's Status parameter line is the Status: line of Copy Diagnostics.
# smoke-results.tsv records each check and answer for evidence.py, which drafts
# the release evidence from it; the transcript, smoke-log.txt, and the
# session's Convolver log go beside it.
#
# Playback has an answer of its own, since a host's release evidence rests
# on it; the version and the sample rate are read from what the plug-in
# wrote in the Convolver log while the step was worked. An ok for a step in
# a host counts only where that log shows the plug-in ran there (in_host
# below). What else a step shows shares one answer.
#
# Usage:  bash mac_smoke.sh FOLDER RUN_ID [PREVIOUS]
# RUN_ID is the "Plug-in distribution candidates" run (release.yml) on the
# tag. Given RUN_ID and an empty FOLDER, the script downloads the two signed
# Mac candidates (as `gh run download RUN_ID -n candidate-macos-arm64
# -n candidate-macos-x86_64` would). PREVIOUS is the published release whose
# project part B saves; by default the latest published release.
#
# Order: (A) automatic receipt and Gatekeeper checks; (B) the
# previous release, installed by its own installer, saves a REAPER project;
# (C) the new Apple silicon installer over it;
# (D) REAPER under load; (E) the old project reopened; (F) Convolver's
# window in REAPER by hand, with a list that follows the host's rate;
# (N) the deeper checks of what is newest, where one is due;
# (L) the look list of the commit under test, one question an entry;
# (G) GarageBand; (H) the Intel installer and REAPER under Rosetta;
# (J) restoration and the Convolver log. The former I questions keep their
# IDs inside F.
#
# Two walks (jrp, 29 December 2026). The default, short, is the eight steps
# by hand that every release gets: the installer (C1); in REAPER a list
# chosen and heard (F1), the Gain box's keys (Q4) and the window and the
# project reopened; in GarageBand the unit added (G1), the echo heard and
# bypassed (G2), the Gain box's keys (Q4) and the refusal of a file in
# Downloads (G3). Then the look list. A deeper check (DEEPER below: VoiceOver,
# keyboard-only use, the window dragged and resized, the Speakers panel,
# lists at other rates, the crossover, Reservoir, Manual after Estimated,
# and each feature too new to have passed in a host) is asked only where an
# entry of the look list names it. CONVOLVER_SMOKE=extended asks them all,
# adds two plain D runs and takes the five optional guide captures into
# FOLDER/screenshots.
#
# Every installer installs for you only, in ~/Library, which needs no
# password (HOST-19). Hosts would also load a copy installed for all users
# in /Library, so before parts B and H the script looks there too and
# removes any copy with its uninstaller: the one step that asks for your
# password, after a line naming what it removes.
LOG_FAILED=0
say() {
  printf '%s\n' "$*" || LOG_FAILED=1
  printf '%s\n' "$*" >>"$LOG" || LOG_FAILED=1
}
run() {
  say "\$ $*"
  "$@" 2>&1 | tee -a "$LOG"
  local pipeline_status=("${PIPESTATUS[@]}")
  # A lost transcript must fail the session, never prevent restoration.
  if [ "${pipeline_status[1]}" -ne 0 ]; then LOG_FAILED=1; fi
  return "${pipeline_status[0]}"
}
pause() {
  printf '\n>>> %s\n    Press Return when done. ' "$1"
  read -r _ || exit 1
}
# One tab-separated line of smoke-results.tsv: a kind (fact, file, check or
# answer), its key, and what was found. Lines are only added, so an
# interrupted session keeps its answers and lacks only the last line,
# "finished". A line that cannot be written stops the session, with
# restoration still handled by the exit trap.
record() {
  local tab=$'\t' field line=""
  for field in "$@"; do
    field=${field//[$'\t\r\n']/ }
    line="$line${line:+$tab}$field"
  done
  printf '%s\n' "$line" >>"$RESULTS" || exit 1
}
# Whether a script's passed finding stands for its question (HOST-31).
# "yes": a question whose finding passed is not asked (jrp, 29 December
# 2026, after the scripts' findings passed on his Mac in the smoke test of
# 1.6.19). "no", through CONVOLVER_SMOKE_SCRIPT_STANDS, asks every question
# as well and records the finding beside the answer, to compare the two.
SCRIPT_STANDS=${CONVOLVER_SMOKE_SCRIPT_STANDS:-yes}
# The questions a script answered in this run, each between spaces: "ask"
# passes over them, and "observe" over a step whose every question has an
# answer. It stays empty while SCRIPT_STANDS is "no".
SCRIPTED=" "
# The question whose ok was last refused for want of a line in the Convolver log.
UNSEEN_SAID=""
scripted_answer() {
  case "$SCRIPTED" in *" $1 "*) return 0 ;; esac
  return 1
}
# Whether any of these questions is still for the person.
unanswered() {
  local key
  for key in "$@"; do
    scripted_answer "$key" || return 0
  done
  return 1
}
# The time as the Convolver log writes it: local, to the second. A host
# opened from the Dock writes in the system's time zone, so a TZ this shell
# was given is set aside for the script and for the REAPER it starts.
unset TZ
log_time() { date '+%Y-%m-%d %H:%M:%S'; }
# The host a part's steps are worked in and the Convolver that runs there
# (HOST-31). An ok for a step in a host counts only where the Convolver log
# has a line that this Convolver wrote from inside that host since the part
# began: the smoke test of 1.6.19 recorded ok for 78 questions, most of them
# never tried, and its Convolver log showed that REAPER had run only for the
# scripts and GarageBand not at all. IN_HOST is REAPER, GarageBand or empty
# (the installer needs no host). HOST_SINCE is when the part began or, later,
# when a script last used the host, whose own REAPER writes the same lines:
# a script's REAPER has quit by then, and a person needs longer than the
# rest of that second to do anything, so only later lines count.
IN_HOST=""
IN_VERSION=""
HOST_SINCE=""
in_host() {
  IN_HOST=$1
  IN_VERSION=${2:-}
  HOST_SINCE=$(log_time)
}
script_used_host() { HOST_SINCE=$(log_time); }
# The lines Convolver IN_VERSION wrote in the Convolver log from inside
# IN_HOST after HOST_SINCE. GarageBand runs an Audio Unit in a process of
# Apple's, which the log names in its place.
host_lines() {
  collect_log 2>/dev/null | awk -v version="$IN_VERSION" -v revision="${COMMIT:-}" -v since="$HOST_SINCE" -v host="$IN_HOST" '
    $3 != "Convolver" || ($1 " " $2) <= since { next }
    $4 != version && $4 != version "+g" substr(revision, 1, 12) { next }
    host == "REAPER" && / (VST3|Audio Unit) #[0-9]+ in REAPER \(process [0-9]+\): / { print; next }
    host == "GarageBand" && / Audio Unit #[0-9]+ in [^(]+ \(process [0-9]+\): / && !/ in (REAPER|auval[A-Za-z]*) \(process / { print }
  '
}
host_seen() { [ -n "$(host_lines | head -n 1)" ]; }
# Such a line that also matches the pattern: what the log says in place of a question.
host_logged() { host_lines | grep -E -m 1 -- "$1"; }
# The person's answer to a question, or nothing.
answer_of() { awk -F'\t' -v key="$1" '$1 == "answer" && $2 == key { print $3 }' "$RESULTS"; }
# A fact read from the Convolver log in place of a question, once the step
# it belongs to was answered ok (a step not worked left nothing to read).
from_log() {
  local key=$1 name=$2 pattern=$3 step=$4
  if [ "$(answer_of "$step")" = ok ]; then
    check "$key" "$name" host_logged "$pattern"
  else
    skipped "$key" "$name" "$step was not answered ok"
  fi
}
ask() {
  local key=$1 question=$2 answer result note unseen=""
  if scripted_answer "$key"; then return 0; fi
  printf '\n??? %s. %s\n' "$key" "$question"
  while :; do
    printf '    ok, fail or skip (o, f, s), then any details: '
    read -r answer || exit 1
    read -r result note <<<"$answer"
    case "${result%[,.:;]}" in
      [Oo]|[Oo][Kk]) result=ok ;;
      [Ff]|[Ff][Aa][Ii][Ll]) result=fail ;;
      [Ss]|[Ss][Kk][Ii][Pp]) result=skip ;;
      *) echo "    Start with ok, fail or skip."; continue ;;
    esac
    if [ "$result" = ok ] && [ -n "$IN_HOST" ] && ! host_seen; then
      unseen="the Convolver log has no line from Convolver $IN_VERSION in $IN_HOST since $HOST_SINCE"
      if [ -z "$UNSEEN_SAID" ] || [ "$UNSEEN_SAID" != "$key" ]; then
        UNSEEN_SAID=$key
        say "    Not taken as ok: $unseen, so nothing shows that the step was worked there. Work it in $IN_HOST and answer again, or answer skip."
        continue
      fi
      # Said twice: recorded as what it is, a step nobody was seen to work.
      result=skip
      note="not observed: answered ok, but $unseen${note:+. $note}"
    fi
    break
  done
  printf 'MANUAL: %s. %s\n' "$key" "$question" >>"$LOG" || LOG_FAILED=1
  say "  -> $result${note:+ $note}"
  record answer "$key" "$result" "$question" "$note"
}
# One step: what to do, then each KEY and question it answers.
observe() {
  local step=$1 keys=() index
  shift
  for ((index = 1; index <= $#; index += 2)); do keys+=("${!index}"); done
  if ! unanswered ${keys[@]+"${keys[@]}"}; then
    say "Answered by script: ${keys[*]}"
    return 0
  fi
  printf '\n>>> %s\n' "$step"
  while [ "$#" -gt 0 ]; do
    ask "$1" "$2"
    shift 2
  done
}
# The deeper checks: what a real host shows of one part of Convolver, beyond
# the eight steps every release gets (HOST-31; jrp, 29 December 2026). The
# extended walk asks them all. The short walk asks one only where an entry
# of the look list of the commit under test names it, which is how a change
# says that it altered what the check covers: such an entry reads
# "ID: Deeper check NAME: what changed. The question?", and it stays on the
# list until the check has passed in a real host.
DEEPER="manual-undo list-rates crossover reservoir window-layout keyboard speakers voiceover folder-steps left-right-pair folder-of-rates compare blind-test before-now aligned-copy speakers-beside"
# The deeper checks this run asks, each between spaces, and the entries of
# the look list that named one, as lines of its number and the name.
DUE=" "
LOOK_DEEPER=""
deeper() {
  [ "$MODE" != extended ] || return 0
  case "$DUE" in *" $1 "*) return 0 ;; esac
  return 1
}
# The questions of a deeper check, in both hosts.
deeper_keys() {
  case "$1" in
    manual-undo) echo "E3 E3.undo" ;;
    list-rates) echo "F2 F2.window F3 I1 I2 I3 F4" ;;
    crossover) echo "F5" ;;
    reservoir) echo "F6 G4" ;;
    window-layout) echo "REAPER.Q1/Q2 REAPER.Q3 REAPER.Q6/Q7 REAPER.Q7.restart REAPER.M2 GarageBand.Q1/Q2 GarageBand.Q3 GarageBand.Q6/Q7 GarageBand.Q7.restart" ;;
    keyboard) echo "REAPER.Q5 REAPER.Q8 GarageBand.Q5 GarageBand.Q8" ;;
    speakers) echo "REAPER.Q9 REAPER.Q9.sound REAPER.Q9.protect REAPER.Q9.reopen GarageBand.Q9 GarageBand.Q9.sound" ;;
    voiceover) echo "REAPER.M1 GarageBand.M1" ;;
    folder-steps) echo "N1" ;;
    left-right-pair) echo "N2" ;;
    folder-of-rates) echo "N3" ;;
    compare) echo "N4" ;;
    blind-test) echo "N5" ;;
    before-now) echo "N6" ;;
    aligned-copy) echo "N7" ;;
    speakers-beside) echo "N8" ;;
  esac
}
# The deeper check an entry of the look list names, or nothing.
deeper_named() {
  local name
  name=$(printf '%s\n' "$1" | sed -n 's/^[A-Z][A-Z0-9]*-[0-9][0-9]*\(, [A-Z][A-Z0-9]*-[0-9][0-9]*\)*: Deeper check \([a-z][a-z-]*\): .*/\2/p')
  [ -n "$name" ] || return 0
  case " $DEEPER " in *" $name "*) printf '%s\n' "$name" ;; esac
}
# Keep both Escapes together. Switching to Terminal between them moves focus.
gain_checks() {
  local host=$1
  if [ "$host" = REAPER ]; then
    printf 'Leave Send all keyboard input to plug-in off.\n'
  else
    printf 'Turn bypass off and loop the clip, so that Echo plays.\n'
  fi
  observe "While Echo loops, replace Gain with -12 and press Return. Before moving focus, watch the slider and listen. Then Clear Peaks on Speakers or Outputs." \
    "$host.Q4.return" "Did the slider move to -12 and the echo get quieter immediately on Return?"
  local escape="Replace Gain with -3 and press Escape once. Check the box and slider."
  if [ "$host" = REAPER ]; then
    escape="$escape Without moving focus, press Escape again. Reopen the FX chain if it closed."
  fi
  observe "$escape" \
    "$host.Q4.escape" "Did the first Escape restore -12 in the box, leaving the slider at -12 and the window open?"
  if [ "$host" = REAPER ]; then
    ask "$host.Q4.second" "Did the second Escape close the FX chain with Gain still at -12 on reopening?"
    # Closing can put "Close FX chain" at the top of the project's Undo history.
    observe "Keep the FX chain open. Confirm Gain is -12 (use Return if needed). Note the latest entry in REAPER's Undo history, then set -3 with Return. Undo once only if the slider moved to -3 and the latest entry is a new Edit FX parameter for this Convolver. Otherwise skip and note the entry." \
      "$host.Q4.undo" "Did project Undo restore both the Gain box and slider to -12? Note the entry name."
  fi
  observe "Set Gain to -12 with Return if needed. Replace it with -3 and, without Return, click the window's close button. Reopen it." \
    "$host.Q4.close" "Do the Gain box and slider both show -3 or both show -12? Note which."
  if [ "$host" = GarageBand ]; then
    printf 'Leave GarageBand project Undo alone. It can remove the whole insert.\n'
  fi
}
# EDGE-20: adjust the stereo track's two outputs, then leave them as found.
outputs_checks() {
  local host=$1
  observe "Play Echo and choose Show > Speakers (Outputs if no speaker has a name). Tick Solo on the second row, then press Clear Solo. Click the first row. Under Adjust, set Trim to -12 and Delay to 20 ms, each with Return. Resize the window if the host allows it." \
    "$host.Q9" "Rows, level bars, Mute, Solo and Adjust all whole, lined up and easy to read? Did a click or Return always do what you expected?" \
    "$host.Q9.sound" "With Solo, sound on the second channel only? After the trim, the first channel 12 dB lower at once, without a click or gap?"
  # GarageBand can bypass the Audio Unit without telling it.
  if [ "$host" = REAPER ]; then
    observe "Tick Never play unfiltered sound, then tick Bypass at the top of the window. Listen, then untick Bypass." \
      "$host.Q9.protect" "Silence while bypassed, and the echo back afterwards?"
    observe "Save the project as $WORK/outputs.rpp, close it, open it again and play." \
      "$host.Q9.reopen" "First row still at -12.0 dB and 20 ms, Never play unfiltered sound still ticked, and the first channel still lower?"
    printf 'Untick Never play unfiltered sound (it asks first). '
  fi
  printf 'Press Reset All Alignment and confirm.\n'
}
# Use the stereo track and the refusal already on screen in REAPER.
# GarageBand needs a wrong-rate file as well as the separate Downloads test.
window_checks() {
  local host=$1 wrong=$2 settings=""
  if deeper window-layout || deeper keyboard || deeper voiceover; then
    settings=yes
    say "Window check: $host. Note your Keyboard navigation and Show scroll bars settings before changing them."
  fi
  if deeper window-layout; then
    # In REAPER the refusal is on screen already where the list's rates were just worked.
    if [ "$host" = GarageBand ] || ! deeper list-rates; then
      printf 'Turn bypass off, play, check the layout, then choose %s while the echo plays.\n' "$wrong"
    fi
    observe "Check the refusal below Show. Turn Keyboard navigation on. Tab to Choose Filter and load Try an Example > Echo without the mouse. Loop the clip." \
      "$host.Q1/Q2" "Nothing clipped or confusing? Refused file, still playing and remedy clear? Echo uninterrupted, frame, Show and Gain steady, focus still on Choose Filter?"
    observe "Set Show scroll bars to When scrolling. Move the window near the screen bottom. Select Details, expand Technical details and scroll down." \
      "$host.Q3" "Stayed on screen? Obvious there was more to scroll? Log reachable and About these figures complete?"
  fi
  gain_checks "$host"
  if deeper keyboard; then
    observe "Stop. Show Response. From Gain, Tab around then Shift-Tab. Repeat with Keyboard navigation off (System Settings > Keyboard), then put it back as it was. Test Space on Technical details and Copy Diagnostics in Details, Bypass twice (VST3), Choose Filter (Escape) and the Gain slider." \
      "$host.Q5" "Focus visible, scrolled into view and never stuck, on and off? With navigation off, text and plot reachable? Buttons worked without starting playback, slider passed Space to host?"
  fi
  if deeper window-layout; then
    observe "On Response resize wide, then small. Close and reopen at a size you recognise. Skip if the host prevents resizing." \
      "$host.Q6/Q7" "Text readable, controls reachable, plot used the room? Reopened at your size?"
  fi
  if deeper keyboard; then
    observe "Play Echo. Response > View > Frequency. Tab to Plot options, open with Space, use arrows and Return to toggle Show Cursor. Reopen with Return and dismiss with Escape. Stop." \
      "$host.Q8" "Did the menu get the keys, with playback and layout undisturbed?"
  fi
  if deeper speakers; then
    outputs_checks "$host"
  fi
  if deeper voiceover; then
    observe "With VoiceOver (Command-F5), move from the filter name to Latency with Control-Option-Right on Response, Speakers and Reverb. Open Plot options with Control-Option-Space, explore Smoothing with arrows, then check unavailable items in Routing. Return to Frequency and try Copy Data. With the echo playing, Choose File... > $wrong (a filter for another sample rate, which Convolver refuses), then Copy Diagnostics in Details." \
      "$host.M1" "Every control named, with View, legend, plot and finding, and each speaker's Mute and Solo and the box that adjusts it? Menu button, ticks and disabled items spoken? Data copied? Refusal announced once without moving focus? Diagnostics copied? Note any omission."
  fi
  [ -z "$settings" ] || printf 'Restore VoiceOver, Keyboard navigation and Show scroll bars.\n'
}
window_reopen() {
  deeper window-layout || return 0
  observe "Quit $1 without saving and open it again. Start a new project$([ "$1" = REAPER ] && echo ' at 48 kHz') and insert Convolver." \
    "$1.Q7.restart" "Did this fresh instance remember the size across host restart?"
  if [ "$1" = REAPER ]; then
    observe "In Dark, load Echo at 48 kHz. Save window captures (Command-Shift-4, Space, click) of Response, Speakers, expanded Technical details and the refusal of $WORK/echo-44100-stereo/filter.cfg, and send them with the log. Restore Appearance and REAPER's dark mode preference." \
      "REAPER.M2" "All text easy to read and every colour right?"
  fi
}
# Part N, inside F: the deeper checks of what is newest, the common
# journeys first (HOST-31). Each has a name of its own, so that an entry
# of the look list can ask for one until it has passed in a real host:
# stepping through a folder, a left and a right file, a folder of rates
# (EDGE-19), two filters compared, the blind test and a file before and
# after an edit (EDGE-4), Save Aligned Copy (EDGE-20), and
# Speakers beside Response with the input's peak (EDGE-2).
NEWEST="folder-steps left-right-pair folder-of-rates compare blind-test before-now aligned-copy speakers-beside"
new_checks() {
  local name any=""
  for name in $NEWEST; do
    if deeper "$name"; then any=yes; fi
  done
  [ -n "$any" ] || return 0
  say ""
  say "== N. The newest features, in a host (about a minute each)"
  printf 'Each step needs the clip looping on a track with Convolver on it: put %s on the track if it has no clip.\n' "$WORK/transients-48000-stereo.wav"
  if deeper folder-steps; then
    observe "Put $WORK/transients-48000-stereo.wav on the track if it has no clip, and loop it. In Convolver's window, Choose File... > $NEW/steps/1 echo.wav. Click the Next arrow beside Choose Filter twice, then Previous once." \
      N1 "The double hit after the first Next, the staircase after the second and the double hit after Previous, each step without a gap, and the line under the name saying where you are in steps and that 1 was skipped (hold the pointer over that: the 44.1 kHz file)?"
  fi
  if deeper left-right-pair; then
    observe "Choose File..., select both $NEW/pair/Echo L.wav and Echo R.wav (Command-click the second) and open them." \
      N2 "The name Echo (L + R).wav, the staircase on the left meter and the double hit on the right?"
  fi
  if deeper folder-of-rates; then
    observe "Open the Choose Filter menu and choose Choose Folder of Rates... > $NEW/rates. Then Show > Details." \
      N3 "The staircase on both meters, the line under the name saying 48000 Hz, 1 of 2 rates, and Rates in this list with a line for each file?"
  fi
  if deeper compare; then
    observe "Choose File... > $WORK/echo-48000-stereo/filter.cfg. Open the Choose Filter menu and choose Compare With Another Filter... > $ARM/examples/repeat-48000-stereo/filter.cfg. Click Play B, then Play A, then press Space twice (each press switches to the other filter)." \
      N4 "B the double hit and A the staircase, each switch at once with no gap or click, also by Space with the clip playing on, Playing marked on the one you hear, and the line under the pair saying how much lower one plays?"
  elif deeper blind-test; then
    printf 'Choose File... > %s. Open the Choose Filter menu and choose Compare With Another Filter... > %s.\n' "$WORK/echo-48000-stereo/filter.cfg" "$ARM/examples/repeat-48000-stereo/filter.cfg"
  fi
  if deeper blind-test; then
    observe "Click Start Blind Test. Use Play 2 and Play 1, click I Prefer This One, then Again, click I Prefer This One once more, then Reveal. Then open the Choose Filter menu and choose Remove B." \
      N5 "During the test: the names hidden and half a second of silence before each round? After Reveal: a line saying which you preferred? After Remove B: the staircase playing on at the same level?"
  fi
  if deeper before-now; then
    pause "In the Choose Filter menu, make sure Auto-Reload While Window Is Open is ticked. Choose File... > $NEW/edited.wav and keep the clip looping (staircase). This script then saves another filter into that file."
    # Whole at once, as a program that saves a file replaces it.
    run cp "$ARM/examples/repeat-48000-stereo/impulse.wav" "$NEW/edited-next.wav" && run mv "$NEW/edited-next.wav" "$NEW/edited.wav"
    observe "Watch the window for a few seconds. Click the one that is not playing, then the other, then Keep Now." \
      N6 "Before and Now appeared within a few seconds, each with its file's time, Now playing the double hit and Before the staircase, and the double hit plays on after Keep Now?"
  fi
  if deeper aligned-copy; then
    observe "Put Auto-Reload While Window Is Open back as it was, if you ticked it for the last step. Choose File... > $WORK/echo-48000-stereo/filter.cfg. Show > Speakers, click the first row and under Adjust set Trim to -6. Open the Choose Filter menu and choose Save Aligned Copy..., keep the folder it offers, name the copy echo aligned.cfg and choose Use the Copy." \
      N7 "The first speaker still 6 dB lower on its meter after a short fade, with its Trim back at 0?"
    run ls -l "$WORK/echo-48000-stereo"
  fi
  if deeper speakers-beside; then
    observe "Show > Response, make the window wider than about 1,100 points and tick Speakers beside Response at the end of the Show bar. Set Gain to -20 first, then select the clip in REAPER, press F2 and set its Volume to +20 dB (or raise the clip's own volume by 20 dB another way), and play. Afterwards set the clip's Volume back to 0 dB, Gain to 0 and press Clear Peaks, and untick Speakers beside Response if it was not ticked before." \
      N8 "Speakers in a column to the right of the plot, with the bar offering Response, Reverb and Details? With the clip 20 dB up: the Input peak line orange after a warning sign, over full scale? After Clear Peaks at 0 dB: no warning?"
  fi
}
# Part L, after N: the look list (HOST-31, step 4). A change that alters
# what a host shows says in its change fragment what a person should see
# once in a real host; folding gathers those entries in
# docs/project/host-look.md, and this asks each one as it stands in the
# commit under test. REAPER is still open from part N.
look_entries() {
  # One entry a line, without its "- ": it goes on through lines indented by
  # two spaces or more, as the fold's check of the page reads it (its tests
  # hold the two to each other). Status 3: the page has no such section.
  awk '
    /^## / { inside = ($0 == "## To look at"); if (inside) found = 1; next }
    !inside { next }
    /^- / { if (entry != "") print entry; entry = substr($0, 3); next }
    /^   *[^ ]/ && entry != "" { sub(/^ +/, ""); entry = entry " " $0; next }
    { if (entry != "") print entry; entry = "" }
    END { if (entry != "") print entry; exit found ? 0 : 3 }
  ' "$1"
}
look_checks() {
  local entries entry count number=0 name
  say ""
  say "== L. The look list: what merged since $PREVIOUS and asks for a look in a real host"
  if [ -z "$LOOK_LIST" ] || [ "$LOOK_ENTRIES" = unread ]; then
    skipped L.list "Look list" "docs/project/host-look.md could not be read from $COMMIT: read it there and look at each entry by hand"
    return 0
  fi
  entries=$LOOK_ENTRIES
  if [ -z "$entries" ]; then
    say "Nothing to look at: no change since the last release asked for a look in a host."
    record fact look_list 0
    return 0
  fi
  count=$(printf '%s\n' "$entries" | wc -l | tr -d ' ')
  record fact look_list "$count"
  say "$count to look at, about a minute each, in REAPER as it stands, with the clip looping."
  [ "$count" -le 10 ] || say "That is more than the ten the releasing guide keeps the list to."
  # The answers come from the terminal, so the entries are read from elsewhere.
  while IFS= read -r entry <&3; do
    number=$((number + 1))
    name=$(deeper_named "$entry")
    if [ -n "$name" ]; then
      # Asked in its own steps, in each host: its answer follows part G.
      say "L$number is the deeper check $name, worked in its own steps: $entry"
      LOOK_DEEPER="$LOOK_DEEPER$number $name
"
      continue
    fi
    ask "L$number" "$entry"
  done 3<<<"$entries"
}
# What each deeper check that an entry named came to, as that entry's
# answer: ok only when every question of the check was answered ok. One
# skip is the step's own: GarageBand does not let its window be resized, and
# Q6/Q7 says to skip then (G1.size has GarageBand's side of it).
look_deeper_answers() {
  local number name key result answers entry all
  [ -n "$LOOK_DEEPER" ] || return 0
  while read -r number name; do
    [ -n "$number" ] || continue
    all=ok
    answers=""
    for key in $(deeper_keys "$name"); do
      result=$(answer_of "$key")
      result=${result:-not asked}
      answers="$answers${answers:+, }$key $result"
      if [ "$key" = GarageBand.Q6/Q7 ] && [ "$result" = skip ]; then continue; fi
      case "$result" in
        ok) ;;
        fail) all=fail ;;
        *) [ "$all" = fail ] || all=skip ;;
      esac
    done
    entry=$(printf '%s\n' "$LOOK_ENTRIES" | sed -n "${number}p")
    printf 'MANUAL: L%s. %s\n' "$number" "$entry" >>"$LOG" || LOG_FAILED=1
    say "  -> $all, by its deeper check $name: $answers"
    record answer "L$number" "$all" "$entry" "by its deeper check $name: $answers"
  done <<<"$LOOK_DEEPER"
}
# Screenshots for the user guides (jrp, 13 December 2026): macOS's own
# window capture, saved in FOLDER/screenshots. Never a gate: a capture
# that is cancelled or refused is logged and the test goes on.
shot() {
  [ "$MODE" = extended ] || return 0
  local file="$SHOTS/$1.png"
  pause "Screenshot for the guides ($1): $2 Then press Return here, and click that window (Esc skips). If macOS asks to let Terminal record the screen, allow it and take this one again by hand with Command-Shift-4, Space and a click, and send it with the log."
  mkdir -p "$SHOTS" && rm -f "$file" && screencapture -i -W -o "$file" 2>>"$LOG"
  if [ -s "$file" ]; then say "SCREENSHOT: $file"; else say "SCREENSHOT skipped: $1"; fi
}
rate_steps() {
  printf 'set REAPER to %s Hz (File > Project settings: tick Project sample rate and choose %s; Preferences > Audio > Device: Request sample rate %s, then Apply)' "$1" "$1" "$1"
}
check() {
  local key=$1 name=$2 result=pass
  shift 2
  say "\$ $*"
  if "$@" >>"$LOG" 2>&1; then
    PASSED=$((PASSED + 1))
    say "PASS  $name"
  else
    result=fail
    FAILED=$((FAILED + 1))
    FAILURES="$FAILURES
  $name"
    say "FAIL  $name (details above in $LOG)"
  fi
  record check "$key" "$result" "$name" "${ACTUAL_VERSION:-}"
}
skipped() {
  say "SKIP  $1: $2 ($3)"
  record check "$1" skip "$2" "$3"
}
# One part of scripts/smoke/reaper_part.py: REAPER, started with settings
# of its own, does what a question would have the person do, and the
# script compares the sound, the settings and the Convolver log. Each
# finding is recorded as an automatic check under its key. While
# SCRIPT_STANDS is "no" every question is asked as well; with "yes" a
# question whose key passed is not asked. A part that cannot run records a
# skip, and a finding that fails is counted: either way the question is
# asked. Only a whole line "KEY<TAB>pass|fail|skip<TAB>detail" with a plain
# key counts.
scripted() {
  local part=$1 version=$2 package=$3 folder="$WORK/script-$1" line key result detail tab=$'\t'
  shift 3
  if [ -z "$SCENARIOS" ] || [ ! -x "$REAPER_APP" ]; then
    case "$part" in
      ready) say "No script for this part (not fetched, or no REAPER): the next step says how to make its project." ;;
      *) say "No script for this part (not fetched, or no REAPER): its questions are asked." ;;
    esac
    return 0
  fi
  say "REAPER now starts by itself with settings of its own, works for a minute and quits: leave it alone."
  say "\$ reaper_part.py $part --package $package --folder $folder --version $version $*"
  /usr/bin/python3 "$SCENARIOS" "$part" --package "$package" --folder "$folder" --version "$version" \
    ${WINDOW_TOOL:+--window-tool "$WINDOW_TOOL"} "$@" >>"$LOG" 2>&1 ||
    say "reaper_part.py $part ended with status $?: what it left is asked or done by hand."
  # Its REAPER wrote the Convolver log as a person's would.
  script_used_host
  [ -f "$folder/results.tsv" ] || return 0
  while IFS= read -r line; do
    case "$line" in *"$tab"*"$tab"*) ;; *) continue ;; esac
    key=${line%%"$tab"*}
    line=${line#*"$tab"}
    result=${line%%"$tab"*}
    detail=${line#*"$tab"}
    case "$key" in ""|*[!A-Za-z0-9.-]*) continue ;; esac
    case "$key" in script.*) key="script.$part.${key#script.}" ;; esac
    case "$result" in
      pass)
        PASSED=$((PASSED + 1))
        if [ "$SCRIPT_STANDS" = yes ]; then
          SCRIPTED="$SCRIPTED$key "
          say "PASS  $key, by script"
        else
          case "$key" in
            script.*|N.pair) say "PASS  $key, by script" ;;
            *) say "PASS  $key, by script (its question is asked as well)" ;;
          esac
        fi
        ;;
      fail)
        FAILED=$((FAILED + 1))
        FAILURES="$FAILURES
  $key, by script"
        say "FAIL  $key, by script: $detail"
        ;;
      skip) say "SKIP  $key, by script: $detail" ;;
      *) continue ;;
    esac
    record check "$key" "$result" "REAPER by script: $key" "$detail"
  done <"$folder/results.tsv"
}
# scripts/smoke/window_part.py: the installed Audio Unit in a host of the
# smoke test's own (scripts/smoke/trial_host.m), which works Convolver's
# window from inside its own process, with no permission, plays a clip
# through it and draws each state into a picture (HOST-31, step 3). The
# unit there keeps a Convolver log and lists of its own in the work folder,
# so the person's are not written and part J's log holds no line of it. A
# finding that failed, or that could not be tried, is a check of its own;
# the rest are counted in one, window.look, which passes only when the
# script reached its end. It takes no question's place.
window_by_script() {
  local folder="$WORK/window-look" line key result detail tab=$'\t' passes=0 skips=0 finished=no attempt status
  say ""
  say "== W. Convolver's window in the smoke test's own host (about a minute, nothing to do)"
  # No earlier run's is here (keep_earlier), so the last line names this
  # file as one to send only when this run made it.
  if [ -z "$WINDOW_PART" ]; then
    skipped window.look "Window by script" "its script was not fetched or its host did not compile"
    return 0
  fi
  say "A small window named Convolver trial host now opens by itself, changes for about a minute and closes."
  say "Leave it in sight and do not click in it. It opens no sound device, so nothing is heard."
  WINDOW_FAILS=0
  for attempt in 1 2; do
    say "\$ window_part.py --package $ARM --folder $folder --version $VERSION --host-tool $TRIAL_HOST"
    status=0
    /usr/bin/python3 "$WINDOW_PART" --package "$ARM" --folder "$folder" --version "$VERSION" \
      --host-tool "$TRIAL_HOST" --zip "$DIR/window-look.zip" >>"$LOG" 2>&1 || status=$?
    [ "$status" -eq 0 ] || say "window_part.py ended with status $status."
    # A window nobody can see is not read, and a release then has no pictures: once more.
    if [ "$attempt" = 2 ] || ! grep -q "^window\.out-of-sight$tab" "$folder/results.tsv" 2>/dev/null; then break; fi
    # What the first try found wrong is not lost with it.
    window_failures "$folder/results.tsv" .first-try
    pause "That window was out of sight, so nothing was read from it. Take this Terminal window out of full screen, stay on its desktop and keep the screen unlocked. The window then opens once more."
    folder="$WORK/window-look-again"
    rm -f "$DIR/window-look.zip"
  done
  if [ ! -f "$folder/results.tsv" ]; then
    skipped window.look "Window by script" "it wrote no findings (status $status)"
    return 0
  fi
  window_failures "$folder/results.tsv" ""
  while IFS= read -r line; do
    case "$line" in *"$tab"*"$tab"*) ;; *) continue ;; esac
    key=${line%%"$tab"*}
    line=${line#*"$tab"}
    result=${line%%"$tab"*}
    detail=${line#*"$tab"}
    case "$key" in window.*) ;; *) continue ;; esac
    case "$key" in *[!A-Za-z0-9.-]*) continue ;; esac
    case "$result" in
      pass)
        passes=$((passes + 1))
        [ "$key" != window.finished ] || finished=yes
        ;;
      skip)
        skips=$((skips + 1))
        say "SKIP  $key, by script: $detail"
        record check "$key" skip "Window by script: $key" "$detail"
        ;;
    esac
  done <"$folder/results.tsv"
  # The window counts as looked at only when the script reached its end: its
  # last finding says so, and a script that stopped part-way has none.
  if [ "$WINDOW_FAILS" -gt 0 ]; then
    :
  elif [ "$finished" = yes ] && [ "$status" -eq 0 ]; then
    PASSED=$((PASSED + 1))
    say "PASS  window.look, by script: $passes findings"
    record check window.look pass "Window by script" "$passes findings passed, and the script reached its end"
  elif [ "$skips" -gt 0 ] && [ "$status" -eq 0 ]; then
    skipped window.look "Window by script" "it did not reach its end, for the reason skipped above; $passes findings passed before that"
  else
    FAILED=$((FAILED + 1))
    FAILURES="$FAILURES
  window.look, by script"
    say "FAIL  window.look, by script: the script did not finish cleanly (status $status; reached its end: $finished); $passes findings passed. Its output is in $LOG."
    record check window.look fail "Window by script" "the script did not finish cleanly (status $status; reached its end: $finished); $passes findings passed"
  fi
  if [ -f "$DIR/window-look.zip" ]; then
    say "The window's pictures, and what accessibility says of each, are in $DIR/window-look.zip."
  else
    say "The window's pictures were not put in $DIR/window-look.zip; they are in $folder."
  fi
}
# The failed findings in a results file of window_part.py become failed
# checks, each under its key with SUFFIX added. Counts them in WINDOW_FAILS.
window_failures() {
  local line key detail tab=$'\t'
  [ -f "$1" ] || return 0
  while IFS= read -r line; do
    case "$line" in window.*"$tab"fail"$tab"*) ;; *) continue ;; esac
    key=${line%%"$tab"*}
    case "$key" in *[!A-Za-z0-9.-]*) continue ;; esac
    detail=${line#*"$tab"fail"$tab"}
    key="$key$2"
    WINDOW_FAILS=$((WINDOW_FAILS + 1))
    FAILED=$((FAILED + 1))
    FAILURES="$FAILURES
  $key, by script"
    say "FAIL  $key, by script: $detail"
    record check "$key" fail "Window by script: $key" "$detail"
  done <"$1"
}
installed() {
  local ACTUAL_VERSION
  ACTUAL_VERSION=$(version_of "$3")
  check "$1" "$2" test "$ACTUAL_VERSION" = "$4"
}
version_of() { defaults read "$1/Contents/Info.plist" CFBundleShortVersionString 2>/dev/null || echo none; }
# gh puts each candidate in its own folder. A manual download may be flat.
receipt() {
  local path found=
  for path in "$DIR/$1" "$DIR"/*/"$1"; do
    [ -f "$path" ] && [ "${path%/*}" != "$WORK" ] || continue
    if [ -n "$found" ]; then
      echo "More than one $1 in $DIR. Use a fresh folder." >&2
      return 1
    fi
    found=$path
  done
  printf '%s' "$found"
}
sha_of() { shasum -a 256 "$1" | cut -d' ' -f1; }
reset_au_cache() { killall -9 AudioComponentRegistrar 2>/dev/null; sleep 2; }
# auval's own process is left out: it makes calls on purpose that the Audio
# Unit refuses, and logs as Audio fault (ROBUST-17), which says nothing of
# the hosts (jrp's 1.2.7 smoke test, 10 December 2026).
no_audio_fault() {
  if [ ! -f "$1" ] || [ ! -s "$1" ]; then
    echo "Missing or empty Convolver log: $1"
    return 1
  fi
  awk -v version="$VERSION" -v revision="$COMMIT" '
    $3 == "Convolver" && / (VST3|Audio Unit) #[0-9]+ in [^(]+ \(process [0-9]+\): / {
      if (/ (VST3|Audio Unit) #[0-9]+ in auval(tool)? \(process [0-9]+\): /) next
      if ($4 == version || $4 == version "+g" substr(revision, 1, 12)) host = 1
    }
    tolower($0) ~ /audio fault/ { print; fault = 1 }
    END {
      if (!host) print "No host lines found for Convolver " version "."
      if (!host || fault) exit 1
    }
  ' "$1"
}
collect_log() {
  if [ -f "$CONVOLVER_LOG.old" ]; then
    cat "$CONVOLVER_LOG.old" || return 1
  fi
  cat "$CONVOLVER_LOG"
}
# HOST-19: hosts load a copy installed for all users as well as yours, so
# any copy in /Library goes, by the uninstaller installed with it and then
# rm for a plug-in it leaves, and for the script and empty folder an older
# uninstaller leaves behind. The only step that needs sudo: it asks once,
# after a line naming what it removes. Files you added to the tools' folder
# stay; hosts never read them.
uninstall_for_all_users() {
  local item found=""
  for item in "$SYS_VST3" "$SYS_AU" "$SYS_SUPPORT/uninstall.sh"; do
    [ -e "$item" ] || continue
    [ -n "$found" ] || say "Convolver is also installed for all users. Hosts may load it instead of the copy this session installs in your own Library:"
    found=yes
    case "$item" in
      */uninstall.sh) say "  $SYS_SUPPORT (tools and examples)" ;;
      *) say "  $item ($(version_of "$item"))" ;;
    esac
  done
  [ -n "$found" ] || return 0
  say "Removing them needs an administrator, so sudo asks once for your Mac login password"
  say "(typing shows nothing). It runs the uninstaller in $SYS_SUPPORT, then removes any plug-in left."
  if ! run sudo -p "Mac login password, to remove Convolver from /Library: " /bin/sh -c \
    'if [ -f "$1/uninstall.sh" ]; then /bin/sh "$1/uninstall.sh" && rm -f "$1/uninstall.sh"; fi
     rm -rf "$2" "$3"; find "$1" -depth -type d -empty -delete 2>/dev/null; :' \
    uninstall-convolver "$SYS_SUPPORT" "$SYS_VST3" "$SYS_AU" ||
    [ -e "$SYS_VST3" ] || [ -e "$SYS_AU" ] || [ -e "$SYS_SUPPORT/uninstall.sh" ]; then
    say "Could not remove Convolver from /Library. Remove it in Finder, or with"
    say "sudo sh \"$SYS_SUPPORT/uninstall.sh\" if that file is there, and run the script again."
    return 1
  fi
  reset_au_cache
  [ ! -e "$SYS_SUPPORT" ] || say "Left $SYS_SUPPORT, which holds files no uninstaller removes; hosts never load them."
}
no_copies_for_all_users() { [ ! -e "$SYS_VST3" ] && [ ! -e "$SYS_AU" ]; }
AUVAL_PID=""
INTEL_INSTALLED=""
DOWNLOADS_COPY=""
stop_auval() {
  [ -n "$AUVAL_PID" ] || return 0
  # The loop is held still while its auval is ended: otherwise it could start
  # another one in between, which nothing would then stop.
  kill -STOP "$AUVAL_PID" 2>/dev/null
  pkill -P "$AUVAL_PID" 2>/dev/null
  kill "$AUVAL_PID" 2>/dev/null
  kill -CONT "$AUVAL_PID" 2>/dev/null
  wait "$AUVAL_PID" 2>/dev/null
  AUVAL_PID=""
}
# True when version $1 is newer than $2, by their first three numbers.
newer_version() {
  local IFS=. i
  local -a a b
  read -r -a a <<<"${1%%[!0-9.]*}"
  read -r -a b <<<"${2%%[!0-9.]*}"
  for i in 0 1 2; do
    if [ "${a[i]:-0}" -gt "${b[i]:-0}" ]; then return 0; fi
    if [ "${a[i]:-0}" -lt "${b[i]:-0}" ]; then return 1; fi
  done
  return 1
}
# Your own copy goes back in place of the one the session installed there
# only if it is newer, or its version cannot be read: the session leaves the
# candidate in ~/Library, and the next release's run parks it like your own
# (HOST-19). An older copy stays parked, and the script says where.
restore_parked() {
  [ -d "$PARKED" ] || return 0
  local failed=0 bundle target own session
  for bundle in "$PARKED"/*; do
    case "$bundle" in
      *.vst3) target="$USER_VST3_DIR/${bundle##*/}" ;;
      *.component) target="$USER_AU_DIR/${bundle##*/}" ;;
      *) continue ;;
    esac
    if [ -e "$target" ]; then
      own=$(version_of "$bundle")
      session=$(version_of "$target")
      if [ "$own" != none ] && ! newer_version "$own" "$session"; then
        say "Kept the session's $target ($session): your own copy ($own) is no newer. It stays in $PARKED; delete it when you like."
        continue
      fi
      say "Your own $target ($own) goes back in place of the session's ($session)."
      if ! run rm -rf "$target"; then
        failed=1
        continue
      fi
    fi
    run mv "$bundle" "$target" || failed=1
  done
  rmdir "$PARKED" 2>/dev/null || :
  if [ "$failed" -ne 0 ]; then say "Restore failed. Check $PARKED before starting a host."; fi
  return "$failed"
}
# Whatever ends the script, even Ctrl-C, stops the auval load, puts the
# Apple silicon plug-ins back after part H's Intel ones, and returns your own
# parked copies.
on_exit() {
  local status=$?
  stop_auval
  if [ -n "$DOWNLOADS_COPY" ] && [ -d "$DOWNLOADS_COPY" ]; then rm -rf "$DOWNLOADS_COPY"; fi
  if [ -n "$INTEL_INSTALLED" ]; then restore_arm || status=1; fi
  restore_parked || status=1
  if [ "$LOG_FAILED" -ne 0 ]; then
    echo "Smoke output is incomplete. Could not write to the terminal or $LOG." >&2
    status=1
  fi
  exit "$status"
}
restore_arm() {
  say "Putting the Apple silicon $VERSION back in ~/Library with its installer (no password)."
  if ! run rm -rf "$USER_VST3" "$USER_AU" || ! run installer -pkg "$ARM_PKG" -target CurrentUserHomeDirectory; then
    INTEL_INSTALLED=""
    say "Restore failed. Reinstall $ARM_PKG before starting a host."
    return 1
  fi
  INTEL_INSTALLED=""
  reset_au_cache
}

finish() {
  [ "$LOG_FAILED" -eq 0 ] || return 1
  say "Automatic checks: $PASSED passed, $FAILED failed.$FAILURES"
  say "Keep $SAVED: it is the project saved with $PREVIOUS."
  say "Send $RESULTS, $LOG, $DIR/convolver-log.txt and $SAVED, plus $([ -f "$DIR/window-look.zip" ] && echo "$DIR/window-look.zip and ")any screenshots in $DIR/screenshots."
  [ "$LOG_FAILED" -eq 0 ] || return 1
  record finished
  [ "$FAILED" -eq 0 ]
}

# What an earlier run left in FOLDER, moved aside whole before this run
# writes anything: running again where the candidates already are must
# lose neither that run's answers and logs, nor your own Convolver log as
# it kept it, nor the project it saved with the previous release, which is
# in its work folder. A start that got no further than its first lines
# left nothing worth a folder. All of it moves or none does. Sets EARLIER
# to the folder it is now in, or leaves it empty.
keep_earlier() {
  local name back stamp number=1 worth=no whole=yes
  local names="smoke-log.txt smoke-results.tsv convolver-log.txt convolver-log-before.txt
    convolver-log-before.old.txt window-look.zip screenshots work"
  EARLIER=""
  [ ! -s "$DIR/smoke-results.tsv" ] || worth=yes
  for name in $names; do
    case "$name" in smoke-log.txt|smoke-results.tsv) continue ;; esac
    [ ! -e "$DIR/$name" ] || worth=yes
  done
  [ "$worth" = yes ] || return 0
  stamp="$DIR/earlier-$(date +%Y%m%d-%H%M%S)"
  EARLIER="$stamp"
  # A folder of that name is another run's, moved aside in the same second.
  while [ -e "$EARLIER" ] && [ "$number" -lt 50 ]; do
    number=$((number + 1))
    EARLIER="$stamp-$number"
  done
  # mkdir says why when it cannot.
  if ! mkdir "$EARLIER"; then
    echo "An earlier run's results are in $DIR, and $EARLIER could not be made to keep them in." >&2
    echo "Nothing was changed. Move them away, or name another folder, and start again." >&2
    return 1
  fi
  for name in $names; do
    [ -e "$DIR/$name" ] || continue
    mv "$DIR/$name" "$EARLIER/" && continue
    # Back where it was, so that the earlier run stays in one place.
    for back in $names; do
      [ ! -e "$EARLIER/$back" ] || mv "$EARLIER/$back" "$DIR/" || whole=no
    done
    echo "An earlier run's results are in $DIR, and its $name could not be moved to $EARLIER to keep it." >&2
    if [ "$whole" = yes ] && rmdir "$EARLIER"; then
      echo "Nothing was changed. Move them away, or name another folder, and start again." >&2
    else
      echo "Nothing of them was lost, but part is now in $EARLIER. Name another folder and start again." >&2
    fi
    return 1
  done
}

# Source the real functions in tests without starting an installation.
if [ "${BASH_SOURCE[0]}" != "$0" ]; then return 0; fi
set -u

REPO=jrp2014/convolver
DIR=${1:?usage: mac_smoke.sh FOLDER RUN_ID [PREVIOUS]}
RUN_ID=${2:-}
PREVIOUS=${3:-}
MODE=${CONVOLVER_SMOKE:-short}
case "$MODE" in
  short) RUNS=1 ;;
  extended) RUNS=3 ;;
  *) echo "CONVOLVER_SMOKE must be short (the default) or extended. The core and window walks are gone: short is the walk for every release." >&2; exit 1 ;;
esac
mkdir -p "$DIR" || exit 1
DIR=$(cd "$DIR" && pwd) || exit 1
LOG="$DIR/smoke-log.txt"
RESULTS="$DIR/smoke-results.tsv"
SHOTS="$DIR/screenshots"
WORK="$DIR/work"
SYS_SUPPORT="/Library/Application Support/Convolver"
SYS_VST3=/Library/Audio/Plug-Ins/VST3/Convolver.vst3
SYS_AU=/Library/Audio/Plug-Ins/Components/Convolver.component
SUPPORT="$HOME/Library/Application Support/Convolver"
USER_VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
USER_AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"
USER_VST3="$USER_VST3_DIR/Convolver.vst3"
USER_AU="$USER_AU_DIR/Convolver.component"
CONVOLVER_LOG="$HOME/Library/Logs/Convolver/Convolver.log"
REAPER_BUNDLE=/Applications/REAPER.app
[ -d "$REAPER_BUNDLE" ] || REAPER_BUNDLE=/Applications/REAPER64.app
REAPER_APP="$REAPER_BUNDLE/Contents/MacOS/REAPER"
GARAGEBAND=/Applications/GarageBand.app
PARKED="$HOME/convolver-parked-$(date +%Y%m%d-%H%M%S)"
PASSED=0
FAILED=0
FAILURES=""

# Before anything of this run's is written, and before the trap that
# tidies up after it.
keep_earlier || exit 1

trap on_exit EXIT
# A terminal pipe can close during a message. Keep the shell alive to
# write the transcript and restore parked plug-ins, but withhold completion.
trap 'LOG_FAILED=1' PIPE
trap 'exit 130' INT TERM

: >"$LOG" || exit 1
say "Convolver release smoke test, $(date -u '+%Y-%m-%d %H:%M UTC')"
say "Walkthrough: $MODE"
[ -z "$EARLIER" ] || say "An earlier run's results were in this folder. They are now in $EARLIER, unchanged."
# A new record beside the new log: an earlier run's was moved aside above,
# and a start that got nowhere left an empty one.
: >"$RESULTS" || exit 1

ARM_RECEIPT=$(receipt macos-arm64-candidate.json) || exit 1
if [ -n "$RUN_ID" ] && [ -z "$ARM_RECEIPT" ]; then
  say ""
  say "== Downloading the candidates from run $RUN_ID"
  run gh run download "$RUN_ID" -R "$REPO" -n candidate-macos-arm64 -n candidate-macos-x86_64 -D "$DIR" || exit 1
  ARM_RECEIPT=$(receipt macos-arm64-candidate.json) || exit 1
fi
X86_RECEIPT=$(receipt macos-x86_64-candidate.json) || exit 1
missing_candidates() {
  say "Both Mac candidates are needed in $DIR (receipt, .pkg and .zip of each)."
  exit 1
}
[ -n "$ARM_RECEIPT" ] && [ -n "$X86_RECEIPT" ] || missing_candidates
receipt_field() { /usr/bin/python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))[sys.argv[2]])' "$1" "$2"; }
VERSION=$(receipt_field "$ARM_RECEIPT" version) || exit 1
COMMIT=$(receipt_field "$ARM_RECEIPT" source_commit) || exit 1
# Never pick the previous installer left under work/ by an earlier walkthrough.
ARM_PKG="${ARM_RECEIPT%/*}/Convolver-$VERSION-macos-arm64.pkg"
X86_PKG="${X86_RECEIPT%/*}/Convolver-$VERSION-macos-x86_64.pkg"
ARM_ZIP="${ARM_PKG%.pkg}.zip"
X86_ZIP="${X86_PKG%.pkg}.zip"
for needed in "$ARM_PKG" "$X86_PKG" "$ARM_ZIP" "$X86_ZIP"; do
  [ -f "$needed" ] || missing_candidates
done
if ! [[ "$COMMIT" =~ ^[0-9a-f]{40}$ ]]; then
  say "The candidate receipt does not identify a source commit."
  exit 1
fi
if [ -z "$PREVIOUS" ]; then
  PREVIOUS=$(gh api "repos/$REPO/releases/latest" --jq .tag_name 2>/dev/null)
fi
PREVIOUS=${PREVIOUS#v}
if [ -z "$PREVIOUS" ] || [ "$PREVIOUS" = "$VERSION" ]; then
  say "Give the published release before $VERSION as the third argument (PREVIOUS):"
  say "the latest published release is '${PREVIOUS:-unknown}'."
  exit 1
fi
say "Candidate $VERSION, commit $COMMIT; previous release $PREVIOUS"
record fact format 1
record fact mode "$MODE"
record fact script_answers "$([ "$SCRIPT_STANDS" = yes ] && echo stand || echo beside)"
record fact version "$VERSION"
record fact source_commit "$COMMIT"
record fact previous "$PREVIOUS"
record fact os_build "$(sw_vers -buildVersion)"
record fact macos "$(sw_vers -productVersion)"
record fact architecture "$(uname -m)"
record fact cpu "$(sysctl -n machdep.cpu.brand_string 2>/dev/null)"
record fact REAPER "$(version_of "$REAPER_BUNDLE")"
record fact GarageBand "$(version_of "$GARAGEBAND")"
record file "$(basename "$ARM_PKG")" "$(sha_of "$ARM_PKG")"
record file "$(basename "$X86_PKG")" "$(sha_of "$X86_PKG")"

say ""
say "== A1. Local receipt checks and Gatekeeper"
verify_receipt() {
  /usr/bin/python3 - "$1" "$2" "$3" "$VERSION" "$COMMIT" <<'PY'
import hashlib, json, pathlib, sys
receipt_path = pathlib.Path(sys.argv[1])
receipt = json.loads(receipt_path.read_text(encoding='utf-8'))
folder = receipt_path.parent
names = [asset['name'] for asset in receipt['assets']]
if (receipt['version'], receipt['source_commit']) != tuple(sys.argv[4:]):
    sys.exit('The Mac receipts disagree on the version or source commit.')
for selected in sys.argv[2:4]:
    if names.count(pathlib.Path(selected).name) != 1:
        sys.exit(f'Expected one receipt entry for {selected}')
bad = 0
for asset in receipt['assets']:
    path = folder / asset['name']
    if not path.is_file():
        print('MISSING', asset['name']); bad += 1; continue
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    ok = digest == asset['sha256']
    bad += not ok
    print('OK      ' if ok else 'MISMATCH', asset['name'], digest)
platform = receipt['platform']
print('version', receipt['version'], 'commit', receipt['source_commit'])
print('bundles signed', platform.get('signed'), 'notarized', platform.get('notarized'))
for name, evidence in platform.get('installer_evidence', {}).items():
    print('installer', name, 'signed', evidence.get('signed'), 'notarized', evidence.get('notarized'))
signed = platform.get('signed') and platform.get('notarized')
sys.exit(1 if bad or not signed else 0)
PY
}
check A.arm "arm64 files match their receipt, signed and notarized" verify_receipt "$ARM_RECEIPT" "$ARM_PKG" "$ARM_ZIP"
check A.intel "x86_64 files match their receipt, signed and notarized" verify_receipt "$X86_RECEIPT" "$X86_PKG" "$X86_ZIP"
[ "$FAILED" -eq 0 ] || exit 1
for pkg in "$ARM_PKG" "$X86_PKG"; do
  check "A.quarantine.$(basename "$pkg")" "quarantine $(basename "$pkg") for Gatekeeper" xattr -w com.apple.quarantine "0083;$(printf %x "$(date +%s)");Safari;" "$pkg"
  check "A.gatekeeper.$(basename "$pkg")" "Gatekeeper accepts $(basename "$pkg") as a Safari download" spctl --assess --type install -vv "$pkg"
done

say ""
say "== A2. The ZIPs (unzipped into $WORK, for the tools, examples and checker)"
# This run's own work folder, inside FOLDER: an earlier run's was moved
# aside with its results (keep_earlier), so nothing is removed here.
mkdir "$WORK" || exit 1
unzip -q "$ARM_ZIP" -d "$WORK/arm64" || exit 1
unzip -q "$X86_ZIP" -d "$WORK/x86_64" || exit 1
ARM="$WORK/arm64"
X86="$WORK/x86_64"
cp "$ARM/examples/host-audio/"transients-*.wav "$WORK/" 2>/dev/null || true
for name in echo-48000-stereo echo-44100-stereo; do
  cp -R "$ARM/examples/$name" "$WORK/" || exit 1
done
# The audible list for parts F and I: the echo at 48 kHz, the repeat at
# 96 kHz and nothing for 44.1 kHz. It has a folder of its own, so that part
# F can move it away and reopen the project without its files.
LIST_DIR="$WORK/audible-list"
mkdir -p "$LIST_DIR" || exit 1
cp -R "$ARM/examples/echo-48000-stereo" "$ARM/examples/repeat-96000-stereo" "$LIST_DIR/" || exit 1
LIST="$LIST_DIR/echo-48k-repeat-96k.txt"
printf '%s\n' echo-48000-stereo/filter.cfg repeat-96000-stereo/filter.cfg >"$LIST" || exit 1
# Candidate CI renders the examples and compares this list with its entries.
FORMATS="$ARM/examples/first-use/formats"
# Files for part N, each clear by ear and on the meter: a folder to step
# through (the third file is for another rate, so a step passes over it), a
# left and a right file that differ, a folder of one name at two rates, and
# a file the script saves again while it plays.
NEW="$WORK/new"
mkdir -p "$NEW/steps" "$NEW/pair" "$NEW/rates"
new_file() { cp "$ARM/examples/$1/impulse.wav" "$NEW/$2" 2>/dev/null; }
NEW_FILES=yes
new_file echo-48000-stereo "steps/1 echo.wav" || NEW_FILES=""
new_file repeat-48000-stereo "steps/2 repeat.wav" || NEW_FILES=""
new_file echo-44100-stereo "steps/3 echo for 44100.wav" || NEW_FILES=""
new_file echo-48000-mono "pair/Echo L.wav" || NEW_FILES=""
new_file repeat-48000-mono "pair/Echo R.wav" || NEW_FILES=""
new_file echo-48000-stereo "rates/Echo 48000.wav" || NEW_FILES=""
new_file repeat-96000-stereo "rates/Echo 96000.wav" || NEW_FILES=""
new_file echo-48000-stereo "edited.wav" || NEW_FILES=""
if [ -z "$NEW_FILES" ]; then
  say "Some of part N's files could not be made from the examples: in part N, skip the steps that need them."
fi
ROSETTA=yes
if ! arch -x86_64 /usr/bin/true 2>/dev/null; then
  ROSETTA=""
  say "Rosetta is not installed (softwareupdate --install-rosetta): part H will be skipped."
fi
CHECKER="$WORK/reaper_check.py"
SCENARIOS="$WORK/smoke/reaper_part.py"
WINDOW_PART="$WORK/smoke/window_part.py"
TRIAL_HOST="$WORK/smoke/trial_host"
mkdir -p "$WORK/reaper" "$WORK/smoke"
fetch() {
  local name
  for name in "$@"; do
    curl -fsSL "https://raw.githubusercontent.com/$REPO/$COMMIT/scripts/$name" -o "$WORK/$name" || return 1
  done
}
# The scripted parts read reaper_check.py and common.lua too, so they need both fetches.
if fetch reaper_check.py reaper/common.lua reaper/first.lua reaper/reopen.lua reaper/soak.lua; then
  say "Fetched scripts/reaper_check.py and its ReaScripts in scripts/reaper/ from $COMMIT."
  if fetch reaper/serve.lua smoke/reaper_part.py smoke/trial.py smoke/window_tool.swift; then
    say "Fetched scripts/smoke/reaper_part.py and what it reads from $COMMIT."
    # The window's script reads trial.py and reaper_check.py as well.
    if ! fetch smoke/window_part.py smoke/trial_host.m; then
      say "Could not fetch scripts/smoke/window_part.py from $COMMIT; the window is not pictured."
      WINDOW_PART=""
    fi
  else
    say "Could not fetch scripts/smoke/reaper_part.py from $COMMIT; every question is asked."
    SCENARIOS=""
    WINDOW_PART=""
  fi
else
  say "Could not fetch the REAPER scripts from $COMMIT; the automatic REAPER runs are skipped and every question is asked."
  CHECKER=""
  SCENARIOS=""
  WINDOW_PART=""
fi
# The look list of the commit under test (part L), and the deeper checks
# its entries name, which this run then asks in their own steps.
LOOK_LIST="$WORK/host-look.md"
LOOK_ENTRIES=unread
if curl -fsSL "https://raw.githubusercontent.com/$REPO/$COMMIT/docs/project/host-look.md" -o "$LOOK_LIST"; then
  say "Fetched docs/project/host-look.md from $COMMIT."
  if LOOK_ENTRIES=$(look_entries "$LOOK_LIST"); then
    while IFS= read -r entry; do
      name=$(deeper_named "$entry")
      [ -z "$name" ] || deeper "$name" || DUE="$DUE$name "
    done <<<"$LOOK_ENTRIES"
  else
    LOOK_ENTRIES=unread
  fi
else
  say "Could not fetch docs/project/host-look.md from $COMMIT; part L is skipped, and with it any deeper check the list asks for."
  LOOK_LIST=""
fi
if [ "$MODE" = short ]; then
  left=""
  for name in $DEEPER; do
    deeper "$name" || left="$left${left:+, }$name"
  done
  say "Deeper checks this run asks:${DUE% } $([ "$DUE" = " " ] && echo none)"
  record fact omitted "the deeper checks no entry of the look list asked for: ${left:-none}"
fi
# The scripted parts put the sound output's sample rate back with this tool;
# without it the output is left at the 48 kHz REAPER asks it for.
WINDOW_TOOL="$WORK/smoke/window_tool"
if [ -z "$SCENARIOS" ] || ! run xcrun swiftc -O -o "$WINDOW_TOOL" "$WORK/smoke/window_tool.swift"; then
  WINDOW_TOOL=""
fi
if [ -n "$WINDOW_PART" ] && ! run xcrun clang -fobjc-arc -O -o "$TRIAL_HOST" "$WORK/smoke/trial_host.m" \
  -framework AppKit -framework AudioToolbox -framework CoreAudioKit -framework AVFoundation; then
  WINDOW_PART=""
fi
if [ -f "$CONVOLVER_LOG" ]; then
  run cp "$CONVOLVER_LOG" "$DIR/convolver-log-before.txt" || exit 1
  say "Your Convolver log is kept as $DIR/convolver-log-before.txt; the session starts an empty one."
fi
if [ -f "$CONVOLVER_LOG.old" ]; then
  run mv "$CONVOLVER_LOG.old" "$DIR/convolver-log-before.old.txt" || exit 1
fi
mkdir -p "$(dirname "$CONVOLVER_LOG")" || exit 1
: >"$CONVOLVER_LOG" || exit 1
say ""
say "Automatic part done: $PASSED passed, $FAILED failed so far."

say ""
say "== B. The published $PREVIOUS, installed by its own installer, saves a REAPER project"
uninstall_for_all_users || exit 1
# An installer never replaces a newer plug-in with an older one.
for bundle in "$USER_VST3" "$USER_AU"; do
  if [ -e "$bundle" ]; then
    mkdir -p "$PARKED" || exit 1
    say "Parking your own copy $bundle ($(version_of "$bundle")) in $PARKED until part J."
    run mv "$bundle" "$PARKED/" || exit 1
  fi
done
OLD_PKG="$WORK/Convolver-$PREVIOUS-macos-arm64.pkg"
run curl -fsSL -o "$OLD_PKG" "https://github.com/$REPO/releases/download/v$PREVIOUS/Convolver-$PREVIOUS-macos-arm64.pkg" || exit 1
say "Installing $PREVIOUS for you only, in ~/Library (no password)."
run installer -pkg "$OLD_PKG" -target CurrentUserHomeDirectory || exit 1
reset_au_cache
installed B.vst3 "VST3 is $PREVIOUS before the upgrade" "$USER_VST3" "$PREVIOUS"
installed B.au "Audio Unit is $PREVIOUS before the upgrade" "$USER_AU" "$PREVIOUS"
SAVED="$WORK/saved-with-$PREVIOUS.rpp"
# While the person saves that project as well, the script keeps one of its own.
SCRIPT_SAVED="$SAVED"
[ "$SCRIPT_STANDS" = yes ] || SCRIPT_SAVED="$WORK/script-saved-with-$PREVIOUS.rpp"
in_host REAPER "$PREVIOUS"
scripted previous "$PREVIOUS" "$ARM" --project "$SCRIPT_SAVED"
observe "Open REAPER; dismiss anything it or macOS asks first (microphone, audio device, evaluation screen), and choose this Mac's input and output at 48 kHz. New project at 48 kHz: put $WORK/transients-48000-stereo.wav on a stereo track, insert Convolver (VST3), load $WORK/echo-48000-stereo/echo-48000-stereo.vstpreset from the preset menu, set Gain to -3 dB, play 7 s, save as $SAVED and quit REAPER." \
  B1 "Echo on the meter (each click back 3 times, 0.3 s apart)?" \
  B1.window "Gain -3 dB, and the project saved?"

say ""
say "== C. The new Apple silicon installer over it, as a user would run it"
in_host ""
run open "$ARM_PKG"
shot mac-installer-destination "Click through the installer to Destination Select and choose Install for me only, but do not continue yet."
observe "Continue through the installer. In Destination Select choose Install for me only (not the default, all users): it needs no password. Keep the selected items. If macOS shows any warning, note its exact words first." \
  C1 "Installed without a warning? If not, fail with its exact words."
check C.location "installed for you only: nothing in /Library" no_copies_for_all_users
installed C.vst3 "VST3 is $VERSION" "$USER_VST3" "$VERSION"
installed C.au "Audio Unit is $VERSION" "$USER_AU" "$VERSION"
check C.vst3-arch "installed VST3 is arm64" test "$(lipo -archs "$USER_VST3/Contents/MacOS/Convolver")" = arm64
check C.au-arch "installed Audio Unit is arm64" test "$(lipo -archs "$USER_AU/Contents/MacOS/Convolver")" = arm64
check C.vst3-signature "installed VST3 signature holds" codesign --verify --strict "$USER_VST3"
check C.au-signature "installed Audio Unit signature holds" codesign --verify --strict "$USER_AU"
reset_au_cache
check C.examples "examples/ installed" test -d "$SUPPORT/examples"
INSTALLED_FORMATS="$SUPPORT/examples/first-use/formats/formats.txt"
check C.formats "the formats list is installed" test -f "$INSTALLED_FORMATS"
[ -f "$INSTALLED_FORMATS" ] || INSTALLED_FORMATS="$FORMATS/formats.txt"

say ""
say "== D. VST3 on Apple silicon: REAPER from one command, $RUNS run(s)"
if [ -n "$CHECKER" ] && [ -x "$REAPER_APP" ]; then
  if scripted_answer B1; then
    pause "Open REAPER once, choose this Mac's output at 48 kHz (Preferences > Audio > Device) and quit it: the script's REAPER kept settings of its own."
  fi
  say "REAPER must be closed and its audio device at 48 kHz. Answer any dialog REAPER shows."
  say "The first run has auval working in another process, the load under which 1.0.0's"
  say "first run rendered the reopened project silent (ROBUST-16); only extended repeats it twice without load."
  for ((attempt=1; attempt<=RUNS; attempt++)); do
    if [ "$attempt" = 1 ]; then
      (
        end=$((SECONDS + 600))
        while [ "$SECONDS" -lt "$end" ]; do auval -v aufx Conv CONV >/dev/null 2>&1; done
      ) &
      AUVAL_PID=$!
    fi
    check "D.render$attempt" "HOST vst3 arm64 run $attempt of $RUNS: REAPER render, save and reopen match the CLI (reaper_check.py)" /usr/bin/python3 "$CHECKER" --package "$ARM" --zip "$ARM_PKG"
    stop_auval
    result=$(find "$ARM" -maxdepth 2 -name result.md -path '*reaper-check-*' | sort | tail -n 1)
    if [ -n "$result" ]; then cat "$result" >>"$LOG" || LOG_FAILED=1; fi
  done
else
  say "Skipped (no checker or no REAPER)."
  for ((attempt=1; attempt<=RUNS; attempt++)); do
    skipped "D.render$attempt" "Native REAPER render" "Checker or REAPER unavailable"
  done
fi
script_used_host
window_by_script

say ""
say "== E. The $PREVIOUS project in $VERSION, and Auto (Estimated)"
in_host REAPER "$VERSION"
scripted upgrade "$VERSION" "$ARM" --project "$SCRIPT_SAVED"
# Whichever step is the first left for the person opens the project.
E_START="Open REAPER (dismiss anything it or macOS asks first), open $SAVED, open Convolver's window and play the first 7 s. "
if unanswered E1.version E1 E1.window; then
  observe "${E_START}Choose Show > Details." \
    E1.version "Details says Convolver $VERSION?" \
    E1 "Echo still there (falling staircase on the meter)?" \
    E1.window "Gain still -3 dB?"
  E_START=""
fi
if unanswered E2; then
  observe "${E_START}While it plays, choose Auto (Estimated) from the menu at the start of the Gain row, then toggle bypass in the window." \
    E2 "Did the Gain box show Estimated's figure at once, and the level on the meter follow it? Did bypass remove the echo and bring it back?"
  E_START=""
fi
if deeper manual-undo; then
  # PLUG-119: Manual takes over Auto's gain. A host that undid only the mode
  # would leave that gain under Manual, so follow Undo back to -3 dB.
  observe "${E_START}Still playing, choose Auto (Estimated) from the menu at the start of the Gain row if it is not chosen, note the figure in the Gain box, then choose Manual from the same menu." \
    E3 "Did the level stay the same, with that figure still in the Gain box and a note saying your earlier Manual gain was -3.0 dB?"
  observe "In REAPER's Undo history (View menu) undo the newest entries one at a time, only while each is an Edit FX parameter for this Convolver. Your bypass on and off may be entries too: with bypass on you hear the louder unfiltered clicks, which is right. Watch the Gain row after each, and stop at Manual and -3 dB." \
    E3.undo "Did Undo go back to Auto (Estimated) at the same figure, then to Manual at -3 dB, and with bypass off was it never louder than either? Note how many entries that took."
  E_START=""
fi
shot window-reaper-response "Choose Try an Example > Concert hall from Choose Filter, then Show > Response, View > Decay and Plot options > Plot shows > Effective response, and play. Wait for the plot and the sentence under it."
# The project for the steps by hand: the clip on a track with Convolver on
# it, saved by the script so that nobody builds it. Without it the step
# says how to make one.
READY="$WORK/by-hand.rpp"
if { [ -z "$E_START" ] || [ "$MODE" = extended ]; } && [ -n "$SCENARIOS" ] && [ -x "$REAPER_APP" ]; then
  pause "Quit REAPER (don't save) if it is open: a script now leaves the project for the next steps ready."
fi
scripted ready "$VERSION" "$ARM" --project "$READY"
say ""
say "== F. Convolver's window in REAPER, by hand: a list that follows the host's format"
LIST_PROJECT="$WORK/list-follows-format.rpp"
if [ -f "$READY" ]; then
  F_START="Open REAPER (dismiss anything it or macOS asks first, and choose this Mac's input and output at 48 kHz), close any project without saving and open $READY: the clip is on a track with Convolver on it. Open Convolver's window (the track's FX button) and"
else
  F_START="In REAPER (open it if it is closed, and choose this Mac's input and output at 48 kHz), close any project without saving. New project at 48 kHz; put $WORK/transients-48000-stereo.wav on a stereo track, insert Convolver (VST3), and in its window"
fi
observe "$F_START Choose Filter > Choose File... > $LIST. Play the first 7 s, and note the layout, then open Show > Details > Technical details." \
  F1 "Each click back 3 times, a falling staircase on the meter?" \
  F1.window "Window whole and easy to read, badge Active, Channels 2 in -> 2 out, List entry names echo-48000-stereo?"
from_log F1.rate "REAPER runs Convolver $VERSION at 48000 Hz (the Convolver log)" 'Started at 48000 Hz' F1
shot window-reaper-stereo "Choose Show > Speakers and play so the meters move, and make Convolver's window fully visible."
if deeper list-rates; then
  observe "Close Convolver's window. Stop, $(rate_steps 96000), and play the first 7 s again (REAPER resamples the clip). Then open the window and Show > Details > Technical details." \
    F2 "With the window closed, each click back only ONCE, a quarter of a second later (a double hit on the meter)?" \
    F2.window "Badge Active, List entry names repeat-96000-stereo?"
  from_log F2.rate "REAPER runs it at 96000 Hz (the Convolver log)" 'Started at 96000 Hz' F2
  pause "Save the project as $LIST_PROJECT and quit REAPER."
  run mv "$LIST_DIR" "$LIST_DIR-moved-away" || exit 1
  observe "The list's folder is moved away. Open REAPER, open $LIST_PROJECT (still 96 kHz) and play 7 s. Then stop, $(rate_steps 48000), and play 7 s again." \
    F3 "Without the list's files: the double hit at 96 kHz, then the staircase at 48 kHz, and no message about missing files?"
  run mv "$LIST_DIR-moved-away" "$LIST_DIR" || exit 1
  observe "Stop, $(rate_steps 44100), play 7 s and show Speakers." \
    I1 "At 44.1 kHz: silence on the meter, the badge Mismatch (orange), and usable rates visible before the entry names, without scrolling?"
  shot window-rate-mismatch "Keep Mismatch showing in Convolver's window (the orange box and the badge)."
  observe "Stop, $(rate_steps 48000), and play 7 s." \
    I2 "Back at 48 kHz: the staircase again and the badge Active, without choosing the list again?"
  observe "Loop the clip. While the staircase plays, Choose File... > $WORK/echo-44100-stereo/filter.cfg in Convolver's window (a 44.1 kHz filter)." \
    I3 "Staircase still playing and badge Active? Does Could not load name echo-44100-stereo/filter.cfg and Still playing name echo-48000-stereo/filter.cfg from echo-48k-repeat-96k.txt? Does the red box say 'The new filter is for 44100 Hz. REAPER is running at 48000 Hz.' and suggest 'Choose a filter made for 48000 Hz.'?"
  shot window-refused-rate "Keep the refusal showing in Convolver's window (the red box and the note)."
fi
window_checks REAPER "$WORK/echo-44100-stereo/filter.cfg"
# AU-28 and PLUG-120: a large size remembered in REAPER leaves room for
# REAPER's frame, and GarageBand, which cannot resize the window, opens it
# at the first size instead (G1.size).
observe "Open Convolver's window. Drag its corner to make it as large as your screen allows, then close the window and open it again." \
  REAPER.large "Reopened at about that large size, with the FX window's title bar and Convolver's top line (Choose Filter, the status, Bypass) still on the screen?"
# The window's size, the filter and the gain are the project's to keep.
observe "Set Gain to -6 with Return. Save the project as $WORK/reopened.rpp (File > Save project as...), close it (File > Close project), open it again, open Convolver's window and play." \
  REAPER.reopen "The echo again, Gain at -6, and the window whole at about the size you left it?"
if deeper list-rates; then
  observe "Still at 48 kHz: in Convolver's window, Choose File... > $INSTALLED_FORMATS (the shipped example, the installed copy) and play 5 s; open Technical details. Then $(rate_steps 96000), and play 5 s." \
    F4 "At 48 kHz: List entry names stereo/filter.cfg, Sample rate 48000 Hz; at 96 kHz: stereo-96000.cfg and 96000 Hz? (This filter is a short room, so read the window rather than listen.)"
  printf 'Stop and %s.\n' "$(rate_steps 48000)"
fi
SIX_TRACK=""
if deeper crossover; then
  observe "Stop and mute the stereo track. Insert a NEW track, give it six channels (its Route button, then Track channels: 6), put $WORK/transients-48000-stereo.wav on it, insert Convolver (VST3) and Choose File... > $INSTALLED_FORMATS. Select Track > Meters > Multichannel peaks. Play 5 s." \
    F5 "Window: badge Active, Channels 2 in -> 6 out? List entry names crossover/filter.cfg? Show > Outputs: Out 1 to Out 6, with no 5.1 speaker names? Six meter bars moving, with bars 3 and 6 (the tweeters) clearly lower, about 19 dB?"
  SIX_TRACK="Mute the six-channel track from F5 (its M button). Unmute the FIRST track (stereo). "
fi
if deeper window-layout; then
  printf 'For the Dark captures after restart, note your settings and enable Appearance > Dark and Allow 10.14+ dark mode in REAPER before quitting.\n'
fi
# Test the host's own project storage near the 64 MiB state limit.
RESERVOIR="show Response, select Choose Filter > Try an Example > Echo and play. While playing, switch to Reservoir, back to Echo and then Reservoir. Close and reopen the editor during analysis if possible. Listen for 10 s."
PLOT_RESULT="No stale plot, freeze or dropout during changes or reopening (note if analysis finished too quickly to check)?"
if deeper reservoir; then
  RESERVOIR_PROJECT="$WORK/reservoir.rpp"
  pause "Stop. ${SIX_TRACK}In Convolver's window on the stereo track, $RESERVOIR Then save the project as $RESERVOIR_PROJECT, note roughly how long saving took, and quit REAPER."
  run ls -l "$RESERVOIR_PROJECT"
  observe "Open REAPER, open $RESERVOIR_PROJECT, note roughly how long opening took, open Convolver's window on the first track and play the first 10 s." \
    F6 "Reservoir (Try an Example): after each click a long, dark wash that keeps ringing, before and after reopening? $PLOT_RESULT Window after reopening: reservoir.txt, badge Active? Did saving and opening each take a few seconds at most (say how long)?"
fi
window_reopen REAPER
new_checks
look_checks
pause "Quit REAPER (don't save)."

say ""
say "== G. Audio Unit on Apple silicon: GarageBand"
in_host GarageBand "$VERSION"
observe "Open GarageBand; dismiss anything it or macOS asks first (microphone, audio device, What's New, sound library). New empty project (44.1 kHz), drag $WORK/transients-44100-stereo.wav onto an audio track, and add Convolver (Audio Units > Convolver) to that track. Choose Show > Details." \
  G1.window "Window says No filter loaded and Choose a filter to start., with Choose File... and Try an Example side by side?" \
  G1.size "Window at its first size (560 by 640 points, the size it had when first opened in REAPER), not the large size from REAPER, and whole on the screen?"
from_log G1.version "GarageBand runs the Audio Unit of Convolver $VERSION (the Convolver log)" 'Audio Unit #' G1.window
# The installed copy, as the user guide says: in jrp's 1.2.7 run GarageBand
# refused filter.cfg itself, chosen in this script's folder in Downloads
# (AU-22).
observe "In the window, Choose File..., press Command-Shift-G and open $SUPPORT/examples/echo-44100-stereo/filter.cfg, then play the first 7 s. Then bypass it in the plug-in's header and play again." \
  G2 "Each click back 3 times, a falling staircase on the meter?" \
  G2.window "Badge Loaded, and no echo when bypassed?"
from_log G2.rate "GarageBand runs it at 44100 Hz (the Convolver log)" 'Started at 44100 Hz' G2
window_checks GarageBand "$SUPPORT/examples/echo-48000-stereo/filter.cfg"
# AU-22, about a minute: GarageBand's Audio Unit hosting process never reads
# the Downloads folder, and Convolver should say so and keep playing. The
# copy goes in a new folder of its own there, whatever FOLDER is, and only
# that folder is removed.
if DOWNLOADS_COPY=$(mktemp -d "$HOME/Downloads/convolver-g3.XXXXXX") && run cp -R "$WORK/echo-44100-stereo" "$DOWNLOADS_COPY/"; then
  observe "Turn bypass off. Reload the installed $SUPPORT/examples/echo-44100-stereo/filter.cfg, then Choose File..., press Command-Shift-G and open $DOWNLOADS_COPY/echo-44100-stereo/filter.cfg. Then play the first 7 s again. Open Technical details and note the reason under Failed load details." \
    G3 "Does Could not load identify the copy in Downloads and Still playing the installed example? Does the red box say macOS prevents this Audio Unit from reading Downloads and suggest copying the folder to Music/Convolver? Badge still Loaded and each click back 3 times on the meter?"
  run rm -rf "$DOWNLOADS_COPY"
  DOWNLOADS_COPY=""
else
  say "MANUAL: G3. GarageBand Downloads refusal"
  say "  -> skip Could not copy the example into a new folder in Downloads."
  record answer G3 skip "GarageBand Downloads refusal" "Could not copy the example into a new folder in Downloads."
fi
if deeper reservoir; then
  # PLUG-45: Reservoir's 63 MiB of saved state, through GarageBand's
  # out-of-process Audio Unit host.
  RESERVOIR_BAND="$WORK/reservoir.band"
  pause "Turn bypass off. In Convolver's window, $RESERVOIR Then File > Save As..., save the project as $RESERVOIR_BAND (press Command-Shift-G for the folder), note roughly how long saving took, and quit GarageBand."
  observe "Open $RESERVOIR_BAND in GarageBand (File > Open...), open Convolver's window and play the first 10 s." \
    G4 "Reservoir: after each click a long, dark wash that keeps ringing, before and after reopening? $PLOT_RESULT Window after reopening: reservoir.txt, badge Loaded? Did saving and opening each take a few seconds at most (say how long)?"
fi
window_reopen GarageBand
pause "Quit GarageBand (don't save)."
look_deeper_answers

if [ -n "$ROSETTA" ]; then
  say ""
  say "== H. The Intel installer, in REAPER under Rosetta (about 8 minutes)"
  in_host REAPER "$VERSION"
  uninstall_for_all_users || exit 1
  say "The Apple silicon plug-ins in ~/Library are removed (put back at the end of this part)"
  say "and the Intel installer installs its own there, for you only (no password)."
  INTEL_INSTALLED=yes
  run rm -rf "$USER_VST3" "$USER_AU" || exit 1
  run installer -pkg "$X86_PKG" -target CurrentUserHomeDirectory || exit 1
  reset_au_cache
  installed H.vst3 "Intel VST3 is $VERSION" "$USER_VST3" "$VERSION"
  installed H.au "Intel Audio Unit is $VERSION" "$USER_AU" "$VERSION"
  check H.vst3-arch "installed Intel VST3 is x86_64 only" test "$(lipo -archs "$USER_VST3/Contents/MacOS/Convolver")" = x86_64
  check H.au-arch "installed Intel Audio Unit is x86_64 only" test "$(lipo -archs "$USER_AU/Contents/MacOS/Convolver")" = x86_64
  check H.vst3-signature "installed Intel VST3 signature holds" codesign --verify --strict "$USER_VST3"
  check H.au-signature "installed Intel Audio Unit signature holds" codesign --verify --strict "$USER_AU"
  check H.auval "auval passes the Intel Audio Unit under Rosetta" arch -x86_64 auval -v aufx Conv CONV
  WRAPPER="$WORK/reaper-under-rosetta.sh"
  printf '#!/bin/bash\nexec arch -x86_64 "%s" "$@"\n' "$REAPER_APP" >"$WRAPPER"
  chmod +x "$WRAPPER"
  if [ -n "$CHECKER" ] && [ -x "$REAPER_APP" ]; then
    say "REAPER now starts under Rosetta; set it back to 48 kHz if asked, and answer any rescan dialog (the first time on a Mac it asks for an administrator's password, for its ReWire link)."
    check H.render "HOST vst3 x86_64 rosetta: REAPER render, save and reopen match (reaper_check.py)" /usr/bin/python3 "$CHECKER" --package "$X86" --zip "$X86_PKG" --reaper "$WRAPPER"
    result=$(find "$X86" -maxdepth 2 -name result.md -path '*reaper-check-*' | sort | tail -n 1)
    if [ -n "$result" ]; then cat "$result" >>"$LOG" || LOG_FAILED=1; fi
  else
    skipped H.render "Intel REAPER render" "Checker or REAPER unavailable"
  fi
  script_used_host
  scripted intel "$VERSION" "$X86" --reaper "$WRAPPER"
  if unanswered H.intel H2.version H2.rate H2 H1.version H1.rate H1 H1.window; then
    say "Starting REAPER under Rosetta for the VST3 and Audio Unit."
    "$WRAPPER" >/dev/null 2>&1 &
    # Read in Activity Monitor before Convolver is in REAPER: the Convolver
    # log has nothing to say of this step.
    in_host ""
    observe "In Activity Monitor's CPU view, find REAPER and read its Kind column." \
      H.intel "REAPER's Kind is Intel?"
    in_host REAPER "$VERSION"
    H_START="In REAPER: new project at 48 kHz, put $WORK/transients-48000-stereo.wav on a stereo track, insert Convolver"
    observe "$H_START (VST3), and in its window Choose File... > $WORK/echo-48000-stereo/filter.cfg. Play the first 7 s, then choose Show > Details > Technical details." \
      H2.version "Details says Convolver $VERSION?" \
      H2.rate "Sample rate 48000 Hz?" \
      H2 "Echo staircase on the meter through the VST3?"
    if unanswered H2.version H2.rate H2; then H_START="Stop. Remove the VST3 and insert Convolver"; fi
    observe "$H_START from the AU list (AU: Convolver). Choose File... > $WORK/echo-48000-stereo/filter.cfg, play the first 7 s, then toggle bypass and choose Show > Details > Technical details." \
      H1.version "Details says Convolver $VERSION?" \
      H1.rate "Sample rate 48000 Hz?" \
      H1 "Echo staircase on the meter through the Audio Unit?" \
      H1.window "Badge Loaded, and no echo when bypassed?"
    pause "Quit REAPER (don't save)."
  fi
  restore_arm || exit 1
  check H.restore "Apple silicon VST3 $VERSION in place" test "$(version_of "$USER_VST3")" = "$VERSION"
  check H.restored-arch "Apple silicon VST3 is arm64 again" test "$(lipo -archs "$USER_VST3/Contents/MacOS/Convolver")" = arm64
else
  say ""
  say "Part H skipped: no Rosetta."
  for key in H.vst3 H.au H.vst3-arch H.au-arch H.vst3-signature H.au-signature H.auval H.render H.restore H.restored-arch; do
    skipped "$key" "Intel session" "Rosetta unavailable"
  done
fi

say ""
say "== J. Your own copies back"
if [ -d "$PARKED" ]; then
  restore_parked || exit 1
else
  say "Nothing was parked."
fi
in_host ""
if [ "$MODE" = extended ]; then
  ask J1 "Did every Convolver window and Status stay free of Audio fault (orange)? If not, fail and say in which part."
fi
if collect_log >"$DIR/convolver-log.txt" 2>>"$LOG"; then
  check J.log "the Convolver log reports no Audio fault (the hosts' lines; auval's are left out)" no_audio_fault "$DIR/convolver-log.txt"
  say "The session's Convolver log is $DIR/convolver-log.txt; last 40 lines:"
  tail -n 40 "$CONVOLVER_LOG" | tee -a "$LOG" || LOG_FAILED=1
else
  check J.log "could not collect the Convolver log" false
fi

say ""
finish
