# SPDX-License-Identifier: GPL-2.0-or-later
"""Play Convolver's LV2 or VST3 plug-in in Carla, headless, through Carla's projects (HOST-23).

  carla_tests.py <convolver.lv2 | Convolver.vst3> <convolver-preset>

Carla's LV2 and VST3 hosts are its own code, not lilv's hosting, Ardour's or
JUCE's validator, and it reads the plug-in's control outputs (Status and
the meters), which Jalv does not. It keeps a project's file paths as links
in a folder of its own, which once broke a linked `.cfg` (CFG-5). This test
loads Carla's standalone library in-process through Carla's own Python
module (Ubuntu's `carla` package; Carla 2.5.10 on Ubuntu 26.04, its newest
release), runs its engine on a private JACK server on the dummy driver,
one JACK client per plug-in, and for each case:

1. loads a Carla project holding the plug-in and its filter: for LV2 the
   filter file's path, as Carla saves it, and the Latency; for VST3 the
   state of a preset that convolver-preset made, as Carla saves a VST3
   plug-in's state;
2. checks what the plug-in reports through Carla: Status Active, and the
   Latency it was given;
3. plays the input and records the output in the same JACK cycles, against
   the double-precision oracle (within 1e-5, no offset but the Latency,
   silence after the tail);
4. saves the project with Carla, empties the engine, opens the saved
   project (its file paths now links in Carla's folder) and plays again.

Known Carla limits are accepted only in the form seen, and every run lists
which it saw (docs/develop/host-testing.md#jalv-and-carla):

- Carla tells JACK no latency for a plug-in, so a JACK graph does not
  compensate it.
- Carla 2.5.10 runs a VST3 plug-in with 2 inputs and 2 outputs whatever its
  JACK ports (it shows Convolver's 16 of each), so the crossover's VST3
  preset (2 in, 6 out) plays silence.
- Carla can keep the initial VST3 Status "Waiting for host" after setup.
  The audio checks still apply on first load and after reopening.

Needs jackd and libjack (JACK 2) and Carla's `libcarla_standalone2.so` and
`carla_backend.py` (`--carla DIR`, default /usr/share/carla, with the
library in /usr/lib/carla). Only Python's standard library is used.
"""

import argparse
import base64
import json
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from xml.sax.saxutils import escape

sys.dont_write_bytecode = True
REPOSITORY = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPOSITORY / 'tests' / 'plugins'))
from fixtures import TOLERANCE, fixtures, read_float_wav, render, tail, worst_error  # noqa: E402
from jack_host import JackServer, play  # noqa: E402

EXAMPLES = REPOSITORY / 'examples' / 'first-use'
REGISTRY = json.loads((REPOSITORY / 'plugins' / 'identities.json').read_text(encoding='utf-8'))
LEAD = 2048  # Silence played first.
MARGIN = 2048  # Frames recorded after the filter's tail, which must be silent.
WAIT = 30
# (fixture, Latency). LV2 plays each fixture in its own layout.
CASES = {
    'LV2': [('mono', 0), ('stereo', 0), ('crossover', 0), ('stereo', 256)],
    'VST3': [('stereo', 0), ('mono', 0), ('crossover', 0)],
}
KNOWN = {
    'latency': 'Carla tells JACK no latency for the plug-in, so a JACK graph does not compensate it',
    'vst3-stereo': 'Carla runs a VST3 plug-in with 2 inputs and 2 outputs whatever its JACK ports, so the '
    "crossover's VST3 preset (2 in, 6 out) plays silence",
    'vst3-status': 'Carla keeps the VST3 Status "Waiting for host" after setup',
}
# JUCE's base-64 form, which Carla's VST3 state uses: "SIZE." and then 6 bits
# a character, least significant first.
JUCE_BASE64 = '.ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+'


def juce_base64(data):
    value = int.from_bytes(data, 'little')
    return f'{len(data)}.' + ''.join(JUCE_BASE64[(value >> (6 * i)) & 63] for i in range((len(data) * 8 + 5) // 6))


def vstpreset_chunks(path):
    """The chunks of a .vstpreset file by ID: 'Comp' (the processor's state) and 'Cont' (the controller's)."""
    data = pathlib.Path(path).read_bytes()
    assert data[:4] == b'VST3', f'{path}: not a .vstpreset'
    offset = struct.unpack('<q', data[40:48])[0]
    assert data[offset : offset + 4] == b'List', f'{path}: no chunk list'
    count = struct.unpack('<i', data[offset + 4 : offset + 8])[0]
    chunks = {}
    for n in range(count):
        entry = data[offset + 8 + 20 * n : offset + 28 + 20 * n]
        start, size = struct.unpack('<qq', entry[4:])
        chunks[entry[:4].decode('ascii')] = data[start : start + size]
    return chunks


def vst3_chunk(preset):
    """A preset's state as Carla keeps a VST3 plug-in's: JUCE's "VC2!" binary XML, base 64."""
    chunks = vstpreset_chunks(preset)
    xml = (
        '<?xml version="1.0" encoding="UTF-8"?> <VST3PluginState>'
        f'<IComponent>{juce_base64(chunks["Comp"])}</IComponent>'
        f'<IEditController>{juce_base64(chunks.get("Cont", b""))}</IEditController>'
        '</VST3PluginState>'
    ).encode() + b'\0'
    return base64.b64encode(b'VC2!' + struct.pack('<I', len(xml)) + xml).decode('ascii')


def project(format_name, name, plugin, data):
    """A Carla project holding one plug-in."""
    if format_name == 'LV2':
        info = f'<Type>LV2</Type><Name>{name}</Name><URI>{escape(plugin)}</URI>'
    else:
        info = f'<Type>VST3</Type><Name>{name}</Name><Binary>{escape(str(plugin))}</Binary><Label>Convolver</Label>'
    return (
        "<?xml version='1.0' encoding='UTF-8'?>\n<!DOCTYPE CARLA-PROJECT>\n<CARLA-PROJECT VERSION='2.5'>\n"
        f' <Plugin>\n  <Info>{info}</Info>\n  <Data>\n   <Active>Yes</Active>\n{data}  </Data>\n </Plugin>\n'
        '</CARLA-PROJECT>\n'
    )


class Carla:
    """Carla's engine on JACK, through its own Python module."""

    def __init__(self, folder):
        sys.path.insert(0, str(folder))
        import carla_backend

        self.backend = carla_backend
        library = pathlib.Path(folder).parent.parent / 'lib' / 'carla'
        self.host = carla_backend.CarlaHostDLL(str(library / 'libcarla_standalone2.so'), loadGlobal=False)
        self.host.set_engine_option(
            carla_backend.ENGINE_OPTION_PROCESS_MODE, carla_backend.ENGINE_PROCESS_MODE_MULTIPLE_CLIENTS, ''
        )
        self.host.set_engine_option(carla_backend.ENGINE_OPTION_PATH_BINARIES, 0, str(library))
        if not self.host.engine_init('JACK', 'convolver-carla'):
            sys.exit(f"Carla's engine did not start on JACK: {self.host.get_last_error()}")

    def idle(self, seconds=1.0):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            self.host.engine_idle()
            time.sleep(0.05)

    def load(self, path):
        assert self.host.load_project(str(path)), f'Carla did not load {path}: {self.host.get_last_error()}'
        self.idle()
        assert self.host.get_current_plugin_count() == 1, (
            f'Carla loaded {self.host.get_current_plugin_count()} plug-ins'
        )

    def parameters(self):
        """{name or symbol: (value, text)} of the plug-in's parameters, outputs included."""
        found = {}
        for index in range(self.host.get_parameter_count(0)):
            info = self.host.get_parameter_info(0, index)
            key = info['symbol'] or info['name']
            found[key] = (self.host.get_current_parameter_value(0, index), self.host.get_parameter_text(0, index))
        return found

    def save(self, path):
        assert self.host.save_project(str(path)), f'Carla did not save {path}: {self.host.get_last_error()}'

    def clear(self):
        self.host.remove_all_plugins()
        self.idle(0.3)

    def close(self):
        self.host.engine_close()


def expect_silence(format_name, fixture_name, state, seen):
    """Select the audio check without treating a stale Status as evidence of silence."""
    # HOST-24: re-entering the host to reload parameters during setup crashes Qtractor.
    # Carla 2.5.10 can retain the pre-activation value (3/7 as a float) and its label.
    waiting = state[1] == 'Waiting for host'
    if waiting:
        assert format_name == 'VST3' and state[0] == 0.4285714328289032, f'{format_name} {fixture_name}: {state}'
        seen.add('vst3-status')
    mismatch = 'Silent, waiting for 2 in, 6 out: the host has 2 in, 2 out.'
    if format_name == 'VST3' and fixture_name == 'crossover' and (waiting or state[1].startswith(mismatch)):
        return True
    assert waiting or state[0] == 0 or state[1].startswith('Filter loaded'), (
        f'{format_name} {fixture_name}: Status {state}'
    )
    return False


def check(carla, server, format_name, bundle, plugin_tool, directory, fixture_name, latency, seen):
    fixture = fixtures()[fixture_name]
    inputs, outputs = fixture['inputs'], fixture['outputs']
    name = f'{format_name} {fixture_name}' + (f' at Latency {latency}' if latency else '')
    client = f'convolver-{format_name.lower()}-{fixture_name}-{latency}'
    filter_path = (EXAMPLES / fixture_name / fixture['filter']).resolve()
    paths = fixture['paths']
    if format_name == 'LV2':
        layout = f'discrete-{inputs}-{outputs}'
        plugin = REGISTRY['lv2']['base_uri'] + layout
        data = (
            f'   <Parameter><Symbol>latency_frames</Symbol><Value>{latency}</Value></Parameter>\n'
            '   <CustomData><Type>http://lv2plug.in/ns/ext/atom#Path</Type>'
            f'<Key>{REGISTRY["lv2"]["base_uri"]}filter</Key><Value>{escape(str(filter_path))}</Value></CustomData>\n'
        )
        sources = [f'{client}:Input {n + 1}' for n in range(inputs)]
        sinks = [f'{client}:Output {n + 1}' for n in range(outputs)]
        status = 'status'
        reported = 'latency'
    else:
        assert latency == 0, 'VST3 cases run at Latency 0'
        plugin = bundle
        preset = directory / f'{fixture_name}.vstpreset'
        if not preset.exists():
            subprocess.run([plugin_tool, filter_path, preset], check=True, capture_output=True)
        # The options Carla gives a VST3 plug-in it adds (0x8 keeps its state
        # as a chunk, which Carla then saves).
        data = f'   <Options>0x9</Options>\n   <Chunk>{vst3_chunk(preset)}</Chunk>\n'
        sources = [f'{client}:input_{n + 1}' for n in range(max(inputs, 2))]
        sinks = [f'{client}:output_{n + 1}' for n in range(outputs)]
        status = 'Status'
        reported = None
        if fixture_name == 'mono':
            # Run at 2 in, 2 out, the mono filter plays on each channel (EDGE-3).
            paths = [
                {'ir': path['ir'], 'inputs': [(channel, 1.0)], 'outputs': [(channel, 1.0)]}
                for path in paths
                for channel in (0, 1)
            ]
            inputs = outputs = 2
            sinks = [f'{client}:output_{n + 1}' for n in range(2)]
    first = directory / f'{client}.carxp'
    first.write_text(project(format_name, client, plugin, data), encoding='utf-8')
    signal = read_float_wav(EXAMPLES / fixture_name / 'input.wav')
    if len(signal) < inputs:
        signal = signal * inputs
    filter_tail = tail(paths, fixture['input_delays'] * 2, fixture['output_delays'] * 2)
    frames = LEAD + latency + len(signal[0]) + filter_tail + MARGIN
    worst = 0.0
    saved = directory / f'{client}-saved.carxp'
    for attempt, path in (('loaded', first), ('saved and reopened', saved)):
        carla.load(path)
        values = carla.parameters()
        state = values[status]
        silent = expect_silence(format_name, fixture_name, state, seen)
        if reported:
            assert values[reported][0] == latency, f'{name} {attempt}: reports latency {values[reported][0]}'
        played = [[0.0] * LEAD + channel for channel in signal[:inputs]]
        recorded, ranges = play(server, sources[:inputs], sinks, played, frames)
        if silent:
            # Check every sample, including the four outputs outside the stereo bus.
            assert len(recorded) == outputs and all(len(channel) == frames for channel in recorded)
            assert all(v == 0 for channel in recorded for v in channel), (
                f'{name} {attempt}: expected silence, Status {state}'
            )
            seen.add('vst3-stereo')
            print(f'Carla {name} {attempt}: silent with 2 in, 2 out (known); Status {state[1]!r}', flush=True)
            if attempt == 'loaded':
                carla.save(saved)
            carla.clear()
            continue
        expected = render(
            signal[:inputs],
            paths,
            outputs,
            (fixture['input_delays'] * 2)[:inputs],
            (fixture['output_delays'] * 2)[:outputs],
            latency=latency,
        )
        expected = [[0.0] * LEAD + c + [0.0] * (frames - LEAD - len(c)) for c in expected]
        error = worst_error(recorded, expected)
        peak = max(abs(v) for channel in expected for v in channel)
        if latency and all(r == ((0, 0), (0, 0)) for r in ranges.values()):
            seen.add('latency')
            jack_latency = 'none (known)'
        elif latency:
            jack_latency = f'{ranges}'
        else:
            jack_latency = '0'
        print(
            f'Carla {name} {attempt}: worst error {error:.3g} (output peak {peak:.3g}); '
            f'Status {state[1] or ("Active" if state[0] == 0 else state[0])}; JACK latency {jack_latency}',
            flush=True,
        )
        assert peak > 0.01, f'{name}: the expected output is silent'
        assert error < TOLERANCE, f'{name} {attempt}: error {error} exceeds {TOLERANCE}'
        assert (
            not latency
            or jack_latency == 'none (known)'
            or all(r[0] == (latency, latency) for port, r in ranges.items() if port in sinks)
        ), f'{name}: JACK latency {ranges}'
        worst = max(worst, error)
        if attempt == 'loaded':
            carla.save(saved)
        carla.clear()
    return worst


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('bundle', type=pathlib.Path, help='convolver.lv2 or Convolver.vst3')
    parser.add_argument('preset_tool', type=pathlib.Path, help='convolver-preset')
    parser.add_argument('--carla', type=pathlib.Path, default=pathlib.Path('/usr/share/carla'))
    args = parser.parse_args()
    format_name = {'.lv2': 'LV2', '.vst3': 'VST3'}.get(args.bundle.suffix)
    if not format_name:
        sys.exit(f'{args.bundle.name}: name an LV2 bundle (.lv2) or a VST3 bundle (.vst3)')
    if not (args.carla / 'carla_backend.py').is_file():
        sys.exit(f"Carla's Python module is not in {args.carla} (Ubuntu: apt-get install carla)")
    if not shutil.which('jackd'):
        sys.exit('jackd is missing (Ubuntu: apt-get install jackd2)')
    seen, worst = set(), 0.0
    with tempfile.TemporaryDirectory() as temporary:
        directory = pathlib.Path(temporary)
        server_name = f'convolver-carla-{os.getpid()}'
        os.environ['JACK_DEFAULT_SERVER'] = server_name
        os.environ['JACK_NO_START_SERVER'] = '1'
        bundle = args.bundle.resolve()
        if format_name == 'LV2':
            (directory / 'lv2').mkdir()
            shutil.copytree(bundle, directory / 'lv2' / bundle.name)
            os.environ['LV2_PATH'] = str(directory / 'lv2')
        server = JackServer(server_name, dict(os.environ))
        carla = None
        try:
            carla = Carla(args.carla)
            for fixture_name, latency in CASES[format_name]:
                worst = max(
                    worst,
                    check(
                        carla,
                        server,
                        format_name,
                        bundle,
                        args.preset_tool.resolve(),
                        directory,
                        fixture_name,
                        latency,
                        seen,
                    ),
                )
        finally:
            if carla:
                carla.close()
            server.stop()
    lines = [
        f'- Known Carla limit ({"seen, accepted" if key in seen else "not seen: if Carla changed, update the docs"}): '
        f'{text}.'
        for key, text in KNOWN.items()
        if key.startswith('vst3-') == (format_name == 'VST3')
    ]
    print(f'Carla ({format_name}): {len(CASES[format_name])} cases, worst error against the oracle {worst:.3g}')
    print('\n'.join(lines))
    summary = os.environ.get('GITHUB_STEP_SUMMARY')
    if summary:
        with pathlib.Path(summary).open('a', encoding='utf-8') as out:
            out.write(f'### Carla ({format_name})\n\nWorst error against the oracle {worst:.3g}.\n\n')
            out.write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
