# SPDX-License-Identifier: GPL-2.0-or-later
"""One-off integration measurement for VSTHost 1.58 x86. Run on a fresh CI desktop only."""

import ctypes as ct
import math
import os
import re
import struct
import sys
import time
import wave
from ctypes import wintypes as wt
from pathlib import Path

pid = int(sys.argv[1])
bridge = int(sys.argv[3])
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


def owner_pid(hwnd):
    owner = wt.DWORD()
    user.GetWindowThreadProcessId(hwnd, ct.byref(owner))
    return owner.value


def ours(hwnd):
    return owner_pid(hwnd) in (pid, bridge)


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
    wait_for(lambda: not user.IsWindowVisible(box), seconds=6)
    time.sleep(0.4)
    pending = dialog()
    if pending:
        describe()
        if user.IsWindowVisible(pending):
            post(pending, 2)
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


def measure(path, sections):
    with wave.open(str(path), 'rb') as f:
        print(path.name, f.getparams())
        if f.getsampwidth() != 2 or f.getframerate() != 44100 or f.getnchannels() != 2:
            raise RuntimeError('Unexpected recorder format')
        frames = list(struct.iter_unpack('<hh', f.readframes(f.getnframes())))
    answers = []
    for side in (0, 1):
        channel = [frame[side] for frame in frames]
        previous = 0
        notes = []
        for i, x in enumerate(channel):
            if abs(x) < 64:
                continue
            if i - previous > 5000 and i + 37485 < len(channel):
                # 50 ms windows. The held tone runs from 0 to 500 ms.
                # Three delayed taps follow it at 100 ms intervals.
                peaks = []
                for offset in (350, 525, 625, 725, 825):
                    start = i + offset * 44100 // 1000
                    peaks.append(max(map(abs, channel[start : start + 2205]), default=0))
                notes.append((round(i / 44100, 3), peaks))
            previous = i
        print('Notes channel', side + 1, notes)
        for (tag, t), (_, end) in zip(sections, sections[1:], strict=False):
            stable = [peaks for start, peaks in notes if t + 0.25 < start < end - 1.05]
            print('Measured', side + 1, tag, stable)
            answers.append((tag, stable))
    if any(not stable for _, stable in answers):
        raise RuntimeError('No complete note in a measurement interval')


def capture(destination):
    if destination.is_file():
        return
    for other in work.rglob('*'):
        if not other.is_file() or other.name in ('notes.wav', 'echo.wav', 'recording0.wav', 'recording1.wav'):
            continue
        if other.suffix.lower() in ('.dll', '.exe', '.pdb', '.pdf', '.zip'):
            continue
        try:
            if not 100000 <= other.stat().st_size <= 14000000:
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
    time.sleep(3)
    dialog()
    describe()
    main = next(h for h in windows() if owner_pid(h) == pid and user.GetMenu(h) and user.IsWindowVisible(h))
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
    print('Editor', view, 'process', owner_pid(view), 'bridge', bridge, 'host', pid)

    def item(n):
        return user.GetDlgItem(view, n)

    observations = {}

    def sample(tag, seconds=1.2):
        send(item(361), click)
        time.sleep(seconds)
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
                    (
                        'Status:',
                        'Filter:',
                        'Host audio settings:',
                        'VST3 parameter',
                        'Bypass:',
                        'Mix:',
                        'Gain:',
                        'Gain differs',
                        'Gain tracks',
                        'Settings:',
                        'Output meters',
                    )
                )
                or 'peak' in line.lower()
            ):
                print(line[:220])
        position = send(item(221), 0x400)
        observations[tag] = (send(item(101), 0xF0), label(item(103)), label(item(222)), position, label(item(202)))
        print('Controls', tag, *observations[tag])
        return int(re.search(r'audio segments rendered: (\d+)', report)[1])

    def mix(value, *, quiet=False):
        buf = ct.create_unicode_buffer(str(value))
        # The unfocused test field can refresh between WM_SETTEXT and Enter.
        # Count only a verified move of the separate Mix slider when filling the queue.
        field = item(222)
        slider = item(221)
        for _ in range(3):
            send(field, 12, 0, ct.addressof(buf))
            send(field, 0x100, 13)
            if not quiet or send(slider, 0x400) == value * 10:
                break
            print('Mix slider did not move to', value)
        else:
            raise RuntimeError('Could not set Mix for the queue test')
        if not quiet:
            print('Mix box', label(item(222)))

    impulse = wave_file('echo.wav', 13231, [(0, 12288), (4410, 4096), (8820, 2048), (13230, 1024)])
    tone = [round(16384 * math.sin(2 * math.pi * 440 * i / 44100)) for i in range(22050)]
    notes = wave_file('notes.wav', 44100 * 180, ((j * 44100 + i, x) for j in range(180) for i, x in enumerate(tone)))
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

    # Exercise the actual engine and controls without simulating parameter delivery.
    def engine(action):
        send(main, command, action)
        time.sleep(0.45)

    def check_box(want):
        if send(item(101), 0xF0) != int(want):
            send(item(101), click)

    def gain(db):
        entry = ct.create_unicode_buffer(str(db))
        send(item(202), 12, 0, ct.addressof(entry))
        send(item(202), 0x100, 13)

    post(main, 32829)
    if not choose(notes):
        raise RuntimeError('Could not select notes.wav')
    post(main, 32850)
    time.sleep(0.5)
    post(main, 32823)
    time.sleep(0.8)
    sample('00-playing')
    if 'Peak: silent' in (work / 'report-00-playing.txt').read_text(encoding='utf-8'):
        post(main, 32850)
        time.sleep(0.6)
        sample('00-rerouted')

    def resume(tag):
        engine(32789)
        post(main, 32823)
        time.sleep(0.4)
        sample(tag)

    def report(tag):
        return (work / f'report-{tag}.txt').read_text(encoding='utf-8')

    restart = os.environ['PROBE_CASE'] == 'restart'
    # Ordinary deferred Gain while Engine > Run is off.
    engine(32789)
    sample('01-stopped', 0.2)
    gain(-3.5)
    sample('02-pending', 0.4)
    resume('03-received')
    if restart:
        for i, db in enumerate((-6, 3, 0, -12, -6.5)):
            gain(db)
            engine(32792)
            post(main, 32823)
            sample(f'04-restart-{i}')
        engine(32819)
        gain(-9)
        sample('05-muted')
        engine(32819)
        sample('06-unmuted')
        gain(-6.5)
        sample('07-restored')
        for index, tag in ((2, 'clip-safe'), (1, 'estimated'), (0, 'manual')):
            send(item(211), 0x14E, index)
            send(view, command, 211 + (1 << 16), item(211))
            time.sleep(0.5)
            sample(tag)
    else:
        # Mix consumes 999 slots. The final accepted edit is a fractional Gain.
        engine(32789)
        for i in range(999):
            mix(i % 98 + 1, quiet=True)
        gain(-6.5)
        sample('04-edit-1000', 0.2)
        gain(3)
        sample('05-edit-1001', 0.2)
        resume('06-resumed')
        mix(100)
        sample('07-restored')
        # Fill all slots with Mix. No new Gain should reach audio.
        engine(32789)
        for i in range(999):
            mix(i % 98 + 1, quiet=True)
        mix(100, quiet=True)
        gain(-12)
        sample('08-refused', 0.2)
        check_box(want=True)
        mix(0)
        resume('09-recovered')

    # Allow the recorder to start before timing the control sequence.
    # Check the capture covers it all, using the stop request as the common clock.
    send(main, command, 32826)
    time.sleep(5)
    started = time.monotonic()
    sections = []

    def mark(tag):
        elapsed = time.monotonic() - started
        sections.append((tag, elapsed))
        print('Action', tag, elapsed)
        time.sleep(0.8)
        sample(tag)
        time.sleep(1.4)

    mark('10-initial')
    gain(-12)
    mark('11-retry')
    gain(3)
    mark('12-boost')
    gain(0)
    mark('13-unity')
    gain(-6)
    mark('14-cut')
    mix(0)
    gain(-9)
    mark('15-dry')
    mix(100)
    mark('16-wet')
    send(main, command, 32851)
    gain(-3.5)
    mark('17-host-bypass')
    send(main, command, 32851)
    mark('18-host-back')
    check_box(want=True)
    gain(-6.5)
    mark('19-checkbox')
    check_box(want=False)
    mark('20-restored')
    sections.append(('stop', time.monotonic() - started))
    post(main, 32827)  # Stop opens a modal Save prompt. Let the recorder close its file.
    path = work / 'recording-gain.wav'
    time.sleep(0.8)
    capture(path)
    with wave.open(str(path), 'rb') as f:
        lead = f.getnframes() / f.getframerate() - sections[-1][1]
    print('Recorded lead seconds', lead)
    if not 0.5 < lead < 5.3:
        raise RuntimeError('Recorder does not cover the timed sequence')
    sections = [(tag, elapsed + lead) for tag, elapsed in sections]
    for tag, elapsed in sections[:-1]:
        print('Mode', tag, elapsed)
    measure(path, sections)

    def expect(tag, db, edit, received=None, *, pending=False):
        data = report(tag)
        line = next(x for x in data.splitlines() if x.startswith('Gain:'))
        if observations[tag][-1] != str(db) or f'last edit {edit}' not in line or not line.endswith(f'window {db} dB'):
            raise RuntimeError(f'{tag} field or edit: {line} {observations[tag]}')
        if received and f'received {received},' not in line:
            raise RuntimeError(f'{tag} wrong delivery: {line}')
        if (not pending and f'last audio {db} dB,' not in line) or ('Gain differs' in data) != pending:
            raise RuntimeError(f'{tag} wrong audio or warning: {line}')

    expect('02-pending', -3.5, '-3.5 dB (OK)', 'none', pending=True)
    expect('03-received', -3.5, '-3.5 dB (OK)', '-3.5 dB (1)')
    if restart:
        for i, db in enumerate((-6, 3, 0, -12, -6.5)):
            expect(f'04-restart-{i}', db, f'{db} dB (OK)')
        expect('06-unmuted', -9, '-9 dB (OK)')
        for tag in ('clip-safe', 'estimated'):
            if 'Gain tracks the stored Manual value' not in report(
                tag
            ) or 'last audio -6.5 dB, window -6.5 dB' not in report(tag):
                raise RuntimeError(f'{tag} did not distinguish manual gain')
        expect('manual', -6.5, '-6.5 dB (OK)')
    else:
        if 'received 19% (999)' not in report('06-resumed') or 'received 100% (2000)' not in report('09-recovered'):
            raise RuntimeError('Unexpected number of Mix changes in the queue test')
        expect('04-edit-1000', -6.5, '-6.5 dB (OK)', '-3.5 dB (1)', pending=True)
        expect('05-edit-1001', -6.5, '3 dB (failed)', '-3.5 dB (1)', pending=True)
        expect('06-resumed', -6.5, '3 dB (failed)', '-6.5 dB (2)')
        for tag in ('08-refused', '09-recovered', '10-initial'):
            expect(tag, -6.5, '-12 dB (failed)', '-6.5 dB (2)')
        if observations['09-recovered'][:4] != (0, 'Active', '100', 1000):
            raise RuntimeError('Refused Bypass or Mix changed controls')
        expect('11-retry', -12, '-12 dB (OK)', '-12 dB (3)')
    for (tag, _), db in zip(sections[1:-1], (-12, 3, 0, -6, -9, -9, -3.5, -3.5, -6.5, -6.5), strict=True):
        expect(tag, db, f'{db} dB (OK)')
    print('Gain assertions passed')


try:
    run()
finally:
    describe()
