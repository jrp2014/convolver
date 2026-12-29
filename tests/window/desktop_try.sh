#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Tries the Linux plug-in window (VST3-13) on a person's own Ubuntu
# desktop, for what a machine without a screen, sound or input devices
# cannot show: something heard, a real pointer and keyboard through the
# desktop's compositor, the desktop's own scaling, and a screen reader
# that speaks. The records of 26 and 27 December 2026
# (docs/archive/test-results/2026-12-26-linux-window-desktops/ and
# 2026-12-27-linux-window-hosts/) say what was already tried without them.
#
# Usage, from a clone of the repository:
#   tests/window/desktop_try.sh prepare
#       Installs what the build, its tests and Ardour need (asks for the
#       password once, for apt), fetches the VST3 SDK, builds the plug-in
#       with both window programs, runs the automated window tests, puts
#       the plug-in in ~/.vst3 and example files in the work folder, and
#       prints the steps to do by hand.
#   tests/window/desktop_try.sh run FACE HOST [ARGUMENT...]
#       Starts a host (ardour, reaper, ...) with the window program FACE
#       (qt6 or gtk4; "any" leaves the choice to the plug-in, as a
#       released package does) and the Convolver log in the work folder.
#   tests/window/desktop_try.sh steps
#       Prints the steps again.
#   tests/window/desktop_try.sh report
#       Writes report.txt in the work folder: the machine, the versions,
#       the automated tests' results and the Convolver log. Nothing else of
#       the machine is read. Send that file back with the answers.
#
# The work folder is ~/convolver-window-try, or CONVOLVER_TRY_DIR.

set -euo pipefail

repository=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
work=${CONVOLVER_TRY_DIR:-$HOME/convolver-window-try}
build=$work/build
log=$work/convolver.log
examples=$work/examples

say() {
  printf '\n== %s\n' "$*"
}

packages() {
  local build_packages=(
    build-essential cmake git python3 pkg-config libsndfile1-dev
    qt6-base-dev libgtk-4-dev libx11-dev libx11-xcb-dev
  )
  # What the automated window tests start: a display, window managers, the
  # accessibility bus and the tools that click, type and take pictures.
  local test_packages=(
    xvfb openbox mutter xwayland xdotool x11-utils x11-xserver-utils dbus
    at-spi2-core python3-gi gir1.2-atspi-2.0 imagemagick qt6-gtk-platformtheme
  )
  if ! command -v apt-get >/dev/null; then
    echo "This machine has no apt-get. Install the equivalents of: ${build_packages[*]} ${test_packages[*]} ardour" >&2
    return 1
  fi
  say "Installing packages (apt asks for your password)"
  local as_root=(sudo)
  if [ "$(id -u)" -eq 0 ]; then
    as_root=()
  fi
  "${as_root[@]}" apt-get update
  "${as_root[@]}" apt-get install -y "${build_packages[@]}" "${test_packages[@]}" ardour
}

bundle() {
  find "$build/VST3" -maxdepth 2 -name Convolver.vst3 -print -quit 2>/dev/null
}

prepare() {
  mkdir -p "$work"
  packages

  say "Fetching the VST3 SDK"
  python3 "$repository/scripts/release/sources.py" --latest --fetch --cache "$work/downloads" \
    --destination "$work/sources" vst3sdk vst3-base vst3-cmake vst3-pluginterfaces vst3-public-sdk

  say "Building the plug-in and both window programs (a few minutes)"
  cmake -S "$repository" -B "$build" -DCMAKE_BUILD_TYPE=Release \
    -DCONVOLVER_BUILD_VST3=ON -DCONVOLVER_VST3_SDK="$work/sources/vst3sdk" \
    -DCONVOLVER_BUILD_LINUX_WINDOW=ON
  cmake --build "$build" --parallel "$(getconf _NPROCESSORS_ONLN)" --target convolver_window_suite

  say "Running the automated window tests (about five minutes; they use displays of their own)"
  # Their result goes into the report; a failure does not stop the rest.
  if ctest --test-dir "$build" -L window --parallel 2 --output-on-failure >"$work/ctest.txt" 2>&1; then
    echo "All passed."
  else
    echo "Some failed: see $work/ctest.txt. Carry on with the steps all the same."
  fi
  grep -E 'Test +#|tests passed|tests failed' "$work/ctest.txt" || true

  say "Installing the plug-in for this user's hosts"
  local built
  built=$(bundle)
  if [ -z "$built" ]; then
    echo "The build left no Convolver.vst3 under $build/VST3." >&2
    return 1
  fi
  mkdir -p "$HOME/.vst3"
  if [ -e "$HOME/.vst3/Convolver.vst3" ]; then
    mv "$HOME/.vst3/Convolver.vst3" "$HOME/.vst3/Convolver.vst3.before-window-try-$(date +%Y%m%d-%H%M%S)"
    echo "The Convolver.vst3 that was in ~/.vst3 is kept beside the new one, renamed."
  fi
  cp -R "$built" "$HOME/.vst3/Convolver.vst3"
  ls "$HOME/.vst3/Convolver.vst3/Contents/"*-linux/

  say "Making the example files"
  mkdir -p "$examples"
  python3 "$repository/examples/try/generate.py" --output "$examples" --rate 48000
  cp "$repository/examples/host-audio/transients-48000-stereo.wav" "$examples/"
  printf 'This is not a sound file.\n' >"$examples/not-a-filter.wav"

  steps
}

run() {
  local face=${1:-}
  case $face in
    qt6 | gtk4 | any) shift ;;
    *)
      echo "usage: $0 run qt6|gtk4|any HOST [ARGUMENT...]" >&2
      return 2
      ;;
  esac
  if [ $# -eq 0 ]; then
    echo "usage: $0 run qt6|gtk4|any HOST [ARGUMENT...]" >&2
    return 2
  fi
  mkdir -p "$work"
  printf '%s  desktop_try.sh: starting %s with the %s window program\n' "$(date '+%Y-%m-%d %H:%M:%S')" "$1" "$face" >>"$log"
  if [ "$face" = any ]; then
    # The plug-in's own choice: Qt 6, or GTK 4 where Qt cannot run.
    unset CONVOLVER_WINDOW_FACE
    CONVOLVER_LOG=$log exec "$@"
  fi
  CONVOLVER_LOG=$log CONVOLVER_WINDOW_FACE=$face exec "$@"
}

steps() {
  local script=$repository/tests/window/desktop_try.sh
  cat <<EOF

== Steps by hand (about thirty minutes). Note each answer by its number.

Files: $examples
  transients-48000-stereo.wav   the audio to play: clicks, then tones
  echo.txt                      a filter you cannot miss: each click comes back three times
  small-room.txt                a second filter
  not-a-filter.wav              a file Convolver must refuse

Start Ardour with the Qt window program:
  $script run qt6 ardour

In Ardour: choose the PulseAudio or ALSA backend at 48 kHz, make a new
session, import transients-48000-stereo.wav onto a stereo track, turn on
loop playback, add the plug-in Convolver to that track and double-click it
to open its window. Start with the volume low.

 1. The window. Is Convolver's window inside Ardour's plug-in window, with
    Choose Filter..., "No filter loaded" and Bypass on its top line and
    Gain, Gain mode, Mix and Latency under it, sharp and nothing cut off?
 2. Sound. Click Choose Filter... and open echo.txt. Did the dialog open in
    front of Ardour? Does the window name echo.txt, and do you HEAR each
    click come back three times?
 3. Bypass. Click Bypass: does the echo stop and the window say Bypassed?
    Click it again: is the echo back?
 4. Space. Click Bypass once more, then press Space twice. Did Space switch
    Bypass both times, and leave Ardour's transport alone? Turn Bypass off
    if it is on, resume playback if needed and check that the echo is back.
 5. A refused file. Choose Filter..., open not-a-filter.wav. Does the window
    say it could not load it, and does the echo play on?
 6. The keyboard after the dialog. Choose Filter..., press Escape, then press
    Space. Did Space open the dialog again (good), or start or stop Ardour
    (the fault looked for)? Close any reopened dialog with Escape and
    resume playback if needed. Try five times in all and count the faults.
 7. Resizing. Drag Ardour's plug-in window larger, then smaller. Does
    Convolver's window follow, with nothing cut off or left blank?
 8. Closing with the dialog open. Choose Filter..., then close Ardour's
    plug-in window by its title bar. If the desktop does not let you
    while the dialog is open (GNOME 50 did not), say so and go on. If it
    does, is the dialog gone too? Double-click Convolver again: is the
    window back, still naming echo.txt, with no old dialog?
 9. Scaling. In Settings > Displays set Scale to 200%, and to a fractional
    scale such as 125% if it is offered. Close and reopen Convolver's
    window at each. Are the controls and text the right size and sharp?
    Put the scale back afterwards.
10. Orca. Press Super+Alt+S, click in Convolver's window and press Tab
    through it. Does Orca name every control (Choose Filter, Bypass, Gain,
    Gain value, Gain mode, Mix, Mix value, Latency)? Load small-room.txt:
    does Orca say "Loaded small-room.txt."? Open not-a-filter.wav: does it
    say "Problem:" and why? Press Super+Alt+S to turn Orca off. Load
    echo.txt again and listen for the three repeats.
11. Gain. With echo.txt playing, set Gain mode to Manual and drag Gain
    down: does the sound get quieter as you drag, and does the box follow?
    Type -6 in the box and press Return: does it show -6 and play at that
    level? Type "loud" and press Return: is it refused with the desktop's
    bell or flash, the box showing -6 again? Ctrl-click the slider: is it
    back at 0, the box showing 0? Ardour's Undo is for edits on its
    timeline and takes no plug-in's settings, so leave Ctrl+Z alone here
    (step 18 asks about REAPER's).
12. Mix and Latency. Drag Mix to Dry: do the echoes go and the clicks
    stay? Ctrl-click it: are they back? Choose another Latency: does the
    sound go on, and does the note beside the menu say what it adds?
13. Two at once. Add a second Convolver on another track and open both
    windows. Does each show its own filter and settings, and does a
    change in one leave the other alone?
14. A saved session. Set Gain to -6 and Latency to 1024, save, quit
    Ardour, start it the same way and open the session. Does echo.txt
    still play, does the window open again, and does it show -6 and 1024?
15. Going back. Change the filter to small-room.txt and, without saving,
    reopen the session with the window still open (Session > Recent, and
    do not save). Does the window show echo.txt, -6 and 1024 again?

Then the GTK window program: quit Ardour and start it with
  $script run gtk4 ardour
16. Repeat steps 2, 4, 6, 11 and 12 and note any difference from the Qt
    window.

Then the plug-in's own choice, as a released package starts it:
  $script run any ardour
17. Which window opens: the Qt one, as in steps 1 to 15, or the GTK one,
    as in step 16? With it open, this names its program in a terminal:
      pgrep -af convolver-window

If REAPER is installed, the same in REAPER (its own program path in place
of "reaper" if it is not on the PATH):
  $script run any reaper
18. Leave "Send all keyboard input to plug-in" off. Repeat steps 1, 2,
    4, 6, 7, 11, 13 and 14 there. Bring REAPER's main window to the
    front before clicking Bypass in the FX window. Does Space change
    Bypass without starting playback? Try Space on Choose Filter too.
    Set Gain to -6 with Return. Click in the box and replace it with -3.
    With -3 still showing, does Escape restore -6 and leave the FX
    window open? After step 11's
    Ctrl-click, one press of Ctrl+Z with REAPER's main window in front:
    does Gain go back to -6, in the box and on the slider, and nothing
    else change?

Afterwards:
  $script report
and send back $work/report.txt with the answers.
EOF
}

version_of() {
  # The first line a program prints for --version, or "not installed".
  if command -v "$1" >/dev/null; then
    "$@" 2>&1 | head -n 1
  else
    echo "not installed"
  fi
}

package_version() {
  dpkg-query -W -f '${Version}' "$1" 2>/dev/null || echo "not installed"
}

report() {
  local out=$work/report.txt built
  mkdir -p "$work"
  built=$(bundle)
  {
    echo "Linux window (VST3-13) on a desktop: report of $(date '+%Y-%m-%d %H:%M:%S %Z')"
    echo
    echo "Source: $(git -C "$repository" rev-parse HEAD 2>/dev/null || echo unknown)" \
      "$(git -C "$repository" status --porcelain 2>/dev/null | grep -q . && echo '(with local changes)' || true)"
    echo "System: $(sed -n 's/^PRETTY_NAME="\(.*\)"$/\1/p' /etc/os-release), $(uname -m), kernel $(uname -r)"
    echo "Machine: $(systemd-detect-virt 2>/dev/null || echo unknown) (none means not a virtual machine)"
    echo "Session: ${XDG_SESSION_TYPE:-unknown}, desktop ${XDG_CURRENT_DESKTOP:-unknown}"
    echo "GNOME Shell: $(version_of gnome-shell --version)"
    echo "Mutter: $(version_of mutter --version)"
    echo "Xwayland: $(package_version xwayland)"
    echo "Qt 6: $(package_version qt6-base-dev)"
    echo "GTK 4: $(package_version libgtk-4-dev)"
    echo "Ardour: $(package_version ardour)"
    echo "REAPER: $(command -v reaper || echo 'not on the PATH')"
    echo "Orca: $(package_version orca)"
    if command -v gsettings >/dev/null; then
      echo "Text scale: $(gsettings get org.gnome.desktop.interface text-scaling-factor 2>/dev/null || echo unknown)"
      echo "Experimental display features: $(gsettings get org.gnome.mutter experimental-features 2>/dev/null || echo unknown)"
    fi
    if command -v xrandr >/dev/null && [ -n "${DISPLAY:-}" ]; then
      echo "Screens:"
      xrandr --current 2>/dev/null | grep -E ' connected|\*' | sed 's/^/  /' || true
    fi
    echo
    echo "The plug-in in ~/.vst3:"
    if [ -d "$HOME/.vst3/Convolver.vst3" ]; then
      (cd "$HOME/.vst3/Convolver.vst3/Contents" && sha256sum -- *-linux/*) | sed 's/^/  /'
    else
      echo "  none"
    fi
    echo "The build: ${built:-none}"
    echo
    echo "Automated window tests:"
    if [ -f "$work/ctest.txt" ]; then
      grep -E 'Test +#|tests passed|tests failed|faces_test \(' "$work/ctest.txt" | sed 's/^/  /' || true
    else
      echo "  not run"
    fi
    echo
    echo "Convolver log ($log):"
    if [ -f "$log" ]; then
      sed 's/^/  /' "$log"
    else
      echo "  none"
    fi
  } >"$out"
  echo "Wrote $out"
}

case ${1:-prepare} in
  prepare) prepare ;;
  run)
    shift
    run "$@"
    ;;
  steps) steps ;;
  report) report ;;
  *)
    sed -n '3,30p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
    exit 2
    ;;
esac
