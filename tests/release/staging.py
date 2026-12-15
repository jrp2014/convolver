# SPDX-License-Identifier: GPL-2.0-or-later
"""Install only PluginDistribution to a private prefix, then relocate it."""

import argparse
import platform
import subprocess
import tempfile
from pathlib import Path

from package_smoke import check
from verify_artifact import check_try_examples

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
    examples = check_try_examples(Path(temporary), windows=platform.system() == 'Windows')
    subprocess.run([args.try_examples, examples], check=True)
    # This source's own staging, so the licence materials are required (REL-1).
    check(temporary, args.validator, args.probe, current=True)
