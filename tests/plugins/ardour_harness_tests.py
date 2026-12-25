#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check how the Ardour test runs Ardour's tools, and the newest Ardour's build, without Ardour."""

import contextlib
import importlib.util
import io
import pathlib
import signal
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location('ardour_tests', HERE / 'ardour_tests.py')
ardour_tests = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(ardour_tests)
BUILD_SPEC = importlib.util.spec_from_file_location('ardour_build', HERE / 'ardour_build.py')
ardour_build = importlib.util.module_from_spec(BUILD_SPEC)
BUILD_SPEC.loader.exec_module(ardour_build)


class Run(unittest.TestCase):
    def run_tool(self, returncode=0, stderr='', *, check=True):
        result = subprocess.CompletedProcess([], returncode, '', stderr)
        with patch.object(subprocess, 'run', return_value=result), contextlib.redirect_stdout(io.StringIO()):
            return ardour_tests.run(['ardour9-lua', 'ardour_reopen.lua'], {}, check=check)

    def test_every_ardour_process_skips_midi_patch_files(self):
        environment = ardour_tests.ardour_environment(pathlib.Path('test'))
        self.assertEqual(environment['ARDOUR_NO_PATCHFILES'], '1')

    def test_an_abort_fails(self):
        for message in ('FATAL: exception not rethrown', 'pure virtual method called'):
            with self.subTest(message=message), self.assertRaisesRegex(SystemExit, f'exit code {-signal.SIGABRT}'):
                self.run_tool(-signal.SIGABRT, message)

    def test_the_fatal_message_fails_even_with_exit_status_0(self):
        with self.assertRaisesRegex(SystemExit, r'ardour9-lua: FATAL.*exit code 0'):
            self.run_tool(0, 'FATAL: exception not rethrown\n')

    def test_without_check_the_caller_decides(self):
        result = self.run_tool(-signal.SIGABRT, 'FATAL: exception not rethrown\n', check=False)
        with self.assertRaisesRegex(SystemExit, 'mono-0: ardour9-lua: FATAL'):
            ardour_tests.fail_on_abort(['ardour9-lua'], result, 'mono-0')
        result.stderr = ''
        with self.assertRaisesRegex(SystemExit, f'mono-0: ardour9-lua failed with exit code {-signal.SIGABRT}'):
            ardour_tests.fail_on_abort(['ardour9-lua'], result, 'mono-0')


class Tool(unittest.TestCase):
    def find(self, *names):
        with tempfile.TemporaryDirectory() as folder:
            for name in names:
                (pathlib.Path(folder) / name).touch(mode=0o755)
            with patch.dict('os.environ', {'PATH': folder}):
                return ardour_tests.tool('lua')

    def test_the_tool_of_ardour_9(self):
        self.assertTrue(self.find('ardour9-lua').endswith('ardour9-lua'))

    def test_an_older_release_is_only_out_of_date(self):
        with self.assertRaisesRegex(SystemExit, 'ardour9-lua is not on PATH; build the newest Ardour'):
            self.find('ardour8-lua')

    def test_a_new_major_release_is_named(self):
        with self.assertRaisesRegex(SystemExit, 'ardour10-lua on PATH, but this test is written for Ardour 9'):
            self.find('ardour10-lua')

    def test_no_ardour_points_at_the_build(self):
        with self.assertRaisesRegex(SystemExit, 'ardour9-lua is not on PATH; build the newest Ardour'):
            self.find('ardour10-lua-helper')


class Export(unittest.TestCase):
    def export(self, outcome):
        with patch.object(subprocess, 'run', side_effect=[outcome]) as launch, contextlib.redirect_stdout(
            io.StringIO()
        ):
            ardour_tests.export('ardour9-export', {}, pathlib.Path('out.wav'), pathlib.Path('session'), 'mono')
        return launch

    def test_one_attempt_that_succeeds(self):
        self.assertEqual(self.export(subprocess.CompletedProcess([], 0, '', '')).call_count, 1)

    def test_a_crash_fails_at_once(self):
        with self.assertRaisesRegex(SystemExit, f'exit code {-signal.SIGABRT}'):
            self.export(subprocess.CompletedProcess([], -signal.SIGABRT, '', 'double free or corruption'))

    def test_a_hang_fails(self):
        with self.assertRaisesRegex(SystemExit, 'did not finish in 120 s'):
            self.export(subprocess.TimeoutExpired('ardour9-export', 120))


class Build(unittest.TestCase):
    LISTING = ''.join(
        f'{commit}\t{ref}\n'
        for commit, ref in [
            ('a' * 40, 'refs/tags/9.10'),
            ('b' * 40, 'refs/tags/9.11'),
            ('c' * 40, 'refs/tags/9.12'),
            ('d' * 40, 'refs/tags/sae-1'),
            ('e' * 40, 'refs/tags/2.0beta11.1'),
        ]
    )

    def newest(self, title):
        remotes = []

        def lister(remote):
            remotes.append(remote)
            return self.LISTING

        page = f'<html><head><title>{title} | Ardour DAW</title></head></html>'
        with patch.dict('os.environ', {'GITHUB_ACTIONS': ''}), contextlib.redirect_stdout(io.StringIO()) as notes:
            found = ardour_build.newest(lister, lambda: page)
        # Ardour's own server, though it, like the GitHub mirror, keeps 9.12.
        self.assertEqual(remotes, ['https://git.ardour.org/ardour/ardour.git'])
        return found, notes.getvalue()

    def test_the_release_is_the_announced_one_not_the_newest_tag(self):
        found, notes = self.newest("Ardour 9.11 — What's new")
        self.assertEqual(found, ('9.11', '9.11', 'b' * 40))
        self.assertIn('Not announced as released, so not built: tags 9.12', notes)

    def test_an_unreachable_page_is_tried_three_times(self):
        waits = []
        failure = OSError('no route to host')
        with contextlib.ExitStack() as stack:
            opened = stack.enter_context(patch.object(ardour_build.urllib.request, 'urlopen', side_effect=failure))
            stack.enter_context(self.assertRaisesRegex(SystemExit, 'could not read https://ardour.org/whatsnew.html'))
            ardour_build.fetch_page(wait=waits.append)
        self.assertEqual((opened.call_count, waits), (3, [5, 10]))

    def test_a_page_without_a_release_stops(self):
        with self.assertRaisesRegex(SystemExit, 'names no Ardour release in its title'):
            self.newest('Download Ardour')

    def test_an_announced_release_without_a_tag_stops(self):
        with self.assertRaisesRegex(SystemExit, 'announces Ardour 9.13, but: no release 9.13 among the tags'):
            self.newest("Ardour 9.13 — What's new")

    def test_runtime_packages_name_what_the_prefix_loads(self):
        with tempfile.TemporaryDirectory() as folder:
            prefix = pathlib.Path(folder)
            (prefix / 'lib').mkdir()
            (prefix / 'lib' / 'libpbd.so.4').write_bytes(b'\x7fELF')
            (prefix / 'bin').mkdir()
            (prefix / 'bin' / 'ardour9-lua').write_text('#!/bin/sh\n', encoding='utf-8')
            ldd = '\tlibpbd.so.4 => not found\n\tlibglib-2.0.so.0 => /usr/lib/libglib-2.0.so.0 (0x1)\n'
            dpkg = (
                'libglib2.0-0t64:amd64: /usr/lib/libglib-2.0.so.0\ndiversion by libc6 from: /usr/lib/libglib-2.0.so.0\n'
            )

            def run(command, **_):
                return subprocess.CompletedProcess(command, 0, ldd if command[0] == 'ldd' else dpkg, '')

            self.assertEqual(ardour_build.runtime_packages(prefix, run), ['libglib2.0-0t64:amd64'])

    def test_a_library_no_package_owns_is_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            (pathlib.Path(folder) / 'tool').write_bytes(b'\x7fELF')
            ldd = (
                '\tlibglib-2.0.so.0 => /usr/lib/libglib-2.0.so.0 (0x1)\n'
                '\tliblocal.so.1 => /usr/local/lib/liblocal.so.1 (0x2)\n'
            )
            # dpkg -S names what it finds and fails on the rest.
            dpkg = 'libglib2.0-0t64:amd64: /usr/lib/libglib-2.0.so.0\n'

            def run(command, **_):
                return subprocess.CompletedProcess(
                    command, 0 if command[0] == 'ldd' else 1, ldd if command[0] == 'ldd' else dpkg, ''
                )

            with self.assertRaisesRegex(SystemExit, 'no Ubuntu package owns /usr/local/lib/liblocal.so.1'):
                ardour_build.runtime_packages(folder, run)

    def test_a_build_names_both_tag_and_commit_or_neither(self):
        with self.assertRaisesRegex(SystemExit, 'both --tag and --revision'):
            ardour_build.build('prefix', tag='9.11')

    def test_a_build_without_dpkg_stops_before_cloning(self):
        def clone(remote, tag, directory):
            self.fail('cloned without the tools the package list needs')

        with contextlib.ExitStack() as stack:
            stack.enter_context(patch.object(ardour_build, 'clone', clone))
            stack.enter_context(patch.object(ardour_build.shutil, 'which', lambda name: None))
            stack.enter_context(self.assertRaisesRegex(SystemExit, 'ldd and dpkg not on PATH'))
            ardour_build.build('prefix', tag='9.11', revision='e' * 40)

    def test_a_moved_tag_is_refused_and_an_earlier_checkout_replaced(self):
        with tempfile.TemporaryDirectory() as folder:
            source = pathlib.Path(folder) / 'ardour-source'
            source.mkdir()
            (source / 'left-over').touch()
            seen = []

            def clone(remote, tag, directory):
                seen.append(directory.exists())
                return 'f' * 40

            with contextlib.ExitStack() as stack:
                stack.enter_context(patch.dict('os.environ', {'RUNNER_TEMP': folder}))
                stack.enter_context(patch.object(ardour_build, 'clone', clone))
                stack.enter_context(patch.object(ardour_build.shutil, 'which', lambda name: f'/usr/bin/{name}'))
                stack.enter_context(self.assertRaisesRegex(SystemExit, 'the tag moved'))
                ardour_build.build(pathlib.Path(folder) / 'prefix', tag='9.11', revision='e' * 40)
            self.assertEqual(seen, [False])

    def test_a_library_nobody_built_is_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            (pathlib.Path(folder) / 'tool').write_bytes(b'\x7fELF')

            def run(command, **_):
                return subprocess.CompletedProcess(command, 0, '\tlibmissing.so.1 => not found\n', '')

            with self.assertRaisesRegex(SystemExit, 'needs libmissing.so.1'):
                ardour_build.runtime_packages(folder, run)

    def test_a_cached_build_is_unpacked_instead_of_built(self):
        with tempfile.TemporaryDirectory() as folder:
            root = pathlib.Path(folder)
            built = root / 'built'
            (built / 'bin').mkdir(parents=True)
            (built / 'bin' / 'ardour9-lua').write_text('exec lua\n', encoding='utf-8')
            (built / 'bin' / 'lua').symlink_to('ardour9-lua')
            (built / 'runtime-packages.txt').write_text('libglib2.0-0t64:amd64\n', encoding='utf-8')
            prefix = root / 'prefix'
            prefix.mkdir()
            (prefix / 'stale').touch()
            archive = root / 'cache' / ardour_build.cache_name('9.11', 'e' * 40, prefix)
            with contextlib.redirect_stdout(io.StringIO()):
                ardour_build.keep(built, archive)

            def clone(remote, tag, directory):
                self.fail('cloned although the cache has the build')

            def query(command, **_):
                self.assertEqual(command[-1], 'libglib2.0-0t64:amd64')
                return subprocess.CompletedProcess(command, 1, '', 'no packages found matching')

            printed = io.StringIO()
            with contextlib.ExitStack() as stack:
                stack.enter_context(patch.object(ardour_build.subprocess, 'run', query))
                stack.enter_context(patch.object(ardour_build, 'clone', clone))
                stack.enter_context(patch.object(ardour_build.shutil, 'which', lambda name: f'/usr/bin/{name}'))
                stack.enter_context(contextlib.redirect_stdout(printed))
                ardour_build.build(prefix, tag='9.11', revision='e' * 40, cache=root / 'cache')
            self.assertEqual((prefix / 'bin' / 'ardour9-lua').read_text(encoding='utf-8'), 'exec lua\n')
            self.assertTrue((prefix / 'bin' / 'lua').is_symlink())
            self.assertFalse((prefix / 'stale').exists())
            self.assertIn('install --no-install-recommends libglib2.0-0t64:amd64', printed.getvalue())
            self.assertEqual([path.name for path in archive.parent.iterdir()], [archive.name])

    def test_a_restore_names_only_the_packages_not_installed(self):
        with tempfile.TemporaryDirectory() as folder:
            built = pathlib.Path(folder) / 'built'
            built.mkdir()
            (built / 'runtime-packages.txt').write_text('libc6:amd64\nliblo7:amd64\nlibvpl2\n', encoding='utf-8')
            archive = pathlib.Path(folder) / 'build.tar.gz'
            with contextlib.redirect_stdout(io.StringIO()):
                ardour_build.keep(built, archive)

            def query(command, **_):
                return subprocess.CompletedProcess(command, 1, 'libc6 installed\nlibvpl2 not-installed\n', '')

            printed = io.StringIO()
            with contextlib.redirect_stdout(printed):
                ardour_build.restore(archive, pathlib.Path(folder) / 'prefix', query)
            self.assertIn('install --no-install-recommends liblo7:amd64 libvpl2\n', printed.getvalue())

    def test_an_empty_package_list_asks_dpkg_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            built = pathlib.Path(folder) / 'built'
            built.mkdir()
            (built / 'runtime-packages.txt').write_text('', encoding='utf-8')
            archive = pathlib.Path(folder) / 'build.tar.gz'
            with contextlib.redirect_stdout(io.StringIO()):
                ardour_build.keep(built, archive)

            def query(command, **_):
                self.fail('asked dpkg-query with no package, which lists every installed one')

            printed = io.StringIO()
            with contextlib.redirect_stdout(printed):
                ardour_build.restore(archive, pathlib.Path(folder) / 'prefix', query)
            self.assertIn('Every Ubuntu package its programs load is installed.', printed.getvalue())

    def test_an_archive_serves_only_its_release_commit_and_prefix(self):
        name = ardour_build.cache_name('9.11', 'e' * 40, '/a')
        self.assertIn(f'-{ardour_build.system()}-', name)
        self.assertNotEqual(name, ardour_build.cache_name('9.12', 'e' * 40, '/a'))
        self.assertNotEqual(name, ardour_build.cache_name('9.11', 'f' * 40, '/a'))
        self.assertNotEqual(name, ardour_build.cache_name('9.11', 'e' * 40, '/b'))


if __name__ == '__main__':
    unittest.main()
