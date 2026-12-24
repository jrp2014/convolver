# SPDX-License-Identifier: GPL-2.0-or-later
"""Mac smoke record and prompts. mac_smoke.sh downloads this file alone from the candidate commit."""

import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

MODES = ('core', 'window', 'extended')


def start(mode, version, commit, previous, build, macos, arch, cpu, reaper, band, arm, arm_hash, intel, intel_hash):
    if mode not in MODES or not previous or previous == version:
        raise ValueError('expected a walkthrough mode and a different previous release')
    return {
        'schema': 1,
        'mode': mode,
        'omitted': {'core': 'F3-F6 G4 I1-I3 Q1-Q8 M1-M2', 'window': 'F3-F6 G4 I1-I3 Q7-restart', 'extended': ''}[mode],
        'version': version,
        'source_commit': commit,
        'previous': previous,
        'os_build': build,
        'macos': macos,
        'architecture': arch,
        'cpu': cpu,
        'versions': {'REAPER': reaper, 'GarageBand': band},
        'files': {arm: arm_hash, intel: intel_hash},
        'automatic': {},
        'answers': {},
        'finished': False,
    }


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'duplicate smoke record: {key}')
        result[key] = value
    return result


def read(text):
    data = json.loads(text, object_pairs_hook=unique)
    if (
        not isinstance(data, dict)
        or type(data.get('schema')) is not int
        or data['schema'] != 1
        or data.get('mode') not in MODES
    ):
        raise ValueError('unknown smoke record or walkthrough mode')
    if not isinstance(data.get('omitted'), str):
        raise TypeError('missing list of omitted checks')
    for key in ('version', 'source_commit', 'previous', 'os_build', 'macos', 'architecture', 'cpu'):
        if not isinstance(data.get(key), str) or (key != 'cpu' and not data[key].strip()):
            raise ValueError(f'missing smoke field: {key}')
    if data['previous'] == data['version'] or type(data.get('finished')) is not bool:
        raise ValueError('invalid previous version or completion status')
    for key in ('versions', 'files', 'automatic', 'answers'):
        if not isinstance(data.get(key), dict):
            raise TypeError(f'missing smoke section: {key}')
    for host in ('REAPER', 'GarageBand'):
        if not isinstance(data['versions'].get(host), str) or not data['versions'][host].strip():
            raise ValueError(f'missing host version: {host}')
    for section, success in [('automatic', 'pass'), ('answers', 'ok')]:
        for key, item in data[section].items():
            if not isinstance(item, dict) or item.get('result') not in (success, 'fail', 'skip'):
                raise ValueError(f'invalid smoke result: {key}')
            if not isinstance(item.get('label'), str) or not isinstance(item.get('note'), str):
                raise TypeError(f'invalid smoke observation: {key}')
    return data


class Session:
    def __init__(self, path, data):
        self.path = path
        self.data = data

    def save(self):
        # An interruption must leave a readable, unfinished session.
        tmp = self.path.with_suffix('.tmp')
        tmp.write_text(json.dumps(self.data, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')
        tmp.replace(self.path)

    def record(self, section, key, result, label, note=''):
        if self.data['finished'] or key in self.data[section]:
            raise ValueError(f'cannot overwrite smoke result: {key}')
        self.data[section][key] = {'result': result, 'label': label, 'note': note}
        self.save()

    def ask(self, key, question):
        print(f'{key}. {question}')
        while True:
            answer = input('  [o]k / [f]ail / [s]kip + optional details: ').strip()
            result, _, note = answer.partition(' ')
            result = {'o': 'ok', 'f': 'fail', 's': 'skip'}.get(result, result)
            if result in ('ok', 'fail', 'skip'):
                self.record('answers', key, result, question, note.strip())
                print(f'  {key} -> {result} {note}'.rstrip())
                return

    def step(self, instructions, *checks):
        print(f'\n>>> {instructions}')
        for key, question in checks:
            self.ask(key, question)

    def previous(self, work):
        previous = self.data['previous']
        self.step(
            f"Open REAPER. Answer startup dialogs and use this Mac's input and output at 48 kHz. "
            f'In a new 48 kHz project put {work}/transients-48000-stereo.wav on a stereo track. '
            f'Insert Convolver VST3, load {work}/echo-48000-stereo/echo-48000-stereo.vstpreset '
            'from the preset menu, set Gain to -3 dB and play 7 s.',
            ('B1', 'Does each click come back three times, fading on the meter?'),
            ('B1.gain', 'Does Gain show -3 dB?'),
        )
        self.step(f'Save as {work}/saved-with-{previous}.rpp and quit REAPER.', ('B1.saved', 'Was the project saved?'))

    def upgrade(self, work):
        self.step(
            f'Reopen {work}/saved-with-{self.data["previous"]}.rpp in REAPER, open Convolver and play 7 s.',
            ('E1.version', f'Does Details show Convolver {self.data["version"]}?'),
            ('E1', 'Is the fading echo still there?'),
            ('E1.gain', 'Is Gain still -3 dB?'),
        )
        self.step(
            'While playing, select Auto (Estimated) in the Gain menu.',
            ('E2', 'Did the Gain box show the estimate immediately?'),
            ('E2.level', 'Did the meter level follow it?'),
        )
        self.step('Switch bypass on and off.', ('E2.bypass', 'Did the echo follow the bypass switch?'))

    def window(self, host, wrong):
        def check(key, question):
            self.ask(f'{host}.{key}', question)

        print(f'\nWindow check in {host}. Note Keyboard navigation and Show scroll bars before changing them.')
        check('Q1', 'Is the layout easy to follow?')
        check('Q1.clip', 'Is everything visible without clipping?')
        print(f'Loop the clip. With bypass off and Echo playing choose {wrong}.')
        if host == 'REAPER':
            self.capture('window-refused-rate', 'Keep the red refusal box and note visible.')
            if self.data['mode'] == 'extended':
                self.ask(
                    'I3.rates',
                    'Does the explanation say "The new filter is for 44100 Hz. REAPER is running at 48000 Hz."?',
                )
                self.ask('I3.badge', 'Does the badge still say Active?')
                self.ask('I3.fix', 'Does it say "Choose a filter made for 48000 Hz."?')
        check('Q2.refused', 'Does Could not load identify the refused file?')
        check('Q2.playing', 'Does Still playing identify the active filter?')
        check('Q2.fix', 'Does the suggested fix make sense?')
        check('Q2.audio', 'Did the echo continue without interruption?')
        check('Q2.layout', 'Did the layout stay steady during the refusal?')
        print('Turn Keyboard navigation on. Tab to Choose Filter and load Try an Example > Echo.')
        check('Q2.keys', 'Could you recover without the mouse?')
        check('Q2.focus', 'Did focus stay on Choose Filter?')
        print(
            'Set Show scroll bars to When scrolling. Move the window near the bottom of the screen. '
            'In Details expand Technical details.'
        )
        check('Q3.screen', 'Did the whole window stay on screen?')
        check('Q3.scroll', 'Could you tell there was more to scroll?')
        print('Scroll to the end.')
        check('Q3.log', 'Can you reach Log?')
        check('Q3.end', 'Is About these figures complete?')
        if host == 'REAPER':
            print('Leave Send all keyboard input to plug-in off.')
        print('Type Gain -12 and press Return.')
        check('Q4.return', 'Did it get quieter?')
        print('On Speakers, Clear Peaks. Type -3 in Gain and press Escape once.')
        check('Q4.escape', 'Did Escape restore -12? Note what happened (PLUG-115).')
        if host == 'REAPER':
            print('Press Escape again.')
            check('Q4.close', 'Did REAPER close the editor?')
        print('Reopen if needed. Type -3, close with the close button and reopen.')
        check('Q4.edit', 'Did closing commit -3? Record the value.')
        print('Try host Undo if available.')
        check('Q4.undo', 'Did Undo restore the old level?')
        print('Stop. On Response start from Gain and try Tab and Shift-Tab.')
        check('Q5.on', 'With Keyboard navigation on, can you follow focus through the controls? Note where it stops.')
        print('Repeat with Keyboard navigation off.')
        check('Q5.off', 'Can you still Tab to the text and plot? Note where focus leaves.')
        print('Turn navigation on again. Test Space on each control while stopped.')
        buttons = [
            ('details', 'Technical details'),
            ('copy', 'Copy Diagnostics'),
            ('choose', 'Choose Filter (dismiss with Escape)'),
        ]
        if host == 'REAPER':
            buttons.append(('bypass', 'Bypass (press again to restore)'))
        for key, button in buttons:
            check('Q5.' + key, f'Did Space operate {button}?')
            check('Q5.' + key + '.stopped', 'Did playback stay stopped? Stop again if necessary.')
        check('Q5.slider', 'On the Gain slider did Space reach the host transport?')
        print('On Response resize wide, then small. Skip resizing if the host prevents it.')
        check('Q6.wide', 'Did the plot use the extra space?')
        check('Q6.text', 'Was the text readable at the smallest size?')
        check('Q6.small', 'Were all controls reachable when small?')
        print('Choose a size you recognise. Close and reopen the editor.')
        check('Q7', 'Did the editor reopen at your size?')
        print(
            'Play Echo. Response > View > Frequency. Tab to Plot options, open with Space, '
            'toggle Show Cursor with arrows and Return, reopen with Return and dismiss with Escape.'
        )
        check('Q8.keys', 'Did the menu receive the keys?')
        check('Q8.layout', 'Did the layout stay steady?')
        check('Q8.audio', 'Was playback uninterrupted?')
        print('Stop. With VoiceOver (Command-F5), use Control-Option-Right from filter name to Latency.')
        for view in ('Response', 'Speakers'):
            check('M1.' + view, f'On {view}, did each control have a spoken name? Note omissions.')
        print('On Response open Plot options with Control-Option-Space. Explore Smoothing with the arrows.')
        check('M1.button', 'Did VoiceOver name the Plot options button?')
        check('M1.menu', 'Were the ticked items identified?')
        print('Open Plot options in Routing.')
        check('M1.routing', 'Were unavailable items announced?')
        print('Return to Frequency and try Copy Data.')
        check('M1.data', 'Did VoiceOver announce Data copied?')
        print(f'Choose {wrong} again.')
        check('M1.refusal', 'Was the refusal announced once?')
        check('M1.focus', 'Did focus stay put?')
        print('In Details press Copy Diagnostics.')
        check('M1.announcement', 'Did VoiceOver announce Diagnostics copied?')
        check('M1.copy', 'Were diagnostics copied?')
        print('Restore VoiceOver, Keyboard navigation and Show scroll bars.')

    def reservoir(self, host, project):
        key = 'F6' if host == 'REAPER' else 'G4'
        self.step(
            'On the stereo track with bypass off, show Response and play Try an Example > Echo. '
            'Switch to Reservoir, back to Echo and then Reservoir. Reopen the editor during analysis if possible.',
            (key + '.plot', 'Did the plot follow the final filter? Skip if too fast to tell.'),
            (key + '.freeze', 'Did the window remain responsive?'),
            (key + '.audio', 'Was playback uninterrupted?'),
        )
        self.step('Play the first 10 s.', (key, 'Did a long dark wash follow each click?'))
        self.step(
            f'Save the project as {project} and quit {host}.',
            (key + '.save', 'Did saving finish in a few seconds? Note how long.'),
        )
        self.step(
            f'Reopen {project} in {host}. Open Convolver on the stereo track and play 10 s.',
            (key + '.open', 'Did the project reopen in a few seconds? Note how long.'),
            (key + '.name', 'Does the filter name show reservoir.txt?'),
            (key + '.tail', 'Can you still hear the long wash?'),
        )
        badge = 'Active' if host == 'REAPER' else 'Loaded'
        self.ask(key + '.badge', f'Does the badge show {badge}?')
        self.step(
            'Start a new project and insert Convolver.',
            (host + '.Q7.restart', 'Did the new instance remember the size across host restart?'),
        )

    def intel(self, work):
        version = self.data['version']
        self.step(
            "In Activity Monitor's CPU view, find REAPER and read its Kind column.",
            ('H.intel', 'Is REAPER running as Intel?'),
        )
        self.step(
            f'In a new 48 kHz REAPER project put {work}/transients-48000-stereo.wav on a stereo track. '
            f'Insert Convolver VST3, choose {work}/echo-48000-stereo/filter.cfg and play 7 s. Open Details.',
            ('H2.version', f'Does the Intel VST3 show Convolver {version}?'),
            ('H2.rate', 'Does the Intel VST3 show 48000 Hz?'),
            ('H2', 'Can you hear the three fading repeats through the Intel VST3?'),
        )
        self.step(
            f'Stop. Remove the VST3. Insert AU: Convolver, choose {work}/echo-48000-stereo/filter.cfg and play 7 s.',
            ('H1.version', f'Does the Intel Audio Unit show Convolver {version} in Details?'),
            ('H1.rate', 'Does Sample rate show 48000 Hz?'),
            ('H1.badge', 'Does the badge say Loaded?'),
            ('H1', 'Is there a falling echo staircase on the meter?'),
        )
        self.step('Turn on bypass.', ('H1.bypass', 'Did the echo disappear?'))

    def capture(self, name, instructions):
        path = self.path.parent / 'screenshots' / (name + '.png')
        input(f'\n{instructions}\nPress Return and click the window for {name} (Esc skips). ')
        try:
            path.parent.mkdir(exist_ok=True)
            if path.exists():
                path.unlink()
            result = subprocess.run(['screencapture', '-i', '-W', '-o', str(path)], check=False)
            if result.returncode == 0 and path.stat().st_size:
                print(f'Screenshot saved to {path}')
                return
        except OSError as error:
            print(error)
        print(f'Screenshot skipped: {name}. If needed, use Command-Shift-4, Space and a click.')

    def installer(self):
        self.capture('mac-installer-destination', 'Stop at Destination Select. Select Install for me only.')
        self.step(
            'Continue with Install for me only and the selected items. Wait for the installer to finish.',
            ('C1', 'Did installation finish without a warning? Record any warning verbatim.'),
        )

    def reaper(self, work, formats):
        self.upgrade(work)
        clip = work / 'transients-48000-stereo.wav'
        folder = work / 'audible-list'
        listing = folder / 'echo-48k-repeat-96k.txt'
        self.step(
            f'Close without saving. In a new 48 kHz project put {clip} on a stereo track. '
            f'Insert Convolver VST3. Choose Filter > Choose File... > {listing}. Play 7 s.',
            ('F1', 'Does each click return three times?'),
            ('F1.rate', 'In Details > Technical details does Sample rate show 48000 Hz?'),
            ('F1.badge', 'Does the badge show Active?'),
            ('F1.entry', 'Does List entry name echo-48000-stereo?'),
            ('F1.channels', 'Does Channels say 2 in -> 2 out?'),
        )
        self.capture('window-reaper-stereo', 'Show Speakers during playback with the window fully visible.')
        self.step(
            'Close the editor. ' + rate(96000) + ' Play the first 7 s with the editor closed.',
            ('F2', 'Does each click now have just one repeat after a quarter second?'),
            ('F2.rate', 'Reopen Details. Does Sample rate show 96000 Hz?'),
            ('F2.badge', 'Does the badge show Active?'),
            ('F2.entry', 'Does List entry name repeat-96000-stereo?'),
        )
        mode = self.data['mode']
        if mode == 'extended':
            project = work / 'list-follows-format.rpp'
            input(f'Save as {project} and quit REAPER. Press Return when done. ')
            moved = folder.with_name('list-moved-away')
            folder.rename(moved)
            try:
                self.step(
                    f'With the list folder moved away, reopen {project} at 96 kHz and play.',
                    ('F3.files', 'Did the project reopen without a missing-file warning? Record any message.'),
                    ('F3.repeat', 'Do you hear the double hit?'),
                )
                self.step(rate(48000) + ' Play again.', ('F3.echo', 'Did the staircase return without the files?'))
            finally:
                moved.rename(folder)
        if mode == 'core':
            print(rate(48000))
            return
        print(rate(44100) + ' Play and show Speakers.')
        if mode == 'extended':
            self.ask('I1.badge', 'Does the badge show Mismatch?')
            self.ask('I1', 'Are the meters silent?')
            self.ask('I1.rates', 'Are the usable rates visible without scrolling?')
        self.capture('window-rate-mismatch', 'Keep the Mismatch badge and orange box visible.')
        print(rate(48000) + ' Loop the clip without reloading the list.')
        if mode == 'extended':
            self.ask('I2.badge', 'Is the badge Active again?')
            self.ask('I2', 'Is the staircase back?')
        wrong = work / 'echo-44100-stereo/filter.cfg'
        self.window('REAPER', wrong)
        if mode == 'extended':
            self.step(
                f'Choose {formats} at 48 kHz. Play 5 s and show Technical details.',
                ('F4.rate48', 'Does Sample rate show 48000 Hz?'),
                ('F4.stereo', 'Does List entry name stereo/filter.cfg?'),
            )
            self.step(
                rate(96000) + ' Play 5 s.',
                ('F4.rate96', 'Does Sample rate show 96000 Hz?'),
                ('F4.repeat', 'Does List entry name stereo-96000.cfg?'),
            )
            self.step(
                rate(48000) + f' Mute the stereo track. Add a track with Route > Track channels: 6. '
                f'Add {clip}, insert Convolver VST3, load {formats}. Select Track > Meters > Multichannel peaks. Play.',
                ('F5.badge', 'Does the badge show Active?'),
                ('F5.channels', 'Does Channels say 2 in -> 6 out?'),
                ('F5.entry', 'Does List entry name crossover/filter.cfg?'),
                ('F5.labels', 'Does Outputs show Out 1 to Out 6 without surround speaker names?'),
                ('F5.meters', 'Are all six bars moving?'),
                ('F5.level', 'Are bars 3 and 6 about 19 dB quieter?'),
            )
            print('Stop. Mute the six-channel track and unmute the first stereo track.')
        print('Note your settings. Enable Appearance > Dark and Allow 10.14+ dark mode in REAPER before quitting.')
        if mode == 'extended':
            self.reservoir('REAPER', work / 'reservoir.rpp')
        else:
            print('Quit without saving. Restart REAPER with a new 48 kHz stereo project and insert Convolver.')
        self.step(
            'Load Echo. Use Command-Shift-4, Space and a click for Dark captures of Response, Speakers, '
            f'expanded Technical details and the refusal of {wrong}. Send them with the log.',
            ('M2.text', 'Is all text readable in Dark?'),
            ('M2.colour', 'Are all colours appropriate for Dark?'),
        )
        print('Restore Appearance and the REAPER dark mode preference.')

    def garageband(self, work, support):
        self.step(
            f'Open GarageBand and answer any startup dialogs. In a new 44.1 kHz project drag '
            f'{work}/transients-44100-stereo.wav onto a track. Insert Audio Units > Convolver.',
            ('G1', f'Does Show > Details say Convolver {self.data["version"]}?'),
            ('G1.empty', 'Does the window say No filter loaded?'),
        )
        installed = Path(support) / 'examples/echo-44100-stereo/filter.cfg'
        self.step(
            f'Choose File..., press Command-Shift-G and open {installed}. Play 7 s.',
            ('G2', 'Does each click return three times on the meter?'),
            ('G2.rate', 'Does Sample rate show 44100 Hz?'),
            ('G2.badge', 'Does the badge say Loaded?'),
        )
        self.step('Bypass in the plug-in header and play again.', ('G2.bypass', 'Did the repeats disappear?'))
        print('Turn bypass off.')
        if self.data['mode'] != 'core':
            self.window('GarageBand', Path(support) / 'examples/echo-48000-stereo/filter.cfg')
        self.downloads(work, installed)
        if self.data['mode'] == 'extended':
            self.reservoir('GarageBand', work / 'reservoir.band')

    def downloads(self, work, installed):
        try:
            temp = tempfile.TemporaryDirectory(dir=Path.home() / 'Downloads', prefix='convolver-g3.')
        except OSError as error:
            self.skip_downloads(error)
            return
        with temp as folder:
            try:
                copy = shutil.copytree(work / 'echo-44100-stereo', Path(folder) / 'echo-44100-stereo')
            except OSError as error:
                self.skip_downloads(error)
                return
            self.step(
                f'Reload {installed}. Choose {copy}/filter.cfg and play 7 s.',
                ('G3.badge', 'Does the badge still say Loaded?'),
                ('G3.refused', 'Does Could not load identify the copy in Downloads?'),
                ('G3.playing', 'Does Still playing identify the installed example?'),
                (
                    'G3.reason',
                    (
                        'Under Failed load details, does it say macOS prevents this Audio Unit from reading Downloads? '
                        'Record the message verbatim.'
                    ),
                ),
                ('G3.fix', 'Does the advice suggest Music/Convolver?'),
                ('G3.audio', 'Is the echo still playing?'),
            )

    def skip_downloads(self, error):
        print(f'G3 skipped: {error}')
        self.record('answers', 'G3', 'skip', 'GarageBand Downloads refusal', str(error))


def rate(hz):
    return (
        f'Stop. Set REAPER to {hz} Hz (File > Project settings > Project sample rate, '
        f'Preferences > Audio > Device > Request sample rate {hz}, Apply).'
    )


def main(folder, action, *args):
    file = Path(folder) / 'smoke.json'
    if action == 'start':
        Session(file, start(*args)).save()
        return
    data = read(file.read_text(encoding='utf-8'))
    session = Session(file, data)
    work = file.parent / 'work'
    if action == 'check':
        session.record('automatic', *args)
    elif action == 'previous':
        session.previous(work)
    elif action == 'installer':
        session.installer()
    elif action == 'reaper':
        session.reaper(work, *args)
    elif action == 'garageband':
        session.garageband(work, *args)
    elif action == 'intel':
        session.intel(work)
    elif action == 'fault':
        session.ask('J1', 'Did the session stay free of the orange Audio fault warning? Note where it appeared.')
    elif action == 'finish':
        data['finished'] = True
        session.save()
    else:
        raise ValueError(f'unknown smoke step {action}')


if __name__ == '__main__':
    try:
        main(*sys.argv[1:])
    except (EOFError, KeyboardInterrupt, OSError, TypeError, ValueError) as exc:
        sys.exit(f'Smoke session interrupted: {exc or type(exc).__name__}')
