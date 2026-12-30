# SPDX-License-Identifier: GPL-2.0-or-later
"""Play Convolver's LV2 or VST3 plug-in in a headless Ardour session (HOST-5, HOST-9).

  ardour_tests.py <convolver.lv2 | Convolver.vst3> <convolver-preset>

Ardour is a full DAW, and its LV2 and VST3 hosts are its own code, not
lilv's, Steinberg's or JUCE's. The bundle's name chooses the format. For each
case below (a first-use fixture from examples/first-use: mono 1 in 1 out,
stereo cross-feed 2 in 2 out, the 2 in 6 out crossover; and a Latency) this
test:

1. makes a preset from the fixture's filter with convolver-preset (an LV2
   preset bundle, or a .vstpreset in the folder Ardour lists VST3 presets
   from);
2. makes a session with ardour9-new_session, its master bus one channel per
   plug-in output;
3. runs ardour_session.lua in ardour9-lua: on Ardour's Dummy backend, a track
   with the plug-in, the preset loaded from Ardour's preset list, the case's
   Latency chosen through Ardour's parameter (Ardour must then report it
   without reopening), white noise recorded onto the track, the region's
   fades off, the session saved;
4. reopens the session in a new ardour9-lua process with ardour_reopen.lua:
   the restored plug-in must report the Latency the session was saved with;
5. exports the session with ardour9-export, a separate process that restores
   the saved session, plug-in state and Latency included, and renders it
   offline with Ardour's latency compensation;
6. compares the export with the direct double-precision oracle applied to
   the recorded take: the same length (take plus tail), no offset (Ardour
   compensates the latency the restored plug-in reports, so a session saved
   at Latency 1024 must play in time when reopened), within 1e-5.

Needs Ardour 9's headless tools on PATH (ardour9-lua, ardour9-new_session,
ardour9-export) and its VST3 scanner beside them (PREFIX/lib/ardour9/
ardour-vst3-scanner). CI builds Ardour's newest release with
ardour_build.py (HOST-25); Ubuntu's `ardour` package lags behind it.
Ardour's configuration and the plug-in's VST3 folder go to a temporary home
folder, not the user's. Every Ardour process runs without Ardour's MIDI
patch files (HOST-8), and any process that aborts fails the test.
"""

import json
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import xml.etree.ElementTree as ET

sys.dont_write_bytecode = True
REPOSITORY = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPOSITORY / 'tests' / 'plugins'))
from fixtures import (  # noqa: E402
    RATE,
    TOLERANCE,
    fixtures,
    float_wav_bytes,
    read_float_wav,
    render,
    sparse_ir,
    tail,
    worst_error,
)

EXAMPLES = REPOSITORY / 'examples' / 'first-use'
SCRIPT = pathlib.Path(__file__).with_name('ardour_session.lua')
REOPEN = pathlib.Path(__file__).with_name('ardour_reopen.lua')
REGISTRY = json.loads((REPOSITORY / 'plugins' / 'identities.json').read_text(encoding='utf-8'))
MAJOR = 9  # Ardour's major version, which names its tools.
VST3_CLASS = 'Convolver'  # The name the VST3 factory gives the processor class.
VST3_CLASS_ID = REGISTRY['vst3']['processor_class_id']  # Ardour finds the plug-in by it.
RECORD = 24000  # Half a second of the Dummy backend's noise.
MARGIN = 1000  # Frames exported after the filter's tail, which must be silent.
# Ardour's gain stages ramp up over the first frames of an export (by 0.3 %
# after 1000 frames): the take starts later, so the ramp acts on silence.
LEAD = 9600
# The Latency menu's entries, in frames, from the one list every format offers.
LATENCIES = [
    int(frames)
    for frames in re.search(
        r'host_latencies\{([^}]*)\}', (REPOSITORY / 'include' / 'convolver' / 'host.hpp').read_text(encoding='utf-8')
    )[1].split(',')
]
# Each fixture at the default Latency, 0; then a session saved at a larger
# Latency, which Ardour must compensate when the export restores it: the
# largest delay a user is likely to choose, and a multichannel one. Ardour's
# LV2 host chooses the layout by URI. On a Strict-I/O track, the kind
# Ardour's window adds by default ('strict'), Ardour keeps the track's
# channel count through the plug-in, so a crossover (2 in, 6 out) cannot
# play there in either format and runs on Flexible-I/O tracks, the kind its
# Lua adds. Since Ardour 9.11, a mono track on a Flexible-I/O track gives
# the VST3 1 in, 1 out (HOST-10's mono half, Ardour's 41cddfe); a VST3
# crossover still gets 2 outputs there, even with its outputs set by hand,
# because Ardour cuts a request wider than the plug-in's default bus to that
# width, so it is not run.
CASES = {
    'LV2': [
        ('mono', 0),
        ('mono', 0, 'strict'),
        ('stereo', 0, 'strict'),
        ('crossover', 0),
        ('stereo', 1024),
        ('crossover', 256),
        ('late', 1024, 'delay'),
    ],
    'VST3': [
        ('stereo', 0, 'strict'),
        ('stereo', 1024),
        ('mono', 0, 'strict'),
        ('mono', 0),
        ('late', 1024, 'delay'),
    ],
}


def late_fixture():
    """EDGE-13: a stereo linear-phase filter, a sound file used directly, whose own delay is one second.

    With Report filter delay on, Ardour compensates that second as well as Latency, so the export has the
    filter's middle in time with the take and its first half before it.
    """
    middle, length = RATE, 2 * RATE + 1
    channels = [
        sparse_ir(length, [(0, 0.125), (middle, 0.5), (length - 1, 0.125)]),
        sparse_ir(length, [(middle - 1000, -0.25), (middle, 0.375), (middle + 1000, -0.25)]),
    ]
    return {
        'filter': 'late.wav',
        'inputs': 2,
        'outputs': 2,
        'files': {'late.wav': float_wav_bytes(RATE, channels)},
        'paths': [{'ir': ir, 'inputs': [(n, 1.0)], 'outputs': [(n, 1.0)]} for n, ir in enumerate(channels)],
        'input_delays': [0, 0],
        'output_delays': [0, 0],
        'own_delay': middle,
    }


def tool(name):
    """Ardour 9's headless tool: ardour9-lua, ardour9-new_session, ardour9-export."""
    path = shutil.which(f'ardour{MAJOR}-{name}')
    if path:
        return path
    # CI builds the newest release, which may be a new major version; an
    # older one, such as Ubuntu 24.04's ardour8-lua, is only out of date.
    newer = sorted(
        {
            found.name
            for folder in os.environ.get('PATH', '').split(os.pathsep)
            if folder
            for found in pathlib.Path(folder).glob(f'ardour*-{name}')
            if (major := re.fullmatch(rf'ardour(\d+)-{re.escape(name)}', found.name)) and int(major[1]) > MAJOR
        }
    )
    if newer:
        sys.exit(
            f'{", ".join(newer)} on PATH, but this test is written for Ardour {MAJOR} (ardour{MAJOR}-{name}): '
            'a new major release is out; set MAJOR in tests/plugins/ardour_tests.py and check the Lua scripts '
            'against it'
        )
    sys.exit(
        f"Ardour's headless tool ardour{MAJOR}-{name} is not on PATH; build the newest Ardour with "
        'tests/plugins/ardour_build.py (docs/develop/plugin-testing.md#ardour-headless)'
    )


def scanner(lua_tool):
    """Ardour's VST3 scanner, which Ardour installs in its library folder, PREFIX/lib/ardour9."""
    path = pathlib.Path(lua_tool).parent.parent / 'lib' / f'ardour{MAJOR}' / 'ardour-vst3-scanner'
    if not path.is_file():
        sys.exit(f"Ardour's VST3 scanner {path} is not installed beside {lua_tool}")
    return path


def explain_vst3_discovery(directory):
    """For a failure: the scanner's cache files and Ardour's scan log, which decide what it lists."""
    for folder in (directory / 'cache', directory / 'config'):
        for path in sorted(folder.rglob('*')):
            if path.is_file() and (path.suffix == '.v3i' or path.name == 'scan_log'):
                print(f'--- {path.relative_to(directory)} (mtime {path.stat().st_mtime:.3f})')
                print(path.read_text(encoding='utf-8', errors='replace')[:4000])
    for module in sorted((directory / 'home' / '.vst3').rglob('*.so')):
        print(f'--- {module.relative_to(directory)} (mtime {module.stat().st_mtime:.3f})')


def convolver_log(directory):
    return directory / 'home' / '.local' / 'state' / 'convolver' / 'convolver.log'


def log_size(directory):
    path = convolver_log(directory)
    return path.stat().st_size if path.is_file() else 0


# The lines that say what layout the plug-in was given: a refusal, a declined
# offer (DIAG-11) and the start.
LAYOUT_LINE = re.compile(
    r"(Refused the host's channel layout: .*"
    r'|The host offered .*, so it declined\..*'
    r'|Started at .*?, blocks of up to \d+ frames\.)'
)


def print_layout_lines(directory, name, start):
    """The layout lines the Convolver log gained since start: what the plug-in was given.

    A declined layout is followed by the one Ardour gave next, so a declined
    offer is not by itself a failure; the export says what was heard.
    """
    path = convolver_log(directory)
    if not path.is_file():
        print(f'{name}: no Convolver log')
        return
    with path.open('rb') as log:
        log.seek(start)
        text = log.read().decode('utf-8', errors='replace')
    last = None
    for line in text.splitlines():
        found = LAYOUT_LINE.search(line)
        if found and found[1] != last:  # Repeats in a row say nothing new.
            last = found[1]
            print(f'{name}: log: {found[1]}')


def show_convolver_log(directory):
    """For a failure: the Convolver log in the test's home folder, which explains a declined layout."""
    path = convolver_log(directory)
    if path.is_file():
        print(f'--- {path.relative_to(directory)}')
        print(path.read_text(encoding='utf-8', errors='replace')[-8000:])
    else:
        print(f'--- no Convolver log at {path.relative_to(directory)}')


def plugin_uri(inputs, outputs):
    """The LV2 URI of the discrete layout with these channel counts."""
    for layout in REGISTRY['fixed_layouts']:
        if (layout['inputs'], layout['outputs'], layout['input'], layout['output']) == (
            inputs,
            outputs,
            'discrete',
            'discrete',
        ):
            return REGISTRY['lv2']['base_uri'] + layout['id']
    sys.exit(f'no discrete {inputs} in, {outputs} out layout in plugins/identities.json')


# glibc's message when a thread's forced unwind is swallowed: Ardour's MIDI
# patch loader can print it as the process exits, even with exit status 0.
FATAL = 'FATAL: exception not rethrown'


def forget_ports(environment):
    """TEST-13: remove the file in which Ardour 9.11 keeps where its audition,
    click and timecode ports were connected. When a process has read one, its
    audio backend's thread updates that record while the main thread saves it,
    with no lock, and the process can end with signal 11. Without the file
    there is no record to update; these tests use none of those ports."""
    configuration = environment.get('XDG_CONFIG_HOME')
    if configuration:
        for ports in pathlib.Path(configuration).glob('ardour*/session_port.rc'):
            ports.unlink()


def run(command, environment, timeout=300, *, check=True):
    forget_ports(environment)
    print('+', ' '.join(str(part) for part in command), flush=True)
    result = subprocess.run(command, env=environment, capture_output=True, text=True, timeout=timeout, check=False)
    sys.stdout.write(result.stdout)
    sys.stdout.write(result.stderr)
    if check:
        fail_on_abort(command, result)
    return result


def fail_on_abort(command, result, case=None):
    """Fails the test if the process failed or printed glibc's abort message."""
    program = f'{case}: {pathlib.Path(command[0]).name}' if case else pathlib.Path(command[0]).name
    if result.returncode < 0:
        show_backtraces(program)
    if FATAL in result.stderr:
        sys.exit(f'{program}: {FATAL} (exit code {result.returncode})')
    if result.returncode != 0:
        sys.exit(f'{program} failed with exit code {result.returncode}')


# TEST-13: the folder where the CI job has the system write core dumps
# (.github/actions/ardour), each named by its executable's path with ! for /.
CORES = 'CONVOLVER_ARDOUR_CORES'


def core_folder():
    folder = os.environ.get(CORES)
    return pathlib.Path(folder) if folder else None


def allow_core_dumps():
    """TEST-13: let Ardour's tools write core dumps where the job asks for
    them, for a crash forget_ports() does not prevent, and check first that a
    crash writes one gdb reads."""
    folder = core_folder()
    if not folder:
        return
    import resource  # POSIX only, as is this test

    _, hard = resource.getrlimit(resource.RLIMIT_CORE)
    resource.setrlimit(resource.RLIMIT_CORE, (hard, hard))
    probe = subprocess.Popen(['sleep', '60'])
    probe.send_signal(signal.SIGSEGV)
    probe.wait()
    if not show_backtraces('a check that core dumps work'):
        print(f'::warning::{CORES}={folder}: a crash left no core dump gdb could read, so a crash has no backtrace')


def show_backtraces(name):
    """For a process that a signal ended: every thread's stack in each core
    dump not yet shown, by gdb; each dump is then removed. Returns how many
    gdb read."""
    folder = core_folder()
    if not folder or not folder.is_dir():
        return 0
    shown = 0
    for core in sorted(folder.glob('core.*')):
        executable = core.name[len('core.') :].rsplit('.', 1)[0].replace('!', '/')
        print(f'--- {name}: the stack of every thread in {core.name}', flush=True)
        command = ['gdb', '-batch', '-nx', '-ex', 'thread apply all bt', executable, str(core)]
        try:
            result = subprocess.run(command, capture_output=True, text=True, errors='replace', timeout=300, check=False)
        except (OSError, subprocess.TimeoutExpired) as error:
            print(f'gdb could not read it: {error}')
        else:
            sys.stdout.write(result.stdout)
            sys.stdout.write(result.stderr[-4000:])
            shown += 'Core was generated by' in result.stdout
        core.unlink()
    return shown


# An export takes a few seconds; a hung one fails the test.
EXPORT_TIMEOUT = 120


def new_session(tool_path, environment, session, name, outputs):
    """Create an audio session, its master bus one channel per plug-in output."""
    run([tool_path, '-m', str(outputs), '-s', str(RATE), session, name], environment)


def export(tool_path, environment, exported, session, name):
    """Export the session: any failure, or no end within EXPORT_TIMEOUT, fails the test."""
    command = [tool_path, '-b', 'float', '-o', exported, session, name]
    try:
        run(command, environment, timeout=EXPORT_TIMEOUT)
    except subprocess.TimeoutExpired:
        sys.exit(f'{name}: {pathlib.Path(tool_path).name} did not finish in {EXPORT_TIMEOUT} s')


def recorded_take(session, name):
    """The recorded channels of the session's one region, in channel order."""
    # The session file was written by Ardour, in this test's own folder.
    root = ET.parse(session / f'{name}.ardour').getroot()  # noqa: S314
    sources = {source.get('id'): source.get('name') for source in root.iter('Source')}
    regions = [region for playlist in root.iter('Playlist') for region in playlist.iter('Region')]
    assert len(regions) == 1, f'expected one region in the playlists, found {len(regions)}'
    region = regions[0]
    assert region.get('start') == 'a0', f'the region starts inside its take: {region.get("start")}'
    channels = []
    while region.get(f'source-{len(channels)}'):
        file = session / 'interchange' / name / 'audiofiles' / sources[region.get(f'source-{len(channels)}')]
        channels.append(read_float_wav(file)[0])
    return channels


def region_position(session, name):
    """The one region's position as the session file writes it, for diagnostics."""
    root = ET.parse(session / f'{name}.ardour').getroot()  # noqa: S314
    return next(region.get('position') for playlist in root.iter('Playlist') for region in playlist.iter('Region'))


def best_lag(got, want, search=512, span=4096):
    """For a failure: the shift, in frames, at which `got` best matches `want` after the lead."""

    def error(lag):
        frames = range(LEAD, min(LEAD + span, len(want), len(got) - lag))
        return max(abs(got[n + lag] - want[n]) for n in frames)

    return min(((lag, error(lag)) for lag in range(-search, search + 1)), key=lambda pair: pair[1])


def preset_path(directory, format_name, fixture_name, label):
    """Where Ardour lists the preset: LV2_PATH for LV2; the vendor's and plug-in's VST3 preset folder."""
    if format_name == 'LV2':
        return directory / 'lv2' / f'{fixture_name}.preset.lv2'
    return directory / 'home' / '.vst3' / 'presets' / REGISTRY['vendor']['name'] / VST3_CLASS / f'{label}.vstpreset'


def check(tools, environment, directory, plugin_tool, format_name, fixture_name, fixture, latency, *, mode=''):
    inputs, outputs = fixture['inputs'], fixture['outputs']
    label = f'Convolver {fixture_name}'
    preset = preset_path(directory, format_name, fixture_name, label)
    if not preset.exists():
        preset.parent.mkdir(parents=True, exist_ok=True)
        source = EXAMPLES / fixture_name / fixture['filter']
        if not source.exists():  # A filter of this test's own, not one of the documented examples.
            source = directory / fixture['filter']
            source.write_bytes(fixture['files'][fixture['filter']])
        run([plugin_tool, '--name', label, source, preset], environment)

    name = f'{fixture_name}-{latency}' + (f'-{mode}' if mode else '')
    session = directory / 'sessions' / name
    new_session(tools['new_session'], environment, session, name, outputs)
    # The filter's own delay, which Ardour takes out of the export where the plug-in reports it.
    own_delay = fixture['own_delay'] if mode == 'delay' else 0
    reported = latency + own_delay
    # What the filter plays before the take must start after Ardour's gain stages have settled.
    lead = LEAD + own_delay
    filter_tail = tail(fixture['paths'], fixture['input_delays'], fixture['output_delays']) - own_delay
    settings = {
        'CONVOLVER_SESSION_DIR': str(session),
        'CONVOLVER_SESSION_NAME': name,
        'CONVOLVER_FORMAT': format_name,
        'CONVOLVER_PLUGIN': plugin_uri(inputs, outputs)
        if format_name == 'LV2'
        else REGISTRY['vst3']['processor_class_id'],
        'CONVOLVER_PRESET': label,
        'CONVOLVER_LATENCY': str(latency),
        'CONVOLVER_FILTER_DELAY': str(own_delay) if own_delay else '',
        'CONVOLVER_LATENCIES': ','.join(str(frames) for frames in LATENCIES),
        'CONVOLVER_INPUTS': str(inputs),
        'CONVOLVER_OUTPUTS': str(outputs),
        'CONVOLVER_FRAMES': str(RECORD),
        'CONVOLVER_TAIL': str(filter_tail + MARGIN),
        'CONVOLVER_LEAD': str(lead),
        'CONVOLVER_STRICT_IO': '1' if mode == 'strict' else '',
    }
    log_start = log_size(directory)
    command = [tools['lua'], SCRIPT]
    result = run(command, {**environment, **settings}, check=False)
    if (result.returncode != 0 or FATAL in result.stderr) and format_name == 'VST3':
        explain_vst3_discovery(directory)
    fail_on_abort(command, result, name)
    log = result.stdout
    # HOST-10: the channels Ardour gives the plug-in are printed, not
    # asserted: what users hear is the export, checked against the oracle
    # below, and a filter Ardour's channels do not suit exports silence.
    # The Convolver log says what the plug-in was given.
    for line in log.splitlines():
        if line.startswith(('Track Pin Mode:', 'Natural streams:', 'Insert channels:')):
            print(f'{name}: {line}')
    print_layout_lines(directory, name, log_start)
    # The region can be a few frames shorter than the take's files.
    recorded = re.search(r'^Recorded (\d+) frames', log, re.MULTILINE)
    assert recorded, f'{name}: the script did not report the recording'
    length = int(recorded[1])

    # A new process reopens the saved session: the restored plug-in must
    # report the Latency it was saved with, not the default.
    log = run([tools['lua'], REOPEN], {**environment, **settings}).stdout
    reopened = re.search(r'^Reopened: Ardour reports latency (\d+)', log, re.MULTILINE)
    assert reopened, f'{name}: the reopening script did not report the latency'
    assert int(reopened[1]) == reported, f'{name}: reopened with latency {reopened[1]}, saved with {reported}'

    exported = directory / f'{name}.wav'
    log_start = log_size(directory)
    export(tools['export'], environment, exported, session, name)
    print_layout_lines(directory, f'{name} export', log_start)

    take = recorded_take(session, name)
    assert len(take) == inputs, f'{name}: recorded {len(take)} channels, expected {inputs}'
    assert RECORD <= length <= len(take[0]), f'{name}: a region of {length} frames from a take of {len(take[0])}'
    take = [channel[:length] for channel in take]
    rendered = read_float_wav(exported)
    assert len(rendered) == outputs, f'{name}: exported {len(rendered)} channels, expected {outputs}'
    expected = render(take, fixture['paths'], outputs, fixture['input_delays'], fixture['output_delays'])
    # The export covers the session range, give or take a few frames at its
    # end; the margin keeps the filter's whole tail inside it.
    frames = len(rendered[0])
    wanted = lead + length + filter_tail + MARGIN
    assert abs(frames - wanted) <= 64, f'{name}: exported {frames} frames, expected about {wanted}'
    expected = [[0.0] * LEAD + channel + [0.0] * (frames - LEAD - len(channel)) for channel in expected]
    worst = worst_error(rendered, expected)
    if worst >= TOLERANCE:
        for c, (got, want) in enumerate(zip(rendered, expected)):
            errors = [abs(a - b) for a, b in zip(got, want)]
            first = next((n for n, e in enumerate(errors) if e >= TOLERANCE), None)
            if first is not None:
                print(f'{name}: output {c} first differs at frame {first}: {got[first]} instead of {want[first]}')
                lag, error = best_lag(got, want)
                print(f'{name}: output {c} matches best {lag:+d} frames from where expected (error {error:.3g})')
        print(f'{name}: the region is at {region_position(session, name)} in the session file')
        show_convolver_log(directory)  # Says which channels the plug-in was given, and why it is silent.
    peak = max(abs(v) for channel in expected for v in channel)
    print(
        f'{format_name} {name}: {inputs} in, {outputs} out, Latency {latency}, {len(take[0])} recorded frames, '
        f'export of {frames}: worst error {worst:.3g} (output peak {peak:.3g})'
    )
    assert peak > 0.01, f'{name}: the recorded input is silent'
    assert worst < TOLERANCE, f'{name}: error {worst} exceeds {TOLERANCE}'
    return worst


def ardour_environment(directory):
    """Ardour's settings for this test: its configuration and plug-in folders under directory."""
    return {
        **os.environ,
        # Ardour lists VST3 plug-ins and their presets under ~/.vst3.
        'HOME': str(directory / 'home'),
        'LV2_PATH': str(directory / 'lv2'),
        'XDG_CONFIG_HOME': str(directory / 'config'),
        'XDG_CACHE_HOME': str(directory / 'cache'),
        'XDG_STATE_HOME': str(directory / 'home' / '.local' / 'state'),
        # HOST-8: Ardour 9.0 to 9.11 can abort as a short-lived tool exits
        # while its MIDI patch loader is still reading; these audio sessions
        # need no patch files. On 9.11, 24 to 27 of 30 session creations and
        # 4 to 12 of 20 reopenings failed with them, none without.
        'ARDOUR_NO_PATCHFILES': '1',
    }


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    bundle = pathlib.Path(sys.argv[1]).resolve()
    plugin_tool = pathlib.Path(sys.argv[2]).resolve()
    format_name = {'.lv2': 'LV2', '.vst3': 'VST3'}.get(bundle.suffix)
    if not format_name:
        sys.exit(f'{bundle.name}: name an LV2 bundle (.lv2) or a VST3 bundle (.vst3)')
    tools = {name: tool(name) for name in ('lua', 'new_session', 'export')}
    allow_core_dumps()
    worst = 0.0
    # CONVOLVER_ARDOUR_KEEP=DIR keeps the sessions and exports in DIR, a new or
    # empty folder, to inspect.
    keep = os.environ.get('CONVOLVER_ARDOUR_KEEP')
    folder = pathlib.Path(keep) if keep else None
    if folder and folder.exists() and (not folder.is_dir() or any(folder.iterdir())):
        sys.exit(f'CONVOLVER_ARDOUR_KEEP={keep} is not an empty folder; name a new or empty folder')
    with tempfile.TemporaryDirectory() as temporary:
        directory = pathlib.Path(keep or temporary)
        directory.mkdir(parents=True, exist_ok=True)
        (directory / 'lv2').mkdir()
        (directory / 'sessions').mkdir()
        (directory / 'home').mkdir()
        environment = ardour_environment(directory)
        if format_name == 'LV2':
            shutil.copytree(bundle, directory / 'lv2' / bundle.name)
        else:
            installed = directory / 'home' / '.vst3' / bundle.name
            shutil.copytree(bundle, installed)
            # Ardour trusts a scanner's cache only when the module's mtime is
            # older than the cache file's, in whole seconds
            # (vst3_valid_cache_file in Ardour's libs/ardour/vst3_scan.cc). A
            # bundle built within the same second as the scan is treated as
            # changed, so Ardour lists nothing: date the copy a minute before the scan.
            past = time.time() - 60
            for path in [installed, *installed.rglob('*')]:
                os.utime(path, (past, past), follow_symlinks=False)
            # Ardour looks for VST3 bundles on VST3_PATH and in ~/.vst3, and
            # lists only those its scanner has indexed; the GUI runs it when
            # it finds a new bundle, the headless tools do not.
            environment['VST3_PATH'] = str(installed.parent)
            scan = scanner(tools['lua'])
            library = {'LD_LIBRARY_PATH': ':'.join(filter(None, [str(scan.parent), os.environ.get('LD_LIBRARY_PATH')]))}
            run([scan, '--force', installed], {**environment, **library})
        all_fixtures = {**fixtures(), 'late': late_fixture()}
        for fixture_name, latency, *mode in CASES[format_name]:
            worst = max(
                worst,
                check(
                    tools,
                    environment,
                    directory,
                    plugin_tool,
                    format_name,
                    fixture_name,
                    all_fixtures[fixture_name],
                    latency,
                    mode=mode[0] if mode else '',
                ),
            )
    # A core dump left by a process whose parent ended normally.
    show_backtraces('a process that crashed while the test ran')
    print(f'Ardour ({format_name}): worst error against the oracle {worst:.3g}')


if __name__ == '__main__':
    main()
