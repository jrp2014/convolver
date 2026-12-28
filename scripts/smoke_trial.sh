#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# HOST-31: one run, on a Mac, of the trial for an unattended release smoke
# test. It asks you nothing and asks macOS for no permission: it fetches
# scripts/smoke/trial.py and its tools from COMMIT, compiles the two small
# tools, downloads the release whose plug-in is installed (for its examples
# and bin/convolver), runs the trial in REAPER and with the installed Audio
# Unit in a host of its own, and leaves a ZIP of what it found. It installs
# nothing, and what it writes goes into a folder it makes itself. The
# programs it runs write what they always write: Convolver its log and its
# Recent Filters list, which a filter chosen in any host joins and which is
# put back as it was, and macOS its preference file for REAPER. REAPER runs
# with settings of its own in that folder, not yours (scripts/smoke/trial.py
# says what else the trial leaves alone).
#
# Usage:  bash smoke_trial.sh COMMIT [FOLDER]
# COMMIT is the commit of this repository the tools come from. FOLDER is the
# folder for everything, which must not exist yet (default: a dated folder
# in your home folder, since macOS asks before a program in Terminal may
# use Desktop, Documents or Downloads). The ZIP is trial-results.zip in FOLDER and holds
# only the files named at the end of this script: the log, the results,
# REAPER's projects and output, and the pictures and accessibility text of
# the window that shows Convolver. FOLDER is left for you to delete.
#
# It needs no permission to control other programs (Accessibility, or
# System & App Protection Override from macOS 27.3): it sends no key to
# another program and presses nothing in one. Convolver's window is worked
# in the trial's own host, from inside that program. Pictures of the window
# in REAPER are taken only where the program this runs under (Terminal)
# already may (Screen & System Audio Recording), and left out otherwise.
# CONVOLVER_TRIAL_REAPER names REAPER's program when it is not in
# /Applications, and CONVOLVER_TRIAL_VERSION the release to download when
# it is not the installed plug-in's. CONVOLVER_TRIAL_ALL_PICTURES=1 is for
# a test machine: it adds pictures of REAPER's window while it has another
# open, and of the whole screen when REAPER does not answer, which can show
# other folders and windows.
#
# It takes under ten minutes. REAPER opens and closes by itself, then a
# window of the trial's own, which floats above the others for about a
# minute and takes no keys: leave it where it is. It plays three seconds of
# quiet clicks through the Mac's sound output, whose sample rate REAPER
# changes meanwhile and the trial puts back. Quit REAPER first.
# Exit status: 0 the trial ran, 2 it could not start.
set -u
REPO=jrp2014/convolver
COMMIT=${1:-}
if [ -z "$COMMIT" ]; then
  echo "usage: bash smoke_trial.sh COMMIT [FOLDER]" >&2
  exit 2
fi
DIR=${2:-$HOME/convolver-smoke-trial-$(date +%Y%m%d-%H%M%S)}
DIR=${DIR%/}
# Made here and new, so that nothing in the folder or the ZIP is anyone else's.
if [ -e "$DIR" ] || [ -L "$DIR" ]; then
  echo "smoke_trial: $DIR exists already. Name a folder that does not exist. Nothing was run." >&2
  exit 2
fi
if ! mkdir "$DIR" || ! DIR=$(cd "$DIR" && pwd -P); then
  echo "smoke_trial: could not make $DIR. Nothing was run." >&2
  exit 2
fi
# In the folder, which is this script's own, so that it cannot be another file.
ZIP="$DIR/trial-results.zip"
TOOLS="$DIR/tools"
if ! mkdir -p "$TOOLS/reaper" "$TOOLS/smoke"; then
  echo "smoke_trial: could not make $TOOLS" >&2
  exit 2
fi
LOG="$DIR/trial-log.txt"
say() {
  printf '%s\n' "$*"
  printf '%s\n' "$*" >>"$LOG"
}
run() {
  say "\$ $*"
  # tee -i: Control-C goes to every program in the terminal, and the one
  # that writes the log must outlive the trial, which then puts things back.
  "$@" 2>&1 | tee -i -a "$LOG"
  return "${PIPESTATUS[0]}"
}

say "Convolver smoke trial (HOST-31), tools from $COMMIT, in $DIR"
run sw_vers
run uname -m

for name in reaper_check.py reaper/common.lua reaper/serve.lua smoke/trial.py smoke/window_tool.swift smoke/trial_host.m; do
  if ! curl -fsSL "https://raw.githubusercontent.com/$REPO/$COMMIT/scripts/$name" -o "$TOOLS/$name"; then
    say "Could not fetch scripts/$name from $COMMIT. Nothing was run."
    exit 2
  fi
done

WINDOW_TOOL="$TOOLS/window_tool"
TRIAL_HOST="$TOOLS/trial_host"
# For tests/smoke_trial_tests.py, where there is no compiler for the tools.
if [ "${CONVOLVER_TRIAL:-}" = script-only ]; then
  say "CONVOLVER_TRIAL=script-only: the window parts are left out."
  WINDOW_TOOL=""
  TRIAL_HOST=""
else
  if ! run xcrun swiftc -O -o "$WINDOW_TOOL" "$TOOLS/smoke/window_tool.swift" ||
    ! run xcrun clang -fobjc-arc -O -o "$TRIAL_HOST" "$TOOLS/smoke/trial_host.m" \
      -framework AppKit -framework AudioToolbox -framework CoreAudioKit -framework AVFoundation; then
    say "The tools did not compile (they need Xcode's command-line tools: xcode-select --install)."
    say "Nothing was run."
    exit 2
  fi
  # Told, not asked for: the trial leaves out what it may not do.
  run "$WINDOW_TOOL" permissions
fi

REAPER=${CONVOLVER_TRIAL_REAPER:-/Applications/REAPER.app/Contents/MacOS/REAPER}
if [ ! -x "$REAPER" ]; then
  say "REAPER is not at $REAPER (CONVOLVER_TRIAL_REAPER names it elsewhere). Nothing was run."
  exit 2
fi
if pgrep -x REAPER >/dev/null; then
  say "REAPER is running. Save your work, quit REAPER, and run the same command again. Nothing was run."
  exit 2
fi

# The release whose plug-in is installed, for its examples and bin/convolver.
VERSION=${CONVOLVER_TRIAL_VERSION:-}
for bundle in "$HOME/Library/Audio/Plug-Ins/VST3/Convolver.vst3" /Library/Audio/Plug-Ins/VST3/Convolver.vst3; do
  if [ -z "$VERSION" ] && [ -f "$bundle/Contents/Info.plist" ]; then
    VERSION=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$bundle/Contents/Info.plist" 2>/dev/null)
    say "Installed VST3: $bundle, version ${VERSION:-unknown}"
  fi
done
for bundle in "$HOME/Library/Audio/Plug-Ins/Components/Convolver.component" /Library/Audio/Plug-Ins/Components/Convolver.component; do
  if [ -f "$bundle/Contents/Info.plist" ]; then
    say "Installed Audio Unit: $bundle, version $(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$bundle/Contents/Info.plist" 2>/dev/null)"
  fi
done
if [ -z "$VERSION" ]; then
  say "No Convolver VST3 is installed in ~/Library or /Library. Install the release first. Nothing was run."
  exit 2
fi
MACHINE=$(uname -m)
PACKAGE="Convolver-$VERSION-macos-$MACHINE"
# The ZIP holds bin/ and examples/ at its top, so it gets a folder of its own.
if ! run curl -fsSL -o "$DIR/$PACKAGE.zip" "https://github.com/$REPO/releases/download/v$VERSION/$PACKAGE.zip" ||
  ! run unzip -q "$DIR/$PACKAGE.zip" -d "$DIR/$PACKAGE"; then
  say "Could not download and unpack $PACKAGE.zip from the releases page. Nothing was run."
  exit 2
fi
if [ ! -d "$DIR/$PACKAGE/examples" ] || [ ! -x "$DIR/$PACKAGE/bin/convolver" ]; then
  say "$PACKAGE.zip does not hold examples/ and bin/convolver. Nothing was run."
  exit 2
fi

arguments=(--package "$DIR/$PACKAGE" --folder "$DIR/results" --reaper "$REAPER")
if [ -n "$WINDOW_TOOL" ]; then
  arguments+=(--window-tool "$WINDOW_TOOL" --host-tool "$TRIAL_HOST")
fi
if [ "${CONVOLVER_TRIAL_ALL_PICTURES:-}" = 1 ]; then
  arguments+=(--all-pictures)
fi
say ""
say "Running the trial. REAPER opens and closes by itself, then a window that floats above the others for about"
say "a minute: leave that window where it is. It says here when it has finished."
run caffeinate -dims python3 "$TOOLS/smoke/trial.py" "${arguments[@]}"
STATUS=$?
say "The trial ended with status $STATUS."

# The ZIP holds these files of the trial's and nothing else: no sound, no
# package, none of REAPER's settings, and nothing that is in the folder
# without being named here.
cd "$DIR" || exit 2
files=(trial-log.txt)
for path in results/trial-results.tsv results/convolver-log.txt results/host-output.txt results/host-errors.txt results/remote-output.txt results/remote-errors.txt \
  results/reaper-serve.log results/*.rpp results/pictures/*.png results/trees/*.txt; do
  if [ -f "$path" ] && [ ! -L "$path" ]; then
    files+=("$path")
  fi
done
say "Results: $ZIP, holding ${#files[@]} file(s)"
if zip -q "$ZIP" "${files[@]}"; then
  open -R "$ZIP" 2>/dev/null
else
  echo "Could not write $ZIP; the results are in $DIR/results."
fi
[ "$STATUS" -eq 0 ] || exit 2
