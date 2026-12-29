# SPDX-License-Identifier: GPL-2.0-or-later
"""Install only PluginDistribution to a private prefix, then relocate it."""

import argparse
import os
import platform
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import needs_assertions  # noqa: F401
from lv2_bundle import package_version_at
from package_smoke import check, check_vst3
from verify_artifact import check_try_examples


def linux_upgrade(archive, loader, validator, had_examples):
    """Linux ships a ZIP. Replace the two bundles as in docs/use/install.md
    and load the new lists with the old package still on disk or absent."""
    from candidate import extract_zip

    with tempfile.TemporaryDirectory(prefix='convolver-upgrade-') as temporary:
        home = Path(temporary)
        previous = home / 'old/examples/try'
        if had_examples:
            previous.mkdir(parents=True)
            (previous / 'echo.txt').write_bytes(b'old list')
        preset = home / 'old/my-room.vstpreset'
        preset.parent.mkdir(exist_ok=True)
        preset.write_bytes(b'user')
        stage = home / 'Convolver'
        extract_zip(archive, stage)
        environment = {**os.environ, 'HOME': str(home)}
        vst = home / '.vst3/Convolver.vst3'
        lv2 = home / '.lv2/convolver.lv2'
        for target, source in ((vst, 'VST3'), (lv2, 'LV2')):
            bundle = stage / source / target.name
            if not bundle.exists() and target == lv2:
                continue  # A VST3-only developer build.
            target.mkdir(parents=True)
            (target / 'obsolete.so').write_bytes(b'old plug-in')
            shutil.rmtree(target)
            shutil.copytree(bundle, target)
            assert not (target / 'obsolete.so').exists()
        if validator:
            check_vst3(validator.resolve(), vst, env=environment, cwd=stage)
        if lv2.exists():
            subprocess.run(
                [sys.executable, Path(__file__).with_name('lv2_bundle.py'), lv2, package_version_at(stage)],
                check=True,
                env=environment,
                cwd=stage,
            )
        check_try_examples(stage, windows=False)
        subprocess.run([loader.resolve(), 'examples/try'], check=True, env=environment, cwd=stage)
        assert preset.read_bytes() == b'user'
        assert previous.exists() == had_examples
        if had_examples:
            assert (previous / 'echo.txt').read_bytes() == b'old list'
        print(f'Linux bundle replacement passed (previous examples: {had_examples})')


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--build', required=True)
parser.add_argument('--config', required=True)
parser.add_argument('--cmake', required=True)
parser.add_argument('--validator', type=Path)
parser.add_argument('--probe', type=Path, required=True)
parser.add_argument('--try-examples', type=Path, required=True)
args = parser.parse_args()
with tempfile.TemporaryDirectory(prefix='convolver-stage-') as temporary:
    subprocess.run(
        [
            args.cmake,
            '--install',
            args.build,
            '--config',
            args.config,
            '--prefix',
            temporary,
            '--component',
            'PluginDistribution',
        ],
        check=True,
    )
    assert not (Path(temporary) / 'include').exists(), 'library export leaked into distribution'
    # REL-46: load the one installed set, including every referenced WAV.
    if platform.system() == 'Linux':
        with tempfile.TemporaryDirectory() as output:
            archive = shutil.make_archive(str(Path(output) / 'Convolver'), 'zip', root_dir=temporary)
            for had_examples in (False, True):
                linux_upgrade(archive, args.try_examples, args.validator, had_examples)
    else:
        examples = check_try_examples(Path(temporary), windows=platform.system() == 'Windows')
        subprocess.run([args.try_examples, examples], check=True)
    # This source's own staging, so the licence materials are required (REL-1).
    check(temporary, args.validator, args.probe, current=True)
