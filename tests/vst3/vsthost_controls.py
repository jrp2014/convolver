# SPDX-License-Identifier: GPL-2.0-or-later
"""One-off integration measurement for VSTHost 1.58 x86. Run on a fresh CI desktop only."""

import ctypes as ct
import re
import struct
import sys
import time
import wave
from ctypes import wintypes as wt
from pathlib import Path

pid = int(sys.argv[1])
work = Path(sys.argv[2])
user = ct.windll.user32
kernel = ct.windll.kernel32
user.GetClipboardData.restype = wt.HANDLE
kernel.GlobalLock.restype = ct.c_void_p
kernel.GlobalLock.argtypes = [wt.HANDLE]
kernel.GlobalUnlock.argtypes = [wt.HANDLE]
callback = ct.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
user.SendMessageTimeoutW.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM, wt.UINT, wt.UINT, ct.POINTER(ct.c_size_t)]
user.SendMessageTimeoutW.restype = wt.LPARAM
command = 0x111
click = 0xF5


def ours(hwnd):
    owner = wt.DWORD()
    user.GetWindowThreadProcessId(hwnd, ct.byref(owner))
    return owner.value == pid


def windows(parent=None):
    result = []

    @callback
    def collect(hwnd, _):
        if ours(hwnd):
            result.append(hwnd)
        return True

    if parent:
        user.EnumChildWindows(parent, collect, 0)
    else:
        user.EnumWindows(collect, 0)
    return result


def kind(hwnd):
    buf = ct.create_unicode_buffer(256)
    user.GetClassNameW(hwnd, buf, len(buf))
    return buf.value


def send(hwnd, msg, w=0, param=0):
    if not hwnd or not ours(hwnd):
        raise RuntimeError('Control missing')
    result = ct.c_size_t()
    if not user.SendMessageTimeoutW(hwnd, msg, w, param, 2, 2500, ct.byref(result)):
        raise RuntimeError(f'No response: {hwnd}, message {msg}')
    return result.value


def label(hwnd):
    buf = ct.create_unicode_buffer(256)
    send(hwnd, 13, len(buf), ct.addressof(buf))
    return buf.value


def post(hwnd, action):
    if not ours(hwnd) or not user.PostMessageW(hwnd, command, action, 0):
        raise RuntimeError(f'Could not choose {action}')


def describe():
    for hwnd in windows():
        if user.IsWindowVisible(hwnd):
            print('Host window', hwnd, kind(hwnd), label(hwnd))
            for child in windows(hwnd):
                if user.IsWindowVisible(child) and (
                    kind(child).startswith(('Afx:', 'Convolver')) or kind(hwnd) == '#32770'
                ):
                    print('  ', child, kind(child), user.GetDlgCtrlID(child), label(child)[:80])


def editor():
    for top in windows():
        for child in windows(top):
            if kind(child) == 'ConvolverVST3Window':
                return child
    return None


def dialog():
    for top in windows():
        if kind(top) == '#32770' and user.IsWindowVisible(top):
            if label(top) == 'Please contribute!':
                print('Dismissing startup reminder')
                user.PostMessageW(top, 16, 0, 0)
                time.sleep(0.3)
                continue
            return top
    return None


def wait_for(find, seconds=4):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        found = find()
        if found:
            return found
        time.sleep(0.15)
    return None


def choose(path):
    time.sleep(0.5)
    box = wait_for(dialog)
    if not box:
        print('No file dialog', path.name)
        return False
    title = label(box)
    print('Dialog:', title)
    if path.name == 'echo.wav' and title != 'Choose Filter':
        describe()
        return False
    items = windows(box)
    yes = user.GetDlgItem(box, 6)
    if yes and user.IsWindowVisible(yes) and 'recording' in path.name:
        user.PostMessageW(yes, click, 0, 0)
        time.sleep(0.6)
        box = wait_for(dialog)
        if not box:
            return False
        items = windows(box)
    if 'recording' in path.name:
        print('Save dialog:', label(box))
        describe()
    edits = [h for h in items if kind(h) == 'Edit' and user.IsWindowVisible(h)]
    if not edits:
        describe()
        post(box, 2)
        return False
    entry = next((h for h in edits if user.GetDlgCtrlID(h) in (1148, 1152)), edits[-1])
    value = ct.create_unicode_buffer(str(path))
    send(entry, 12, 0, ct.addressof(value))
    print('File name:', label(entry))
    user.PostMessageW(user.GetDlgItem(box, 1), click, 0, 0)
    time.sleep(0.8)
    if dialog():
        describe()
        post(dialog(), 2)
        time.sleep(0.3)
        return False
    return True


def clipboard():
    if not ours(user.GetClipboardOwner()) or not user.OpenClipboard(None):
        return None
    try:
        handle = user.GetClipboardData(13)
        if not handle:
            return None
        ptr = kernel.GlobalLock(handle)
        if not ptr:
            return None
        try:
            text = ct.wstring_at(ptr)
            return text if text.startswith('Convolver diagnostics') else None
        finally:
            kernel.GlobalUnlock(handle)
    finally:
        user.CloseClipboard()


def wave_file(name, frames, points):
    data = bytearray(4 * frames)
    for frame, value in points:
        struct.pack_into('<hh', data, frame * 4, value, value)
    path = work / name
    with wave.open(str(path), 'wb') as f:
        f.setparams((2, 2, 44100, 0, 'NONE', 'not compressed'))
        f.writeframes(data)
    return path


def measure(path):
    if not path.is_file():
        print('No host recording', path.name)
        return
    with wave.open(str(path), 'rb') as f:
        print(path.name, f.getparams())
        if f.getsampwidth() != 2 or f.getframerate() != 44100:
            return
        channel = [t[0] for t in struct.iter_unpack('<' + 'h' * f.getnchannels(), f.readframes(f.getnframes()))]
    start = 0
    hits = []
    for i, x in enumerate(channel):
        if i >= start and abs(x) > 50 and i + 4410 < len(channel):
            hits.append((i, x, channel[i + 4410]))
            start = i + 8800
    print('Frame, pulse, echo at +100ms:', hits[:64])


def capture(destination):
    if destination.is_file():
        return
    for other in work.rglob('*'):
        if not other.is_file() or other.name in ('pulses.wav', 'echo.wav', 'recording0.wav', 'recording1.wav'):
            continue
        if other.suffix.lower() in ('.dll', '.exe', '.pdb', '.pdf', '.zip'):
            continue
        try:
            if not 100000 <= other.stat().st_size <= 8000000:
                continue
            with other.open('rb') as f:
                header = f.read(12)
                print('Recorder candidate', other.name, other.stat().st_size, header)
                if header[:4] == b'RIFF' and header[8:] == b'WAVE':
                    destination.write_bytes(header + f.read())
                    return
        except PermissionError:
            print('Still recording', other.name)


def bypass_menu(main):
    menu = user.GetMenu(main)
    for n in range(user.GetMenuItemCount(menu)):
        submenu = user.GetSubMenu(menu, n)
        if submenu and user.GetMenuState(submenu, 32851, 0) != -1:
            send(main, 0x117, submenu, n)
            flags = user.GetMenuState(submenu, 32851, 0)
            return 'checked' if flags & 8 else 'clear'
    return 'unknown'


def run():
    time.sleep(2)
    describe()
    main = next(h for h in windows() if user.GetMenu(h) and user.IsWindowVisible(h))
    print('VSTHost', main, label(main))
    view = editor()
    if not view:
        post(main, 32771)  # PlugIn > Window > Edit
        view = wait_for(editor)
    if not view:
        for h in windows(main):
            if 'convolver' in label(h).lower() and kind(user.GetParent(h)) == 'MDIClient':
                send(user.GetParent(h), 0x222, h)
                post(main, 32771)
                view = wait_for(editor)
                if view:
                    break
    if not view:
        raise RuntimeError('No Convolver window')
    print('Editor', view)

    def item(n):
        return user.GetDlgItem(view, n)

    def sample(tag):
        send(item(361), click)
        time.sleep(1.2)
        before = user.GetClipboardSequenceNumber()
        send(item(401), click)
        if user.GetClipboardSequenceNumber() == before:
            raise RuntimeError('Copy Diagnostics did not update the clipboard')
        report = wait_for(clipboard)
        if not report:
            raise RuntimeError('No diagnostic text from the VST3 editor')
        (work / f'report-{tag}.txt').write_text(report, encoding='utf-8')
        print(tag, 'checkbox', send(item(101), 0xF0), 'status', label(item(103)), 'host menu', bypass_menu(main))
        for line in report.splitlines():
            if (
                line.startswith(
                    ('Status:', 'Filter:', 'Host audio settings:', 'VST3 parameter', 'Bypass:', 'Mix:', 'Output meters')
                )
                or 'peak' in line.lower()
            ):
                print(line[:220])
        return int(re.search(r'audio segments rendered: (\d+)', report)[1])

    def mix(value):
        buf = ct.create_unicode_buffer(str(value))
        send(item(222), 12, 0, ct.addressof(buf))
        send(item(222), 0x100, 13)
        print('Mix box', label(item(222)))

    impulse = wave_file('echo.wav', 4411, [(0, 16384), (4410, 8192)])
    pulses = wave_file('pulses.wav', 44100 * 60, [(i, 16384) for i in range(0, 44100 * 60, 11025)])
    time.sleep(4)
    dialog()
    time.sleep(1)
    post(view, 990)
    if not choose(impulse):
        raise RuntimeError('Could not select echo.wav')
    time.sleep(0.8)
    if 'echo.wav' not in label(item(102)).lower():
        sample('00-filter')
        if 'echo.wav' not in (work / 'report-00-filter.txt').read_text(encoding='utf-8'):
            raise RuntimeError('Filter load not confirmed')
    if sample('01-start') == 0:
        post(main, 32789)
        time.sleep(1)
        sample('02-engine')
    send(item(101), click)
    sample('03-wet-checked')
    send(item(101), click)
    sample('04-wet-cleared')
    mix(0)
    sample('05-dry-cleared')
    send(item(101), click)
    sample('06-dry-checked')
    send(item(101), click)
    mix(100)
    sample('07-wet-restored')
    post(main, 32851)
    sample('08-host-bypass')
    post(main, 32851)
    sample('09-host-active')
    post(main, 32829)
    if not choose(pulses):
        raise RuntimeError('Could not select pulses.wav')
    post(main, 32823)
    time.sleep(0.3)
    for i in range(2):
        sample(f'1{i}-route')
        mix(0)
        sample(f'1{i}-dry')
        mix(100)
        time.sleep(0.3)
        send(item(101), click)
        sample(f'1{i}-checked')
        send(item(101), click)
        sample(f'1{i}-wet')
        post(main, 32850)
        time.sleep(0.4)
    for i in range(2):
        started = time.monotonic()
        post(main, 32826)
        time.sleep(0.5)
        if dialog():
            describe()
            post(dialog(), 2)
            return
        sample(f'2{i}-active')
        print('Editor on at', time.monotonic() - started)
        send(item(101), click)
        sample(f'3{i}-editor')
        print('Editor off at', time.monotonic() - started)
        send(item(101), click)
        sample(f'3{i}-active')
        print('Host on at', time.monotonic() - started)
        post(main, 32851)
        sample(f'4{i}-host')
        print('Host off at', time.monotonic() - started)
        post(main, 32851)
        sample(f'5{i}-restored')
        post(main, 32827)
        path = work / f'recording{i}.wav'
        time.sleep(0.6)
        capture(path)
        if path.is_file() and dialog():
            box = dialog()
            no = user.GetDlgItem(box, 7)
            if no:
                user.PostMessageW(no, click, 0, 0)
                time.sleep(0.8)
            else:
                post(box, 2)
        else:
            choose(path)
            time.sleep(1)
            capture(path)
        measure(path)
        if i == 0:
            post(main, 32850)
            post(main, 32823)
            time.sleep(0.4)


try:
    run()
finally:
    describe()
