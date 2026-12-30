# SPDX-License-Identifier: GPL-2.0-or-later
"""convolver-preset (PLUG-3): one filter, presets for VST3, AU and LV2.

Every preset is read back here without Convolver's code: the .vstpreset by its
documented layout, the .aupreset with plistlib, the LV2 bundle by its Turtle
(and with serdi, a real Turtle parser, when it is installed). All three must
carry the same encoded host state, and that state, decoded by the version-1
reader below, must hold the filter the .cfg describes.

Usage: preset_tests.py CONVOLVER_PRESET
"""

import base64
import errno
import faulthandler
import json
import os
import plistlib
import re
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import threading
import wave
from pathlib import Path

from fixtures import read_float_wav

REPOSITORY = Path(__file__).resolve().parents[2]
REGISTRY = json.loads((REPOSITORY / 'plugins/identities.json').read_text(encoding='utf-8'))
CROSSOVER = REPOSITORY / 'examples/first-use/crossover'
TOOL = sys.argv[1]


def four_char(code):
    return int.from_bytes(code.encode('ascii'), 'big')


def run(*args, ok=True, status=None):
    result = subprocess.run([TOOL, *map(str, args)], capture_output=True, text=True, check=False)
    # DIAG-35: 2 for a mistake on the command line, 1 for a file or filter problem.
    if status is not None and result.returncode != status:
        raise AssertionError(f'{args}: exit status {result.returncode}, not {status}: {result.stderr}')
    if ok and result.returncode != 0:
        raise AssertionError(f'{args}: {result.stderr}')
    if not ok and result.returncode == 0:
        raise AssertionError(f'{args} was accepted: {result.stdout}')
    return result


# --- Independent readers ------------------------------------------------------


def decode_state(data):
    """Host state as convolver-preset writes it (portable/state.cpp), as a
    dictionary: version 1, version 5 with the preset's own name (PLUG-53)
    after the flags, or version 6 with a list in the filter's place (EDGE-1)."""
    words = struct.unpack(f'<{len(data) // 4}I', data)
    position = 0

    def word():
        nonlocal position
        position += 1
        return words[position - 1]

    def sample():
        return struct.unpack('<f', struct.pack('<I', word()))[0]

    assert word() == int.from_bytes(REGISTRY['host_state']['magic'].encode(), 'little')
    version = word()
    assert version in (1, 5, 6), f'version 1, 5 or 6, not {version}'
    flags = word()
    assert not flags & 8, 'convolver-preset writes no settings'
    state = {'bypass': bool(flags & 2), 'configuration': None, 'preset_name': ''}

    def text():
        size = word()
        padded = (size + 3) // 4
        raw = struct.pack(f'<{padded}I', *(word() for _ in range(padded)))
        assert raw[size:] == b'\0' * (len(raw) - size), 'zero padding'
        return raw[:size].decode('utf-8')

    def configuration():
        c = {'rate': word(), 'inputs': word(), 'outputs': word(), 'mask': word()}
        c['input_delays'] = [word() for _ in range(word())]
        c['output_delays'] = [word() for _ in range(word())]
        c['paths'] = []
        for _ in range(word()):
            impulse = [sample() for _ in range(word())]
            routes = [[(word(), sample()) for _ in range(word())] for _ in range(2)]
            c['paths'].append({'impulse': impulse, 'inputs': routes[0], 'outputs': routes[1]})
        return c

    if version >= 5:
        state['preset_name'] = text()
        assert state['preset_name'], 'versions 5 and 6 hold a name'
    assert bool(flags & 16) == (version == 6), 'a list in version 6 alone'
    if flags & 1:
        state['configuration'] = configuration()
    if flags & 16:
        state['list'] = [(word(), word(), text(), configuration()) for _ in range(word())]
    assert position == len(words), 'no trailing words'
    return state


def decode_bank(data):
    """A version 7 state with two or more filters (EDGE-4), read as
    docs/develop/plugin-state-format.md lays it out: its name, the slot that
    plays, its partner, the matching bits and each slot."""
    position = 0

    def words(count):
        nonlocal position
        position += 4 * count
        return struct.unpack_from(f'<{count}I', data, position - 4 * count)

    def word():
        return words(1)[0]

    def double():
        nonlocal position
        position += 8
        return struct.unpack_from('<d', data, position - 8)[0]

    def text():
        nonlocal position
        size = word()
        position += (size + 3) // 4 * 4
        raw = data[position - (size + 3) // 4 * 4 : position]
        assert not any(raw[size:]), 'zero padding'
        return raw[:size].decode('utf-8')

    def impulse():
        nonlocal position
        count, encoding = words(2)
        width = (4, 2, 3)[encoding]
        raw = data[position : position + count * width]
        position += (count * width + 3) // 4 * 4
        if encoding == 0:
            return list(struct.unpack(f'<{count}f', raw))
        whole = [int.from_bytes(raw[i : i + width], 'little', signed=True) for i in range(0, len(raw), width)]
        return [n / 2 ** (8 * width - 1) for n in whole]

    assert data[:4] == REGISTRY['host_state']['magic'].encode() and words(3)[1:] == (7, 32), 'slots and nothing else'
    bank = {'preset_name': text(), 'slots': {}}
    count = word()
    bank['playing'], bank['partner'], bank['matching'] = words(3)
    for _ in range(count):
        letter, kind, marks, entry = words(4)
        assert kind == 1 and entry == 0, 'a filter'
        slot = {'marks': marks, 'offset': double(), 'delay': double(), 'name': text(), 'source': text()}
        bank['slots']['ABCDEFGH'[letter]] = slot
    for slot in bank['slots'].values():
        slot['measured'] = (word(), double())
        slot['rate'], slot['inputs'], slot['outputs'], _ = words(4)
        assert words(1 + slot['inputs'])[1:] == (0,) * slot['inputs'], 'no delays'
        assert words(1 + slot['outputs'])[1:] == (0,) * slot['outputs'], 'no delays'
        slot['impulses'] = []
        for _ in range(word()):
            slot['impulses'].append(impulse())
            for _ in range(2):
                words(2 * word())
    assert position == len(data), 'no trailing bytes'
    return bank


def vstpreset_chunks(path):
    """The chunks of a .vstpreset as convolver-preset writes it: 'Comp', then
    'Cont' (PLUG-31) when it names the filter, back to back after the header."""
    data = path.read_bytes()
    magic, version, class_id, list_offset = struct.unpack_from('<4si32sq', data)
    assert magic == b'VST3' and version == 1
    assert class_id.decode() == REGISTRY['vst3']['processor_class_id']
    assert data[list_offset : list_offset + 4] == b'List'
    (count,) = struct.unpack_from('<i', data, list_offset + 4)
    assert count in (1, 2) and len(data) == list_offset + 8 + 20 * count
    chunks = {}
    end = 48
    for i in range(count):
        chunk, offset, size = struct.unpack_from('<4sqq', data, list_offset + 8 + 20 * i)
        assert chunk == (b'Comp', b'Cont')[i] and offset == end, (chunk, offset)
        end = offset + size
        chunks[chunk] = data[offset:end]
    assert end == list_offset
    return chunks


def read_vstpreset(path):
    comp = vstpreset_chunks(path)[b'Comp']
    (length,) = struct.unpack_from('<I', comp)
    assert length == len(comp) - 4
    return comp[4:]


def vstpreset_filter_name(path):
    """The filter's name in the controller state (PLUG-22's "CVCS" version 1:
    the name, then the filter's identity, each with a 32-bit length), or None."""
    cont = vstpreset_chunks(path).get(b'Cont')
    if cont is None:
        return None
    assert cont[:4] == b'CVCS' and struct.unpack_from('<I', cont, 4) == (1,)
    (name_size,) = struct.unpack_from('<I', cont, 8)
    name = cont[12 : 12 + name_size].decode('utf-8')
    (identity_size,) = struct.unpack_from('<I', cont, 12 + name_size)
    identity = cont[16 + name_size :].decode('ascii')
    assert len(identity) == identity_size == 16 and re.fullmatch('[0-9a-f]{16}', identity), identity
    return name


def read_aupreset(path, name, filter_name=None):
    raw = path.read_bytes()
    plist = plistlib.loads(raw)
    # PERF-41: byte for byte as Python writes the same plist (sorted keys,
    # data in lines of 68 digits after one tab), as Core Foundation does.
    assert plistlib.dumps(plist) == raw, 'the .aupreset is not laid out as a plist writer lays it out'
    au = REGISTRY['au']
    assert plist['version'] == 0
    assert plist['type'] == four_char(au['type'])
    assert plist['subtype'] == four_char(au['subtype'])
    assert plist['manufacturer'] == four_char(au['manufacturer'])
    assert plist['name'] == name, plist['name']
    assert plist['data'] == b'', 'AUBase parameter data: empty, so settings keep their values'
    keys = {'version', 'type', 'subtype', 'manufacturer', 'name', 'data', 'convolver-state'}
    # PLUG-53: the filter file's name beside the preset's own.
    if filter_name is not None:
        keys.add('convolver-filter-name')
        assert plist['convolver-filter-name'] == filter_name, plist['convolver-filter-name']
    assert set(plist) == keys, sorted(plist)
    return plist['convolver-state']


def turtle_label(text):
    match = re.search(r'rdfs:label "((?:[^"\\]|\\.)*)" ;', text)
    return re.sub(r'\\(.)', r'\1', match.group(1))


def read_lv2(bundle, name, layout):
    base = REGISTRY['lv2']['base_uri']
    plugin = base + layout
    assert sorted(p.name for p in bundle.iterdir()) == ['manifest.ttl', 'preset.ttl']
    manifest = (bundle / 'manifest.ttl').read_text(encoding='utf-8')
    preset = (bundle / 'preset.ttl').read_text(encoding='utf-8')
    assert re.search(
        r'<preset\.ttl>\s+a pset:Preset ;\s+lv2:appliesTo <'
        + re.escape(plugin)
        + r'> ;\s+rdfs:seeAlso <preset\.ttl> \.',
        manifest,
    ), manifest
    assert f'lv2:appliesTo <{plugin}> ;' in preset
    assert turtle_label(preset) == name
    match = re.search(
        r'state:state \[\s+<' + re.escape(base + 'state') + r'> "([A-Za-z0-9+/=]*)"\^\^xsd:base64Binary\s+\] \.', preset
    )
    assert match, preset
    # PERF-41: byte for byte the form lilv writes (the label as it is escaped).
    label = re.search(r'rdfs:label ("(?:[^"\\]|\\.)*") ;', preset).group(1)
    assert preset == (
        '@prefix lv2: <http://lv2plug.in/ns/lv2core#> .\n'
        '@prefix pset: <http://lv2plug.in/ns/ext/presets#> .\n'
        '@prefix rdfs: <http://www.w3.org/2000/01/rdf-schema#> .\n'
        '@prefix state: <http://lv2plug.in/ns/ext/state#> .\n'
        '@prefix xsd: <http://www.w3.org/2001/XMLSchema#> .\n'
        '\n'
        '<>\n'
        '\ta pset:Preset ;\n'
        f'\tlv2:appliesTo <{plugin}> ;\n'
        f'\trdfs:label {label} ;\n'
        '\tstate:state [\n'
        f'\t\t<{base}state> "{base64.b64encode(base64.b64decode(match.group(1))).decode()}"^^xsd:base64Binary\n'
        '\t] .\n'
    ), preset
    if shutil.which('serdi'):
        # A real Turtle parser: both files parse, and the triples say what we expect.
        for file in ('manifest.ttl', 'preset.ttl'):
            subprocess.run(
                ['serdi', '-q', '-i', 'turtle', '-o', 'ntriples', str(bundle / file)], check=True, capture_output=True
            )
        triples = subprocess.run(
            ['serdi', '-i', 'turtle', '-o', 'ntriples', str(bundle / 'preset.ttl')],
            check=True,
            capture_output=True,
            text=True,
        ).stdout
        assert f'<http://lv2plug.in/ns/lv2core#appliesTo> <{plugin}>' in triples
        assert f'<{base}state> "{match.group(1)}"^^<http://www.w3.org/2001/XMLSchema#base64Binary>' in triples
    return base64.b64decode(match.group(1), validate=True)


# --- Fixtures -------------------------------------------------------------------


def write_pcm16(path, rate, channels):
    with wave.open(str(path), 'wb') as wav:
        wav.setnchannels(len(channels))
        wav.setsampwidth(2)
        wav.setframerate(rate)
        wav.writeframes(b''.join(struct.pack(f'<{len(channels)}h', *frame) for frame in zip(*channels)))


def check_crossover(state):
    """The 2→6 crossover fixture: one input forked to three outputs per side."""
    c = state['configuration']
    assert (c['rate'], c['inputs'], c['outputs'], c['mask']) == (48000, 2, 6, 0)
    assert c['input_delays'] == [0, 0] and c['output_delays'] == [0, 0, 24, 0, 0, 24]
    responses = read_float_wav(CROSSOVER / 'crossover.wav')
    assert len(c['paths']) == 6
    for band, path in enumerate(c['paths']):
        expected = responses[band]
        while expected and expected[-1] == 0:
            expected = expected[:-1]
        assert path['impulse'][: len(expected)] == expected, f'path {band} response'
        assert not any(path['impulse'][len(expected) :])
        assert path['inputs'] == [(band // 3, 1.0)], path['inputs']
        assert path['outputs'] == [(band, 0.5 if band in (2, 5) else 1.0)], path['outputs']


def main():
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        assert run('--help').stdout.startswith('Usage: convolver-preset')

        # 2→6 crossover: every format, from one command.
        names = ['Crossover.vstpreset', 'Crossover.aupreset', 'Crossover.preset.lv2']
        out = run(CROSSOVER / 'filter.cfg', *(root / n for n in names)).stdout
        assert out.count('Created self-contained') == 3, out
        assert REGISTRY['lv2']['base_uri'] + 'discrete-2-6' in out, out
        states = [
            read_vstpreset(root / names[0]),
            read_aupreset(root / names[1], 'Crossover', 'filter.cfg'),
            read_lv2(root / names[2], 'Crossover', 'discrete-2-6'),
        ]
        assert states[0] == states[1] == states[2], 'one encoded state in every format'
        check_crossover(decode_state(states[0]))
        # PLUG-53: the preset's own name in the state, the same in every format.
        assert decode_state(states[0])['preset_name'] == 'Crossover'

        # PLUG-31: the .vstpreset names the filter file, with its extension.
        assert vstpreset_filter_name(root / names[0]) == 'filter.cfg'
        print('Crossover (2->6) as VST3, AU and LV2 presets with identical state')

        # Converting a .vstpreset keeps the state byte for byte, after the
        # original files are gone.
        work = root / 'work'
        work.mkdir()
        write_pcm16(work / 'ir ü.wav', 44100, [[16384, -8192, 4096], [0, 32767, -32768]])
        (work / 'mono.cfg').write_text('44100 1 2 0\n0\n0 0\nir ü.wav\n1\n0\n0.25 1\n', encoding='utf-8')
        run('--name', 'Raum «ü» <A&B> "q" \\', work / 'mono.cfg', root / 'Fork.vstpreset')
        # A raw filter is embedded as f32le, and the tool says so.
        (work / 'drc.pcm').write_bytes(b'\0\0\0\x3f')
        (work / 'raw.cfg').write_text('44100 1 1 0\n0\n0\ndrc.pcm\n0\n0\n0\n', encoding='utf-8')
        note = run(work / 'raw.cfg', root / 'Raw.vstpreset').stderr
        assert "raw filter 'drc.pcm' read as mono f32le at 44100 Hz" in note, note
        assert vstpreset_filter_name(root / 'Raw.vstpreset') == 'raw.cfg'
        # The filter file's name, not --name (the AU and LV2 preset name).
        assert vstpreset_filter_name(root / 'Fork.vstpreset') == 'mono.cfg'
        shutil.rmtree(work)
        run(root / 'Fork.vstpreset', root / 'Fork.aupreset', root / 'Fork.preset.lv2', root / 'Fork 2.vstpreset')
        # A converted .vstpreset keeps the filter and its file's name; its own
        # name (PLUG-53) is the conversion's, as for its AU and LV2 presets.
        original, converted = (decode_state(read_vstpreset(root / n)) for n in ('Fork.vstpreset', 'Fork 2.vstpreset'))
        assert original['preset_name'] == 'Raum «ü» <A&B> "q" \\' and converted['preset_name'] == 'Fork'
        assert {**original, 'preset_name': ''} == {**converted, 'preset_name': ''}
        assert vstpreset_filter_name(root / 'Fork 2.vstpreset') == 'mono.cfg'
        # A name saved for another filter is not carried over.
        data = bytearray((root / 'Fork.vstpreset').read_bytes())
        (list_offset,) = struct.unpack_from('<q', data, 40)
        data[list_offset - 16 : list_offset] = b'0' * 16
        (root / 'Other.vstpreset').write_bytes(bytes(data))
        run(root / 'Other.vstpreset', root / 'Other 2.vstpreset')
        assert vstpreset_filter_name(root / 'Other 2.vstpreset') is None
        assert decode_state(read_vstpreset(root / 'Other 2.vstpreset')) == {**original, 'preset_name': 'Other 2'}
        # One command writes one state, its own name included, in every format.
        fork = read_vstpreset(root / 'Fork 2.vstpreset')
        assert read_aupreset(root / 'Fork.aupreset', 'Fork', 'mono.cfg') == fork
        assert read_lv2(root / 'Fork.preset.lv2', 'Fork', 'discrete-1-2') == fork
        c = decode_state(fork)['configuration']
        # One input forked to two outputs: route 0.25 is output 0 at gain 0.25.
        assert (c['rate'], c['inputs'], c['outputs']) == (44100, 1, 2)
        assert c['paths'] == [
            {'impulse': [0.0, 32767 / 32768, -1.0], 'inputs': [(0, 1.0)], 'outputs': [(0, 0.25), (1, 1.0)]}
        ], c['paths']
        print('Converted a .vstpreset to AU and LV2 without the original files')

        # Names: the default, and any text, escaped in XML and Turtle.
        name = 'Raum «ü» <A&B> "q" \\'
        run('--name', name, CROSSOVER / 'filter.cfg', root / 'n.aupreset', root / 'n.preset.lv2')
        assert decode_state(read_aupreset(root / 'n.aupreset', name, 'filter.cfg'))['preset_name'] == name
        read_lv2(root / 'n.preset.lv2', name, 'discrete-2-6')

        # Refusals leave nothing behind, and explain themselves.
        (root / 'three.cfg').write_text(
            '48000 3 3 0\n0 0 0\n0 0 0\n'
            + ''.join(f'{CROSSOVER / "crossover.wav"}\n{i}\n{i}\n{i}\n' for i in range(3)),
            encoding='utf-8',
        )
        before = sorted(p.name for p in root.iterdir())
        result = run(root / 'three.cfg', root / 'three.vstpreset', root / 'three.preset.lv2', ok=False)
        assert '2->6' in result.stderr and '3 inputs' in result.stderr, result.stderr
        result = run(CROSSOVER / 'filter.cfg', root / 'a.vstpreset', root / names[1], ok=False, status=1)
        assert 'already exists' in result.stderr, result.stderr
        # PERF-37: an existing output is refused before the filter is read,
        # so a filter that would fail to load is never opened.
        result = run(root / 'missing.cfg', root / names[1], ok=False)
        assert 'already exists' in result.stderr and 'missing.cfg' not in result.stderr, result.stderr
        result = run(CROSSOVER / 'filter.cfg', root / 'filter.txt', ok=False, status=2)
        assert '.aupreset' in result.stderr, result.stderr
        result = run('--sample-rate', 48000, root / names[0], root / 'b.aupreset', ok=False, status=2)
        assert 'choose an entry from' in result.stderr and 'configuration list' in result.stderr, result.stderr
        result = run('--name', 'a\tb', CROSSOVER / 'filter.cfg', root / 'c.aupreset', ok=False, status=2)
        assert 'control characters' in result.stderr, result.stderr
        foreign = bytearray((root / names[0]).read_bytes())
        foreign[8:40] = b'0123456789ABCDEF0123456789ABCDEF'
        (root / 'foreign.vstpreset').write_bytes(bytes(foreign))
        result = run(root / 'foreign.vstpreset', root / 'd.aupreset', ok=False, status=1)
        assert 'another plug-in' in result.stderr, result.stderr
        (root / 'foreign.vstpreset').unlink()
        result = run('--name', 'a\ufffeb', CROSSOVER / 'filter.cfg', root / 'e.aupreset', ok=False, status=2)
        assert '--name' in result.stderr, result.stderr
        # DIAG-35: a name from the output's file name that AU presets cannot
        # store is a command-line mistake, refused before the filter is read.
        for source in (CROSSOVER / 'filter.cfg', root / 'missing.cfg'):
            result = run(source, root / 'a\tb.aupreset', ok=False, status=2)
            assert 'control characters' in result.stderr and 'missing.cfg' not in result.stderr, result.stderr
        # PLUG-54 (jrp's review of 7bd024f): a --name the filter's state
        # cannot hold is refused for every format, a .vstpreset included,
        # instead of a preset written without it.
        result = run('--name', 'x' * 201, CROSSOVER / 'filter.cfg', root / 'long.vstpreset', ok=False, status=2)
        assert '201 bytes long; a preset keeps at most 200' in result.stderr, result.stderr
        assert 'shorter name with --name' in result.stderr, result.stderr
        result = run('--name', 'a\tb', CROSSOVER / 'filter.cfg', root / 'tab.vstpreset', ok=False, status=2)
        assert 'given with --name contains control characters' in result.stderr, result.stderr
        # AU and LV2 too (0.18.29 wrote these), and 201 bytes in letters of
        # more than one byte.
        for name in ('x' * 201, 'x' * 199 + 'ü', 'x' * 197 + '😀'):
            result = run('--name', name, CROSSOVER / 'filter.cfg', root / 'l.aupreset', root / 'l.preset.lv2', ok=False)
            assert '201 bytes long' in result.stderr, (name, result.stderr)
        if sys.platform.startswith('linux'):
            # Text that is not UTF-8, as bytes a POSIX shell can pass.
            done = subprocess.run(
                [TOOL, b'--name', b'ab\xffcd', str(CROSSOVER / 'filter.cfg').encode(), bytes(root / 'u.vstpreset')],
                capture_output=True,
                check=False,
            )
            assert done.returncode == 2 and b'given with --name cannot be stored' in done.stderr, done.stderr
        # A failure part-way (a missing folder) removes what the run wrote,
        # names the output, and reports nothing as created.
        result = run(CROSSOVER / 'filter.cfg', root / 'f.vstpreset', root / 'nodir' / 'f.aupreset', ok=False, status=1)
        assert 'Created' not in result.stdout, result.stdout
        assert 'f.aupreset' in result.stderr and 'No presets were kept' in result.stderr, result.stderr
        assert sorted(p.name for p in root.iterdir()) == before, 'refusals wrote nothing'
        # 200 bytes, in two-byte letters, are kept in every format.
        longest = 'ü' * 100
        run('--name', longest, CROSSOVER / 'filter.cfg', root / 'longest.vstpreset', root / 'longest.aupreset')
        assert decode_state(read_vstpreset(root / 'longest.vstpreset'))['preset_name'] == longest
        assert decode_state(read_aupreset(root / 'longest.aupreset', longest, 'filter.cfg'))['preset_name'] == longest
        for path in (root / 'longest.vstpreset', root / 'longest.aupreset'):
            path.unlink()
        # A file name too long to keep as the name still gives a preset,
        # without the name (the documented fallback). 202 bytes in 101
        # letters, so the path stays inside Windows' 260-character limit.
        long_file = root / ('ü' * 101 + '.vstpreset')
        run(CROSSOVER / 'filter.cfg', long_file)
        assert not decode_state(read_vstpreset(long_file)).get('preset_name'), 'a 202-byte file name was kept'
        long_file.unlink()
        message_tests(root)
        long_path_tests(root)
        reading_tests(root)
        interrupted_write_tests(root)
        # A .vstpreset stores no name, so its file name may be anything the
        # file system allows; an AU or LV2 name comes from the first of those.
        if sys.platform.startswith('linux'):
            target = bytes(root) + b'/R\xe4um\tx.vstpreset'
            done = subprocess.run(
                [TOOL, str(CROSSOVER / 'filter.cfg').encode(), target, bytes(root / 'Named.aupreset')],
                capture_output=True,
                check=False,
            )
            assert done.returncode == 0, done.stderr
            read_aupreset(root / 'Named.aupreset', 'Named', 'filter.cfg')
            Path(target.decode('utf-8', 'surrogateescape')).unlink()
            (root / 'Named.aupreset').unlink()
        run(root / 'three.cfg', root / 'three.vstpreset', root / 'three.aupreset')
        default_name_tests(root)
        bank_tests(root)
        whole_list_tests(root)
        print('Refusals: LV2 layouts, existing paths, unknown formats, names, other plug-ins')


def bank_tests(root):
    """EDGE-4: one preset of two to eight filters, in every format."""
    work = root / 'bank'
    work.mkdir()
    write_pcm16(work / 'reference.wav', 48000, [[16384, 8192], [16384, 0]])
    write_pcm16(work / 'corrected.wav', 48000, [[-8192, 1], [8192, 0]])
    write_pcm16(work / 'mono.wav', 48000, [[4096]])
    write_pcm16(work / 'cd.wav', 44100, [[16384], [16384]])
    write_pcm16(work / 'three.wav', 48000, [[16384]] * 3)
    pair = ('--slot', f'A={work / "reference.wav"}', '--slot', f'B={work / "corrected.wav"}')
    names = [work / n for n in ('Both.vstpreset', 'Both.aupreset', 'Both.preset.lv2')]
    run('--bank', *pair, '--name', 'Living room', *names)
    state = read_vstpreset(names[0])
    assert vstpreset_filter_name(names[0]) == 'reference.wav', 'the name of the filter that plays'
    assert read_aupreset(names[1], 'Living room', 'reference.wav') == state
    assert read_lv2(names[2], 'Living room', 'discrete-2-2') == state
    bank = decode_bank(state)
    assert (bank['preset_name'], bank['playing'], bank['partner'], bank['matching']) == ('Living room', 0, 1, 1), bank
    plain = {'marks': 0, 'offset': 0.0, 'delay': 0.0, 'name': '', 'measured': (0, 0.0)}
    shape = {'rate': 48000, 'inputs': 2, 'outputs': 2}
    assert bank['slots'] == {
        'A': {**plain, **shape, 'source': 'reference.wav', 'impulses': [[0.5, 0.25], [0.5, 0.0]]},
        'B': {**plain, **shape, 'source': 'corrected.wav', 'impulses': [[-0.25, 1 / 32768], [0.25, 0.0]]},
    }, bank['slots']
    # The first one given plays, whatever its letter.
    run('--bank', *pair[2:], *pair[:2], work / 'Other way.vstpreset')
    other = decode_bank(read_vstpreset(work / 'Other way.vstpreset'))
    assert (other['playing'], other['partner'], other['slots']) == (1, 0, bank['slots']), other
    # Converted, it is the same comparison under a new name.
    run(names[0], work / 'Copy.aupreset')
    copy = decode_bank(read_aupreset(work / 'Copy.aupreset', 'Copy', 'reference.wav'))
    assert copy == {**bank, 'preset_name': 'Copy'}, copy
    # A preset of one filter brings its name and its file's; a mono one plays
    # beside a stereo one, which decides the LV2 plug-in.
    run('--name', 'Old one', work / 'reference.wav', work / 'one.vstpreset')
    mixed = work / 'Mixed.preset.lv2'
    run('--bank', '--slot', f'C={work / "mono.wav"}', '--slot', f'H={work / "one.vstpreset"}', mixed)
    slots = decode_bank(read_lv2(mixed, 'Mixed', 'discrete-2-2'))['slots']
    assert (slots['H']['name'], slots['H']['marks'], slots['H']['source']) == ('Old one', 2, 'reference.wav'), slots
    assert (slots['C']['name'], slots['C']['inputs']) == ('', 1), slots
    # Up to eight: the first two given are compared first.
    full = [work / n for n in ('Eight.vstpreset', 'Eight.aupreset', 'Eight.preset.lv2')]
    eight = [x for letter in 'DBACEFGH' for x in ('--slot', f'{letter}={work / "reference.wav"}')]
    run('--bank', *eight, *full)
    state = read_vstpreset(full[0])
    assert read_aupreset(full[1], 'Eight', 'reference.wav') == state
    assert read_lv2(full[2], 'Eight', 'discrete-2-2') == state
    bank = decode_bank(state)
    assert (bank['playing'], bank['partner'], ''.join(bank['slots'])) == (3, 1, 'ABCDEFGH'), bank
    before = sorted(p.name for p in work.iterdir())
    a, new = pair[:2], work / 'new.vstpreset'
    for args, status, text in (
        (('--bank', *a, new), 2, '--bank needs two or more --slot options'),
        ((*pair, new), 2, '--slot needs --bank'),
        (('--bank', *a, *a, new), 2, 'two --slot options have the same letter'),
        (('--bank', *a, '--slot', 'I=x.wav', new), 2, '--slot needs a letter from A to H and a file'),
        (('--bank', *a, '--slot', 'B=', new), 2, '--slot needs a letter from A to H and a file'),
        (('--bank', *a, new, '--slot'), 2, '--slot needs a value'),
        ((), 2, 'convolver-preset --help'),
        (('--bank', *pair), 2, 'no output preset given'),
        ((work / 'reference.wav',), 2, 'no output preset given'),
        (('--bank', *a, '--slot', f'B={names[0]}', new), 1, 'holds filters to compare already'),
        (('--bank', *a, '--slot', f'B={work / "none.wav"}', new), 1, 'none.wav'),
        (
            ('--bank', *a, '--slot', f'C={work / "cd.wav"}', new),
            1,
            'filters A and C cannot play on the same track',
        ),
        (('--bank', *pair, '--slot', f'C={work / "cd.wav"}', new), 1, 'A and C cannot play on the same track'),
        # Each beside a mono filter, but not beside each other.
        (
            ('--bank', '--slot', f'A={work / "mono.wav"}', *pair[2:], '--slot', f'C={work / "three.wav"}', new),
            1,
            'filters B and C cannot play on the same track',
        ),
        (('--bank', *a, '--slot', f'B={work / "three.wav"}', new), 1, 'cannot play on the same track'),
    ):
        message = run(*args, ok=False, status=status).stderr
        assert text in message, (args, text, message)
        if status == 2:
            assert 'Fix:' in message and 'Usage: convolver-preset' not in message, message
    assert sorted(p.name for p in work.iterdir()) == before, 'refusals wrote nothing'
    shutil.rmtree(work)
    print('Two to eight filters in one preset: the same state in every format, converted, and refusals')


def whole_list_tests(root):
    """PLUG-135: --whole-list keeps every entry, so the preset follows the host."""
    formats = CROSSOVER.parent / 'formats/formats.txt'
    names = [root / n for n in ('Formats.vstpreset', 'Formats.aupreset')]
    run('--whole-list', formats, *names)
    state = read_vstpreset(names[0])
    assert vstpreset_filter_name(names[0]) == 'formats.txt'
    assert read_aupreset(names[1], 'Formats', 'formats.txt') == state
    whole = decode_state(state)
    assert whole['configuration'] is None and whole['preset_name'] == 'Formats'
    kept = [(at, kind, label, c['rate'], c['inputs'], c['outputs']) for at, kind, label, c in whole['list']]
    assert kept == [
        (1, 0, 'stereo-96000.cfg', 96000, 2, 2),
        (2, 0, 'stereo/filter.cfg', 48000, 2, 2),
        (3, 0, 'crossover/filter.cfg', 48000, 2, 6),
    ], kept
    # Each entry is the filter its own preset holds; without the option the
    # preset holds the first.
    for i, options in enumerate(((), ('--sample-rate', 48000), ('--output-channels', 6))):
        one = root / f'entry{i}.vstpreset'
        run(*options, formats, one)
        assert decode_state(read_vstpreset(one))['configuration'] == whole['list'][i][3], options
        one.unlink()
    # Every raw filter the preset keeps is named once, in a list or alone.
    raws = root / 'raw'
    raws.mkdir()
    for rate in (48000, 96000):
        (raws / f'{rate}.raw').write_bytes(struct.pack('<4f', 1, 0, 0, 0))
        (raws / f'{rate}.cfg').write_text(f'{rate} 1 1 0\n0\n0\n{rate}.raw\n0\n0\n0\n', encoding='utf-8')
    (raws / 'both.txt').write_text('48000.cfg\n96000.cfg\n', encoding='utf-8')
    for name, rates in (('both.txt', (48000, 96000)), ('48000.cfg', (48000,))):
        said = run('--whole-list', raws / name, raws / f'{name}.vstpreset').stderr
        assert [line for line in said.splitlines() if 'raw filter' in line] == [
            f"convolver-preset: raw filter '{rate}.raw' read as mono f32le at {rate} Hz; "
            'convert raw filters in other sample types to WAV first'
            for rate in rates
        ], said
    # A list with one entry a plug-in can play is that filter, though another
    # that no plug-in plays, whose IR is missing, comes first.
    (raws / 'wide.cfg').write_text('44100 20 1 0\n' + '0 ' * 20 + '\n0\nabsent.raw\n0\n0\n0\n', encoding='utf-8')
    (raws / 'one.txt').write_text('wide.cfg\n48000.cfg\n', encoding='utf-8')
    said = run('--whole-list', raws / 'one.txt', raws / 'one.vstpreset').stderr
    assert "'48000.raw' read as mono f32le at 48000 Hz" in said and said.count('raw filter') == 2, said
    assert decode_state(read_vstpreset(raws / 'one.vstpreset'))['configuration']['rate'] == 48000
    shutil.rmtree(raws)
    # A filter that is no list is the same with it as without.
    for options in ((), ('--whole-list',)):
        run(*options, '--name', 'Same', CROSSOVER / 'filter.cfg', root / f'same{len(options)}.vstpreset')
    assert (root / 'same0.vstpreset').read_bytes() == (root / 'same1.vstpreset').read_bytes()
    before = sorted(p.name for p in root.iterdir())
    for args, status, text in (
        (
            ('--whole-list', '--sample-rate', 48000, formats, root / 'n.vstpreset'),
            2,
            '--whole-list cannot be used with',
        ),
        (('--whole-list', formats, root / 'n.vstpreset', root / 'whole.preset.lv2'), 1, 'cannot become an LV2 preset'),
        (('--whole-list', root / 'none.txt', root / 'n.vstpreset'), 1, 'none.txt'),
    ):
        message = run(*args, ok=False, status=status).stderr
        assert text in message, (args, text, message)
    assert sorted(p.name for p in root.iterdir()) == before, 'refusals wrote nothing'
    for name in ('same0.vstpreset', 'same1.vstpreset', *names):
        (root / name).unlink()
    print('A list kept whole: every entry, in both formats, and refusals')


def default_name_tests(root):
    """IO-23 (release audit of 0.22.0): the default name strips only the
    format's ending, so Concert.preset.aupreset is named Concert.preset, and
    only an LV2 bundle's two-part ending goes whole. A filter redirected to
    /dev/stdin is read as the file, keeping the file's name (on macOS a second
    read through the descriptor started where the first stopped)."""
    for outputs, name in (
        (['Concert.preset.aupreset'], 'Concert.preset'),
        (['Hall.preset.lv2'], 'Hall'),
        (['Only.preset.vstpreset'], 'Only.preset'),
        (['Room.vstpreset', 'Room b.aupreset'], 'Room b'),
    ):
        run(CROSSOVER / 'filter.cfg', *(root / o for o in outputs))
        checked = root / outputs[-1]
        if checked.suffix == '.aupreset':
            read_aupreset(checked, name, 'filter.cfg')
        elif checked.suffix == '.lv2':
            read_lv2(checked, name, 'discrete-2-6')
        else:
            assert decode_state(read_vstpreset(checked))['preset_name'] == name
        for output in outputs:
            path = root / output
            if path.is_dir():
                shutil.rmtree(path)
            else:
                path.unlink()
    if sys.platform != 'win32':
        with (CROSSOVER / 'filter.cfg').open('rb') as stdin:
            done = subprocess.run(
                [TOOL, '/dev/stdin', str(root / 'piped.vstpreset')], stdin=stdin, capture_output=True, check=False
            )
        assert done.returncode == 0, done.stderr
        run(CROSSOVER / 'filter.cfg', root / 'direct.vstpreset')
        piped, direct = (decode_state(read_vstpreset(root / f'{n}.vstpreset')) for n in ('piped', 'direct'))
        assert {**piped, 'preset_name': ''} == {**direct, 'preset_name': ''}, (
            'a filter redirected to /dev/stdin must give the same state as the file'
        )
        assert vstpreset_filter_name(root / 'piped.vstpreset') == 'filter.cfg'
        (root / 'piped.vstpreset').unlink()
        (root / 'direct.vstpreset').unlink()


def interrupted_write_tests(root):
    """IO-15: a preset whose writing stops part-way (here a file-size limit
    lets the .vstpreset finish and cuts the .aupreset short) leaves nothing
    behind, so the same command works on a retry, and the run says that
    nothing was kept only when nothing was."""
    if sys.platform == 'win32':
        return
    import resource  # POSIX only

    sizes = {}
    for name in ('size.vstpreset', 'size.aupreset'):
        run(CROSSOVER / 'filter.cfg', root / name)
        sizes[name] = (root / name).stat().st_size
        (root / name).unlink()
    limit = sizes['size.vstpreset']
    assert sizes['size.aupreset'] > limit, sizes

    def limited():
        # Ignored, so that writing past the limit fails with EFBIG instead
        # of ending the process; an ignored signal stays ignored after exec.
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
        resource.setrlimit(resource.RLIMIT_FSIZE, (limit, limit))

    outputs = [root / 'cut.vstpreset', root / 'cut.aupreset']
    command = [TOOL, str(CROSSOVER / 'filter.cfg'), *map(str, outputs)]
    result = subprocess.run(command, capture_output=True, text=True, check=False, preexec_fn=limited)
    assert result.returncode != 0, 'a preset past the file-size limit was accepted'
    assert 'cut.aupreset' in result.stderr and 'the incomplete file was removed' in result.stderr.lower(), result.stderr
    assert 'No presets were kept from this run.' in result.stderr, result.stderr
    assert 'file size limit' in result.stderr and f'error {errno.EFBIG})' in result.stderr, result.stderr
    assert 'Created' not in result.stdout, result.stdout
    assert not [p for p in outputs if p.exists()], 'an interrupted run left a preset behind'
    # The same command, without the limit, now works.
    run(CROSSOVER / 'filter.cfg', *outputs)
    for path in outputs:
        path.unlink()
    loop = root / 'link-loop'
    loop.symlink_to(loop.name)
    result = subprocess.run(
        [TOOL, CROSSOVER / 'filter.cfg', loop / 'output.vstpreset'], capture_output=True, text=True, check=False
    )
    assert result.returncode and f'error {errno.ELOOP})' in result.stderr, result
    assert 'already exists' not in result.stderr, result.stderr
    print('Interrupted writing: nothing left behind, and a retry works')


def long_path_tests(root):
    """IO-13: on Windows, a preset path over its length limit is refused with advice that names
    its length rather than the folder's permissions (the tools are not long-path aware), and
    nothing is left behind."""
    if sys.platform != 'win32':
        return
    # Over the limits whatever the temporary folder, and under NTFS's 255 for the name.
    stem = 'p' * max(240, 270 - len(str(root)))
    for name in (stem + '.vstpreset', stem + '.preset.lv2'):
        target = root / name
        extended = Path('\\\\?\\' + str(target))  # Reachable whatever its length.
        try:
            result = subprocess.run(
                [TOOL, str(CROSSOVER / 'filter.cfg'), str(target)], capture_output=True, text=True, check=False
            )
            assert result.returncode != 0, f'{name}: a path over the limit was written'
            assert f'Its full path is {len(str(target))} characters long' in result.stderr, result.stderr
            assert 'shorter' in result.stderr and 'writable' not in result.stderr, result.stderr
            assert not extended.exists(), 'a refused preset was left behind'
        finally:
            if extended.is_dir():
                shutil.rmtree(extended)
            elif extended.exists():
                extended.unlink()
    print('Paths too long for Windows: refused with their length')


def message_tests(root):
    """DIAG-1: refusals name the program, the file or value, and what to do instead."""
    cfg = CROSSOVER / 'filter.cfg'
    junk = root / 'junk.vstpreset'
    junk.write_bytes(b'not a preset at all')
    wide = root / 'wide.wav'
    write_pcm16(wide, 48000, [[16384, 0]] * 17)
    cases = (
        ((junk, root / 'g.aupreset'), [str(junk), 'it is not a VST3 preset', 'make the preset from the filter']),
        ((wide, root / 'g.aupreset'), ['17 inputs and 17 outputs', 'command-line tool, convolver']),
        (
            ('--sample-rate', 44100, cfg, root / 'g.vstpreset'),
            [
                'the requested selection: its sample rate is 48000 Hz, not 44100 Hz',
                'choose 48000 Hz with --sample-rate',
            ],
        ),
        ((cfg, root / 'g.vstpreset', '--sample-rate', 44100), ['the requested selection: its sample rate is 48000 Hz']),
        (
            ('--input-channels', 3, cfg, root / 'g.vstpreset'),
            ['--input-channels asked for 3 input channels', 'omit --input-channels'],
        ),
        ((cfg, root / 'g.vstpreset', '--sample-rate'), ['--sample-rate needs a value']),
        ((cfg, root / 'g.vstpreset', '--bogus'), ['error: invalid option: --bogus']),
        (('--bogus', 1, cfg, root / 'g.vstpreset'), ['error: invalid option: --bogus']),
        (
            ('--sample-rate', 'fast', cfg, root / 'g.vstpreset'),
            ['--sample-rate fast is not a whole number from 1 to 768000', 'such as --sample-rate 48000'],
        ),
    )
    for args, texts in cases:
        message = run(*args, ok=False).stderr
        assert message.startswith('convolver-preset: '), (args, message)
        for text in texts:
            assert text in message, (args, text, message)
    # A preset from a newer Convolver keeps the advice to update it (Codex's
    # review of #538), and nothing is written.
    newer = root / 'newer.vstpreset'
    data = bytearray((root / 'Crossover.vstpreset').read_bytes())
    at = data.index(b'CNVS', 48) + 4
    data[at : at + 4] = (99).to_bytes(4, 'little')
    newer.write_bytes(bytes(data))
    message = run(newer, root / 'g.aupreset', ok=False).stderr
    for text in (str(newer), 'saved by a newer version of Convolver', 'Fix: Update Convolver'):
        assert text in message, (text, message)
    assert not (root / 'g.aupreset').exists()
    # DIAG-22: an Audio Unit preset given as the filter is named as one.
    room = root / 'room.aupreset'
    room.write_text(
        '<?xml version="1.0" encoding="UTF-8"?>\n<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" '
        '"http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n<plist version="1.0">\n<dict/>\n</plist>\n',
        encoding='utf-8',
    )
    message = run(room, root / 'g.vstpreset', ok=False).stderr
    for text in ('an Audio Unit preset (.aupreset), not a filter', 'converts only a .vstpreset'):
        assert text in message, (text, message)
    for path in (newer, room):
        path.unlink()
    # PLUG-25's sentence about a host's export rate is for plug-in hosts only.
    message = run('--sample-rate', 44100, cfg, root / 'g.vstpreset', ok=False).stderr
    assert 'exports at' not in message, message
    # The CLI hint belongs to the channel limit only.
    message = run('--name', 'a\tb', wide, root / 'g.aupreset', ok=False).stderr
    assert 'control characters' in message and 'command-line tool' not in message, message
    # Help is shown wherever --help is written.
    assert run(cfg, root / 'g.vstpreset', '--help').stdout.startswith('Usage: convolver-preset')
    assert not (root / 'g.vstpreset').exists()
    # Options may follow the file names.
    run(cfg, root / 'g.vstpreset', '--sample-rate', 48000, '--input-channels', 2)
    same = decode_state(read_vstpreset(root / 'Crossover.vstpreset'))
    assert decode_state(read_vstpreset(root / 'g.vstpreset')) == {**same, 'preset_name': 'g'}
    for path in (junk, wide, root / 'g.vstpreset'):
        path.unlink()
    print('Messages: program name, file, value and next step; options after the file names')


def reading_tests(root):
    """PERF-41: a .vstpreset is read in bounded, checked reads."""
    folder = root / 'folder.vstpreset'
    folder.mkdir()
    message = run(folder, root / 'r.aupreset', ok=False).stderr
    assert 'cannot read' in message and 'It is a folder' in message, message
    folder.rmdir()
    if not hasattr(os, 'mkfifo'):
        print('Reading: a folder refused (no named pipes here)')
        return
    # A pipe has no size to check first. Exactly the limit (64 MiB of state
    # and 4 KiB of preset) is read and then judged as a preset; one byte more
    # is refused as too large, and the reader stops there, not at the pipe's
    # end.
    pipe = root / 'pipe.vstpreset'
    os.mkfifo(pipe)
    limit = 64 * 1024 * 1024 + 4096
    for size, expected in ((limit, 'it is not a VST3 preset'), (2 * limit, 'too large to be a Convolver preset')):
        written = 0

        def feed(size=size):
            nonlocal written
            piece = bytes(1024 * 1024)
            try:
                with pipe.open('wb') as out:
                    while written < size:
                        out.write(piece[: min(len(piece), size - written)])
                        written += min(len(piece), size - written)
            except BrokenPipeError:
                pass

        writer = threading.Thread(target=feed, daemon=True)
        writer.start()
        message = run(pipe, root / 'r.aupreset', ok=False).stderr
        # A tool that exited without opening the pipe leaves the writer
        # waiting for a reader: this one lets it finish.
        os.close(os.open(pipe, os.O_RDONLY | os.O_NONBLOCK))
        writer.join(timeout=30)
        assert not writer.is_alive(), 'the pipe writer did not finish'
        assert expected in message, (size, message)
        if size > limit:
            assert written < limit + 4 * 1024 * 1024, written
        assert not (root / 'r.aupreset').exists()
    pipe.unlink()
    print('Reading: a folder refused; a pipe read to the limit and no further')


if __name__ == '__main__':
    # TEST-12: one run hung until CTest's 120 s limit and printed nothing,
    # its progress lines still in the pipe's buffer (macOS CI, 26 December 2026).
    # Show each section as it passes, and every thread's stack before CTest
    # gives up, so a hang names the call that waited. On POSIX by an alarm,
    # not dump_traceback_later's watchdog thread: interrupted_write_tests
    # forks with preexec_fn, which is unsafe while another thread runs.
    sys.stdout.reconfigure(line_buffering=True)
    if hasattr(signal, 'SIGALRM'):
        faulthandler.register(signal.SIGALRM, all_threads=True)
        signal.alarm(100)
    else:
        faulthandler.dump_traceback_later(100)
    main()
