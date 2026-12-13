# SPDX-License-Identifier: GPL-2.0-or-later
"""COMPAT-1: check this build against the files kept from published releases.

Each folder beside this script (tests/upgrade/VERSION/) holds presets, filters
and inputs from one published release, with the audio that release rendered
(see README.md). This build must load every retained file and reproduce that
audio after the latency it reports, within the tolerance: 1e-5 (the PLUG-2
oracle tolerance) times the expected file's peak, or 1e-5 absolute for a file
that peaks below full scale. A newer compiler may change the samples within
that bound. Sample for sample is required only where this build is the
captured release's own version, compiled and run as the capture was: the same
compiler and version, configuration, compiler flags, FFT backend and CPU
kernels. A later version's engine may round differently within the bound.

    python3 tests/upgrade/run_upgrade.py --cli build/convolver
    python3 tests/upgrade/run_upgrade.py --vst3-render build/.../convolver_vst3_render \
        --vst3-bundle build/VST3/Release/Convolver.vst3 --vst3-backend OOURA
    python3 tests/upgrade/run_upgrade.py --lv2-render build/.../convolver_lv2_render \
        --lv2-bundle build/.../convolver.lv2 --lv2-backend OOURA
    python3 tests/upgrade/run_upgrade.py --au-render avaudioengine_render

A folder's lv2.json, where a release shipped the LV2 plug-in, lists LV2
state that release saved through lilv; each is restored as a host reopens a
session, ports included, and must reproduce the release's own render.
A folder's reaper.json lists REAPER projects saved with the release; each
project's Convolver component state is taken out of it, wrapped in a
.vstpreset and restored through this build's VST3 plug-in, and must
reproduce the release's own render of that state (vst3 checks).
A folder's au.json lists the ClassInfo the release's Audio Unit saved; on
macOS, with this build's unit installed for the user, avaudioengine_render
(the Audio Unit tests' AVAudioEngine host, built with `xcrun swiftc`)
restores each in a new unit and renders it, which must report the release's
latency and match the expected audio within the bound (never sample for
sample: the expected audio comes from the Linux capture).

CTest also passes --compiler, --configuration and --flags; without all
three the check is held to the tolerance only.

Only the standard library is used.
"""

import argparse
import base64
import hashlib
import json
import math
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'plugins'))
import fixtures  # noqa: E402  (tests/plugins/fixtures.py: WAV helpers)

TOLERANCE = 1e-5
EPSILON = 2.0**-23  # Single-precision machine epsilon, for the report.
# Gain mode Estimated's figure changed on purpose in PLUG-87 (jrp, 8 December
# 2026: it may move by up to about 1 dB), so a state saved in Estimated plays
# its release's audio at another level. The level may differ by this much.
ESTIMATED_LEVEL_DB = 1.0
# REAPER's own header for a VST3 plug-in's saved state starts with the
# plug-in's number from the <VST line and then this word.
REAPER_VST3_MAGIC = 0xFEED5EEE
PROCESSOR_CLASS_ID = json.loads((HERE.parents[1] / 'plugins' / 'identities.json').read_text(encoding='utf-8'))['vst3'][
    'processor_class_id'
]


def bound(expected):
    """The largest difference allowed from the expected audio.

    Single-precision FFT convolution errors grow with the signal level, so the
    bound scales with the expected file's peak above full scale; at or below
    it, the PLUG-2 oracle's absolute tolerance applies.
    """
    return TOLERANCE * max(1.0, max((abs(v) for channel in expected for v in channel), default=0.0))


def estimated(case):
    """True when the case's state was saved in Gain mode Estimated."""
    return case.get('settings', {}).get('gain_mode') == 1.0


def at_release_level(label, actual, expected):
    """actual scaled to expected's level, and a line saying by how much, or a failure.

    For a state saved in Gain mode Estimated, whose figure PLUG-87 changed:
    one gain, the least-squares fit over every channel, must be within
    ESTIMATED_LEVEL_DB, and the audio it scales must then meet the usual
    bound, so anything but the level still fails.
    """
    across = sum(a * e for x, y in zip(actual, expected) for a, e in zip(x, y))
    power = sum(e * e for y in expected for e in y)
    if not math.isfinite(across):
        return actual, None  # compare names the sample that is not finite.
    if power == 0.0 or across <= 0.0:
        return None, f'{label}: no level to compare in Gain mode Estimated'
    ratio = across / power
    level = 20.0 * math.log10(ratio)
    if abs(level) > ESTIMATED_LEVEL_DB:
        return (
            None,
            f'{label}: {level:+.2f} dB from the release in Gain mode Estimated, more than {ESTIMATED_LEVEL_DB} dB',
        )
    print(f'{label}: Gain mode Estimated, {level:+.2f} dB from the release; compared at its level')
    return [[a / ratio for a in x] for x in actual], None


def normal_flags(flags):
    return ' '.join((flags or '').split())


def run(args):
    try:
        result = subprocess.run([str(a) for a in args], capture_output=True, text=True, check=False)
    except OSError as error:
        return 127, f'cannot run {args[0]}: {error}'
    return result.returncode, result.stdout + result.stderr


def compare(label, actual, expected, exact, worst_seen):
    """None when actual reproduces expected, otherwise what differs.

    worst_seen keeps the largest difference of any check against its bound,
    for the summary.
    """
    if len(actual) != len(expected):
        return f'{label}: {len(actual)} channels, expected {len(expected)}'
    worst, first, where = 0.0, None, None
    for c, (a, e) in enumerate(zip(actual, expected)):
        if len(a) != len(e):
            return f'{label}: {len(a)} frames in channel {c}, expected {len(e)}'
        for i, (x, y) in enumerate(zip(a, e)):
            if not math.isfinite(x):
                return f'{label}: sample {i} of channel {c} is {x}'
            if not math.isfinite(y):
                return f'{label}: reference sample {i} of channel {c} is {y}'
            if x != y:
                if first is None:
                    first = (c, i, x, y)
                if abs(x - y) > worst:
                    worst, where = abs(x - y), (c, i)
    if first is None:
        print(f'{label}: identical')
        return None
    limit = bound(expected)
    peak = max(abs(v) for channel in expected for v in channel)
    if worst / limit > worst_seen.get('share', 0.0):
        worst_seen.update(share=worst / limit, worst=worst, limit=limit, label=label)
    c, i, x, y = first
    detail = (
        f'first difference at channel {c}, frame {i}: {x!r} for {y!r}; '
        f'largest {worst:.3g} at channel {where[0]}, frame {where[1]}, '
        f'{worst / limit:.1%} of the bound {limit:.3g}, '
        f'{worst / (peak or 1.0) / EPSILON:.1f} float epsilons of the peak'
    )
    if worst > limit:
        return f'{label}: {detail}; above the bound'
    if exact:
        # Within the bound, so the audio is compatible, but something that
        # changes rounding differs from the capture without the check knowing
        # (a libm, a per-target flag), or the DSP changed.
        return f'{label}: not identical, though built and run as the capture was; {detail}'
    print(f'{label}: within the bound ({detail})')
    return None


class Renders:
    """Each distinct render once in a run, compared with every release that expects it.

    Releases keep many byte-identical filters, presets, states and inputs, so
    most checks repeat a render already made (CI-78). A render is the same when
    the renderer is given the same bytes and settings: a filter or preset with
    the files in its folder (a .cfg names the impulse files beside it), an LV2
    state folder, or an Audio Unit ClassInfo, which holds its filter. Each
    comparison still runs, with its own release's expected audio, latency and
    exactness, and fails under its own release's name.
    """

    def __init__(self):
        self.results = {}
        self.digests = {}
        self.checks = 0

    def digest(self, path):
        """SHA-256 of a file's bytes, or of a folder's file names and bytes."""
        if path not in self.digests:
            whole = hashlib.sha256()
            if path.is_dir():
                for item in sorted(p for p in path.rglob('*') if p.is_file()):
                    whole.update(item.relative_to(path).as_posix().encode('utf-8') + b'\0')
                    whole.update(hashlib.sha256(item.read_bytes()).digest())
            else:
                whole.update(path.read_bytes())
            self.digests[path] = whole.hexdigest()
        return self.digests[path]

    def get(self, key, render, label):
        """render()'s (exit code, text, audio), made only the first time key is asked for.

        A failed render's text may name the files of the check it was made for,
        so a later check that shares it is told whose they are.
        """
        self.checks += 1
        if key not in self.results:
            self.results[key] = (render(), label)
            return self.results[key][0]
        (code, text, audio), first = self.results[key]
        if code != 0:
            text += f'\n(rendered once, for {first}, whose files are the same)'
        return code, text, audio


def interleaved_input(path, endian, raw_in):
    """Write the input WAV's samples, interleaved, as the renderers read them."""
    planar = fixtures.read_float_wav(path)
    interleaved = [planar[c][i] for i in range(len(planar[0])) for c in range(len(planar))]
    raw_in.write_bytes(struct.pack(f'{endian}{len(interleaved)}f', *interleaved))


def rendered_channels(raw_out, endian, outputs):
    data = raw_out.read_bytes()
    samples = struct.unpack(f'{endian}{len(data) // 4}f', data)
    return [list(samples[c::outputs]) for c in range(outputs)]


def check_files(folder, record):
    """Retained files are never regenerated or edited."""
    failures = []
    for name, digest in record['files'].items():
        path = folder / name
        if not path.is_file():
            failures.append(f'{folder.name}: {name} is missing')
        elif hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            failures.append(f'{folder.name}: {name} changed; retained files are never regenerated')
    return failures


def version_lines(cli):
    code, text = run([cli, '--version'])
    return text.splitlines() if code == 0 else []


def captured_line(record, prefix):
    return next((line for line in record['captured']['cli_version'] if line.startswith(prefix)), None)


def same_kernels(record, lines):
    """True when this CPU uses the multiply-accumulate kernels the capture used."""
    wanted = captured_line(record, 'CPU kernels')
    return wanted is not None and wanted in lines


def same_version(folder, lines):
    """True when this build is the captured release's own version, as its CLI reports it."""
    return f'Convolver portable {folder.name}' in lines


def same_backend(record, lines):
    wanted = captured_line(record, 'FFT backend')
    return wanted is not None and wanted in lines


def check_cli(folder, record, case, check, cli, exact, work, worst_seen, renders=None):
    renders = Renders() if renders is None else renders
    filter_path, input_path = folder / case['filter'], folder / case['input']

    def render():
        output = work / 'cli.wav'
        code, text = run(
            [
                cli,
                '--filter',
                filter_path,
                '--input',
                input_path,
                '--output',
                output,
                '--block-size',
                check['block_size'],
            ]
        )
        return code, text, fixtures.read_float_wav(output, with_rate=True) if code == 0 else None

    key = (
        'cli',
        renders.digest(filter_path.parent),
        filter_path.name,
        renders.digest(input_path),
        check['block_size'],
    )
    label = f'{folder.name} {case["name"]} cli block {check["block_size"]}'
    code, text, audio = renders.get(key, render, label)
    if code != 0:
        return f'{label}: exit {code}\n{text}'
    actual, rate = audio
    if rate != case['rate']:
        return f'{label}: rate {rate}, expected {case["rate"]}'
    return compare(label, actual, fixtures.read_float_wav(folder / check['expected']), exact, worst_seen)


def check_vst3(folder, case, check, render, bundle, exact, work, worst_seen, renders=None):
    renders = Renders() if renders is None else renders
    label = f'{folder.name} {case["name"]} vst3'
    expected = fixtures.read_float_wav(folder / check['expected'])
    preset, input_path = folder / case['preset'], folder / case['input']

    def make():
        raw_in, raw_out = work / 'in.f32', work / 'out.f32'
        interleaved_input(input_path, '=', raw_in)
        code, text = run(
            [
                render,
                bundle,
                preset,
                case['rate'],
                case['inputs'],
                case['outputs'],
                raw_in,
                raw_out,
                len(expected[0]),
            ]
        )
        return code, text, rendered_channels(raw_out, '=', case['outputs']) if code == 0 else None

    key = (
        'vst3',
        renders.digest(preset.parent),
        preset.name,
        renders.digest(input_path),
        case['rate'],
        case['inputs'],
        case['outputs'],
        len(expected[0]),
    )
    code, text, actual = renders.get(key, make, label)
    if code != 0:
        return f'{label}: exit {code}\n{text}'
    reported = text.split()
    if len(reported) != 2 or reported[0] != 'latency' or int(reported[1]) != check['latency']:
        # Hosts delay other tracks by the reported latency, so a change is
        # audible in a project even when the aligned audio matches.
        return f'{label}: reported {text.strip()!r}; the release reported latency {check["latency"]}'
    return compare(label, actual, expected, exact, worst_seen)


def reaper_states(project):
    """Each Convolver VST3 component state in a REAPER project's text, in order.

    REAPER keeps a VST3 plug-in's state as base64 lines inside its <VST
    block, in three chunks each encoded and padded on its own and each
    starting a line: REAPER's header (the plug-in's number from the <VST
    line, then REAPER_VST3_MAGIC and the pin mappings), the plug-in's
    component and controller states, each after REAPER's own size words, and
    the program's name. So each line is decoded on its own. The component
    state is what the processor's getState() wrote: a 4-byte length and the
    CNVS state it counts (the VST3 adapter's write_state()). It is found by that
    length and magic after REAPER's header, and REAPER's size for it, the
    word 8 bytes before, must agree, as in the project REAPER 7.86 saved
    with 0.22.87. Raises ValueError for a block that does not read so.
    """
    states = []
    lines = project.splitlines()
    for at, line in enumerate(lines):
        start = line.strip()
        if not start.startswith('<VST "VST3: Convolver'):
            continue
        ids = re.search(r' (\d+)\{([0-9A-F]{32})\}', start)
        if not ids or ids.group(2) != PROCESSOR_CLASS_ID:
            raise ValueError(f"line {at + 1}: the <VST line does not name Convolver's processor")
        text = []
        for body in lines[at + 1 :]:
            if body.strip() == '>':
                break
            text.append(body.strip())
        states.append(
            reaper_component(b''.join(base64.b64decode(t, validate=True) for t in text), int(ids.group(1)), at + 1)
        )
    return states


def reaper_component(data, number, line):
    """The component state in one decoded REAPER VST3 block, as reaper_states() describes."""

    def word(offset):
        if offset < 0 or offset + 4 > len(data):
            raise ValueError(f'line {line}: the state ends at byte {len(data)}')
        return struct.unpack_from('<I', data, offset)[0]

    if word(0) != number or word(4) != REAPER_VST3_MAGIC:
        raise ValueError(f'line {line}: no REAPER VST3 header')
    offset = 8
    for _ in range(2):  # Input pins, then output pins: a count and 8 bytes for each.
        offset += 4 + 8 * word(offset)
    magic = data.find(b'CNVS', offset + 4)
    if magic < 0:
        raise ValueError(f'line {line}: no Convolver state')
    length = word(magic - 4)
    if word(magic - 12) != length + 4 or magic + length > len(data):
        raise ValueError(f"line {line}: the Convolver state's length does not match REAPER's")
    return data[magic - 4 : magic + length]


def vstpreset(class_id, component):
    """A .vstpreset holding only a component state, as the VST3 SDK's PresetFile reads it."""
    header = 4 + 4 + 32 + 8  # 'VST3', the format version, the class ID, the chunk list's offset.
    head = b'VST3' + struct.pack('<i', 1) + class_id.encode('ascii') + struct.pack('<q', header + len(component))
    return head + component + b'List' + struct.pack('<i', 1) + b'Comp' + struct.pack('<qq', header, len(component))


def check_reaper(folder, case, render, bundle, exact, work, worst_seen, renders=None):
    """A REAPER project's Convolver state, restored through this build's VST3 plug-in."""
    label = f'{folder.name} {case["name"]} reaper'
    try:
        states = reaper_states((folder / case['project']).read_text(encoding='utf-8'))
    except ValueError as error:
        return f'{label}: {error}'
    if len(states) <= case['fx']:
        return f'{label}: the project holds {len(states)} Convolver states, not number {case["fx"] + 1}'
    # A folder of its own, so that the render shared between checks (Renders)
    # is keyed by this state's bytes alone.
    place = work / 'reaper' / folder.name / case['name']
    place.mkdir(parents=True, exist_ok=True)
    preset = place / 'state.vstpreset'
    preset.write_bytes(vstpreset(PROCESSOR_CLASS_ID, states[case['fx']]))
    return check_vst3(
        folder, dict(case, preset=preset), case['check'], render, bundle, exact, work, worst_seen, renders
    )


def check_lv2(folder, case, render, bundle, exact, work, worst_seen, renders=None):
    renders = Renders() if renders is None else renders
    label = f'{folder.name} {case["name"]} lv2'
    expected = fixtures.read_float_wav(folder / case['expected'])
    state, input_path = folder / case['state'], folder / case['input']

    def make():
        raw_in, raw_out = work / 'in.f32', work / 'out.f32'
        interleaved_input(input_path, '=', raw_in)
        code, text = run(
            [
                render,
                'render',
                bundle,
                state,
                case['rate'],
                case['inputs'],
                case['outputs'],
                raw_in,
                raw_out,
                len(expected[0]),
            ]
        )
        return code, text, rendered_channels(raw_out, '=', case['outputs']) if code == 0 else None

    key = (
        'lv2',
        renders.digest(state),
        renders.digest(input_path),
        case['rate'],
        case['inputs'],
        case['outputs'],
        len(expected[0]),
    )
    code, text, actual = renders.get(key, make, label)
    if code != 0:
        return f'{label}: exit {code}\n{text}'
    reported = text.split()
    if len(reported) != 2 or reported[0] != 'latency' or int(reported[1]) != case['latency']:
        # The latency port is what hosts compensate, so a change is audible
        # in a session even when the aligned audio matches.
        return f'{label}: reported {text.strip()!r}; the release reported latency {case["latency"]}'
    if estimated(case):
        actual, failure = at_release_level(label, actual, expected)
        if failure:
            return failure
        exact = False
    return compare(label, actual, expected, exact, worst_seen)


def check_au(folder, case, render, block, work, worst_seen, renders=None):
    renders = Renders() if renders is None else renders
    label = f'{folder.name} {case["name"]} au'
    expected = fixtures.read_float_wav(folder / case['expected'])
    state, input_path = folder / case['state'], folder / case['input']
    latency = case['latency']

    def make():
        raw_in, raw_out = work / 'in.f32', work / 'out.f32'
        interleaved_input(input_path, '<', raw_in)
        registry = json.loads((HERE.parents[1] / 'plugins' / 'identities.json').read_text(encoding='utf-8'))['au']
        codes = ','.join(registry[key] for key in ('type', 'subtype', 'manufacturer'))
        code, text = run(
            [
                render,
                codes,
                state,
                raw_in,
                raw_out,
                case['rate'],
                case['inputs'],
                case['outputs'],
                block,
                latency + len(expected[0]),
            ]
        )
        return code, text, rendered_channels(raw_out, '<', case['outputs']) if code == 0 else None

    key = (
        'au',
        renders.digest(state),
        renders.digest(input_path),
        case['rate'],
        case['inputs'],
        case['outputs'],
        block,
        latency + len(expected[0]),
    )
    code, text, rendered = renders.get(key, make, label)
    if code != 0:
        return f'{label}: exit {code}\n{text}'
    reported = [line.split() for line in text.splitlines() if line.startswith('latency ')]
    if reported != [['latency', str(latency)]]:
        return f'{label}: reported {reported}; the release reported latency {latency}'
    failure = check_prefix(label, rendered, latency, bound(expected))
    if failure:
        return failure
    actual = [channel[latency:] for channel in rendered]
    if estimated(case):
        actual, failure = at_release_level(label, actual, expected)
        if failure:
            return failure
    return compare(label, actual, expected, exact=False, worst_seen=worst_seen)


def check_prefix(label, rendered, latency, limit):
    """None when the audio before the reported latency is finite and near silent.

    The comparison drops these frames, so every one is checked here: a
    maximum alone would pass a NaN, since no comparison with NaN is true.
    """
    for c, channel in enumerate(rendered):
        for i, v in enumerate(channel[:latency]):
            if not math.isfinite(v):
                return f'{label}: sample {i} of channel {c} is {v}, before the reported latency of {latency} frames'
    early = max((abs(v) for channel in rendered for v in channel[:latency]), default=0.0)
    if early > limit:
        return f'{label}: {early:.3g} before the reported latency of {latency} frames'
    return None


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--cli', type=Path, help='the convolver command-line tool to check')
    parser.add_argument('--vst3-render', type=Path, help='convolver_vst3_render')
    parser.add_argument('--vst3-bundle', type=Path, help='the Convolver.vst3 bundle to check')
    parser.add_argument('--vst3-backend', help="the bundle's FFT backend, as CMake names it (OOURA)")
    parser.add_argument('--lv2-render', type=Path, help='convolver_lv2_render')
    parser.add_argument('--lv2-bundle', type=Path, help='the convolver.lv2 bundle to check')
    parser.add_argument('--lv2-backend', help="the bundle's FFT backend, as CMake names it (OOURA)")
    parser.add_argument('--au-render', type=Path, help="avaudioengine_render, with this build's Audio Unit installed")
    parser.add_argument('--compiler', help='this build\'s compiler and version, as CMake names them ("GNU 11.4.0")')
    parser.add_argument('--configuration', help="this build's configuration (Release)")
    parser.add_argument(
        '--flags', help='this build\'s compiler flags, as the package manifest records them (" -O3 -DNDEBUG -g")'
    )
    parser.add_argument(
        '--kernels-from', type=Path, help='a convolver CLI from this build, asked which CPU kernels run here'
    )
    args = parser.parse_args(argv)
    lv2 = bool(args.lv2_render and args.lv2_bundle)
    if not args.cli and not (args.vst3_render and args.vst3_bundle) and not lv2 and not args.au_render:
        parser.error('give --cli, --vst3-render with --vst3-bundle, --lv2-render with --lv2-bundle, or --au-render')

    folders = sorted(p.parent for p in HERE.glob('*/manifest.json'))
    if not folders:
        sys.exit('no retained releases found')
    failures = []
    worst_seen = {}
    renders = Renders()
    cli_lines = version_lines(args.cli) if args.cli else []
    kernel_lines = version_lines(args.kernels_from) if args.kernels_from else cli_lines
    with tempfile.TemporaryDirectory() as temporary:
        work = Path(temporary)
        for folder in folders:
            record = json.loads((folder / 'manifest.json').read_text(encoding='utf-8'))
            failures += check_files(folder, record)
            # Sample for sample only where this build is the release's own
            # version (a later engine may round differently within the bound;
            # jrp, 1 December 2026) and compiles and runs as the
            # capture did (the block sizes always are): the same compiler and
            # version (GCC 15 differs from 0.13.2's GCC 11 by up to 1.3e-7 with
            # the same backend and kernels; jrp: a newer compiler may change
            # the output within the tolerance), configuration, flags, FFT
            # backend and CPU kernels. Anything missing means the tolerance.
            # The bundle's kernels are chosen on this CPU as the CLI's are;
            # without a CLI to report them, the bundle gets the tolerance.
            build = record['captured']['build']
            same_build = (
                args.compiler == build['compiler']
                and args.configuration == build['configuration']
                and args.flags is not None
                and normal_flags(args.flags) == normal_flags(build['flags'])
            )
            cli_exact = (
                same_build
                and same_version(folder, cli_lines)
                and same_backend(record, cli_lines)
                and same_kernels(record, cli_lines)
            )
            vst3_exact = (
                same_build
                and same_version(folder, kernel_lines)
                and same_kernels(record, kernel_lines)
                and args.vst3_backend == build['backend']
            )
            print(f'{folder.name}: captured by {build["compiler"]} {build["configuration"]}, {build["backend"]}')
            if args.cli:
                print(f'  cli: {"identical samples required" if cli_exact else "within the bound"}')
            if args.vst3_render and args.vst3_bundle:
                print(f'  vst3: {"identical samples required" if vst3_exact else "within the bound"}')
            for case in record['cases']:
                for check in case['checks']:
                    if check['renderer'] == 'cli' and args.cli:
                        failure = check_cli(folder, record, case, check, args.cli, cli_exact, work, worst_seen, renders)
                    elif check['renderer'] == 'vst3' and args.vst3_render and args.vst3_bundle:
                        failure = check_vst3(
                            folder,
                            case,
                            check,
                            args.vst3_render,
                            args.vst3_bundle,
                            vst3_exact,
                            work,
                            worst_seen,
                            renders,
                        )
                    else:
                        continue
                    if failure:
                        failures.append(failure)
            reaper_path = folder / 'reaper.json'
            if args.vst3_render and args.vst3_bundle and reaper_path.is_file():
                reaper_record = json.loads(reaper_path.read_text(encoding='utf-8'))
                failures += check_files(folder, reaper_record)
                for case in reaper_record['cases']:
                    failure = check_reaper(
                        folder, case, args.vst3_render, args.vst3_bundle, vst3_exact, work, worst_seen, renders
                    )
                    if failure:
                        failures.append(failure)
            lv2_path = folder / 'lv2.json'
            if lv2 and lv2_path.is_file():
                lv2_record = json.loads(lv2_path.read_text(encoding='utf-8'))
                failures += check_files(folder, lv2_record)
                lv2_build = lv2_record['captured']['build']
                lv2_exact = (
                    args.compiler == lv2_build['compiler']
                    and args.configuration == lv2_build['configuration']
                    and args.flags is not None
                    and normal_flags(args.flags) == normal_flags(lv2_build['flags'])
                    and same_version(folder, kernel_lines)
                    and same_kernels(lv2_record if 'cli_version' in lv2_record['captured'] else record, kernel_lines)
                    and args.lv2_backend == lv2_build['backend']
                )
                print(f'  lv2: {"identical samples required" if lv2_exact else "within the bound"}')
                for case in lv2_record['cases']:
                    failure = check_lv2(
                        folder, case, args.lv2_render, args.lv2_bundle, lv2_exact, work, worst_seen, renders
                    )
                    if failure:
                        failures.append(failure)
            au_path = folder / 'au.json'
            if args.au_render and au_path.is_file():
                au_record = json.loads(au_path.read_text(encoding='utf-8'))
                failures += check_files(folder, au_record)
                print('  au: within the bound')
                block = au_record['captured']['block_size']
                for case in au_record['cases']:
                    failure = check_au(folder, case, args.au_render, block, work, worst_seen, renders)
                    if failure:
                        failures.append(failure)
    if lv2 and not any((folder / 'lv2.json').is_file() for folder in folders):
        failures.append('no folder holds LV2 state (lv2.json) for --lv2-render to check')
    if args.au_render and not any((folder / 'au.json').is_file() for folder in folders):
        failures.append('no folder holds Audio Unit state (au.json) for --au-render to check')
    print(f'{renders.checks} checks compared, from {len(renders.results)} renders')
    if worst_seen:
        print(
            f'largest difference: {worst_seen["worst"]:.3g} in {worst_seen["label"]}, '
            f'{worst_seen["share"]:.1%} of its bound {worst_seen["limit"]:.3g}'
        )
    for failure in failures:
        print(f'FAIL {failure}', file=sys.stderr)
    if failures:
        return 1
    print(f'all retained files from {", ".join(f.name for f in folders)} reproduced')
    return 0


if __name__ == '__main__':
    sys.exit(main())
