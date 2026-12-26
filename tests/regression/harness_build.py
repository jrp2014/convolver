# SPDX-License-Identifier: GPL-2.0-or-later
"""The sanitizer build that the extraction harnesses share."""

import os
import subprocess

COMPILER = os.environ.get('CXX', 'clang++')


def compile_harness(sources, binary, *options, standard='c++11'):
    """Builds `sources` with Clang's address and undefined-behaviour checks; a failed build raises."""
    command = [COMPILER, '-std=' + standard, '-O1', '-g', '-fno-omit-frame-pointer']
    command += ['-fsanitize=address,undefined', '-fno-sanitize-recover=all', *options]
    subprocess.run([*command, *map(str, sources), '-o', str(binary)], check=True)
