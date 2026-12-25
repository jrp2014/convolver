#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Cloud bootstrap keeps the commit hook and working tools when optional downloads fail,
and records each failure in the status file agents read."""

import os
import shlex
import shutil
import subprocess
import tempfile
import unittest
import unittest.mock
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HOOK = ROOT / '.claude/hooks/session-start.sh'


def write_tools(directory, tools):
    """Writes executable shell stubs, name to body."""
    directory.mkdir(parents=True, exist_ok=True)
    for name, body in tools.items():
        path = directory / name
        path.write_text('#!/bin/sh\n' + body, encoding='utf-8')
        path.chmod(0o755)


def hook_function(source, name):
    """The text of one function of the hook, from its first line to its closing brace."""
    start = source.index(f'{name}() {{')
    return source[start : source.index('\n}\n', start) + 3]


def hook_script(root, name, replacements=()):
    """A script that runs the hook's real function name, with its warn helper and
    status file, after replacing each (original, new) text that must occur once."""
    source = HOOK.read_text(encoding='utf-8')
    function = hook_function(source, name)
    for original, new in replacements:
        if function.count(original) != 1:
            raise AssertionError(f'{name} no longer contains {original!r} once')
        function = function.replace(original, new)
    status = root / 'status.txt'
    status.write_text('Convolver cloud setup\n', encoding='utf-8')
    script = root / f'{name}.sh'
    script.write_text(
        'set -euo pipefail\n'
        f'status={shlex.quote(str(status))}\n' + hook_function(source, 'warn') + function + f'\n{name} || true\n',
        encoding='utf-8',
    )
    return script, status


def run_with_stubs(script, stubs):
    environment = dict(os.environ, PATH=f'{stubs}{os.pathsep}{os.environ["PATH"]}')
    return subprocess.run(['bash', str(script)], capture_output=True, text=True, check=False, env=environment)


STUBS = {
    'git': "echo 'abc\trefs/tags/llvmorg-23.1.0'\necho 'abc\trefs/tags/llvmorg-24.0.0-rc1'\n",
    'sudo': 'exec "$@"\n',
}


def install_paths(name, **paths):
    """Moves a function's install paths, declared in one `local` line, under a test folder."""
    original = {
        'install_newest_clang': 'local llvm_root=/usr/lib bin=/usr/local/bin',
        'install_newest_cmake': 'local venv="${HOME}/.cache/convolver-cmake" bin=/usr/local/bin',
        'install_lint_hook': 'local venv="${HOME}/.cache/convolver-lint"',
    }[name]
    new = 'local ' + ' '.join(f'{key}={shlex.quote(str(value))}' for key, value in paths.items())
    return [(original, new)]


@unittest.skipUnless(os.name != 'nt' and shutil.which('bash'), 'cloud setup is Linux Bash')
class CloudSetupTests(unittest.TestCase):
    def test_failed_clang_upgrade_still_installs_available_commit_hook(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            venv = root / 'lint'
            marker = root / 'hook-installed'
            write_tools(
                venv / 'bin',
                {
                    'python': 'exit 1\n',
                    'pre-commit': f'if [ "$1" = install ]; then\n  touch {shlex.quote(str(marker))}\nfi\nexit 0\n',
                },
            )
            script, status = hook_script(root, 'install_lint_hook', install_paths('install_lint_hook', venv=venv))
            result = subprocess.run(['bash', str(script)], capture_output=True, text=True, check=False)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn('Could not update the Clang tools', result.stderr)
            self.assertIn('FAILED: Could not update the Clang tools', status.read_text(encoding='utf-8'))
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
            paths = install_paths('install_newest_clang', llvm_root=root / 'lib', bin=bin_dir)
            script, status = hook_script(root, 'install_newest_clang', paths)
            result = run_with_stubs(script, stubs)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn('Could not install LLVM 23 from apt.llvm.org', result.stderr)
            self.assertIn('FAILED: Could not install LLVM 23 from apt.llvm.org', status.read_text(encoding='utf-8'))
            self.assertIn("using the image's Clang 18.1.3", status.read_text(encoding='utf-8'))
            self.assertFalse(calls.exists(), 'apt-get ran although the key download failed')
            self.assertEqual(list(bin_dir.iterdir()), [], 'a failed install changed the compiler links')

    def test_installed_newest_llvm_is_linked_as_clang_without_downloading(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            stubs, bin_dir, downloads = root / 'stubs', root / 'bin', root / 'downloads'
            bin_dir.mkdir()
            curl = f'touch {shlex.quote(str(downloads))}\nexit 1\n'
            write_tools(stubs, {**STUBS, 'curl': curl, 'apt-get': 'exit 1\n'})
            llvm_bin = root / 'lib' / 'llvm-23' / 'bin'
            write_tools(
                llvm_bin,
                {'clang': 'exit 0\n', 'clang++': 'echo "clang version 23.1.0"\n', 'llvm-symbolizer': 'exit 0\n'},
            )
            paths = install_paths('install_newest_clang', llvm_root=root / 'lib', bin=bin_dir)
            script, status = hook_script(root, 'install_newest_clang', paths)
            result = run_with_stubs(script, stubs)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertFalse(downloads.exists(), 'an installed LLVM was downloaded again')
            for tool in ('clang', 'clang++', 'llvm-symbolizer'):
                self.assertEqual((bin_dir / tool).resolve(), (llvm_bin / tool).resolve())
            self.assertIn('clang version 23.1.0', result.stdout)
            self.assertNotIn('FAILED', status.read_text(encoding='utf-8'))

    def test_failed_cmake_download_keeps_ubuntu_cmake_and_changes_nothing(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            stubs, bin_dir, venv = root / 'stubs', root / 'bin', root / 'cmake-venv'
            bin_dir.mkdir()
            write_tools(venv / 'bin', {'python': 'exit 1\n'})
            write_tools(stubs, {**STUBS, 'cmake': 'echo "cmake version 3.28.3"\n'})
            paths = install_paths('install_newest_cmake', venv=venv, bin=bin_dir)
            script, status = hook_script(root, 'install_newest_cmake', paths)
            result = run_with_stubs(script, stubs)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn(
                'FAILED: Could not install the newest CMake from PyPI; using cmake version 3.28.3',
                status.read_text(encoding='utf-8'),
            )
            self.assertEqual(list(bin_dir.iterdir()), [], 'a failed download changed the CMake links')

    def test_newest_cmake_is_linked_ahead_of_ubuntu_cmake(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            stubs, bin_dir, venv = root / 'stubs', root / 'bin', root / 'cmake-venv'
            bin_dir.mkdir()
            write_tools(
                venv / 'bin',
                {
                    'python': 'exit 0\n',
                    'cmake': 'echo "cmake version 4.5.1"\n',
                    'ctest': 'exit 0\n',
                    'cpack': 'exit 0\n',
                },
            )
            write_tools(stubs, STUBS)
            paths = install_paths('install_newest_cmake', venv=venv, bin=bin_dir)
            script, status = hook_script(root, 'install_newest_cmake', paths)
            result = run_with_stubs(script, stubs)
            self.assertEqual(result.returncode, 0, result.stderr)
            for tool in ('cmake', 'ctest', 'cpack'):
                self.assertEqual((bin_dir / tool).resolve(), (venv / 'bin' / tool).resolve())
            self.assertIn('cmake version 4.5.1', result.stdout)
            self.assertNotIn('FAILED', status.read_text(encoding='utf-8'))

    def test_rebuild_tools_match_clang_and_a_failed_install_only_warns(self):
        for installs in (True, False):
            with self.subTest(installs=installs), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                stubs, home, calls = root / 'stubs', root / 'home', root / 'apt-calls'
                home.mkdir()
                clang = 'case "$1" in -dumpversion) echo 23.1.0 ;; *) echo ld.lld ;; esac\n'
                apt = f'echo "$@" >> {shlex.quote(str(calls))}\nexit {0 if installs else 1}\n'
                write_tools(stubs, {**STUBS, 'clang++': clang, 'apt-get': apt})
                script, status = hook_script(root, 'install_build_speedups')
                with unittest.mock.patch.dict(os.environ, {'HOME': str(home)}):
                    result = run_with_stubs(script, stubs)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn('ccache lld-23', calls.read_text(encoding='utf-8'))
                text = status.read_text(encoding='utf-8')
                self.assertEqual('FAILED: Could not install ccache and LLD' in text, not installs)
                self.assertEqual('-DCMAKE_LINKER_TYPE=LLD' in text, installs)
                self.assertEqual((home / '.config/ccache/ccache.conf').exists(), installs)

    def test_status_file_ends_with_tools_and_whether_every_step_succeeded(self):
        for failed in (False, True):
            with self.subTest(failed=failed), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                stubs = root / 'stubs'
                write_tools(
                    stubs,
                    {'clang++': 'echo "clang version 23.1.0"\n', 'cmake': 'echo "cmake version 4.5.1"\n'},
                )
                script, status = hook_script(root, 'report_tools')
                if failed:
                    with status.open('a', encoding='utf-8') as file:
                        file.write(
                            'FAILED: Could not install the newest CMake from PyPI; using cmake version 3.28.3.\n'
                        )
                result = run_with_stubs(script, stubs)
                self.assertEqual(result.returncode, 0, result.stderr)
                text = status.read_text(encoding='utf-8')
                self.assertIn('clang++: clang version 23.1.0', text)
                self.assertIn('cmake: cmake version 4.5.1', text)
                self.assertIn('pre-commit: ', text)
                expected = 'Result: some steps failed' if failed else 'Result: every step succeeded.'
                self.assertEqual(text.splitlines()[-1].startswith(expected), True, text)


if __name__ == '__main__':
    unittest.main()
