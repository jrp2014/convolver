# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the released x86 host on a disposable Windows runner."""

import ctypes
import logging
import os
import subprocess
import time
from pathlib import Path

from pywinauto import Application, clipboard

ROOT = Path(os.environ['PROGRAMFILES(X86)']) / 'Convolver'
HOST = Path('host/vsthost.exe').resolve()
LOG = Path(os.environ['LOCALAPPDATA']) / 'Convolver/Convolver.log'
EVIDENCE = Path('vsthost-evidence').resolve()


def snapshot(app, label):
    print('OBSERVATION', label)
    for window in app.windows(visible_only=True):
        controls = [(c.class_name(), c.window_text()) for c in window.descendants() if c.window_text()]
        print(window.window_text(), controls[:110])


def start(module=None):
    args = ['/noload', str(module)] if module else ['/perf=0']
    proc = subprocess.Popen([HOST, '/nolocal', *args], cwd=HOST.parent)
    app = Application(backend='win32').connect(process=proc.pid)
    for _ in range(30):
        windows = app.windows(visible_only=False)
        candidates = [w for w in windows if w.class_name().startswith('Afx:') and w.menu()]
        if candidates:
            break
        if proc.poll() is not None:
            raise RuntimeError(f'VSTHost exited with {proc.returncode}')
        time.sleep(0.5)
    print('TOP WINDOWS', [(w.class_name(), w.window_text()) for w in windows])
    main = candidates[0]
    time.sleep(4)
    welcome = app.window(title='Please contribute!', class_name='#32770')
    if welcome.exists(timeout=1):
        print('DISMISSING', welcome.window_text())
        welcome.child_window(title='OK', class_name='Button').post_message(0xF5)
        time.sleep(2)
    print('MAIN', main.handle, main.window_text(), main.is_enabled(), 'exit', proc.poll())
    return app, main, proc


def command(main, menu):
    print('MENU', menu, 'enabled', main.menu_item(menu).is_enabled())
    main.post_message(0x111, main.menu_item(menu).item_id())
    time.sleep(0.6)


def dialog(app):
    return app.window(
        class_name='#32770', title_re=r'^(?!Please contribute!).*', visible_only=True, enabled_only=True, found_index=0
    )


def choose(app, path):
    box = dialog(app)
    box.wait('visible', timeout=5)
    print('FILE', box.window_text(), path)
    print(
        'FILE CONTROLS',
        [
            (c.class_name(), c.control_id(), c.window_text())
            for c in box.descendants()
            if c.class_name() in ('Edit', 'Button')
        ],
    )
    edits = [c for c in box.descendants(class_name='Edit') if c.is_visible()]
    if not edits:
        raise RuntimeError('No filename box')
    filename = next((e for e in edits if e.control_id() in (1148, 1152, 1001)), edits[-1])
    filename.set_edit_text(str(path))
    box.post_message(0x111, 1)
    time.sleep(1)


def attempt(name, operation):
    try:
        operation()
    except Exception:
        logging.getLogger(__name__).exception('INCOMPLETE %s', name)


def configure(app, main):
    command(main, 'Devices->Wave')
    box = dialog(app)
    combos = box.descendants(class_name='ComboBox')
    for idx, combo in enumerate(combos[:2]):
        options = combo.item_texts()
        print('DEVICE', idx, options)
        if idx == 0 and '* No Wave *' in options:
            combo.select('* No Wave *')
        if idx == 1:
            preferred = next((v for v in options if 'CABLE' in v.upper() and 'MME' in v), None)
            if preferred:
                combo.select(preferred)
        time.sleep(0.5)
    for combo in combos:
        print('WAVE OPTIONS', combo.texts())
        rates = [s for s in combo.texts() if s.strip() in {'48000', '48000 Hz'}]
        if rates:
            combo.select(rates[0])
    box.post_message(0x111, 1)
    time.sleep(2)


def audio(app, main):
    rec = 'Engine->Wave Recorder->'
    command(main, rec + 'Player File')
    choose(app, Path('examples/host-audio/transients-48000-stereo.wav').resolve())
    command(main, rec + 'Add to Input')
    command(main, rec + 'Record')
    command(main, rec + 'Play')
    time.sleep(7)
    command(main, rec + 'Stop')
    snapshot(app, 'recorder stop')
    if dialog(app).exists(timeout=2):
        choose(app, EVIDENCE / 'echo.wav')
    for f in HOST.parent.rglob('*.wav'):
        print('RECORDER WAV', f, f.stat().st_size)


def editor_checks(app, window, rate):
    editor = next(c for c in window.descendants() if c.class_name() == 'ConvolverVST3Window')
    controls = {c.control_id(): c for c in editor.children()}
    controls[101].click()
    time.sleep(1)
    print('Bypass status', controls[103].window_text())
    controls[101].click()
    controls[120].post_message(0xF5)
    other = 44100 if rate == 48000 else 48000
    basename = f'identity-{other}-stereo'
    choose(app, ROOT / 'presets' / basename / (basename + '.vstpreset'))
    time.sleep(1)
    print('Refusal', [(i, controls[i].window_text()) for i in (102, 103, 122, 123)])
    for control_id, value in ((202, '-12'), (222, '50')):
        ctrl = controls[control_id]
        ctrl.set_focus()
        ctrl.set_edit_text(value)
        ctrl.send_message(0x100, 13, 0)
        print('Committed', control_id, ctrl.window_text())
    controls[401].click()
    time.sleep(0.5)
    print('COPY DIAGNOSTICS', clipboard.GetData())


def prepare_wave_device():
    if ctypes.windll.winmm.waveOutGetNumDevs():
        return
    setup = Path('cable/VBCABLE_Setup_x64.exe').resolve()
    driver = Application(backend='win32').start(str(setup), work_dir=str(setup.parent))
    for _ in range(15):
        for window in driver.windows():
            for button in window.descendants(class_name='Button'):
                if button.window_text().replace('&', '').lower().strip() == 'install driver':
                    print('Installing virtual output with vendor setup')
                    button.post_message(0xF5)
                    for _ in range(20):
                        time.sleep(1)
                        if ctypes.windll.winmm.waveOutGetNumDevs():
                            return
                    snapshot(driver, 'driver installer')
                    return
        time.sleep(1)
    snapshot(driver, 'driver selection')


def main():
    EVIDENCE.mkdir(exist_ok=True)
    attempt('virtual Wave device', prepare_wave_device)
    module = Path(os.environ['COMMONPROGRAMFILES(X86)']) / 'VST3/Convolver.vst3/Contents/x86-win/Convolver.vst3'
    print('Wave device counts', ctypes.windll.winmm.waveInGetNumDevs(), ctypes.windll.winmm.waveOutGetNumDevs())
    app, window, proc = start(module)
    snapshot(app, 'plug-in loaded')
    attempt('configure wave', lambda: configure(app, window))
    print(LOG.read_text(errors='replace')[-1500:])
    rate = 48000 if '48000 Hz' in LOG.read_text(errors='replace').split('Started at')[-1] else 44100
    name = f'echo-{rate}-stereo'
    command(window, 'PlugIn->Load Program')
    choose(app, ROOT / 'presets' / name / (name + '.vstpreset'))
    command(window, 'PlugIn->Window->Edit')
    snapshot(app, 'after preset import and editor open')
    attempt('wave recording', lambda: audio(app, window))
    attempt('editor checks', lambda: editor_checks(app, window, rate))
    command(window, 'Performance->Export')
    choose(app, EVIDENCE / 'echo.vsthostperf')
    command(window, 'Performance->Save')
    snapshot(app, 'saved performance')
    window.post_message(0x10)
    for _ in range(8):
        if proc.poll() is not None:
            break
        snapshot(app, 'closing')
        for w in app.windows(visible_only=True):
            if w.window_text() == 'Please contribute!':
                for b in w.descendants(class_name='Button'):
                    if b.window_text() == 'OK':
                        b.post_message(0xF5)
        time.sleep(1)
    if proc.poll() is None:
        print('Host remained open after close request; starting fresh from exported performance')
        proc.terminate()
    proc.wait(timeout=10)
    app, window, proc = start()
    snapshot(app, 'reopened performance 0')
    if 'Convolver' not in str([c.window_text() for c in window.descendants()]):
        command(window, 'Performance->Import')
        choose(app, EVIDENCE / 'echo.vsthostperf')
    attempt('reopen editor', lambda: command(window, 'PlugIn->Window->Edit'))
    snapshot(app, 'reopened editor')
    print(LOG.read_text(errors='replace')[-6000:])


if __name__ == '__main__':
    main()
