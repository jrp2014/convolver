#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the published macOS VST3 with bundled ReaVerb in a disposable REAPER profile."""

import argparse
import csv
import fcntl
import json
import math
import os
import platform
import random
import re
import signal
import subprocess
import sys
import time
import zipfile
from pathlib import Path

SCRIPTS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SCRIPTS))
import reaper_check as host  # noqa: E402

RATE = 48000
PRODUCTS = ('Convolver', 'ReaVerb')
LUA = Path(__file__).with_name('reaverb.lua')
PROBE_COMMON = """slider1:0<0,31,1>Probe pair
options:gmem=EDGE5_paired_probes
@init
ext_noinit=1;
@block
slot=slider1*8;
playing = play_state & 1;
playing && !previous ? (frame=0; events=0;);
previous=playing;
@sample
"""
# Independent counters on the same track bracket the processor. A bypass run measures
# their relative origin. Preserve the first event, and count subsequent events as a check.
SOURCE = """playing ? (
  marker = frame % 96000 == 12000;
  spl0 = spl1 = marker ? 0.25 : 0.0001*sin(frame*0.37);
  marker ? (events+=1; events==1 ? gmem[slot+1]=frame; gmem[slot+4]=events;);
  gmem[slot+3]=samplesblock; frame+=1;
);
"""
RECEIVER = """playing ? (
  abs(spl0)>0.04 && frame-last>48000 || (events==0 && abs(spl0)>0.04) ? (
    last=frame; events+=1; events==1 ? (gmem[slot+2]=frame; gmem[slot+6]=spl0; gmem[slot+7]=spl1;); gmem[slot+5]=events;
  );
  frame+=1;
);
"""


def write_wav(path, channels):
    path.write_bytes(host.wav_bytes(RATE, len(channels), len(channels[0]), (v for row in zip(*channels) for v in row)))


def prepare(folder, job, product, tool, seconds, timeout):
    """Build signed per-route responses and an oracle by shifting them by the two input impulses."""
    folder.mkdir()
    (folder / 'session.rpp').write_text(BLANK, encoding='utf-8')
    media = folder / 'Media'
    media.mkdir()
    live = job == 'monitor'
    cross = job.startswith('crossover')
    frames = 65536 if live else 96000 if not cross else 4096
    count = 6 if cross else 2
    length = 2400 if live else frames + 2400
    onsets = [317, 1451]
    inputs = [[0.0] * length for _ in onsets]
    for samples, start in zip(inputs, onsets):
        samples[start] = 0.25
    write_wav(folder / 'input.wav', inputs)
    cfg = ['48000 2 6 0', '0 0', '0 0 0 0 0 0']
    expected, taps, paths = [], [], []
    for ch in range(count):
        ir = [0.0] * frames
        ir[0] = 0.5 if not ch % 2 else -0.375
        ir[953 + ch] = -0.25
        ir[-1] = (ch + 1) / 32
        if live:
            rng = random.Random(41 + ch)  # noqa: S311 - deterministic test audio
            for i in range(1, frames - 1):
                ir[i] = rng.uniform(-0.003, 0.003) * math.exp(-4 * i / frames)
        if not cross:
            taps.append(ir)
        if job == 'reverse':
            ir = ir[::-1]
        if job == 'trim':
            ir = ir[:RATE]
        if cross:
            # Revision changes one signed route gain and one whole-millisecond output delay.
            revised = job == 'crossover-revised'
            gain = 0.5 if revised and ch == 1 else 1
            delay = 48 if revised and ch == 4 else 0
            base = media / f'filter-{ch}.wav'
            write_wav(base, [ir])
            if gain != 1:
                ir = [gain * x for x in ir]
            ir = [0.0] * delay + ir
            cfg += [base.name, '0', str(ch // 3), str(ch) if gain == 1 else f'{ch}.5']
            if delay:
                cfg[2] = '0 0 0 0 1 0'
            paths.append(base)
        start = onsets[ch // 3 if cross else ch]
        if not live:
            expected.append([0.0] * start + [x * 0.25 for x in ir] + [0.0] * (length - start - len(ir)))
    if cross:
        src = media / 'routes.cfg'
        src.write_text('\n'.join(cfg) + '\n', encoding='utf-8')
    else:
        src = media / 'hall.wav'
        write_wav(src, taps)
        paths = [src]
        if job in ('reverse', 'trim') and product == 'Convolver':
            src = media / 'edited.wav'
            write_wav(src, [x[::-1] if job == 'reverse' else x[:RATE] for x in taps])
    if not live:
        write_wav(folder / 'expected.wav', expected)
    preset = folder / 'filter.vstpreset'
    if product == 'Convolver':
        error = host.make_preset(tool, src, preset, timeout=timeout)
        if error:
            raise RuntimeError(error)
    return {
        'channels': count,
        'paths': paths,
        'preset': preset,
        'input': folder / 'input.wav',
        'project': folder / 'session.rpp',
        'live': live,
        'edit': job,
        'seconds': seconds,
        'product': product,
    }


BLANK = '<REAPER_PROJECT 0.1 "7" 0\n  SAMPLERATE 48000 1 0\n>\n'
DISPATCH = """
local function write(path, value)
  local f = assert(io.open(path, "w"))
  f:write(value)
  f:close()
end
local last_task = reaper.time_precise()
local function idle()
  local f = io.open(QUEUE .. "/request", "r")
  if not f then
    if reaper.time_precise()-last_task > IDLE_LIMIT then reaper.Main_OnCommand(40004,0)
    else reaper.defer(idle) end
    return
  end
  local script = f:read("*l")
  f:close()
  os.remove(QUEUE .. "/request")
  if script == "quit" then reaper.Main_OnCommand(40004, 0); return end
  local function finished()
    reaper.Main_openProject("noprompt:" .. BLANK_PROJECT)
    last_task = reaper.time_precise()
    reaper.defer(idle)
  end
  local ok, err = pcall(function() assert(loadfile(script))(finished) end)
  if not ok then write(QUEUE .. "/error", tostring(err)) end
end
assert(reaper.GetResourcePath() == PROFILE, "not the private benchmark instance")
write(QUEUE .. "/ready", reaper.GetAppVersion())
reaper.defer(idle)
"""


class HostBlockedError(RuntimeError):
    """Stop the campaign before another launch when a host fails to respond."""


class Session:
    """One owned, co-operative REAPER instance for a complete set of jobs."""

    def __init__(self, app, profile, queue, timeout):
        self.app, self.profile, self.queue, self.timeout = app, profile, queue, timeout
        self.proc = None

    def __enter__(self):
        self.queue.mkdir()
        self.blank = self.queue / 'empty.rpp'
        self.blank.write_text(BLANK, encoding='utf-8')
        return self

    def wait(self, ready, purpose):
        deadline = time.monotonic() + self.timeout
        while time.monotonic() < deadline:
            if ready():
                return
            if self.proc.poll() is not None or (self.queue / 'error').exists():
                break
            time.sleep(0.1)
        raise HostBlockedError(f'{purpose}: host exited or timed out. See {self.queue}; no further windows will open.')

    def start(self):
        script = self.queue / 'dispatcher.lua'
        script.write_text(
            'local QUEUE, PROFILE, BLANK_PROJECT = '
            + ', '.join(host.lua_string(str(p)) for p in (self.queue, self.profile, self.blank))
            + '\n'
            + f'local IDLE_LIMIT = {max(120, 2 * self.timeout)}\n'
            + DISPATCH,
            encoding='utf-8',
        )
        with (self.queue / 'host.log').open('w', encoding='utf-8') as log:
            self.proc = subprocess.Popen(
                [
                    str(self.app),
                    '-newinst',
                    '-nosplash',
                    '-noactivate',
                    '-ignoreerrors',
                    '-cfgfile',
                    str(self.profile / 'reaper.ini'),
                    str(self.blank),
                    str(script),
                ],
                stdin=subprocess.DEVNULL,
                stdout=log,
                stderr=subprocess.STDOUT,
                start_new_session=True,
            )
        self.wait((self.queue / 'ready').exists, 'REAPER startup (audio device or evaluation prompt possible)')

    def post(self, value):
        request = self.queue / 'request.tmp'
        request.write_text(value + '\n', encoding='utf-8')
        request.replace(self.queue / 'request')

    def run(self, folder, config):
        if self.proc is None:
            self.start()
        folder.mkdir()
        result = folder / 'host.tsv'
        script = folder / 'run.lua'
        script.write_text(
            host.lua_config(dict(config, results=result, output=folder, profile=self.profile, rate=RATE))
            + '\nCONFIG.stage_finished = ...\n\n'
            + host.lua_text('common')
            + LUA.read_text(encoding='utf-8'),
            encoding='utf-8',
        )
        self.post(str(script))
        self.wait(lambda: host.read_results(result).get('done') == 'yes', str(folder))
        return host.read_results(result)

    def __exit__(self, error_type, _error, _traceback):
        if self.proc is not None and self.proc.poll() is None:
            if error_type is None:
                self.post('quit')
                try:
                    self.proc.wait(4)
                except subprocess.TimeoutExpired:
                    pass
                else:
                    return
            os.killpg(self.proc.pid, signal.SIGKILL)
            self.proc.wait()


def check_render(cli, stage, expected, data, timeout=60):
    if 'error' in data:
        return False
    comparison = host.compare(cli, stage / 'render.wav', expected, timeout=timeout)
    data['comparison'] = comparison['output']
    peak = re.search(r'^Largest difference: ([0-9.eE+-]+)', comparison['output'], re.MULTILINE)
    lengths = re.findall(r'^.*?channels?, (\d+) frames? ', comparison['output'], re.MULTILINE)
    return bool(
        comparison['match'] and peak and float(peak.group(1)) <= 1e-5 and len(lengths) == 2 and lengths[0] == lengths[1]
    )


def handoff(config, session, folder, cli):
    """Move a closed project. A signed substitute detects a file dependency without a missing-file dialog."""
    moved = folder.with_name(folder.name + '-moved')
    folder.rename(moved)
    media = moved / 'Media'
    original = media / 'hall.wav'
    # No original preset or IR remains at its authoring location. The dry source travels with the RPP.
    preset = moved / 'filter.vstpreset'
    if preset.exists():
        preset.unlink()
    outcomes = {}
    withheld = session.queue / (folder.name + '-original.wav')
    original.rename(withheld)
    for mode in ('external-ir-challenge', 'collected'):
        if mode == 'collected':
            withheld.replace(original)
        elif config['product'] == 'ReaVerb':
            ir = [[0.0] * 74 for _ in range(2)]
            for ch in ir:
                ch[-1] = -0.5
            write_wav(original, ir)
            expected = [[0.0] * 98400 for _ in range(2)]
            for ch, t in zip(expected, (317, 1451)):
                ch[t + 73] = -0.125
            write_wav(moved / 'challenge.wav', expected)
        stage = moved / mode
        data = session.run(stage, dict(config, project=moved / 'session.rpp', reopen=True))
        matches = check_render(cli, stage, moved / 'expected.wav', data, session.timeout)
        outcome = {'matches_original': matches, 'host': data}
        if mode == 'external-ir-challenge' and config['product'] == 'ReaVerb' and 'error' not in data:
            detail = {}
            matched = check_render(cli, stage, moved / 'challenge.wav', detail, session.timeout)
            outcome['substitute_comparison'] = detail['comparison']
            outcome['matches_substitute'] = matched
            outcome['verified'] = matches or matched
        else:
            outcome['verified'] = matches
        outcomes[mode] = outcome
    return outcomes


def bundle_files(bundle):
    return {p.relative_to(bundle): host.sha256(p) for p in bundle.rglob('*') if p.is_file()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', required=True, type=Path)
    parser.add_argument('--sha256', required=True, help='digest from the published release asset')
    parser.add_argument('--profile', required=True, type=Path, help='dedicated persistent REAPER settings directory')
    parser.add_argument('--out', required=True, type=Path)
    parser.add_argument('--reaper', type=Path, default=Path('/Applications/REAPER.app/Contents/MacOS/REAPER'))
    parser.add_argument(
        '--copies', type=int, default=1, choices=range(1, 33), help='independent active plug-ins for monitoring'
    )
    parser.add_argument('--cold-recall', action='store_true', help='use one additional fresh process for the handoff')
    parser.add_argument('--seconds', type=int, default=10)
    parser.add_argument('--timeout', type=int, default=60)
    parser.add_argument(
        '--jobs',
        nargs='+',
        choices=['stereo', 'crossover', 'crossover-revised', 'trim', 'reverse', 'monitor'],
        default=['crossover', 'crossover-revised', 'trim', 'reverse', 'monitor', 'stereo'],
    )
    args = parser.parse_args()
    if args.seconds < 4 or args.timeout <= args.seconds + 5:
        parser.error('allow at least four playback seconds and sufficient host timeout')
    if host.sha256(args.archive) != args.sha256 or not args.reaper.is_file():
        parser.error('release digest mismatch or missing host')
    root = args.out.resolve()
    root.mkdir(parents=True, exist_ok=False)
    package = root / 'package'
    with zipfile.ZipFile(args.archive) as bundle:
        bundle.extractall(package)
    for directory in [package / 'bin', package / 'VST3/Convolver.vst3/Contents/MacOS']:
        for program in directory.iterdir():
            program.chmod(0o755)
    profile = args.profile.resolve()
    marker = profile / 'edge5-private-profile'
    if profile.exists() and not marker.is_file():
        parser.error('choose a new dedicated profile or one created by this harness')
    profile.mkdir(parents=True, exist_ok=True)
    marker.touch()
    lock = (profile / 'edge5.lock').open('a', encoding='utf-8')
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        parser.error('another campaign is already using this private profile')
    effects = profile / 'Effects'
    effects.mkdir(exist_ok=True)
    for label, code in [('source', SOURCE), ('receiver', RECEIVER)]:
        (effects / f'edge5_{label}').write_text(f'desc:EDGE5 {label}\n' + PROBE_COMMON + code, encoding='utf-8')
    if not (profile / 'reaper.ini').exists():
        (profile / 'reaper.ini').write_text(
            '[REAPER]\nnewprojdo=0\ncoreaudiosrateuse=1\ncoreaudiosrate=48000\n'
            'coreaudioindevnew=<default>\ncoreaudiooutdevnew=<default>\n'
            f'coreaudiobsuse=1\ncoreaudiobs=64\nvstpath_arm64={package}/VST3\n',
            encoding='utf-8',
        )
    else:
        ini = profile / 'reaper.ini'
        original = ini.read_text(encoding='utf-8')
        refreshed = re.sub(r'(?im)^vstpath_arm64=.*$', lambda _: f'vstpath_arm64={package}/VST3', original)
        if original != refreshed:
            ini.write_text(refreshed, encoding='utf-8')
    cli = package / 'bin/convolver'
    rows = {}
    report = {
        'release': (package / 'VERSION.txt').read_text(encoding='utf-8').splitlines()[0],
        'archive_sha256': args.sha256,
        'reaper': str(args.reaper),
        'cold_recall': args.cold_recall,
        'playback_seconds': args.seconds,
        'monitor_copies': args.copies,
        'jobs': args.jobs,
        'machine': platform.machine(),
        'macos': platform.mac_ver()[0],
        'cpu': host.command_output(['sysctl', '-n', 'machdep.cpu.brand_string']),
        'rows': rows,
    }
    saved = {}

    def checkpoint():
        tmp = root / 'results.partial'
        tmp.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
        tmp.replace(root / 'results.json')
        with (root / 'measurements.csv').open('w', newline='', encoding='utf-8') as output:
            writer = csv.writer(output)
            writer.writerow(['job', 'verified', 'REAPER', 'added_samples', 'new_underrun_timestamp', 'render_seconds'])
            for case, result in rows.items():
                obs = result['host']
                writer.writerow(
                    [
                        case,
                        result['verified'],
                        obs.get('version'),
                        obs.get('delay_samples'),
                        obs.get('new_underrun_timestamp'),
                        obs.get('render_seconds'),
                    ]
                )
                for mode, probe in result.get('handoff', {}).items():
                    writer.writerow(
                        [
                            case + '/' + mode,
                            probe['verified'],
                            probe['host'].get('version'),
                            '',
                            '',
                            probe['host'].get('render_seconds'),
                        ]
                    )

    try:
        with Session(args.reaper, profile, root / 'bench-host', args.timeout) as session:
            for job in args.jobs:
                participants = ('Bypass', 'Delayed control', *PRODUCTS) if job == 'monitor' else PRODUCTS
                for product in participants:
                    key = f'{job}-{product}'
                    folder = root / key
                    print(key, flush=True)
                    config = prepare(folder, job, product, package / 'bin/convolver-preset', args.seconds, args.timeout)
                    config['copies'] = args.copies if product in PRODUCTS and job == 'monitor' else 1
                    stage = folder / 'initial'
                    data = session.run(stage, dict(config, reopen=False))
                    if product == 'Convolver' and 'error' not in data:
                        ident = data.get('ident_VST3: Convolver', '').split('<', 1)[0]
                        if not ident or bundle_files(Path(ident)) != bundle_files(package / 'VST3/Convolver.vst3'):
                            data['error'] = 'loaded plug-in bytes differ from the release archive'
                        else:
                            data['binary_sha256'] = host.sha256(Path(ident) / 'Contents/MacOS/Convolver')
                    ok = (
                        monitor_result(data, args.seconds, product, config['copies'])
                        if job == 'monitor'
                        else check_render(cli, stage, folder / 'expected.wav', data, args.timeout)
                    )
                    rows[key] = {'verified': ok, 'host': data}
                    if job == 'stereo' and ok:
                        saved[key] = (config, folder)
                    checkpoint()
            if saved and not args.cold_recall:
                for key, (config, folder) in saved.items():
                    rows[key]['handoff'] = handoff(config, session, folder, cli)
                    checkpoint()
        if saved and args.cold_recall:
            with Session(args.reaper, profile, root / 'recall-host', args.timeout) as session:
                for key, (config, folder) in saved.items():
                    rows[key]['handoff'] = handoff(config, session, folder, cli)
                    checkpoint()
    except (OSError, ValueError, RuntimeError, KeyError, subprocess.TimeoutExpired) as exc:
        report['error'] = str(exc)
        checkpoint()
        print(str(exc), file=sys.stderr)
        return 1
    finally:
        lock.close()
    recall_ok = all(outcome['verified'] for row in rows.values() for outcome in row.get('handoff', {}).values())
    return 0 if recall_ok and all(row['verified'] for row in rows.values()) else 1


def monitor_result(data, seconds, product, copies=1):
    if 'error' in data:
        return False
    if (
        float(data['device_rate']) != RATE
        or float(data['device_block']) != 64
        or int(data['probe_block']) != 64
        or int(data['emissions']) < 2
        or int(data['arrivals']) != int(data['emissions'])
        or float(data['end_position']) - float(data['start_position']) < seconds - 0.5
    ):
        return False
    data['delay_samples'] = int(data['arrival']) - int(data['emission'])
    control = product in ('Bypass', 'Delayed control')
    expected = (0.25, 0.25) if control else (0.125, -0.09375)
    if any(abs(float(data[key]) - target) > 0.001 for key, target in zip(('left_marker', 'right_marker'), expected)):
        return False
    for slot in range(1, copies):
        # Each independent instance must actually produce the wet markers on time.
        names = ('emission', 'arrival', 'emissions', 'arrivals', 'left_marker', 'right_marker')
        sent, received, n_in, n_out, left, right = (float(data[f'copy_{slot}_{key}']) for key in names)
        if (
            n_in != int(data['emissions'])
            or n_in != n_out
            or received - sent != data['delay_samples']
            or abs(left - expected[0]) > 0.001
            or abs(right - expected[1]) > 0.001
        ):
            return False
    if control and data['delay_samples'] != (137 if product == 'Delayed control' else 0):
        return False
    before = host.parse_underrun_times(data.get('before', ''))
    after = host.parse_underrun_times(data.get('after', ''))
    if not before or not after:
        return False
    data['new_underrun_timestamp'] = before[:2] != after[:2]
    return True


def stop_campaign(_signum, _frame):
    raise InterruptedError('Benchmark cancelled')


if __name__ == '__main__':
    signal.signal(signal.SIGTERM, stop_campaign)
    sys.exit(main())
