#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Cloud bootstrap keeps the commit hook and a working Clang when optional downloads fail."""

import os
import shlex
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def write_tools(directory, tools):
    """Writes executable shell stubs, name to body."""
    directory.mkdir(parents=True, exist_ok=True)
    for name, body in tools.items():
        path = directory / name
        path.write_text('#!/bin/sh\n' + body)
        path.chmod(0o755)


def newest_clang_script(root, llvm_root, bin_dir):
    """The hook's real install_newest_clang with its install paths moved under root."""
    source = (ROOT / '.claude/hooks/session-start.sh').read_text()
    source = source[source.index('install_newest_clang() {') : source.index("# The plug-in host tests' tools:")]
    original = 'local llvm_root=/usr/lib bin=/usr/local/bin'
    if source.count(original) != 1:
        raise AssertionError('install_newest_clang no longer declares its install paths in one line')
    source = source.replace(original, f'local llvm_root={shlex.quote(str(llvm_root))} bin={shlex.quote(str(bin_dir))}')
    script = root / 'newest-clang.sh'
    script.write_text('set -euo pipefail\n' + source + '\ninstall_newest_clang || true\n')
    return script


def run_with_stubs(script, stubs):
    environment = dict(os.environ, PATH=f'{stubs}{os.pathsep}{os.environ["PATH"]}')
    return subprocess.run(['bash', str(script)], capture_output=True, text=True, check=False, env=environment)


STUBS = {
    'git': "echo 'abc\trefs/tags/llvmorg-23.1.0'\necho 'abc\trefs/tags/llvmorg-24.0.0-rc1'\n",
    'sudo': 'exec "$@"\n',
}


@unittest.skipUnless(os.name != 'nt' and shutil.which('bash'), 'cloud setup is Linux Bash')
class CloudSetupTests(unittest.TestCase):
    def test_failed_clang_upgrade_still_installs_available_commit_hook(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            venv = root / 'lint'
            binary = venv / 'bin'
            binary.mkdir(parents=True)
            marker = root / 'hook-installed'
            for name, body in (
                ('python', '#!/bin/sh\nexit 1\n'),
                (
                    'pre-commit',
                    f'#!/bin/sh\nif [ "$1" = install ]; then\n  touch {shlex.quote(str(marker))}\nfi\nexit 0\n',
                ),
            ):
                path = binary / name
                path.write_text(body)
                path.chmod(0o755)
            source = (ROOT / '.claude/hooks/session-start.sh').read_text()
            # Exercise the real hook-install function with an isolated tool prefix.
            source = source[source.index('install_lint_hook() {') : source.index('# No step')]
            original = 'local venv="${HOME}/.cache/convolver-lint"'
            self.assertEqual(source.count(original), 1)
            source = source.replace(original, 'local venv=' + shlex.quote(str(venv)))
            script = root / '.claude/hooks/session-start.sh'
            script.parent.mkdir(parents=True)
            script.write_text('set -euo pipefail\n' + source + '\ninstall_lint_hook || true\n')
            result = subprocess.run(['bash', str(script)], capture_output=True, text=True, check=False)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn('Could not update the Clang tools', result.stderr)
            self.assertTrue(marker.exists(), 'Clang download failure prevented Git-hook setup')

    def test_blocked_llvm_download_keeps_image_clang_and_changes_nothing(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            stubs, bin_dir, calls = root / 'stubs', root / 'bin', root / 'apt-calls'
            bin_dir.mkdir()
            write_tools(
                stubs,
                {
                    **STUBS,
                    'curl': 'echo "curl: (22) The requested URL returned error: 403" >&2\nexit 22\n',
                    'apt-get': f'echo "$@" >> {shlex.quote(str(calls))}\nexit 1\n',
                    'clang++': 'echo 18.1.3\n',
                },
            )
            result = run_with_stubs(newest_clang_script(root, root / 'lib', bin_dir), stubs)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn('Could not install LLVM 23 from apt.llvm.org', result.stderr)
            self.assertIn("using the image's Clang 18.1.3", result.stderr)
            self.assertFalse(calls.exists(), 'apt-get ran although the key download failed')
            self.assertEqual(list(bin_dir.iterdir()), [], 'a failed install changed the compiler links')

    def test_installed_newest_llvm_is_linked_as_clang_without_downloading(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            stubs, bin_dir, downloads = root / 'stubs', root / 'bin', root / 'downloads'
            bin_dir.mkdir()
            write_tools(
                stubs, {**STUBS, 'curl': f'touch {shlex.quote(str(downloads))}\nexit 1\n', 'apt-get': 'exit 1\n'}
            )
            llvm_bin = root / 'lib' / 'llvm-23' / 'bin'
            write_tools(
                llvm_bin,
                {'clang': 'exit 0\n', 'clang++': 'echo "clang version 23.1.0"\n', 'llvm-symbolizer': 'exit 0\n'},
            )
            result = run_with_stubs(newest_clang_script(root, root / 'lib', bin_dir), stubs)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertFalse(downloads.exists(), 'an installed LLVM was downloaded again')
            for tool in ('clang', 'clang++', 'llvm-symbolizer'):
                self.assertEqual((bin_dir / tool).resolve(), (llvm_bin / tool).resolve())
            self.assertIn('clang version 23.1.0', result.stdout)


if __name__ == '__main__':
    unittest.main()
