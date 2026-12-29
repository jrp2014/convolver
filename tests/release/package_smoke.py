# SPDX-License-Identifier: GPL-2.0-or-later
"""Check a staged distribution after relocation; optionally run SDK tools."""

import argparse
import array
import hashlib
import json
import math
import os
import platform
import re
import shutil
import struct
import subprocess
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
import trademarks  # noqa: E402

sys.path.insert(0, str(ROOT / 'scripts/release'))
from contract import libsndfile_licence_problems  # noqa: E402

sys.path.insert(0, str(ROOT / 'tests/release'))
import needs_assertions  # noqa: E402, F401
from scratch import temporary_directory  # noqa: E402

COMPONENT = 'Components/Convolver.component'


def vstpreset_parts(path):
    """A .vstpreset's chunks by ID ('Comp' holds the audio state; 'Cont', the
    filter file's name and identity, PLUG-31)."""
    data = path.read_bytes()
    (list_offset,) = struct.unpack_from('<q', data, 40)
    assert data[list_offset : list_offset + 4] == b'List', f'{path.name}: no chunk list'
    (count,) = struct.unpack_from('<i', data, list_offset + 4)
    parts = {}
    for i in range(count):
        chunk, offset, size = struct.unpack_from('<4sqq', data, list_offset + 8 + 20 * i)
        parts[chunk] = data[offset : offset + size]
    return parts


def staged_tool(root, name):
    tool = root / 'bin' / name
    if not tool.exists():
        tool = tool.with_suffix('.exe')
    assert tool.is_file(), f'missing staged tool: bin/{name}'
    return tool


def check_trademarks(root):
    """PLUG-5: the VST trademark wording and the unmodified VST Compatible
    logo, from packaging/trademarks/vst.json, in the plug-in's credits and in
    every packaged guide that mentions VST, with each logo link resolving
    inside the package."""
    wording = trademarks.load(ROOT)
    logo = root / wording['logo']['file']
    assert logo.is_file(), f'missing packaged logo: {wording["logo"]["file"]}'
    assert hashlib.sha256(logo.read_bytes()).hexdigest() == wording['logo']['sha256'], 'packaged logo differs'
    notice = (root / 'VST3/Convolver.vst3/Contents/Resources/NOTICE.txt').read_text(encoding='utf-8')
    assert wording['support'] in notice and wording['notice'] in notice, 'plug-in credits lack the VST wording'
    marked = 0
    for page in sorted((root / 'docs/use').glob('*.md')):
        text = page.read_text(encoding='utf-8')
        first = trademarks.first_mention_marked(trademarks.prose(text))
        if first is None:
            continue
        name = page.relative_to(root).as_posix()
        assert first, f'{name}: first mention of VST without ®'
        assert trademarks.block(wording, name) in text, f'{name}: no VST trademark block'
        for source in re.findall(r'<img\s[^>]*?src="([^"]+)"', text):
            assert (page.parent / source).is_file(), f'{name}: image {source} is not in the package'
        marked += 1
    assert marked >= 2, 'expected the VST notice in several packaged guides'


def check_audio_unit(root, version=None):
    """AU-5: macOS packages hold the signed component, as au.bundle checks
    a build's (identities, version, one exported symbol, macOS libraries
    only, licence notices, signature); other packages hold none. The version
    is the source's unless given (the clean-machine check gives the
    package's own)."""
    if platform.system() != 'Darwin':
        assert not (root / 'Components').exists(), 'Audio Unit outside a macOS package'
        return
    component = root / COMPONENT
    assert component.is_dir(), f'missing staged distribution content: {COMPONENT}'
    subprocess.run(['codesign', '--verify', '--deep', '--strict', str(component)], check=True)
    version = version or (ROOT / 'VERSION').read_text(encoding='utf-8').strip()
    subprocess.run(
        [
            sys.executable,
            str(ROOT / 'tests/au/bundle_tests.py'),
            str(ROOT / 'plugins/identities.json'),
            str(component),
            version,
            'system-only',
        ],
        check=True,
    )


def check_vst3(validator, bundle, **kwargs):
    subprocess.run([sys.executable, ROOT / 'tests/vst3/validate_bundle.py', validator, bundle], check=True, **kwargs)


def check_headless(validator, bundle):
    """VST3-13: the packaged plug-in is scanned and played with no display and with one named, and each time
    the dynamic linker loads no desktop library and one process does it all (tests/window/headless_module.py).
    """
    (module,) = (bundle / 'Contents').glob('*-linux/Convolver.so')
    subprocess.run(
        [sys.executable, ROOT / 'tests/window/headless_module.py', module, validator, bundle],
        check=True,
    )


def check_lv2(root):
    """LV2-5: a package that holds LV2/ (Linux) holds the bundle, whose
    library loads and describes the plug-ins its manifest lists
    (lv2_bundle.py, in its own process, so nothing here keeps it loaded).
    Which packages must hold it is the release policy's "formats", checked by
    verify_artifact.py. A sanitizer build's library cannot be loaded into
    this uninstrumented Python; no CI build packages one."""
    folder = root / 'LV2'
    if not folder.exists():
        return
    bundles = sorted(folder.iterdir())
    assert [p.name for p in bundles] == ['convolver.lv2'], f'LV2/ holds {[p.name for p in bundles]}'
    subprocess.run([sys.executable, str(ROOT / 'tests/release/lv2_bundle.py'), str(bundles[0])], check=True)


# FFT-2: the notices each FFT backend's code needs beside the package's own
# licence (scripts/release/verify_artifact.py requires the same for the
# backend the release policy names). PFFFT builds compile Ooura in too.
FFT_NOTICES = {
    'PFFFT': ('licenses/PFFFT.txt', 'licenses/Ooura.txt'),
    'Ooura': ('licenses/Ooura.txt',),
}


def check_fft_notices(root, cli):
    """The staged tools' FFT backend, as --version names it, has its notices,
    and tools with EDGE-2's response analysis (in any backend) have Ooura's."""
    version = subprocess.run([str(cli), '--version'], check=True, text=True, capture_output=True).stdout
    found = re.search(r'^FFT backend: (\S+)', version, re.MULTILINE)
    assert found, f'no FFT backend line in --version:\n{version}'
    for name in FFT_NOTICES.get(found.group(1), ()):
        assert (root / name).is_file(), f'{found.group(1)} build without its notice: {name}'
    usage = subprocess.run([str(cli), '--inspect', '--help'], check=True, text=True, capture_output=True).stdout
    if '--response' in usage:
        assert (root / 'licenses/Ooura.txt').is_file(), 'tools with --response without licenses/Ooura.txt'


# REL-1: the licence materials libsndfile's Apple ALAC code needs. A pull
# request's publishing dry run checks a candidate built before them with these
# scripts, so a package without this file passes here; verify_artifact.py
# holds every new candidate to them, and the installer checks hold the
# installed copies to them too.
LIBSNDFILE_NOTICE = 'licenses/Convolver-libsndfile.txt'


def check_licences(root, *, current=False):
    """current: the package was staged from this source (release.stage), so
    it cannot be an older candidate and must hold them."""
    if current or (root / LIBSNDFILE_NOTICE).is_file():
        problems = libsndfile_licence_problems(
            root,
            macos=platform.system() == 'Darwin',
            dependencies=(root / 'licenses/DEPENDENCIES.json').is_file(),
        )
        assert not problems, f'licence materials: {problems}'


def render_and_compare(cli, source, output_dir):
    """Render a first-use example and compare it to the expected audio beside its filter."""
    folder = source.parent
    render = output_dir / 'render ü.wav'
    subprocess.run(
        [str(cli), '--filter', str(source), '--input', str(folder / 'input.wav'), '--output', str(render)],
        check=True,
        capture_output=True,
    )
    compared = subprocess.run(
        [str(cli), '--compare', str(render), str(folder / 'expected.wav')],
        capture_output=True,
        text=True,
        check=False,
    )
    assert compared.returncode == 0 and 'Match' in compared.stdout, compared.stdout + compared.stderr


def check_smoke_list(cli, examples):
    """Exercise the guided Mac test's audible list on each relocated package."""
    listing = examples / 'echo-48k-repeat-96k.txt'
    entries = {'echo-48000-stereo/filter.cfg': 'stereo', 'repeat-96000-stereo/filter.cfg': 'formats'}
    listing.write_text(''.join(f'{entry}\n' for entry in entries), encoding='utf-8')
    subprocess.run([cli, '--validate', listing], check=True)
    for entry, source in entries.items():
        audio = examples / 'first-use' / source / 'input.wav'
        direct = examples / f'{source}-direct.wav'
        selected = examples / f'{source}-list.wav'
        for config, output in ((examples / entry, direct), (listing, selected)):
            subprocess.run([cli, '--filter', config, '--input', audio, '--output', output], check=True)
        subprocess.run([cli, '--compare', selected, direct], check=True)

    # F5: compare all six peaks from the shipped 20-second clip, not a
    # host meter's momentary reading. Channels 3 and 6 are the tweeters.
    result = subprocess.run(
        [
            cli,
            '--filter',
            examples / 'first-use/formats/formats.txt',
            '--input',
            examples / 'host-audio/transients-48000-stereo.wav',
            '--output-channels',
            '6',
            '--output-format',
            'raw-float',
            '--output',
            '-',
        ],
        capture_output=True,
        check=True,
    )
    samples = array.array('f', result.stdout)
    if sys.byteorder != 'little':
        samples.byteswap()
    assert len(samples) >= 6 * 48000 * 20 and len(samples) % 6 == 0, 'incomplete six-channel render'
    for index, expected in enumerate((-24.23, -23.54, -42.66, -24.79, -24.10, -43.22)):
        peak = max(map(abs, samples[index::6]))
        assert peak > 0 and abs(20 * math.log10(peak) - expected) < 0.1, (
            f'crossover Out {index + 1}: peak {peak}, expected {expected} dBFS'
        )


def check_doctor(root, *, current=False):
    """DIAG-51: Windows packages hold Convolver Doctor, which writes its
    report (status 0, or 1 when something needs attention: this machine has
    no Convolver installed) to a file named on its command line; other
    packages hold none. A package made before DIAG-51 has none either, which
    passes here unless it was staged from this source; verify_artifact.py
    holds every new candidate to it."""
    doctor = root / 'bin/convolver-doctor.exe'
    if platform.system() != 'Windows':
        assert not list((root / 'bin').glob('convolver-doctor*')), 'Convolver Doctor outside a Windows package'
        return
    if not doctor.is_file():
        assert not current, 'missing staged Convolver Doctor: bin/convolver-doctor.exe'
        return
    with temporary_directory(prefix='convolver-doctor-') as temporary:
        report = Path(temporary) / 'report ü.txt'
        result = subprocess.run([str(doctor), '--save', str(report)], capture_output=True, timeout=120, check=False)
        assert result.returncode in (0, 1), f'convolver-doctor --save exited with {result.returncode}'
        text = report.read_bytes()
    assert text.startswith(b'\xef\xbb\xbfConvolver Doctor '), 'the report has no heading'
    assert b'\r\nRead-only: Convolver Doctor changed nothing' in text, 'the report does not say it is read-only'


def check(root, validator=None, probe=None, version=None, *, current=False):
    root = Path(root).resolve()
    for name in (
        'VST3/Convolver.vst3',
        'examples/first-use/stereo/first-use-stereo.vstpreset',
        'docs/use/README.md',
        'docs/use/first-sound-in-a-host.md',
        'docs/use/presets.md',
        'docs/use/equalizer-apo.md',
        'docs/use/images/VST_Compatible_Logo_Steinberg.png',
        'VST3/Convolver.vst3/Contents/Resources/NOTICE.txt',
        'licenses/Convolver.txt',
        'VERSION.txt',
    ):
        assert (root / name).exists(), f'missing staged distribution content: {name}'
    if platform.system() == 'Darwin':
        subprocess.run(['codesign', '--verify', '--deep', '--strict', str(root / 'VST3/Convolver.vst3')], check=True)
    check_audio_unit(root, version)
    check_lv2(root)
    check_trademarks(root)
    check_licences(root, current=current)
    check_doctor(root, current=current)
    cli, tool, exporter = (
        staged_tool(root, name) for name in ('convolver', 'convolver-preset', 'convolver-equalizer-apo')
    )
    assert not list((root / 'bin').glob('convolver-vst3-preset*')), 'convolver-vst3-preset was removed (IO-18)'
    check_fft_notices(root, cli)
    from documentation_examples import check as check_documentation

    check_documentation(root)
    # REL-32 and REL-41: the examples' folder and the listening clip. A pull
    # request's publishing dry run checks a candidate built before them with
    # these scripts, so their presets/ folder and no clip pass here;
    # verify_artifact.py holds every new candidate to examples/.
    examples_folder = 'examples' if (root / 'examples/examples.json').is_file() else 'presets'
    examples = json.loads((root / examples_folder / 'examples.json').read_text(encoding='utf-8'))
    assert len(examples) == 18, 'expected mono/stereo x three rates x identity/echo/repeat'
    for rate in (48000, 44100) if examples_folder == 'examples' else ():
        with wave.open(str(root / f'examples/host-audio/transients-{rate}-stereo.wav'), 'rb') as clip:
            assert (clip.getframerate(), clip.getnchannels(), clip.getnframes()) == (rate, 2, 20 * rate), rate
    with temporary_directory(prefix='convolver-relocation-') as temporary:
        relocated = Path(temporary) / 'Convolver ü with spaces'
        shutil.copytree(root, relocated)
        cli = relocated / 'bin' / cli.name
        tool = relocated / 'bin' / tool.name
        exporter = relocated / 'bin' / exporter.name
        # The first-use examples (REL-2): the CLI renders each to its
        # expected.wav, as --compare confirms, and each shipped preset is the
        # converter's output for its filter, under the shipped preset's own
        # name (PLUG-53: the tool stores the preset's name, by default its
        # file's, so a differently named output differs by that name only).
        # EDGE-1: formats/ is a list; its own input picks its 96 kHz entry. A
        # pull request's publishing dry run checks a candidate built before it
        # with these scripts, so a package without it passes here;
        # verify_artifact.py holds every new candidate to it.
        listed = current or (relocated / 'examples/first-use/formats').is_dir()
        if listed:
            check_smoke_list(cli, relocated / 'examples')
        # PLUG-135: that candidate's tool may also be from before --whole-list.
        usage = subprocess.run([str(tool), '--help'], capture_output=True, text=True, check=True).stdout
        assert not current or '--whole-list' in usage, 'the packaged convolver-preset has no --whole-list'
        whole = ['--whole-list'] if '--whole-list' in usage else []
        for name, source in (
            ('mono', 'impulse.wav'),
            ('stereo', 'filter.cfg'),
            ('crossover', 'filter.cfg'),
            *((('formats', 'formats.txt'),) if listed else ()),
        ):
            folder = relocated / 'examples/first-use' / name
            assert not (folder / 'README.md').exists() and not (folder.parent / 'README.md').exists()
            render_and_compare(cli, folder / source, folder)
            converted = folder / 'converted ü.vstpreset'
            options = [*(whole if name == 'formats' else []), '--name', f'first-use-{name}']
            subprocess.run([str(tool), *options, str(folder / source), str(converted)], check=True)
            shipped = folder / f'first-use-{name}.vstpreset'
            assert converted.read_bytes() == shipped.read_bytes(), f'{name} preset differs'
            assert not (folder / 'filter.vstpreset').exists(), f'{name} preset still has the old name'
        for example in examples:
            folder = relocated / examples_folder / example['name']
            output = folder / 'converted ü.vstpreset'
            named = ['--name', example['name']]  # As shipped (PLUG-53).
            subprocess.run([str(tool), *named, str(folder / 'impulse.wav'), str(output)], check=True)
            original = output.read_bytes()
            result = subprocess.run(
                [str(tool), *named, str(folder / 'impulse.wav'), str(output)], capture_output=True, check=False
            )
            assert result.returncode and output.read_bytes() == original, 'converter overwrote existing preset'
            config_output = folder / 'from config.vstpreset'
            subprocess.run([str(tool), *named, str(folder / 'filter.cfg'), str(config_output)], check=True)
            # The same filter from either file; each preset names its own file.
            from_wav, from_config = vstpreset_parts(output), vstpreset_parts(config_output)
            assert from_wav[b'Comp'] == from_config[b'Comp'], 'WAV and config conversion disagree'
            assert b'impulse.wav' in from_wav[b'Cont'] and b'filter.cfg' in from_config[b'Cont'], (
                'a converted preset does not name its file'
            )
            shipped = folder / f'{example["name"]}.vstpreset'
            assert original == shipped.read_bytes(), 'shipped example differs from converter'
            assert not (folder / 'filter.vstpreset').exists(), 'example preset still has the old name'
            other_formats = [folder / 'other ü.aupreset', folder / 'other ü.preset.lv2']
            subprocess.run([str(tool), str(folder / 'filter.cfg'), *map(str, other_formats)], check=True)
            assert all(path.exists() for path in other_formats), 'AU/LV2 presets not written'
            export = folder / 'Equalizer APO ü'
            subprocess.run([str(exporter), str(folder / 'filter.cfg'), str(export)], check=True, capture_output=True)
            commands = (export / 'convolver.txt').read_text(encoding='utf-8')
            assert 'Convolution:' in commands and list(export.glob('ir-*.wav')), 'incomplete Equalizer APO export'
            result = subprocess.run(
                [str(exporter), str(folder / 'filter.cfg'), str(export)], capture_output=True, check=False
            )
            assert result.returncode and (export / 'convolver.txt').read_text(encoding='utf-8') == commands, (
                'exporter replaced an existing folder'
            )
            for source in folder.glob('*.wav'):
                source.unlink()
            (folder / 'filter.cfg').unlink()
            if probe:
                # VST3-13: on Linux the probe plays through the packaged plug-in itself, with a display named
                # as on a desktop, and fails if that brings a desktop library or another program into it.
                on_linux = platform.system() == 'Linux'
                subprocess.run(
                    [str(probe), str(output), str(example['rate']), str(example['channels']), example['kind']]
                    + ([str(relocated / 'VST3/Convolver.vst3')] if on_linux else []),
                    env={**os.environ, 'DISPLAY': ':0', 'WAYLAND_DISPLAY': 'wayland-0'} if on_linux else None,
                    check=True,
                )
        bad = relocated / 'malformed.cfg'
        bad.write_text('not a configuration\n', encoding='utf-8')
        result = subprocess.run(
            [str(tool), str(bad), str(relocated / 'bad.vstpreset')], capture_output=True, check=False
        )
        # DIAG-2: the problem names the file and line, and a Fix line follows.
        assert result.returncode and b'malformed.cfg:1' in result.stderr, result.stderr
        assert b'\n  Fix: ' in result.stderr, result.stderr
        assert not (relocated / 'bad.vstpreset').exists(), 'malformed input left an output'
        result = subprocess.run(
            [str(exporter), str(bad), str(relocated / 'bad export')], capture_output=True, check=False
        )
        assert result.returncode and not (relocated / 'bad export').exists(), 'malformed input left an export'
        if platform.system() == 'Darwin':
            subprocess.run(
                ['codesign', '--verify', '--deep', '--strict', str(relocated / 'VST3/Convolver.vst3')], check=True
            )
            subprocess.run(['codesign', '--verify', '--deep', '--strict', str(relocated / COMPONENT)], check=True)
        if validator:
            check_vst3(validator, relocated / 'VST3/Convolver.vst3')
            if platform.system() == 'Linux':
                check_headless(validator, relocated / 'VST3/Convolver.vst3')
    print('Relocated tools, embedded examples and requested SDK checks passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, required=True)
    parser.add_argument('--validator', type=Path)
    parser.add_argument('--probe', type=Path)
    args = parser.parse_args()
    check(args.root, args.validator, args.probe)
