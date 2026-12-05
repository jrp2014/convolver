# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the released x86 host on a disposable Windows runner."""

import ctypes
import os
import subprocess
import time
from pathlib import Path

from pywinauto import Application


def print_windows(app):
    for window in app.windows():
        print('WINDOW', window.class_name(), window.window_text())
        controls = [(ctrl.class_name(), ctrl.window_text()) for ctrl in window.descendants() if ctrl.window_text()]
        print('CONTROLS', controls[:90])


def main():
    root = Path(os.environ['PROGRAMFILES(X86)']) / 'Convolver'
    bundle = Path(os.environ['COMMONPROGRAMFILES(X86)']) / 'VST3' / 'Convolver.vst3'
    module = bundle / 'Contents/x86-win/Convolver.vst3'
    if not module.is_file():
        raise FileNotFoundError(module)
    print('Wave devices in/out', ctypes.windll.winmm.waveInGetNumDevs(), ctypes.windll.winmm.waveOutGetNumDevs())
    host = Path('host/vsthost.exe').resolve()
    process = subprocess.Popen([host, '/noload', '/nolocal', str(module)], cwd=host.parent)
    app = Application(backend='win32').connect(process=process.pid)
    time.sleep(5)
    print_windows(app)
    main_window = next(w for w in app.windows() if w.menu() and 'VSTHost' in w.window_text())
    print('MENUS', main_window.menu().get_properties())
    print('LOADED MODULES')
    subprocess.run(['tasklist', '/fi', f'PID eq {process.pid}', '/m', 'Convolver.vst3'], check=True)
    preset = root / 'presets/echo-48000-stereo/echo-48000-stereo.vstpreset'
    if not preset.is_file():
        raise FileNotFoundError(preset)
    item = main_window.menu_item('PlugIn->Load Program')
    item.select()
    dialog = app.window(class_name='#32770')
    dialog.wait('visible', 8)
    dialog.child_window(class_name='Edit', found_index=0).set_edit_text(str(preset))
    dialog.child_window(control_id=1).click()
    time.sleep(3)
    print_windows(app)
    main_window.menu_item('PlugIn->Window->Edit').select()
    time.sleep(2)
    print_windows(app)


if __name__ == '__main__':
    main()
