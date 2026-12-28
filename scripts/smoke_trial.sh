#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# HOST-31: one run, on a Mac, of the trial for an unattended release smoke
# test. It asks nothing once it has started: it fetches scripts/smoke/trial.py
# and its tools from COMMIT, compiles the two Swift tools, downloads the
# release whose plug-in is installed (for its examples and bin/convolver),
# runs the trial in REAPER and with the installed Audio Unit, and leaves a
# ZIP of what it found. It installs nothing. Everything it writes is in a
# folder it makes itself, but for one copy of an example in a new folder in
# Downloads, which the trial removes again, and Convolver's own Recent
# Filters list, which it puts back as it was. REAPER runs with settings of
# its own in that folder, not yours (scripts/smoke/trial.py says what else
# the trial leaves alone).
#
# Usage:  bash smoke_trial.sh COMMIT [FOLDER]
# COMMIT is the commit of this repository the tools come from. FOLDER is the
# folder for everything, which must not exist yet (default: a dated folder
# in your home folder, which an Audio Unit hosted out of process can read,
# unlike Downloads). The ZIP is trial-results.zip in FOLDER and holds only
# the files named at the end of this script: the log, the results, REAPER's
# projects and output, and the pictures and accessibility trees of the
# window that shows Convolver. FOLDER is left for you to delete.
#
# The window parts need two macOS permissions for the program this runs
# under (Terminal): Accessibility, to read and work another program's
# window and send it keys, and Screen Recording, for the pictures. When one
# is missing the script has macOS ask for it and stops; allow it in System
# Settings > Privacy & Security, then run the command again (with a FOLDER,
# name another: the first one exists by then). Terminal keeps both
# permissions afterwards, until you take them away there.
# CONVOLVER_TRIAL_REAPER names REAPER's program when it is not in
# /Applications, and CONVOLVER_TRIAL_VERSION the release to download when
# it is not the installed plug-in's. CONVOLVER_TRIAL_ALL_PICTURES=1 is for
# a test machine: it adds pictures of file dialogs, and of the whole screen
# when REAPER does not answer, which can show other folders and windows.
#
# Do not use the Mac while it runs (about ten minutes): it presses real
# keys, and a part of the trial ends, failed, when another program comes to
# the front. It plays three seconds of quiet clicks through the Mac's
# sound output. Quit REAPER first.
# Exit status: 0 the trial ran, 2 it could not start, 3 a permission is missing.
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
  "$@" 2>&1 | tee -a "$LOG"
  return "${PIPESTATUS[0]}"
}

say "Convolver smoke trial (HOST-31), tools from $COMMIT, in $DIR"
run sw_vers
run uname -m

for name in reaper_check.py reaper/common.lua reaper/serve.lua smoke/trial.py smoke/window_tool.swift smoke/au_host.swift; do
  if ! curl -fsSL "https://raw.githubusercontent.com/$REPO/$COMMIT/scripts/$name" -o "$TOOLS/$name"; then
    say "Could not fetch scripts/$name from $COMMIT. Nothing was run."
    exit 2
  fi
done

WINDOW_TOOL="$TOOLS/window_tool"
AU_HOST="$TOOLS/au_host"
# For tests/smoke_trial_tests.py, which has no Swift compiler: without the
# window tool nothing answers what REAPER asks on a first start on a Mac.
if [ "${CONVOLVER_TRIAL:-}" = script-only ]; then
  say "CONVOLVER_TRIAL=script-only: the window parts are left out."
  WINDOW_TOOL=""
  AU_HOST=""
else
  if ! run xcrun swiftc -O -o "$WINDOW_TOOL" "$TOOLS/smoke/window_tool.swift" ||
    ! run xcrun swiftc -O -o "$AU_HOST" "$TOOLS/smoke/au_host.swift"; then
    say "The Swift tools did not compile (they need Xcode's command-line tools: xcode-select --install)."
    say "Nothing was run."
    exit 2
  fi
  if ! run "$WINDOW_TOOL" permissions ask; then
    say ""
    say "A permission is missing for the program this runs under (Terminal), and macOS has been asked to offer it."
    say "In System Settings > Privacy & Security, turn it on under Accessibility (screen=yes accessibility=no above)"
    say "or under Screen & System Audio Recording (screen=no). If macOS asks to quit and reopen it, do."
    say "Then run the same command again (with a folder named, name another). Nothing was run."
    exit 3
  fi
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
  arguments+=(--window-tool "$WINDOW_TOOL" --au-tool "$AU_HOST")
fi
if [ "${CONVOLVER_TRIAL_ALL_PICTURES:-}" = 1 ]; then
  arguments+=(--all-pictures)
fi
# The trial copies one example into Downloads. Reading that folder now
# brings up macOS's question about it, if it has one, while someone is there.
if [ -z "$WINDOW_TOOL" ]; then
  :
elif ls "$HOME/Downloads" >/dev/null 2>&1; then
  say "Downloads can be read."
else
  say "Downloads cannot be read from here: the trial will leave out its check of a filter chosen there."
fi
say ""
say "Running the trial. Leave the Mac alone until it says it has finished."
run caffeinate -dims python3 "$TOOLS/smoke/trial.py" "${arguments[@]}"
STATUS=$?
say "The trial ended with status $STATUS."

# The ZIP holds these files of the trial's and nothing else: no sound, no
# package, none of REAPER's settings, and nothing that is in the folder
# without being named here.
cd "$DIR" || exit 2
files=(trial-log.txt)
for path in results/trial-results.tsv results/convolver-log.txt results/au-host.txt \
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
