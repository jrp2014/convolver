#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Guided smoke test of a signed release candidate on a Mac, about 55
# minutes: the host test a release needs (docs/develop/releasing.md#production-gates),
# on the files each installer installed:
#   VST3 and Audio Unit on Apple silicon (REAPER, GarageBand), and
#   VST3 and Audio Unit from the Intel package under Rosetta (REAPER),
# plus a project saved with the previous release reopened, and a
# configuration list that follows the host's sample rate and channels.
# See docs/develop/host-testing.md#smoke-test-for-a-release; HOST-15
# replaced the per-release scripts kept outside the repository with this one.
#
# Common journeys come first and corner cases last. The test filters are
# the packaged echo (each sound back 3 times, 0.3 s apart: a falling
# staircase on the meter) and repeat (each sound back once, 0.25 s later:
# a double hit), so a switch between them is clear by ear and on the meter.
# Automatic checks print PASS or FAIL; manual steps pause and ask what you
# saw, in Convolver's window: the badge beside the filter's name (Active,
# Mismatch, Load failed), the facts under it, and Technical details; the
# host's Status parameter line is the Status: line of Copy Diagnostics.
# Everything goes to smoke-log.txt in FOLDER, with the session's Convolver
# log beside it.
#
# Usage:  bash mac_smoke.sh FOLDER RUN_ID [PREVIOUS]
# RUN_ID is the "Plug-in distribution candidates" run (release.yml) on the
# tag. Given RUN_ID and an empty FOLDER, the script downloads the two signed
# Mac candidates (as `gh run download RUN_ID -n candidate-macos-arm64
# -n candidate-macos-x86_64` would). PREVIOUS is the published release whose
# project part B saves; by default the latest published release.
#
# Order: (A) automatic signing, Gatekeeper and command-line checks; (B) the
# previous release, installed by its own installer, saves a REAPER project;
# (C) the new Apple silicon installer over it;
# (D) REAPER from one command, three times, the first under load
# (ROBUST-16); (E) the old project reopened, and Auto
# (Estimated); (F) a list that follows the host's format in REAPER: 48 and
# 96 kHz, reopened without its files, the shipped formats.txt, a
# six-channel track and the Reservoir example saved and reopened; (G)
# GarageBand, with Reservoir saved and reopened; (H) the Intel installer and REAPER
# under Rosetta; (I) corner cases: no entry for 44.1 kHz shows Mismatch, and
# a file that does not fit is refused while the list plays; (J) your own
# copies back and the session's Convolver log saved. Four steps (in C, F
# and twice in I) capture a window for the user guides into FOLDER/screenshots.
#
# Every installer installs for you only, in ~/Library, which needs no
# password (HOST-19). Hosts would also load a copy installed for all users
# in /Library, so before parts B and H the script looks there too and
# removes any copy with its uninstaller: the one step that asks for your
# password, after a line naming what it removes.
set -u

REPO=jrp2014/convolver
DIR=${1:?usage: mac_smoke.sh FOLDER RUN_ID [PREVIOUS]}
RUN_ID=${2:-}
PREVIOUS=${3:-}
mkdir -p "$DIR" || exit 1
DIR=$(cd "$DIR" && pwd) || exit 1
LOG="$DIR/smoke-log.txt"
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

LOG_FAILED=0
say() { printf '%s\n' "$*" | tee -a "$LOG" || LOG_FAILED=1; }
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
  read -r _
}
ask() {
  printf '\n??? %s\n    Type what you saw, then Return: ' "$1"
  local answer
  read -r answer
  say "MANUAL: $1"
  say "  -> $answer"
}
# Screenshots for the user guides (jrp, 13 December 2026): macOS's own
# window capture, saved in FOLDER/screenshots. Never a gate: a capture
# that is cancelled or refused is logged and the test goes on.
SHOTS="$DIR/screenshots"
shot() {
  local file="$SHOTS/$1.png"
  pause "Screenshot for the guides ($1): $2 Then press Return here, and click that window (Esc skips). If macOS asks to let Terminal record the screen, allow it and take this one again by hand with Command-Shift-4, Space and a click, and send it with the log."
  mkdir -p "$SHOTS" && rm -f "$file" && screencapture -i -W -o "$file" 2>>"$LOG"
  if [ -s "$file" ]; then say "SCREENSHOT: $file"; else say "SCREENSHOT skipped: $1"; fi
}
check() {
  local name=$1
  shift
  say "\$ $*"
  if "$@" >>"$LOG" 2>&1; then
    PASSED=$((PASSED + 1))
    say "PASS  $name"
  else
    FAILED=$((FAILED + 1))
    FAILURES="$FAILURES
  $name"
    say "FAIL  $name (details above in $LOG)"
  fi
}
rate_steps() {
  printf 'set REAPER to %s Hz (File > Project settings: tick Project sample rate and choose %s; Preferences > Audio > Device: Request sample rate %s, then Apply)' "$1" "$1" "$1"
}
version_of() { defaults read "$1/Contents/Info.plist" CFBundleShortVersionString 2>/dev/null || echo none; }
find_one() { find "$DIR" -maxdepth 2 -name "$1" | head -n 1; }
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
stop_auval() {
  [ -n "$AUVAL_PID" ] || return 0
  pkill -P "$AUVAL_PID" 2>/dev/null
  kill "$AUVAL_PID" 2>/dev/null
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
  if [ -n "$INTEL_INSTALLED" ]; then restore_arm || status=1; fi
  restore_parked || status=1
  if [ "$LOG_FAILED" -ne 0 ]; then
    echo "The smoke log is incomplete. Could not write $LOG." >&2
    status=1
  fi
  exit "$status"
}
trap on_exit EXIT
trap 'exit 130' INT TERM

: >"$LOG" || exit 1
say "Convolver release smoke test, $(date -u '+%Y-%m-%d %H:%M UTC')"
say "EVIDENCE os_build $(sw_vers -buildVersion) (macOS $(sw_vers -productVersion)), $(uname -m), $(sysctl -n machdep.cpu.brand_string 2>/dev/null)"
say "EVIDENCE REAPER $(version_of "$REAPER_BUNDLE"), GarageBand $(version_of "$GARAGEBAND")"

if [ -n "$RUN_ID" ] && [ -z "$(find_one 'macos-arm64-candidate.json')" ]; then
  say ""
  say "== Downloading the candidates from run $RUN_ID"
  run gh run download "$RUN_ID" -R "$REPO" -n candidate-macos-arm64 -n candidate-macos-x86_64 -D "$DIR"
fi

ARM_RECEIPT=$(find_one 'macos-arm64-candidate.json')
X86_RECEIPT=$(find_one 'macos-x86_64-candidate.json')
ARM_PKG=$(find_one 'Convolver-*-macos-arm64.pkg')
X86_PKG=$(find_one 'Convolver-*-macos-x86_64.pkg')
ARM_ZIP=$(find_one 'Convolver-*-macos-arm64.zip')
X86_ZIP=$(find_one 'Convolver-*-macos-x86_64.zip')
for needed in "$ARM_RECEIPT" "$X86_RECEIPT" "$ARM_PKG" "$X86_PKG" "$ARM_ZIP" "$X86_ZIP"; do
  [ -n "$needed" ] || {
    say "Both Mac candidates are needed in $DIR (receipt, .pkg and .zip of each)."
    exit 1
  }
done
receipt_field() { /usr/bin/python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))[sys.argv[2]])' "$1" "$2"; }
VERSION=$(receipt_field "$ARM_RECEIPT" version)
COMMIT=$(receipt_field "$ARM_RECEIPT" source_commit)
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
say "EVIDENCE file $(basename "$ARM_PKG") $(sha_of "$ARM_PKG")"
say "EVIDENCE file $(basename "$X86_PKG") $(sha_of "$X86_PKG")"

say ""
say "== A1. Checksums, signatures, notarization and Gatekeeper"
verify_receipt() {
  /usr/bin/python3 - "$1" <<'PY'
import hashlib, json, pathlib, sys
receipt_path = pathlib.Path(sys.argv[1])
receipt = json.loads(receipt_path.read_text())
folder = receipt_path.parent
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
check "arm64 files match their receipt, signed and notarized" verify_receipt "$ARM_RECEIPT"
check "x86_64 files match their receipt, signed and notarized" verify_receipt "$X86_RECEIPT"
for pkg in "$ARM_PKG" "$X86_PKG"; do
  check "$(basename "$pkg") signature" pkgutil --check-signature "$pkg"
  check "$(basename "$pkg") notarization ticket" xcrun stapler validate "$pkg"
  xattr -w com.apple.quarantine "0083;$(printf %x "$(date +%s)");Safari;" "$pkg"
  check "Gatekeeper accepts $(basename "$pkg") as a Safari download" spctl --assess --type install -vv "$pkg"
done

say ""
say "== A2. The ZIPs (unzipped into $WORK, for the tools, examples and checker)"
# Only this run's own work folder, inside FOLDER: earlier runs keep theirs.
rm -rf "$WORK"
mkdir -p "$WORK"
unzip -q "$ARM_ZIP" -d "$WORK/arm64"
unzip -q "$X86_ZIP" -d "$WORK/x86_64"
ARM="$WORK/arm64"
X86="$WORK/x86_64"
cp "$ARM/examples/host-audio/"transients-*.wav "$WORK/" 2>/dev/null
for name in echo-48000-stereo echo-44100-stereo; do
  cp -R "$ARM/examples/$name" "$WORK/"
done
# The audible list for parts F and I: the echo at 48 kHz, the repeat at
# 96 kHz and nothing for 44.1 kHz. It has a folder of its own, so that part
# F can move it away and reopen the project without its files.
LIST_DIR="$WORK/audible-list"
mkdir -p "$LIST_DIR"
cp -R "$ARM/examples/echo-48000-stereo" "$ARM/examples/repeat-96000-stereo" "$LIST_DIR/"
LIST="$LIST_DIR/echo-48k-repeat-96k.txt"
printf '%s\n' echo-48000-stereo/filter.cfg repeat-96000-stereo/filter.cfg >"$LIST"
check "VERSION.txt says Release" grep -qx 'Release.' "$ARM/VERSION.txt"
run "$ARM/bin/convolver" --version
FIRST="$ARM/examples/first-use/stereo"
check "CLI renders the first-use example" "$ARM/bin/convolver" --filter "$FIRST/filter.cfg" --input "$FIRST/input.wav" --output "$WORK/cli-arm64.wav"
check "CLI render matches expected.wav" "$ARM/bin/convolver" --compare "$WORK/cli-arm64.wav" "$FIRST/expected.wav"
FORMATS="$ARM/examples/first-use/formats"
check "CLI plays formats.txt's 96 kHz entry for its 96 kHz input" "$ARM/bin/convolver" --filter "$FORMATS/formats.txt" --input "$FORMATS/input.wav" --output "$WORK/cli-formats.wav"
check "formats.txt render matches its expected.wav" "$ARM/bin/convolver" --compare "$WORK/cli-formats.wav" "$FORMATS/expected.wav"
check "the audible list is valid" "$ARM/bin/convolver" --validate "$LIST"
ROSETTA=yes
arch -x86_64 /usr/bin/true 2>/dev/null || ROSETTA=""
if [ -n "$ROSETTA" ]; then
  check "Intel CLI renders under Rosetta" arch -x86_64 "$X86/bin/convolver" --filter "$FIRST/filter.cfg" --input "$FIRST/input.wav" --output "$WORK/cli-x86_64.wav"
  check "Intel render matches expected.wav" "$ARM/bin/convolver" --compare "$WORK/cli-x86_64.wav" "$FIRST/expected.wav"
else
  say "Rosetta is not installed (softwareupdate --install-rosetta): part H will be skipped."
fi
CHECKER="$WORK/reaper_check.py"
mkdir -p "$WORK/reaper"
FETCHED=yes
for name in reaper_check.py reaper/common.lua reaper/first.lua reaper/reopen.lua reaper/soak.lua; do
  curl -fsSL "https://raw.githubusercontent.com/$REPO/$COMMIT/scripts/$name" -o "$WORK/$name" || FETCHED=""
done
if [ -n "$FETCHED" ]; then
  say "Fetched scripts/reaper_check.py and its ReaScripts in scripts/reaper/ from $COMMIT."
else
  say "Could not fetch reaper_check.py and its ReaScripts from $COMMIT; the automatic REAPER runs are skipped."
  CHECKER=""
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
check "VST3 is $PREVIOUS before the upgrade" test "$(version_of "$USER_VST3")" = "$PREVIOUS"
check "Audio Unit is $PREVIOUS before the upgrade" test "$(version_of "$USER_AU")" = "$PREVIOUS"
SAVED="$WORK/saved-with-$PREVIOUS.rpp"
pause "Open REAPER; dismiss anything it or macOS asks first (microphone, audio device, evaluation screen), and set the audio device to 48 kHz. New project at 48 kHz: put $WORK/transients-48000-stereo.wav on a stereo track, insert Convolver (VST3), load $WORK/echo-48000-stereo/echo-48000-stereo.vstpreset from the preset menu, set Gain to -3 dB, save as $SAVED and quit REAPER."
ask "B1. Echo on the meter (each click back 3 times, 0.3 s apart)? Gain -3 dB? Saved?"

say ""
say "== C. The new Apple silicon installer over it, as a user would run it"
run open "$ARM_PKG"
shot mac-installer-destination "Click through the installer to Destination Select and choose Install for me only, but do not continue yet."
pause "Click through the installer. In Destination Select choose Install for me only (not the default, all users): it needs no password. Keep the selected items. If macOS shows any warning, note its exact words first."
ask "C1. Installer warnings (exact text), or none"
check "installed for you only: nothing in /Library" no_copies_for_all_users
check "VST3 is $VERSION" test "$(version_of "$USER_VST3")" = "$VERSION"
check "Audio Unit is $VERSION" test "$(version_of "$USER_AU")" = "$VERSION"
check "installed VST3 is arm64" test "$(lipo -archs "$USER_VST3/Contents/MacOS/Convolver")" = arm64
check "installed VST3 signature holds" codesign --verify --strict "$USER_VST3"
check "installed Audio Unit signature holds" codesign --verify --strict "$USER_AU"
reset_au_cache
check "auval passes" auval -v aufx Conv CONV
check "examples/ installed" test -d "$SUPPORT/examples"
INSTALLED_FORMATS="$SUPPORT/examples/first-use/formats/formats.txt"
check "the formats list is installed" test -f "$INSTALLED_FORMATS"
[ -f "$INSTALLED_FORMATS" ] || INSTALLED_FORMATS="$FORMATS/formats.txt"

say ""
say "== D. VST3 on Apple silicon: REAPER from one command, three times (about 6 minutes)"
if [ -n "$CHECKER" ] && [ -x "$REAPER_APP" ]; then
  say "REAPER must be closed and its audio device at 48 kHz. Answer any dialog REAPER shows."
  say "The first run has auval working in another process, the load under which 1.0.0's"
  say "first run rendered the reopened project silent (ROBUST-16); the other two run alone."
  for attempt in 1 2 3; do
    if [ "$attempt" = 1 ]; then
      (
        end=$((SECONDS + 600))
        while [ "$SECONDS" -lt "$end" ]; do auval -v aufx Conv CONV >/dev/null 2>&1; done
      ) &
      AUVAL_PID=$!
    fi
    check "HOST vst3 arm64 run $attempt of 3: REAPER render, save and reopen match the CLI (reaper_check.py)" /usr/bin/python3 "$CHECKER" --package "$ARM" --zip "$ARM_PKG"
    stop_auval
    result=$(find "$ARM" -maxdepth 2 -name result.md -path '*reaper-check-*' | sort | tail -n 1)
    [ -n "$result" ] && cat "$result" >>"$LOG"
  done
else
  say "Skipped (no checker or no REAPER)."
fi

say ""
say "== E. The $PREVIOUS project in $VERSION, and Auto (Estimated) (about 3 minutes)"
pause "Open REAPER, open $SAVED, open Convolver's window and play the first 7 s."
ask "E1. Echo still there (falling staircase on the meter)? Gain still -3 dB? Window says $VERSION?"
pause "While it plays, choose Auto (Estimated) from the menu at the start of the Gain row, then toggle bypass in the window."
ask "E2. Did the Gain box show Estimated's figure at once, and the level on the meter follow it? Did bypass remove the echo and bring it back?"
pause "Quit REAPER (don't save)."

say ""
say "== F. A list that follows the host's format, and Reservoir saved, in REAPER (about 14 minutes)"
LIST_PROJECT="$WORK/list-follows-format.rpp"
pause "Open REAPER and $(rate_steps 48000). New project; put $WORK/transients-48000-stereo.wav on a stereo track, insert Convolver (VST3), and in its window Choose Filter > Choose File... > $LIST. Play the first 7 s, and open Technical details in the window."
ask "F1. Each click back 3 times, a falling staircase on the meter? Window: badge Active, Sample rate 48000 Hz, Channels 2 in -> 2 out? List entry names echo-48000-stereo?"
shot window-reaper-stereo "Close Technical details, turn on REAPER's repeat (R) and play, so that the Output section's meters move, and make Convolver's window fully visible."
pause "Stop, and turn REAPER's repeat off (R)."
pause "Close Convolver's window. Stop, $(rate_steps 96000), and play the first 7 s again (REAPER resamples the clip)."
ask "F2. With the window closed, now each click back only ONCE, a quarter of a second later (a double hit on the meter)? Then open the window: badge Active, Sample rate 96000 Hz? List entry names repeat-96000-stereo?"
pause "Save the project as $LIST_PROJECT and quit REAPER."
run mv "$LIST_DIR" "$LIST_DIR-moved-away"
pause "The list's folder is moved away. Open REAPER, open $LIST_PROJECT (still 96 kHz) and play 7 s. Then stop, $(rate_steps 48000), and play 7 s again."
ask "F3. Without the list's files: the double hit at 96 kHz, then the staircase at 48 kHz? Any message about missing files?"
run mv "$LIST_DIR-moved-away" "$LIST_DIR"
pause "Still at 48 kHz: in Convolver's window, Choose File... > $INSTALLED_FORMATS (the shipped example, the installed copy) and play 5 s; open Technical details. Then $(rate_steps 96000), and play 5 s."
ask "F4. At 48 kHz: List entry names stereo/filter.cfg, Sample rate 48000 Hz; at 96 kHz: stereo-96000.cfg and 96000 Hz? (This filter is a short room, so read the window rather than listen.)"
pause "Now $(rate_steps 48000). Insert a NEW track, give it six channels (its Route button, then Track channels: 6), put $WORK/transients-48000-stereo.wav on it, insert Convolver (VST3) and Choose File... > $INSTALLED_FORMATS. Play 5 s and watch the track's meter."
ask "F5. Window: badge Active, Channels 2 in -> 6 out? List entry names crossover/filter.cfg? Button labelled Outputs, with no 5.1 speaker names? Six meter bars moving, with bars 3 and 6 (the tweeters) clearly lower, about 19 dB?"
# PLUG-45: the Reservoir example puts about 63 MiB of filter data in the
# project for each instance, close to the 64 MiB limit; saving and reopening
# it is checked once in a real host at each release.
RESERVOIR_PROJECT="$WORK/reservoir.rpp"
pause "Stop. Mute the six-channel track from F5 (its M button). On the FIRST track (the stereo one), in Convolver's window Choose Filter > Try an Example > Reservoir, and play the first 10 s. Then save the project as $RESERVOIR_PROJECT, note roughly how long saving took, and quit REAPER."
run ls -l "$RESERVOIR_PROJECT"
pause "Open REAPER, open $RESERVOIR_PROJECT, note roughly how long opening took, open Convolver's window on the first track and play the first 10 s."
ask "F6. Reservoir (Try an Example): after each click a long, dark wash that keeps ringing, before and after reopening? Window after reopening: reservoir.txt, badge Active? Did saving and opening each take a few seconds at most (say how long)?"
# PLUG-109, PLUG-110 and EDGE-2 (21 December 2026): Details shows that it
# scrolls even where macOS hides scroll bars, and the window resizes.
pause "Set System Settings > Appearance > Show scroll bars to When scrolling. In Convolver's window open Technical details, without scrolling it yet."
ask "F7. Did the window keep its size, with a scroll bar beside Details before you scroll? Scrolling, do you reach the Log line, with About these figures ending in a full sentence?"
pause "Close Technical details. Drag the corner of REAPER's window holding Convolver to make it wider and taller, then close Convolver's window and open it again."
ask "F8. Did Convolver's window follow the drag, with the plot taking the extra room and nothing cut off? Did it reopen at the size you gave it?"
# PLUG-110: in the editor test on macOS 27 most Tabs leave the focus where it
# is and the test moves it on, so a host has to show Tab at work.
pause "Turn System Settings > Keyboard > Keyboard navigation on. In Convolver's window choose Show: Response, click in the Gain box and press Tab until the focus is back in the Gain box. Then turn Keyboard navigation off and do the same again."
ask "F9. With Keyboard navigation on, did Tab reach the menus, buttons and sliders too, each scrolled into view? With it off, did it still go between the Gain box, the plot and the Mix box? Did it stick anywhere, or leave Convolver's window for REAPER's?"
pause "Set Keyboard navigation and Show scroll bars back as you had them, and quit REAPER (don't save)."

say ""
say "== G. Audio Unit on Apple silicon: GarageBand (about 9 minutes)"
pause "Open GarageBand; dismiss anything it or macOS asks first (microphone, audio device, What's New, sound library). New empty project (44.1 kHz), drag $WORK/transients-44100-stereo.wav onto an audio track, and add Convolver (Audio Units > Convolver) to that track."
ask "G1. Does the window say No filter loaded and Show > Details say $VERSION?"
# The installed copy, as the user guide says: in jrp's 1.2.7 run GarageBand
# refused filter.cfg itself, chosen in this script's folder in Downloads
# (AU-22).
pause "In the window, Choose File..., press Command-Shift-G and open $SUPPORT/examples/echo-44100-stereo/filter.cfg, then play the first 7 s. Then bypass it in the plug-in's header and play again."
ask "G2. Window: badge Loaded, Sample rate 44100 Hz? Each click back 3 times, a falling staircase on the meter, and none when bypassed?"
# AU-22, about a minute: GarageBand's Audio Unit hosting process never reads
# the Downloads folder, and Convolver should say so and keep playing. The
# copy goes in a new folder of its own there, whatever FOLDER is, and only
# that folder is removed.
if DOWNLOADS_COPY=$(mktemp -d "$HOME/Downloads/convolver-g3.XXXXXX") && run cp -R "$WORK/echo-44100-stereo" "$DOWNLOADS_COPY/"; then
  pause "Turn the plug-in's bypass off. In the window, Choose File..., press Command-Shift-G and open $DOWNLOADS_COPY/echo-44100-stereo/filter.cfg. Then play the first 7 s again."
  ask "G3. Does Could not load identify the copy in Downloads and Still playing the installed example? Does the red box say macOS prevents this Audio Unit from reading Downloads and suggest copying the folder to Music/Convolver? Badge still Loaded and each click back 3 times on the meter? Open Technical details and record the reason under Failed load details."
  # PLUG-109, PLUG-110: opening the details never grows the window, so near
  # the bottom of the screen it stays on it.
  pause "Close Technical details. Move GarageBand's Convolver window down until its bottom edge is near the bottom of the screen, then open Technical details again."
  ask "G3a. Does the window keep its size and stay on the screen, playback at its foot included, with a scroll bar beside Details?"
  pause "Close Technical details and try to drag the corner of GarageBand's Convolver window wider."
  ask "G3b. Could you resize it? If so, did Convolver's window follow, the plot taking the room, with nothing cut off?"
  run rm -rf "$DOWNLOADS_COPY"
else
  say "Could not copy the example into a new folder in $HOME/Downloads: G3 skipped."
fi
# PLUG-45: Reservoir's 63 MiB of saved state, through GarageBand's
# out-of-process Audio Unit host.
RESERVOIR_BAND="$WORK/reservoir.band"
pause "Turn the plug-in's bypass off. In Convolver's window Choose Filter > Try an Example > Reservoir, and play the first 10 s. Then File > Save As..., save the project as $RESERVOIR_BAND (press Command-Shift-G for the folder), note roughly how long saving took, and quit GarageBand."
pause "Open $RESERVOIR_BAND in GarageBand (File > Open...), open Convolver's window and play the first 10 s."
ask "G4. Reservoir: after each click a long, dark wash that keeps ringing, before and after reopening? Window after reopening: reservoir.txt, badge Loaded? Did saving and opening each take a few seconds at most (say how long)?"
pause "Quit GarageBand (don't save)."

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

if [ -n "$ROSETTA" ]; then
  say ""
  say "== H. The Intel installer, in REAPER under Rosetta (about 8 minutes)"
  uninstall_for_all_users || exit 1
  say "The Apple silicon plug-ins in ~/Library are removed (put back at the end of this part)"
  say "and the Intel installer installs its own there, for you only (no password)."
  INTEL_INSTALLED=yes
  run rm -rf "$USER_VST3" "$USER_AU" || exit 1
  run installer -pkg "$X86_PKG" -target CurrentUserHomeDirectory || exit 1
  reset_au_cache
  check "Intel VST3 is $VERSION" test "$(version_of "$USER_VST3")" = "$VERSION"
  check "installed Intel VST3 is x86_64 only" test "$(lipo -archs "$USER_VST3/Contents/MacOS/Convolver")" = x86_64
  check "installed Intel Audio Unit is x86_64 only" test "$(lipo -archs "$USER_AU/Contents/MacOS/Convolver")" = x86_64
  check "installed Intel VST3 signature holds" codesign --verify --strict "$USER_VST3"
  check "installed Intel Audio Unit signature holds" codesign --verify --strict "$USER_AU"
  check "auval passes the Intel Audio Unit under Rosetta" arch -x86_64 auval -v aufx Conv CONV
  WRAPPER="$WORK/reaper-under-rosetta.sh"
  printf '#!/bin/bash\nexec arch -x86_64 "%s" "$@"\n' "$REAPER_APP" >"$WRAPPER"
  chmod +x "$WRAPPER"
  if [ -n "$CHECKER" ] && [ -x "$REAPER_APP" ]; then
    say "REAPER now starts under Rosetta; set it back to 48 kHz if asked, and answer any rescan dialog."
    check "HOST vst3 x86_64 rosetta: REAPER render, save and reopen match (reaper_check.py)" /usr/bin/python3 "$CHECKER" --package "$X86" --zip "$X86_PKG" --reaper "$WRAPPER"
    result=$(find "$X86" -maxdepth 2 -name result.md -path '*reaper-check-*' | tail -n 1)
    [ -n "$result" ] && cat "$result" >>"$LOG"
  fi
  say "Starting REAPER under Rosetta for the Audio Unit."
  "$WRAPPER" >/dev/null 2>&1 &
  pause "In Activity Monitor's CPU view, find REAPER and read its Kind column. Then in REAPER: new project at 48 kHz, put $WORK/transients-48000-stereo.wav on a stereo track, insert Convolver from the AU list (AU: Convolver), and in its window Choose File... > $WORK/echo-48000-stereo/filter.cfg. Play the first 7 s, then toggle bypass."
  ask "H1. REAPER's Kind is Intel? Details says $VERSION, badge Loaded, Sample rate 48000 Hz? Echo staircase on the meter, gone when bypassed?"
  pause "Quit REAPER (don't save)."
  restore_arm || exit 1
  check "Apple silicon VST3 $VERSION in place" test "$(version_of "$USER_VST3")" = "$VERSION"
  check "Apple silicon VST3 is arm64 again" test "$(lipo -archs "$USER_VST3/Contents/MacOS/Convolver")" = arm64
else
  say "Part H skipped: no Rosetta."
fi

say ""
say "== I. Corner cases: a rate the list has no entry for, and a file that does not fit (about 5 minutes)"
pause "Open REAPER (Apple silicon), open $LIST_PROJECT (saved at 96 kHz), then $(rate_steps 48000). Play 5 s: the staircase. Stop, $(rate_steps 44100), and play 7 s."
ask "I1. At 44.1 kHz: silence on the meter, the badge Mismatch (orange), and usable rates visible before the entry names, without scrolling?"
shot window-rate-mismatch "Keep Mismatch showing in Convolver's window (the orange box and the badge)."
pause "Stop, $(rate_steps 48000), and play 7 s."
ask "I2. Back at 48 kHz: the staircase again and the badge Active, without choosing the list again?"
pause "While the staircase plays, Choose File... > $WORK/echo-44100-stereo/filter.cfg in Convolver's window (a 44.1 kHz filter)."
ask "I3. Staircase still playing and badge Active? Does Could not load name echo-44100-stereo/filter.cfg and Still playing name echo-48000-stereo/filter.cfg from echo-48k-repeat-96k.txt? Does the red box say 'The new filter is for 44100 Hz. REAPER is running at 48000 Hz.' and suggest 'Choose a filter made for 48000 Hz.'?"
shot window-refused-rate "Keep the refusal showing in Convolver's window (the red box and the note)."
pause "Quit REAPER (don't save)."

say ""
say "== J. Your own copies back"
if [ -d "$PARKED" ]; then
  restore_parked || exit 1
else
  say "Nothing was parked."
fi
ask "J1. Did Convolver's window or Status show Audio fault (orange) at any point? If so, in which part."
if collect_log >"$DIR/convolver-log.txt" 2>>"$LOG"; then
  check "the Convolver log reports no Audio fault (the hosts' lines; auval's are left out)" no_audio_fault "$DIR/convolver-log.txt"
  say "The session's Convolver log is $DIR/convolver-log.txt; last 40 lines:"
  tail -n 40 "$CONVOLVER_LOG" | tee -a "$LOG"
else
  check "could not collect the Convolver log" false
fi

say ""
say "Automatic checks: $PASSED passed, $FAILED failed.$FAILURES"
say "Keep $SAVED: it is the project saved with $PREVIOUS."
say "Done. Send $LOG, $DIR/convolver-log.txt and $SAVED to Claude (pbcopy < \"$LOG\"), with the screenshots in $SHOTS if any were taken."
[ "$FAILED" -eq 0 ]
