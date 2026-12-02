# SPDX-License-Identifier: GPL-2.0-or-later
"""Run a Linux x86-64 package's command-line renderer on a processor without AVX2 (REL-29).

QEMU's user-mode emulator, with its basic x86-64 model (`-cpu qemu64`, no
AVX, AVX2 or FMA), tells the program that the processor has none of them
and stops it with SIGILL at the first such instruction. Under it, the
packaged `convolver` must name the baseline kernels and render every
first-use example to its expected output. So the run-time choice of kernels
(portable/kernels.cpp) works on such a processor, and no global compiler
flag has put AVX2 or FMA code on the path the examples take. Two probes
come first. One, using the C and C++ libraries, must run: the package uses
the system's own libraries, and on a system built for newer processors
(Ubuntu 26.04's amd64v3 packages) they stop the program themselves. The
other must stop at an AVX2 instruction, so the check cannot pass only
because the emulator ran it.

  python3 tests/release/without_avx2.py --archive build/assets/Convolver-X.Y.Z-linux-x86_64.zip

It needs `qemu-x86_64` 7.2 or later (Debian and Ubuntu: qemu-user), whose
decoder stops at instructions the chosen model lacks; Ubuntu 22.04's QEMU
6.2 ran the probe's AVX2 instruction, and the probe refuses it. It also
needs a C++ compiler for the probes, `c++` unless --cxx names another.
"""

import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
from candidate import extract_zip  # noqa: E402

CPU = 'qemu64'
EXAMPLES = (('mono', 'impulse.wav'), ('stereo', 'filter.cfg'), ('crossover', 'filter.cfg'))
PROBE = r"""
#include <cmath>
#include <cstdio>
#include <string>
int main(int argc, char** argv) {
#ifdef AVX2
    __asm__ volatile("vpaddd %%ymm0, %%ymm0, %%ymm0" ::: "xmm0");
#endif
    std::string text = std::to_string(std::sin(argc * 0.5)) + argv[0];
    std::printf("%zu\n", text.size());
    return 0;
}
"""


def emulated(*command):
    return subprocess.run(['qemu-x86_64', '-cpu', CPU, *map(str, command)], capture_output=True, text=True, check=False)


def check_probes(folder, cxx):
    """The system's libraries run under the model, and QEMU stops a program at an AVX2 instruction."""
    source = folder / 'probe.cpp'
    source.write_text(PROBE, encoding='utf-8')
    plain, avx2 = folder / 'plain', folder / 'avx2'
    subprocess.run([cxx, '-O1', '-o', str(plain), str(source)], check=True)
    subprocess.run([cxx, '-O1', '-DAVX2', '-o', str(avx2), str(source)], check=True)
    result = emulated(plain)
    if result.returncode != 0:
        raise SystemExit(
            f'a plain C++ program stopped under qemu-x86_64 -cpu {CPU} (status {result.returncode}, -4 is '
            "SIGILL), so this system's own libraries need more than the x86-64 baseline (Ubuntu's amd64v3 "
            f'packages, say) and cannot show what the package needs:\n{result.stdout}{result.stderr}'
        )
    result = emulated(avx2)
    if result.returncode != -4:  # SIGILL
        raise SystemExit(
            f'qemu-x86_64 -cpu {CPU} ran an AVX2 instruction (status {result.returncode}), '
            'so it cannot show that the package avoids them'
        )


def check(root):
    cli = root / 'bin/convolver'
    version = emulated(cli, '--version')
    if version.returncode != 0 or 'CPU kernels: baseline' not in version.stdout:
        raise SystemExit(
            f'convolver --version without AVX2 (status {version.returncode}, -4 is SIGILL); '
            f'expected "CPU kernels: baseline":\n{version.stdout}{version.stderr}'
        )
    for name, source in EXAMPLES:
        folder = root / 'examples/first-use' / name
        render = root / f'without-avx2-{name}.wav'
        rendered = emulated(cli, '--filter', folder / source, '--input', folder / 'input.wav', '--output', render)
        if rendered.returncode != 0:
            raise SystemExit(
                f'rendering the {name} example without AVX2 failed (status {rendered.returncode}, '
                f'-4 is SIGILL):\n{rendered.stdout}{rendered.stderr}'
            )
        compared = subprocess.run(
            [str(cli), '--compare', str(render), str(folder / 'expected.wav')],
            capture_output=True,
            text=True,
            check=False,
        )
        if compared.returncode != 0 or 'Match' not in compared.stdout:
            raise SystemExit(f'the {name} example rendered without AVX2 differs:\n{compared.stdout}{compared.stderr}')
        print(f'{name}: rendered with the baseline kernels and matches expected.wav')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--archive', type=Path, required=True, help='the Linux x86-64 package (.zip)')
    parser.add_argument('--cxx', default='c++', help='C++ compiler for the probes')
    args = parser.parse_args()
    if not shutil.which('qemu-x86_64'):
        raise SystemExit('qemu-x86_64 is not installed (Debian and Ubuntu: qemu-user)')
    with tempfile.TemporaryDirectory(prefix='convolver-without-avx2-') as temporary:
        folder = Path(temporary)
        check_probes(folder, args.cxx)
        root = folder / 'package'
        extract_zip(args.archive, root)
        check(root)
    print(f'The package runs on an emulated x86-64 processor without AVX2 (qemu-x86_64 -cpu {CPU})')


if __name__ == '__main__':
    main()
