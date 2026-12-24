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
# Automatic checks print PASS or FAIL; manual steps pause and ask what you
# saw, in Convolver's window: the badge beside the filter's name (Active,
# Mismatch, Load failed), the facts under it, and Technical details; the
# host's Status parameter line is the Status: line of Copy Diagnostics.
# smoke.json records individual checks. Keep the transcript and Convolver log beside it.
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
# (D) REAPER under load; (E) the old project reopened; (F) list rates,
# with mismatch and refusal pictures in the window pass;
# (G) GarageBand; (H) the Intel installer and REAPER under Rosetta;
# (J) restoration and the Convolver log. The former I questions keep their
# IDs inside F. Four optional guide captures go into FOLDER/screenshots.
# CONVOLVER_SMOKE=core omits the window walkthrough. The default (window)
# includes it in F and G. Extended adds two plain D runs, F3–F6, G4, I1–I3 and Q7 restart.
#
# Every installer installs for you only, in ~/Library, which needs no
# password (HOST-19). Hosts would also load a copy installed for all users
# in /Library, so before parts B and H the script looks there too and
# removes any copy with its uninstaller: the one step that asks for your
# password, after a line naming what it removes.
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
  read -r _ || exit 1
}
# One record per check. A recording failure stops the session, with
# restoration still handled by the exit trap.
guide() {
  /usr/bin/python3 -u "$WORK/smoke.py" "$DIR" "$@" 2>&1 | tee -a "$LOG"
  local pipeline_status=("${PIPESTATUS[@]}")
  if [ "${pipeline_status[1]}" -ne 0 ]; then LOG_FAILED=1; fi
  if [ "${pipeline_status[0]}" -ne 0 ] || [ "$LOG_FAILED" -ne 0 ]; then exit 1; fi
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
  guide check "$key" "$result" "$name" "${ACTUAL_VERSION:-}"
}
installed() {
  local ACTUAL_VERSION
  ACTUAL_VERSION=$(version_of "$3")
  check "$1" "$2" test "$ACTUAL_VERSION" = "$4"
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
  say "Send $DIR/smoke.json, $LOG, $DIR/convolver-log.txt and $SAVED, plus any screenshots in $DIR/screenshots."
  [ "$LOG_FAILED" -eq 0 ] || return 1
  guide finish
  [ "$FAILED" -eq 0 ]
}

# Source the real functions in tests without starting an installation.
if [ "${BASH_SOURCE[0]}" != "$0" ]; then return 0; fi
set -u

REPO=jrp2014/convolver
DIR=${1:?usage: mac_smoke.sh FOLDER RUN_ID [PREVIOUS]}
RUN_ID=${2:-}
PREVIOUS=${3:-}
MODE=${CONVOLVER_SMOKE:-window}
case "$MODE" in
  core|window) RUNS=1 ;;
  extended) RUNS=3 ;;
  *) echo "CONVOLVER_SMOKE must be core, window or extended." >&2; exit 1 ;;
esac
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

trap on_exit EXIT
trap 'exit 130' INT TERM

: >"$LOG" || exit 1
say "Convolver release smoke test, $(date -u '+%Y-%m-%d %H:%M UTC')"
say "Walkthrough: $MODE"
# Never leave a finished record from a previous attempt next to a new log.
: >"$DIR/smoke.json" || exit 1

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
rm -rf "$WORK"
mkdir -p "$WORK" || exit 1
# Fetch the matching questions before parking anything.
curl -fsSL "https://raw.githubusercontent.com/$REPO/$COMMIT/scripts/release/smoke.py" -o "$WORK/smoke.py" || exit 1
guide start "$MODE" "$VERSION" "$COMMIT" "$PREVIOUS" \
  "$(sw_vers -buildVersion)" "$(sw_vers -productVersion)" "$(uname -m)" "$(sysctl -n machdep.cpu.brand_string 2>/dev/null)" \
  "$(version_of "$REAPER_BUNDLE")" "$(version_of "$GARAGEBAND")" \
  "$(basename "$ARM_PKG")" "$(sha_of "$ARM_PKG")" "$(basename "$X86_PKG")" "$(sha_of "$X86_PKG")"

say ""
say "== A1. Local receipt checks and Gatekeeper"
verify_receipt() {
  /usr/bin/python3 - "$1" <<'PY'
import hashlib, json, pathlib, sys
receipt_path = pathlib.Path(sys.argv[1])
receipt = json.loads(receipt_path.read_text(encoding='utf-8'))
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
check A.arm "arm64 files match their receipt, signed and notarized" verify_receipt "$ARM_RECEIPT"
check A.intel "x86_64 files match their receipt, signed and notarized" verify_receipt "$X86_RECEIPT"
for pkg in "$ARM_PKG" "$X86_PKG"; do
  check "A.quarantine.$(basename "$pkg")" "quarantine $(basename "$pkg") for Gatekeeper" xattr -w com.apple.quarantine "0083;$(printf %x "$(date +%s)");Safari;" "$pkg"
  check "A.gatekeeper.$(basename "$pkg")" "Gatekeeper accepts $(basename "$pkg") as a Safari download" spctl --assess --type install -vv "$pkg"
done

say ""
say "== A2. The ZIPs (unzipped into $WORK, for the tools, examples and checker)"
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
# Candidate CI renders the examples and compares this list with its entries.
FORMATS="$ARM/examples/first-use/formats"
ROSETTA=yes
if ! arch -x86_64 /usr/bin/true 2>/dev/null; then
  ROSETTA=""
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
installed B.vst3 "VST3 is $PREVIOUS before the upgrade" "$USER_VST3" "$PREVIOUS"
installed B.au "Audio Unit is $PREVIOUS before the upgrade" "$USER_AU" "$PREVIOUS"
SAVED="$WORK/saved-with-$PREVIOUS.rpp"
guide previous

say ""
say "== C. The new Apple silicon installer over it, as a user would run it"
run open "$ARM_PKG"
guide installer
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
    guide check "D.render$attempt" skip "Native REAPER render" "Checker or REAPER unavailable"
  done
fi

say ""
say "== E. Upgrade and F. List and window in REAPER"
guide reaper "$INSTALLED_FORMATS"
pause "Quit REAPER (don't save)."

say "== G. Audio Unit on Apple silicon: GarageBand"
guide garageband "$SUPPORT"
pause "Quit GarageBand (don't save)."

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
    say "REAPER now starts under Rosetta; set it back to 48 kHz if asked, and answer any rescan dialog."
    check H.render "HOST vst3 x86_64 rosetta: REAPER render, save and reopen match (reaper_check.py)" /usr/bin/python3 "$CHECKER" --package "$X86" --zip "$X86_PKG" --reaper "$WRAPPER"
    result=$(find "$X86" -maxdepth 2 -name result.md -path '*reaper-check-*' | tail -n 1)
    if [ -n "$result" ]; then cat "$result" >>"$LOG" || LOG_FAILED=1; fi
  else
    guide check H.render skip "Intel REAPER render" "Checker or REAPER unavailable"
  fi
  say "Starting REAPER under Rosetta for the VST3 and Audio Unit."
  "$WRAPPER" >/dev/null 2>&1 &
  guide intel
  pause "Quit REAPER (don't save)."
  restore_arm || exit 1
  check H.restore "Apple silicon VST3 $VERSION in place" test "$(version_of "$USER_VST3")" = "$VERSION"
  check H.restored-arch "Apple silicon VST3 is arm64 again" test "$(lipo -archs "$USER_VST3/Contents/MacOS/Convolver")" = arm64
else
  say "Part H skipped: no Rosetta."
  for key in H.vst3 H.au H.vst3-arch H.au-arch H.vst3-signature H.au-signature H.auval H.render H.restore H.restored-arch; do
    guide check "$key" skip "Intel session" "Rosetta unavailable"
  done
fi

say ""
say "== J. Your own copies back"
if [ -d "$PARKED" ]; then
  restore_parked || exit 1
else
  say "Nothing was parked."
fi
guide fault
if collect_log >"$DIR/convolver-log.txt" 2>>"$LOG"; then
  check J.log "the Convolver log reports no Audio fault (the hosts' lines; auval's are left out)" no_audio_fault "$DIR/convolver-log.txt"
  say "The session's Convolver log is $DIR/convolver-log.txt; last 40 lines:"
  tail -n 40 "$CONVOLVER_LOG" | tee -a "$LOG" || LOG_FAILED=1
else
  check J.log "could not collect the Convolver log" false
fi

say ""
finish
