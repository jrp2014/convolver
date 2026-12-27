#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# usage: run.sh <tag> ; env SPIKE_TAKE_FOCUS optional
tag=$1
ax=0
ay=0
Xvfb :77 -screen 0 800x560x24 >/dev/null 2>&1 &
xv=$!
export DISPLAY=:77
sleep 1
if [ -n "$SPIKE_WM" ]; then openbox >/dev/null 2>&1 & sleep 1; fi
./host "$PWD/${SPIKE_PROGRAM:-window}" >"out-$tag.txt" 2>"err-$tag.txt" &
hp=$!
sleep 3
xwininfo -root -tree | grep -E "Plain X11|window\"|has no name" | head -8 >"tree-$tag.txt"
# click in the Gain field (host at 40,40; area at 30,60; field near bottom-left)
eval "$(xwininfo -root -tree | awk '/560x330\+30\+60/ {split($NF,a,"+"); print "ax="a[2]"; ay="a[3]}')"
echo "area at $ax,$ay" >>"tree-$tag.txt"
xdotool mousemove $((ax+${SPIKE_GAIN_X:-160})) $((ay+305)) click 1
sleep 0.5
xdotool type --delay 40 -- "-3.5"
sleep 0.5
# click Bypass
xdotool mousemove $((ax+540)) $((ay+27)) click 1
sleep 0.5
# click Choose
xdotool mousemove $((ax+450)) $((ay+27)) click 1
sleep 0.5
# click the field again, then move the pointer off the plug-in area (still over the host) and type
xdotool mousemove $((ax+${SPIKE_GAIN_X:-160})) $((ay+305)) click 1
sleep 0.3
xdotool mousemove $((ax+200)) $((ay-30))
sleep 0.3
xdotool type --delay 40 -- "9"
sleep 0.5
import -window root "shot-$tag.png"
# memory of the window program and what it started (kB, proportional share)
for p in $(pgrep -f "$PWD/${SPIKE_PROGRAM:-window} " ; pgrep -f WebKit); do
  awk -v n="$(tr '\0' ' ' <"/proc/$p/cmdline" | cut -c1-40)" '/^Pss:/ {s+=$2} END {print s, n}' "/proc/$p/smaps_rollup" 2>/dev/null
done >"mem-$tag.txt"
kill $hp; sleep 0.3; kill $xv 2>/dev/null
wait 2>/dev/null
