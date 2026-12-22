#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
Xvfb :78 -screen 0 800x560x24 >/dev/null 2>&1 &
xv=$!
export DISPLAY=:78
sleep 1
/usr/libexec/at-spi-bus-launcher --launch-immediately >/dev/null 2>&1 &
sleep 1
export GTK_MODULES=gail:atk-bridge NO_AT_BRIDGE=0 GNOME_ACCESSIBILITY=1
dbus-send --session --print-reply --dest=org.a11y.Bus /org/a11y/bus org.freedesktop.DBus.Properties.Set string:org.a11y.Status string:IsEnabled variant:boolean:true >/dev/null 2>&1
./host "$PWD/${SPIKE_PROGRAM:-window}" >out-a11y.txt 2>err-a11y.txt &
hp=$!
sleep 3
timeout 20 /usr/bin/python3.12 -I a11y.py
kill $hp; sleep 0.3; kill $xv 2>/dev/null; pkill -f at-spi-bus-launcher; pkill -f at-spi2-registryd
wait 2>/dev/null
