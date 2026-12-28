# SPDX-License-Identifier: GPL-2.0-or-later
"""Keep a REAPER project saved with one published release (COMPAT-1).

Run on Linux x86-64, after capture.py has made the release's folder, with a
REAPER project that a person saved with the release's own VST3 plug-in and
the release's Linux package unpacked. The project is kept under the logical
path `reaper/NAME.rpp` in `tests/upgrade/objects/`, with each media file's
path cut to its file name (a path on the person's computer says nothing about
Convolver).
Nothing else is changed: a preset's path in PRESETNAME and in REAPER's
program-name chunk stays, since cutting it would change the block.
Its Convolver state is taken out as run_upgrade.py takes it, restored by the
release's own VST3 plug-in, which `convolver_vst3_render` loads from the
package as a host does, and rendered from the folder's input at the
reference case's rate and channel counts. The project must match them: its
SAMPLERATE is the case's rate, and the track that holds Convolver has at
least the larger of the case's channel counts (NCHAN; a REAPER track has an
even number, so a mono case's track has 2). That render is the
expected audio later builds must reproduce.

    python3 tests/upgrade/capture_reaper.py --project saved-with-0.22.87.rpp \
        --version 0.22.87 --package DIR --zip Convolver-0.22.87-linux-x86_64.zip \
        --render build/.../convolver_vst3_render --reference echo-48000-stereo \
        --saved "how and by whom it was saved"

DIR is the unpacked Linux ZIP, whose SHA-256 must be the folder's record.
--reference names the folder's case whose filter the project holds: the
script reports how far the render falls from that case's expected audio at
the project's gain, as evidence that the state holds what the person chose.
A state with settings for the speakers (version 7, EDGE-20) also has its trims,
delays, polarities and mutes applied to that case's audio before the two are
compared, and is recorded in `reaper-speakers.json` instead of `reaper.json`,
so that a release can have a project of each kind.
The script stores the project and render in `tests/upgrade/objects/` and writes
the record, and refuses to write if it exists: a retained file is never
regenerated (tests/upgrade/README.md).
"""

import argparse
import datetime as dt
import importlib.util
import json
import math
import re
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / 'plugins'))
import fixtures  # noqa: E402  (tests/plugins/fixtures.py: WAV helpers)
import store  # noqa: E402  (tests/upgrade/store.py: content-addressed fixture store)
from capture import machine, render_vst3, sha256  # noqa: E402

SPEC = importlib.util.spec_from_file_location('run_upgrade', HERE / 'run_upgrade.py')
run_upgrade = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(run_upgrade)

GAIN_MODES = ('Manual', 'Estimated', 'Clip-safe')


class Reader:
    """A state's fields in order (docs/develop/plugin-state-format.md)."""

    def __init__(self, state):
        self.state, self.at = state, 4  # After the VST3 adapter's length.

    def values(self, form):
        found = struct.unpack_from('<' + form, self.state, self.at)
        self.at += struct.calcsize('<' + form)
        return found

    def text(self):
        (size,) = self.values('I')
        text = self.state[self.at : self.at + size].decode('utf-8')
        self.at += (size + 3) // 4 * 4
        return text


def settings(state):
    """The filter's name, the settings and the speakers' settings that a
    version 5 or 7 state holds (portable/state.cpp); None for the last when
    it holds none, as version 5 always does."""
    reader = Reader(state)
    magic, version, flags = reader.values('4sII')
    if magic != b'CNVS' or version not in (5, 7) or not flags & 8:
        raise SystemExit(f'expected a version 5 or 7 state with settings, found {magic!r} version {version}')
    name = reader.text()
    gain_db, mix, latency, mode = reader.values('ddII')
    chosen = {'gain_db': gain_db, 'mix': mix, 'latency_frames': latency, 'gain_mode': GAIN_MODES[mode]}
    if version == 5 or not flags & 64:
        return name, chosen, None
    if flags & 32:
        slots, _, _, _ = reader.values('4I')
        if slots != 1:
            raise SystemExit(f'the project holds {slots} filters to compare; this script keeps one with one')
        reader.values('4Idd')
        reader.text(), reader.text()  # The slot's name and its source.
    outputs = []
    for _ in range(reader.values('I')[0]):
        label = reader.text()
        trim, delay, marks = reader.values('ddI')
        outputs.append(
            {'name': label, 'trim_db': trim, 'delay_ms': delay, 'inverted': bool(marks & 1), 'muted': bool(marks & 2)}
        )
    return name, chosen, {'outputs': outputs, 'never_unfiltered': bool(flags & 256)}


def with_speakers(audio, rate, speakers):
    """Planar audio with each output's trim, delay, polarity and mute applied."""
    played = []
    for number, channel in enumerate(audio):
        output = speakers['outputs'][number] if number < len(speakers['outputs']) else None
        if output is None:
            played.append(channel)
            continue
        scale = 0.0 if output['muted'] else 10.0 ** (output['trim_db'] / 20.0) * (-1.0 if output['inverted'] else 1.0)
        frames = round(output['delay_ms'] * rate / 1000.0)
        played.append(([0.0] * frames + [v * scale for v in channel])[: len(channel)])
    return played


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--project', type=Path, required=True)
    parser.add_argument('--version', required=True)
    parser.add_argument('--package', type=Path, required=True)
    parser.add_argument('--zip', type=Path, required=True)
    parser.add_argument('--render', type=Path, required=True)
    parser.add_argument('--reference', required=True)
    parser.add_argument('--saved', required=True, help='who saved the project, when, and how')
    args = parser.parse_args()

    out = HERE / args.version
    record = json.loads((out / 'manifest.json').read_text(encoding='utf-8'))
    if record['packages'].get(args.zip.name) != sha256(args.zip):
        sys.exit(f'{args.zip.name} is not the package {args.version} recorded')
    if args.zip.name != record['captured']['from']:
        sys.exit(f'{args.zip.name} is not the Linux ZIP {args.version} was captured from, {record["captured"]["from"]}')
    manifest = json.loads((args.package / 'artifact-manifest.json').read_text(encoding='utf-8'))
    if manifest['version'] != args.version or manifest['source_commit'] != record['source_commit']:
        sys.exit('the package is not the version and commit the folder was captured from')
    file_map = store.load_file_map(out)
    reference = next(c for c in record['cases'] if c['name'] == args.reference)
    expected_reference = fixtures.read_float_wav(store.resolve_file(out, reference['checks'][0]['expected'], file_map))

    original = args.project.read_bytes()
    project = original.decode('utf-8')
    host = re.match(r'<REAPER_PROJECT \S+ "([^"]+)"', project)
    kept = re.sub(r'(\n\s*FILE ")([^"\n]*[/\\])([^"/\\\n]+")', r'\1\3', project)
    states = run_upgrade.reaper_states(kept)
    if len(states) != 1:
        sys.exit(f'the project holds {len(states)} Convolver states; this script keeps a project with one')
    rate = re.search(r'\n\s*SAMPLERATE (\d+)', kept)
    if not rate or int(rate.group(1)) != reference['rate']:
        sys.exit(f"the project is not at {args.reference}'s rate, {reference['rate']} Hz")
    channels = re.findall(r'\n\s*NCHAN (\d+)', kept[: kept.find('<VST "VST3: Convolver')])
    if not channels or int(channels[-1]) < max(reference['inputs'], reference['outputs']):
        sys.exit(f"Convolver's track has fewer channels than {args.reference} uses")
    name, chosen, speakers = settings(states[0])
    record_path = out / ('reaper.json' if speakers is None else 'reaper-speakers.json')
    stem = args.project.stem
    if record_path.exists() or f'reaper/{stem}.rpp' in file_map:
        sys.exit(f'{out} already holds that REAPER project: retained files are never regenerated')
    case = {
        'name': f'reaper-{stem}',
        'project': f'reaper/{stem}.rpp',
        'fx': 0,
        'filter_name': name,
        'settings': chosen,
        'rate': reference['rate'],
        'inputs': reference['inputs'],
        'outputs': reference['outputs'],
        'input': reference['input'],
        'check': {'renderer': 'vst3', 'expected': f'expected/reaper-{stem}.wav'},
    }
    if speakers is not None:
        case['speakers'] = speakers
        expected_reference = with_speakers(expected_reference, reference['rate'], speakers)
    bundle = args.package / 'VST3' / 'Convolver.vst3'
    with tempfile.TemporaryDirectory() as temporary:
        work = Path(temporary)
        preset = work / 'state.vstpreset'
        preset.write_bytes(run_upgrade.vstpreset(run_upgrade.PROCESSOR_CLASS_ID, states[0]))
        rendered, latency = render_vst3(
            args.render, bundle, out, dict(case, preset=preset), len(expected_reference[0]), work
        )
        case['check']['latency'] = latency
        scale = 10.0 ** (chosen['gain_db'] / 20.0)
        worst = max(abs(a - e * scale) for x, y in zip(rendered, expected_reference) for a, e in zip(x, y))
        print(f'{case["name"]}: {name}, {chosen}; latency {latency}')
        print(f'largest difference from {args.reference} at {chosen["gain_db"]:.4f} dB: {worst:.3g}')
        if not math.isfinite(worst):
            sys.exit('the render is not finite')
        rendered_wav = work / 'rendered.wav'
        fixtures.write_float_wav(rendered_wav, case['rate'], rendered)
        expected_digest = store.put_file(rendered_wav, root=out.parent)

    project_digest = store.put_bytes(kept.encode('utf-8'), root=out.parent)
    reaper = {
        'schema': 1,
        'version': args.version,
        'captured': {
            'date': dt.datetime.now(tz=dt.timezone.utc).date().isoformat(),
            'by': 'tests/upgrade/capture_reaper.py',
            'saved': args.saved,
            'host': host.group(1) if host else 'unknown',
            'original_sha256': sha256(args.project),
            'edited': 'each media FILE path cut to its file name; nothing else changed',
            'rendered_by': f'{args.zip.name} (its VST3 plug-in, through convolver_vst3_render)',
            'machine': machine(),
            'reference': {
                'case': args.reference,
                'gain_db': chosen['gain_db'],
                'largest_difference': worst,
                'bound': run_upgrade.bound(rendered),
            },
        },
        'files': {
            case['project']: project_digest,
            case['check']['expected']: expected_digest,
        },
        'cases': [case],
    }
    record_path.write_text(json.dumps(reaper, indent=2) + '\n', encoding='utf-8')
    print(f'wrote {record_path}')


if __name__ == '__main__':
    main()
