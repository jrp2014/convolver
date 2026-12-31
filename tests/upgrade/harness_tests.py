#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for run_upgrade.py's checks that need no build, without macOS (COMPAT-1).

The Audio Unit check drops the frames before the reported latency and then
compares the rest. These feed it a render, as avaudioengine_render would
write one, for 0.14.0's first-use-stereo-settings state (Latency 256), and
check that damage in the dropped frames fails it, and that a state saved in
Gain mode Estimated may differ only in level, by at most 1 dB. Others check that a
render is shared only between checks given the same files (CI-78). They run
in pre-commit.
"""

import base64
import contextlib
import importlib.util
import io
import json
import math
import pathlib
import shutil
import struct
import sys
import tempfile
import unittest
from unittest import mock

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location('run_upgrade', HERE / 'run_upgrade.py')
run_upgrade = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(run_upgrade)

CAPTURE = importlib.util.spec_from_file_location('capture', HERE / 'capture.py')
capture = importlib.util.module_from_spec(CAPTURE)
CAPTURE.loader.exec_module(capture)

FOLDER = HERE / '0.14.0'
CASE = next(
    c
    for c in json.loads((FOLDER / 'au.json').read_text(encoding='utf-8'))['cases']
    if c['name'] == 'first-use-stereo-settings'
)


class CaptureLayout(unittest.TestCase):
    def test_names_the_system_without_os_release(self):
        # Python 3.9 and older have no freedesktop_os_release.
        with mock.patch.object(capture, 'platform', spec=['system', 'libc_ver', 'machine']) as platform:
            platform.system.return_value = 'Linux'
            platform.libc_ver.return_value = ('glibc', '2.31')
            platform.machine.return_value = 'x86_64'
            self.assertEqual(capture.machine(), 'Linux, glibc 2.31, x86_64')

    def test_names_the_x86_64_linux_package(self):
        x86_64 = 'Convolver-1.8.0-linux-x86_64.zip'
        others = ['Convolver-1.8.0-linux-aarch64.zip', 'Convolver-1.8.0-macos-x86_64.zip']
        for names in ([x86_64, *others], [*others, x86_64]):
            with self.subTest(names=names):
                self.assertEqual(capture.linux_zip(names), x86_64)
        for names in (others, [x86_64, 'Convolver-1.7.0-linux-x86_64.zip']):
            with self.subTest(names=names), self.assertRaisesRegex(SystemExit, 'linux-x86_64.zip'):
                capture.linux_zip(names)

    def test_captures_old_and_new_package_paths(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = pathlib.Path(temporary)
            package = root / 'source'
            shutil.copytree(run_upgrade.store.materialize_tree(FOLDER, 'package', root / 'stage'), package)
            for folder in ('presets', 'examples'):
                with self.subTest(folder=folder):
                    if folder == 'examples':
                        for path in (package / 'presets').iterdir():
                            path.rename(package / folder / path.name)
                        (package / 'presets').rmdir()
                        (package / 'examples/host-audio').mkdir()
                        (package / 'examples/try').mkdir()
                    out = root / folder
                    found = capture.capture_examples(package, out)
                    self.assertEqual(len(found), 21)
                    for case in found:
                        for key in ('preset', 'filter'):
                            rel = pathlib.Path(case[key]).relative_to('package')
                            self.assertEqual((out / 'package' / rel).read_bytes(), (package / rel).read_bytes())
                    self.assertFalse((out / 'package/examples/host-audio').exists())
                    self.assertFalse((out / 'package/examples/try').exists())


def check_au(case, change=None):
    """check_au's result for the release's audio after silence, changed by change(channels)."""
    latency = case['latency']
    expected_path = run_upgrade.store.resolve_file(FOLDER, case['expected'])
    channels = [[0.0] * latency + list(channel) for channel in run_upgrade.fixtures.read_float_wav(expected_path)]
    if change:
        change(channels)
    frames = len(channels[0])
    interleaved = [channels[c][i] for i in range(frames) for c in range(len(channels))]

    def render(args):
        pathlib.Path(args[4]).write_bytes(struct.pack(f'<{len(interleaved)}f', *interleaved))
        return 0, f'latency {latency}\n'

    with tempfile.TemporaryDirectory() as work, contextlib.redirect_stdout(io.StringIO()):
        original, run_upgrade.run = run_upgrade.run, render
        try:
            return run_upgrade.check_au(FOLDER, case, 'render', 509, pathlib.Path(work), {})
        finally:
            run_upgrade.run = original


class RenderChecks(unittest.TestCase):
    def test_nonfinite_sample_on_either_side(self):
        for value in (math.nan, math.inf, -math.inf):
            good, bad = [[0.0, 1.0]], [[0.0, value]]
            for actual, expected in ((good, bad), (bad, good)):
                with self.subTest(value=value, reference=expected is bad):
                    with self.assertRaises(AssertionError):
                        run_upgrade.fixtures.worst_error(actual, expected)
                    failure = run_upgrade.compare('test', actual, expected, {})
                    self.assertIsNotNone(failure)
                    self.assertIn('sample 1 of channel 0', failure)
                    self.assertEqual('reference' in failure, expected is bad)

    def test_invalid_wav_frames(self):
        wav = run_upgrade.fixtures
        with tempfile.TemporaryDirectory() as folder:
            path = pathlib.Path(folder) / 'broken.wav'
            for channels, declared, actual in [(2, 16, 8), (2, 12, 12), (0, 0, 0)]:
                with self.subTest(channels=channels, declared=declared, actual=actual):
                    header = wav.wav_header(48000, channels, tag=3, bits=32, data_size=declared)
                    path.write_bytes(header + bytes(actual))
                    with self.assertRaisesRegex(AssertionError, 'broken.wav'):
                        wav.read_float_wav(path)


class AudioUnitPrefix(unittest.TestCase):
    def setUp(self):
        self.latency = CASE['latency']
        self.assertGreater(self.latency, 0, 'the case must have frames before its latency')

    def check(self, change=None):
        return check_au(CASE, change)

    def test_release_audio_after_silence_passes(self):
        self.assertIsNone(self.check())

    def test_invalid_prefix(self):
        for channel, frame, value in [(1, 10, math.nan), (0, self.latency - 1, -math.inf), (0, 100, 0.5)]:
            with self.subTest(channel=channel, frame=frame, value=value):

                def change(channels, c=channel, i=frame, v=value):
                    channels[c][i] = v

                failure = self.check(change)
                self.assertIsNotNone(failure)
                self.assertIn(str(value), failure)
                self.assertIn(f'{self.latency} frames', failure)
                if not math.isfinite(value):
                    self.assertIn(f'sample {frame} of channel {channel}', failure)

    def test_nan_after_the_latency_fails(self):
        def change(channels):
            channels[0][self.latency + 5] = math.nan

        self.assertIn('sample 5 of channel 0 is nan', self.check(change) or '')


class EstimatedLevel(unittest.TestCase):
    """PLUG-87 moved Gain mode Estimated's figure, so its states may play at another level, and nothing else."""

    CASE = next(
        c
        for c in json.loads((FOLDER / 'au.json').read_text(encoding='utf-8'))['cases']
        if c['name'] == 'first-use-crossover-settings'
    )

    def setUp(self):
        self.assertEqual(self.CASE['settings']['gain_mode'], 1.0, 'the case must be saved in Gain mode Estimated')
        self.latency = self.CASE['latency']

    def check(self, change=None, case=None):
        return check_au(case or self.CASE, change)

    def scaled(self, db):
        def change(channels):
            for channel in channels:
                channel[:] = [v * 10.0 ** (db / 20.0) for v in channel]

        return change

    def test_a_level_within_the_limit_passes(self):
        self.assertIsNone(self.check(self.scaled(0.9)))
        self.assertIsNone(self.check(self.scaled(-0.9)))

    def test_a_larger_level_change_fails(self):
        failure = self.check(self.scaled(-1.2)) or ''
        self.assertIn('-1.20 dB from the release in Gain mode Estimated, more than 1.0 dB', failure)

    def test_a_changed_shape_still_fails(self):
        def change(channels):
            self.scaled(0.5)(channels)
            channels[2][self.latency + 600] += 0.01

        self.assertIn('above the bound', self.check(change) or '')

    def test_a_nan_is_found_where_it_is(self):
        def change(channels):
            self.scaled(0.5)(channels)
            channels[1][self.latency + 7] = math.nan

        self.assertIn('sample 7 of channel 1 is nan', self.check(change) or '')

    def test_another_gain_mode_keeps_its_level(self):
        case = dict(self.CASE, settings=dict(self.CASE['settings'], gain_mode=0.0))
        self.assertIn('above the bound', self.check(self.scaled(0.1), case) or '')


class SharedRenders(unittest.TestCase):
    """CI-78: a render is made once for checks given the same bytes and settings, and compared for each."""

    NAME = 'identity-44100-mono'

    def case(self, folder):
        record = json.loads((folder / 'manifest.json').read_text(encoding='utf-8'))
        case = next(c for c in record['cases'] if c['name'] == self.NAME)
        return case, next(k for k in case['checks'] if k['renderer'] == 'cli')

    def checks(self, runs, code=0):
        """check_cli's result for each (folder, block size), with one Renders, and how many times the CLI ran."""
        calls = []
        current = {}

        def render(args):
            calls.append(args)
            if code == 0:
                expected_path = run_upgrade.store.resolve_file(current['folder'], current['check']['expected'])
                expected = run_upgrade.fixtures.read_float_wav(expected_path)
                run_upgrade.fixtures.write_float_wav(pathlib.Path(args[6]), current['case']['rate'], expected)
            return code, 'refused\n'

        renders = run_upgrade.Renders()
        results = []
        with tempfile.TemporaryDirectory() as work, contextlib.redirect_stdout(io.StringIO()):
            original, run_upgrade.run = run_upgrade.run, render
            try:
                for folder, block_size in runs:
                    case, check = self.case(folder)
                    check = dict(check, block_size=block_size)
                    current.update(folder=folder, case=case, check=check)
                    results.append(
                        run_upgrade.check_cli(
                            folder,
                            case,
                            check,
                            'cli',
                            work=pathlib.Path(work),
                            worst_seen={},
                            renders=renders,
                        )
                    )
            finally:
                run_upgrade.run = original
        self.assertEqual(renders.checks, len(runs))
        return results, len(calls)

    def test_identical_files_render_once(self):
        results, calls = self.checks([(HERE / '0.22.68', 0), (HERE / '0.22.79', 0)])
        self.assertEqual(results, [None, None])
        self.assertEqual(calls, 1)

    def test_a_failure_names_every_release(self):
        results, calls = self.checks([(HERE / '0.22.68', 0), (HERE / '0.22.79', 0)], code=1)
        self.assertEqual(calls, 1)
        self.assertTrue(results[0].startswith(f'0.22.68 {self.NAME} cli block 0: exit 1'), results[0])
        self.assertTrue(results[1].startswith(f'0.22.79 {self.NAME} cli block 0: exit 1'), results[1])
        self.assertNotIn('rendered once', results[0])
        self.assertIn(f'(rendered once, for 0.22.68 {self.NAME} cli block 0, whose files are the same)', results[1])

    def test_another_block_size_renders_again(self):
        results, calls = self.checks([(HERE / '0.22.79', 0), (HERE / '0.22.79', 256)])
        self.assertEqual(results, [None, None])
        self.assertEqual(calls, 2)

    def test_a_changed_file_beside_the_filter_renders_again(self):
        with tempfile.TemporaryDirectory() as temporary:
            temp = pathlib.Path(temporary)
            copy = temp / '0.22.79'
            copy.mkdir()
            shutil.copyfile(HERE / '0.22.79' / 'manifest.json', copy / 'manifest.json')
            case, _ = self.case(copy)
            filter_parent = pathlib.Path(case['filter']).parent
            staged = run_upgrade.store.materialize_tree(HERE / '0.22.79', filter_parent, temp / 'stage')
            shutil.copytree(staged, copy / filter_parent)
            impulse = (copy / case['filter']).parent / 'impulse.wav'
            impulse.write_bytes(impulse.read_bytes() + b'\0')
            results, calls = self.checks([(HERE / '0.22.79', 0), (copy, 0)])
        self.assertEqual(results, [None, None])
        self.assertEqual(calls, 2)


class ReaperProject(unittest.TestCase):
    """The state run_upgrade.py takes out of 0.22.87's REAPER project, and the preset it makes."""

    FOLDER = HERE / '0.22.87'
    RECORD = json.loads((FOLDER / 'reaper.json').read_text(encoding='utf-8'))
    CASE = RECORD['cases'][0]

    def project(self):
        return run_upgrade.store.resolve_file(self.FOLDER, self.CASE['project']).read_text(encoding='utf-8')

    def test_the_state_is_the_one_recorded(self):
        states = run_upgrade.reaper_states(self.project())
        self.assertEqual(len(states), 1)
        state = states[0]
        self.assertEqual(struct.unpack_from('<I', state)[0], len(state) - 4)
        self.assertEqual(state[4:8], b'CNVS')
        spec = importlib.util.spec_from_file_location('capture_reaper', HERE / 'capture_reaper.py')
        capture_reaper = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(capture_reaper)
        self.assertEqual(capture_reaper.settings(state), (self.CASE['filter_name'], self.CASE['settings'], None))

    def test_a_damaged_block_is_refused(self):
        project = self.project()
        lines = project.splitlines()
        first = next(i for i, line in enumerate(lines) if line.strip().startswith('<VST')) + 1
        damages = {
            'another plug-in number': project.replace(' 2085337909{', ' 2085337908{'),
            'another class': project.replace(
                '{' + run_upgrade.PROCESSOR_CLASS_ID + '}', '{' + run_upgrade.PROCESSOR_CLASS_ID[:-1] + 'X}'
            ),
            'not base64': '\n'.join([*lines[:first], '!' + lines[first].strip(), *lines[first + 1 :]]),
            'cut short': '\n'.join([*lines[: first + 100], '>']),
        }
        for name, damaged in damages.items():
            with self.subTest(name), self.assertRaises(ValueError):
                run_upgrade.reaper_states(damaged)

    def test_chunks_that_end_in_padding_are_read(self):
        # REAPER encodes its header, the plug-in's states and the program's
        # name as three base64 chunks, each padded on its own and starting a
        # line. The kept project's states happen to need no padding; a state
        # 1 or 2 bytes longer does, which reading the lines as one stream
        # refuses.
        project = self.project()
        state = run_upgrade.reaper_states(project)[0]
        lines = project.splitlines()
        first = next(i for i, line in enumerate(lines) if line.strip().startswith('<VST')) + 1
        last = next(i for i in range(first + 1, len(lines)) if len(lines[i].strip()) < 128)
        indent = lines[first][: len(lines[first]) - len(lines[first].lstrip())]
        header = bytearray(base64.b64decode(lines[first].strip()))
        body = b''.join(base64.b64decode(line.strip()) for line in lines[first + 1 : last + 1])
        self.assertEqual(struct.unpack_from('<I', header, len(header) - 12)[0], len(body))
        for extra in (1, 2):
            with self.subTest(extra=extra):
                longer = body + bytes(extra)
                struct.pack_into('<I', header, len(header) - 12, len(longer))
                text = base64.b64encode(longer).decode('ascii')
                self.assertTrue(text.endswith('='))
                wrapped = [indent + text[i : i + 128] for i in range(0, len(text), 128)]
                head = indent + base64.b64encode(bytes(header)).decode('ascii')
                padded = '\n'.join([*lines[:first], head, *wrapped, *lines[last + 1 :]])
                self.assertEqual(run_upgrade.reaper_states(padded), [state])

    def test_the_preset_holds_the_state_as_its_component(self):
        state = run_upgrade.reaper_states(self.project())[0]
        preset = run_upgrade.vstpreset(run_upgrade.PROCESSOR_CLASS_ID, state)
        self.assertEqual(preset[:4], b'VST3')
        self.assertEqual(struct.unpack_from('<i', preset, 4)[0], 1)
        self.assertEqual(preset[8:40].decode('ascii'), run_upgrade.PROCESSOR_CLASS_ID)
        list_at = struct.unpack_from('<q', preset, 40)[0]
        self.assertEqual(preset[list_at : list_at + 4], b'List')
        self.assertEqual(struct.unpack_from('<i', preset, list_at + 4)[0], 1)
        chunk, offset, size = struct.unpack_from('<4sqq', preset, list_at + 8)
        self.assertEqual((chunk, preset[offset : offset + size]), (b'Comp', state))
        self.assertEqual(len(preset), list_at + 8 + 20)


class SpeakersReaperProject(unittest.TestCase):
    """EDGE-20: 1.5.0's project with settings for the speakers (state version 7)."""

    FOLDER = HERE / '1.5.0'
    CASE = json.loads((FOLDER / 'reaper-speakers.json').read_text(encoding='utf-8'))['cases'][0]

    def test_it_holds_the_settings_recorded_and_plays_them(self):
        spec = importlib.util.spec_from_file_location('capture_reaper', HERE / 'capture_reaper.py')
        capture_reaper = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(capture_reaper)
        store = run_upgrade.store
        project = store.resolve_file(self.FOLDER, self.CASE['project']).read_text(encoding='utf-8')
        (state,) = run_upgrade.reaper_states(project)
        self.assertEqual(struct.unpack_from('<4sI', state, 4), (b'CNVS', 7))
        speakers = self.CASE['speakers']
        self.assertEqual(capture_reaper.settings(state), (self.CASE['filter_name'], self.CASE['settings'], speakers))
        # Each kind of setting is there, so that losing one changes the audio.
        for kind in ('trim_db', 'delay_ms', 'inverted', 'muted'):
            self.assertTrue(any(output[kind] for output in speakers['outputs']), kind)
        # The release's render is the crossover's, with those settings applied.
        manifest = json.loads((self.FOLDER / 'manifest.json').read_text(encoding='utf-8'))
        crossover = next(c for c in manifest['cases'] if c['name'] == 'first-use-crossover')
        plain = run_upgrade.fixtures.read_float_wav(store.resolve_file(self.FOLDER, crossover['checks'][0]['expected']))
        gain = 10.0 ** (self.CASE['settings']['gain_db'] / 20.0)
        wanted = capture_reaper.with_speakers([[v * gain for v in c] for c in plain], self.CASE['rate'], speakers)
        kept = run_upgrade.fixtures.read_float_wav(store.resolve_file(self.FOLDER, self.CASE['check']['expected']))
        self.assertIsNone(run_upgrade.compare('kept render', kept, wanted, {}))
        self.assertIsNotNone(run_upgrade.compare('without them', kept, [[v * gain for v in c] for c in plain], {}))


class EstimatedReaperProject(unittest.TestCase):
    def test_a_project_saved_in_estimated_is_compared_at_its_level(self):
        # capture_reaper.py records Gain mode by name; none retained uses
        # Estimated yet, so the first one would have failed for its level.
        folder = HERE / '1.4.31'
        case = json.loads((folder / 'reaper.json').read_text(encoding='utf-8'))['cases'][0]
        expected = run_upgrade.fixtures.read_float_wav(
            run_upgrade.store.resolve_file(folder, case['check']['expected'])
        )

        def check(gain_mode, gain):
            class Rendered(run_upgrade.Renders):
                def get(self, key, make, label):
                    actual = [[sample * gain for sample in channel] for channel in expected]
                    return 0, f'latency {case["check"]["latency"]}', actual

            changed = dict(case, preset=case['project'], settings=dict(case['settings'], gain_mode=gain_mode))
            with contextlib.redirect_stdout(io.StringIO()):
                return run_upgrade.check_vst3(folder, changed, case['check'], 'render', 'bundle', None, {}, Rendered())

        self.assertIsNone(check('Manual', 1.0))
        self.assertIsNotNone(check('Manual', 1.02))
        self.assertIsNone(check('Estimated', 1.02))
        self.assertIsNotNone(check('Estimated', 10.0))


class FixtureStore(unittest.TestCase):
    """TEST-27: content-addressed deduplication of retained release payloads."""

    def test_all_retained_releases_verify_and_have_no_orphans(self):
        store = run_upgrade.store
        folders = sorted(p.parent for p in HERE.glob('*/manifest.json'))
        self.assertTrue(folders, 'expected at least one retained release')
        verified = set()
        for folder in folders:
            with self.subTest(release=folder.name):
                extra = [
                    p.relative_to(folder).as_posix()
                    for p in folder.rglob('*')
                    if p.is_file() and p.relative_to(folder).as_posix() not in store.RECORD_NAMES
                ]
                self.assertEqual(extra, [], f'{folder.name} holds files that belong in objects/')
                for name in store.RECORD_NAMES:
                    record_path = folder / name
                    if record_path.is_file():
                        record = json.loads(record_path.read_text(encoding='utf-8'))
                        self.assertEqual(store.check_files(folder, record, root=HERE, verified_objects=verified), [])
        self.assertEqual(store.check_orphans(folders, root=HERE), [])

    def test_put_and_resolve_deduplicates_across_releases(self):
        store = run_upgrade.store
        with tempfile.TemporaryDirectory() as temporary:
            root = pathlib.Path(temporary)
            shared = store.put_bytes(b'shared impulse bytes', root=root)
            first_only = store.put_bytes(b'release one render', root=root)
            second_only = store.put_bytes(b'release two render', root=root)
            self.assertEqual(store.put_bytes(b'shared impulse bytes', root=root), shared)
            objects = [p for p in store.objects_dir(root).rglob('*') if p.is_file()]
            self.assertEqual(len(objects), 3)

            r1, r2 = root / '1.0.0', root / '1.0.1'
            for folder, unique in ((r1, first_only), (r2, second_only)):
                folder.mkdir()
                record = {'files': {'package/filter/impulse.wav': shared, 'expected/out.wav': unique}}
                (folder / 'manifest.json').write_text(json.dumps(record), encoding='utf-8')
                self.assertEqual(store.check_files(folder, record, root=root), [])

            self.assertEqual(store.check_orphans([r1, r2], root=root), [])
            self.assertEqual(
                store.resolve_file(r1, 'package/filter/impulse.wav', root=root).read_bytes(), b'shared impulse bytes'
            )
            # Absolute Path (reaper preset) and missing file paths resolve cleanly.
            external = root / 'external.vstpreset'
            external.write_bytes(b'preset')
            self.assertEqual(store.resolve_file(r1, external, root=root), external)
            self.assertFalse(store.resolve_file(r1, 'missing.wav', root=root).exists())

            staged = store.materialize_tree(r2, 'package/filter', root / 'work', root=root)
            self.assertEqual((staged / 'impulse.wav').read_bytes(), b'shared impulse bytes')
            # Empty / '.' prefix materializes the whole recorded tree without polluting it with markers.
            for whole in ('', '.'):
                staged_all = store.materialize_tree(r2, whole, root / 'work-all', root=root)
                self.assertEqual((staged_all / 'package/filter/impulse.wav').read_bytes(), b'shared impulse bytes')
                self.assertEqual((staged_all / 'expected/out.wav').read_bytes(), b'release two render')
                self.assertFalse(any(p.name.startswith('.ready') for p in staged_all.rglob('*')))

    def test_materialize_tree_isolates_same_named_folders_in_one_work_dir(self):
        store = run_upgrade.store
        with tempfile.TemporaryDirectory() as temporary:
            temp = pathlib.Path(temporary)
            root_a, root_b = temp / 'a', temp / 'b'
            digest_a = store.put_bytes(b'from a', root=root_a)
            digest_b = store.put_bytes(b'from b', root=root_b)
            folder_a, folder_b = root_a / '0.22.79', root_b / '0.22.79'
            for folder, digest in ((folder_a, digest_a), (folder_b, digest_b)):
                folder.mkdir(parents=True)
                (folder / 'manifest.json').write_text(
                    json.dumps({'files': {'package/f/impulse.wav': digest}}), encoding='utf-8'
                )
            work = temp / 'shared-work'
            staged_a = store.materialize_tree(folder_a, 'package/f', work, root=root_a)
            staged_b = store.materialize_tree(folder_b, 'package/f', work, root=root_b)
            self.assertEqual((staged_a / 'impulse.wav').read_bytes(), b'from a')
            self.assertEqual((staged_b / 'impulse.wav').read_bytes(), b'from b')

    def test_materialize_tree_completes_a_partly_unpacked_folder(self):
        store = run_upgrade.store
        with tempfile.TemporaryDirectory() as temporary:
            root = pathlib.Path(temporary)
            config, impulse = b'impulse.wav\n', b'impulse bytes'
            record = {
                'files': {
                    'package/f/filter.cfg': store.sha256_bytes(config),
                    'package/f/impulse.wav': store.put_bytes(impulse, root=root),
                }
            }
            folder = root / '1.0.0'
            unpacked = folder / 'package/f'
            unpacked.mkdir(parents=True)
            (folder / 'manifest.json').write_text(json.dumps(record), encoding='utf-8')
            (unpacked / 'filter.cfg').write_bytes(config)
            self.assertEqual(store.check_files(folder, record, root=root), [])
            staged = store.materialize_tree(folder, 'package/f', root / 'work', root=root)
            self.assertEqual((staged / 'filter.cfg').read_bytes(), config)
            self.assertEqual((staged / 'impulse.wav').read_bytes(), impulse)
            # With every recorded file unpacked, the folder itself is used.
            (unpacked / 'impulse.wav').write_bytes(impulse)
            self.assertEqual(store.materialize_tree(folder, 'package/f', root / 'work', root=root), unpacked)

    def test_load_file_map_rejects_conflicting_digests(self):
        store = run_upgrade.store
        with tempfile.TemporaryDirectory() as temporary:
            folder = pathlib.Path(temporary) / '1.0.0'
            folder.mkdir()
            (folder / 'manifest.json').write_text(json.dumps({'files': {'a.wav': '1' * 64}}), encoding='utf-8')
            (folder / 'lv2.json').write_text(json.dumps({'files': {'a.wav': '2' * 64}}), encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'conflicting digests'):
                store.load_file_map(folder)

    def test_missing_corrupted_and_orphan_objects_fail(self):
        store = run_upgrade.store
        with tempfile.TemporaryDirectory() as temporary:
            root = pathlib.Path(temporary)
            digest = store.put_bytes(b'original', root=root)
            folder = root / '1.0.0'
            folder.mkdir()
            record = {'files': {'expected/out.wav': digest}}
            (folder / 'manifest.json').write_text(json.dumps(record), encoding='utf-8')

            # Corrupting an object fails check_files.
            obj = store.object_path(digest, root=root)
            obj.write_bytes(b'tampered')
            failures = store.check_files(folder, record, root=root)
            self.assertEqual(len(failures), 1)
            self.assertIn('changed', failures[0])

            # Removing an object fails check_files.
            obj.unlink()
            failures = store.check_files(folder, record, root=root)
            self.assertEqual(len(failures), 1)
            self.assertIn('missing', failures[0])

            # An unreferenced or misplaced file in objects/ fails check_orphans.
            store.put_bytes(b'original', root=root)
            orphan = store.put_bytes(b'unused', root=root)
            wrong_shard = '00' if digest[:2] != '00' else 'ff'
            misplaced = store.objects_dir(root) / wrong_shard / digest
            misplaced.parent.mkdir(parents=True, exist_ok=True)
            misplaced.write_bytes(b'original')
            orphan_failures = store.check_orphans([folder], root=root)
            self.assertEqual(len(orphan_failures), 2)
            self.assertTrue(any(orphan in msg for msg in orphan_failures))
            self.assertTrue(any(f'{wrong_shard}/{digest}' in msg for msg in orphan_failures))

    def test_store_run_resolves_release_arguments_and_fails_on_missing(self):
        code = run_upgrade.store.main(
            [
                'run',
                '--release',
                '1.0.0',
                '--',
                sys.executable,
                '-c',
                'import pathlib, sys; assert pathlib.Path(sys.argv[1]).read_bytes()[:4] == b"VST3"',
                '@package/examples/identity-48000-stereo/identity-48000-stereo.vstpreset',
            ]
        )
        self.assertEqual(code, 0)
        with contextlib.redirect_stderr(io.StringIO()):
            missing = run_upgrade.store.main(
                ['run', '--release', '1.0.0', '--', sys.executable, '-c', 'pass', '@no/such/file.vstpreset']
            )
        self.assertEqual(missing, 1)

    def test_vst3_identical_presets_render_once(self):
        calls = []
        renders = run_upgrade.Renders()
        folders = (HERE / '0.22.68', HERE / '0.22.79')
        with tempfile.TemporaryDirectory() as temporary, contextlib.redirect_stdout(io.StringIO()):
            work = pathlib.Path(temporary)
            for folder in folders:
                record = json.loads((folder / 'manifest.json').read_text(encoding='utf-8'))
                case = next(c for c in record['cases'] if c['name'] == 'identity-44100-mono')
                check = next(k for k in case['checks'] if k['renderer'] == 'vst3')
                expected = run_upgrade.fixtures.read_float_wav(
                    run_upgrade.store.resolve_file(folder, check['expected'])
                )
                interleaved = [expected[c][i] for i in range(len(expected[0])) for c in range(len(expected))]

                def fake_run(args, data=interleaved, latency=check['latency']):
                    calls.append(args)
                    pathlib.Path(args[7]).write_bytes(struct.pack(f'={len(data)}f', *data))
                    return 0, f'latency {latency}\n'

                original, run_upgrade.run = run_upgrade.run, fake_run
                try:
                    self.assertIsNone(run_upgrade.check_vst3(folder, case, check, 'r', 'b', work, {}, renders))
                finally:
                    run_upgrade.run = original
        self.assertEqual(len(calls), 1)


if __name__ == '__main__':
    unittest.main()
