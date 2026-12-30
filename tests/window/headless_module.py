# SPDX-License-Identifier: GPL-2.0-or-later
"""PLUG-112, VST3-13: the plug-in's library needs no desktop library and no display.

Usage: headless_module.py MODULE [VALIDATOR BUNDLE]

A saved project must load and render on a machine with no display and no
desktop libraries. The plug-in's side of the Linux window uses one, the X11
client library (libxcb), and loads it itself only when a host opens the
window (plugins/window/holder.cpp). So MODULE, the plug-in's library, must
name no desktop library for the dynamic linker to load with it and must
import none of their functions.

With VALIDATOR and BUNDLE (a build without sanitizers, whose library any
program can load), the VST3 SDK's validator also scans the plug-in and
plays through it, once with no display named and once with one named, as
on a desktop. Each time the dynamic linker's own list of what it loaded
(LD_DEBUG=libs) must hold no desktop library, so nothing connected to a
display, and must come from one process, so no window program was started.
The release build runs this on the packaged plug-in too
(tests/release/package_smoke.py).

Exit code 77 means readelf or nm was not found (skipped).
"""

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

# The package probe holds the same list, for the libraries in its own process.
DESKTOP = re.compile(
    r'^lib(xcb|X11|Xext|Xau|Xdmcp|Xrender|Xi|Xcursor|Xrandr|xkb|Qt|gtk|gdk|wayland|glib|gobject|gio|cairo|pango'
    r'|atk|atspi|dbus|GL|EGL)',
)
FUNCTIONS = re.compile(r'\b(xcb_\w+|X[A-Z][A-Za-z]+|gtk_\w+|gdk_\w+|g_\w+|wl_\w+)\b')


def run(command, **options):
    return subprocess.run(
        command, check=False, text=True, errors='replace', stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **options
    )


def symbols(command):
    """What readelf or nm prints; one that fails has shown nothing about the library."""
    result = run(command)
    if result.returncode:
        raise SystemExit(f'{command[0]} could not read the plug-in library: {result.stdout[-2000:]}')
    return result.stdout


def main():
    module = sys.argv[1]
    if not shutil.which('readelf') or not shutil.which('nm'):
        print('readelf or nm was not found; skipped.')
        return 77
    named = re.findall(r'\(NEEDED\).*?\[(.*?)\]', symbols(['readelf', '-d', module]))
    if not named:
        raise SystemExit(f'{module} names no library at all: not read as a shared library')
    desktop = [name for name in named if DESKTOP.match(name)]
    if desktop:
        raise SystemExit(f'the plug-in library names desktop libraries, so it cannot load without them: {desktop}')
    imported = sorted(set(FUNCTIONS.findall(symbols(['nm', '-D', '--undefined-only', module]))))
    if imported:
        raise SystemExit(f'the plug-in library imports desktop functions: {imported[:10]}')
    print(f'{Path(module).name} names {", ".join(named)}: no desktop library.')
    if len(sys.argv) == 2:
        return 0

    validator, bundle = sys.argv[2], sys.argv[3]
    plain = {key: value for key, value in os.environ.items() if key not in ('DISPLAY', 'WAYLAND_DISPLAY')}
    # A display's name is enough: connecting to it would take libxcb.
    for display, env in (
        ('no display', plain),
        ('a display named', {**plain, 'DISPLAY': ':0', 'WAYLAND_DISPLAY': 'wayland-0'}),
    ):
        result = run([validator, bundle], env={**env, 'LD_DEBUG': 'libs'})
        lines = re.findall(r'^\s*(\d+):\s+calling init: (.+)$', result.stdout, flags=re.MULTILINE)
        loaded = sorted({path for _, path in lines})
        if result.returncode or not re.search(r'\b[1-9]\d* tests passed, 0 tests failed', result.stdout):
            print(result.stdout[-4000:])
            raise SystemExit(f'the SDK validator did not pass with {display}')
        if not any(Path(path).name == Path(module).name for path in loaded):
            raise SystemExit(f'the dynamic linker did not list the plug-in library among what it loaded: {loaded}')
        desktop = [path for path in loaded if DESKTOP.match(Path(path).name)]
        if desktop:
            raise SystemExit(f'scanning and playing with {display} loaded desktop libraries: {desktop}')
        processes = sorted({process for process, _ in lines})
        if len(processes) != 1:
            raise SystemExit(f'scanning and playing with {display} started other programs: processes {processes}')
        print(
            f'The SDK validator passed with {display}; one process, {len(loaded)} libraries loaded, '
            'none of the desktop.'
        )
    return 0


if __name__ == '__main__':
    sys.exit(main())
