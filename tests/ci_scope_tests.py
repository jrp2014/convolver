#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for scripts/ci_scope.py and for the workflows that rely on it."""

import base64
import contextlib
import datetime as dt
import functools
import importlib.util
import io
import itertools
import json
import os
import re
import runpy
import shutil
import subprocess
import sys
import tempfile
import unittest
import urllib.error
from functools import partial
from pathlib import Path, PurePosixPath
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / 'scripts' / 'ci_scope.py'
SPEC = importlib.util.spec_from_file_location('ci_scope', SCRIPT)
ci_scope = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(ci_scope)
WORKFLOWS = ROOT / '.github' / 'workflows'
UNGATED = {'lint.yml'}  # Runs for every change, documentation included.
# A Git hook's GIT_DIR or GIT_INDEX_FILE would point the scratch repository's
# commands at the real one.
CLEAN = {key: value for key, value in os.environ.items() if not key.startswith('GIT_')}
OVERRIDE = re.compile(r'^    if:.*(always|cancelled)\(\)', re.MULTILINE)
GATE = re.compile(
    r"^    if: needs\.scope\.outputs\.(build|package) == 'true'"
    r"( && needs\.scope\.outputs\.full == 'true'| && !contains\(needs\.scope\.outputs\.passed, '[a-z0-9]+'\))?$",
    re.MULTILINE,
)
# The AU SDK is also needed by a portable PFFFT run. Both outputs
# stay false on drafts (test_au_pffft_scope).
AU_GATE = re.compile(
    r"^    if: >-\n      needs\.scope\.outputs\.build == 'true' &&\n"
    r"      \(needs\.scope\.outputs\.full == 'true' \|\| needs\.scope\.outputs\.pffft == 'true'\)$",
    re.MULTILINE,
)
# REL-44: this manual measurement consumes the source prepared by scope.
RESPONSIVENESS_GATE = re.compile(
    r"^    if: >-\n      github\.event_name == 'workflow_dispatch' && needs\.scope\.outputs\.package == 'true' &&\n"
    r"      \(startsWith\(github\.ref, 'refs/tags/v'\) \|\| inputs\.responsiveness\)$",
    re.MULTILINE,
)
# What gates a job to every platform (CI-54): a draft pull request skips it.
MANUAL_ONLY = re.compile(r"^    if: >-\n      github\.event_name == 'workflow_dispatch' && ", re.MULTILINE)
FULL_GATE = re.compile(r"^    if: .*needs\.scope\.outputs\.full == 'true'$", re.MULTILINE)
SCOPED_MATRIX = re.compile(
    r'^        include: \$\{\{ fromJSON\(needs\.scope\.outputs\.([a-z0-9]+)\) \}\}$', re.MULTILINE
)
# Advisory jobs, which only warn, also leave out pull requests (CI-49). Only
# the jobs listed here may: a required job that skipped pull requests would
# still pass every other check here.
ADVISORY = {('lv2.yml', 'upstream-lilv')}
ADVISORY_GATE = re.compile(
    r"^    if: needs\.scope\.outputs\.build == 'true' && github\.event_name != 'pull_request'$",
    re.MULTILINE,
)
# Jobs kept for runs started by hand (the overnight full CI and the release
# tags start them so) and the weekly schedule: never pull requests or pushes
# to main (HOST-23, jrp 15 December 2026).
BY_HAND = {('lv2.yml', 'jalv'), ('vst3.yml', 'carla')}
BY_HAND_GATE = re.compile(
    r"^    if: >-\n      needs\.scope\.outputs\.build == 'true' &&\n"
    r"      \(github\.event_name == 'workflow_dispatch' \|\| github\.event_name == 'schedule'\)$",
    re.MULTILINE,
)

# The overnight full CI's own jobs (CI-108..CI-111, jrp 15 December 2026):
# only when a run started by hand asks for them with the overnight input, as
# scripts/nightly.py does; never for pull requests, pushes to main, release
# tags or the weekly runs.
OVERNIGHT = {
    ('regression.yml', 'soak'),
    ('regression.yml', 'next-compilers'),
    ('fuzz.yml', 'overnight'),
    ('release.yml', 'clean-machines'),
    ('release.yml', 'smoke-rehearsal'),
}
OVERNIGHT_GATE = re.compile(
    r"^    if: needs\.scope\.outputs\.build == 'true' && "
    r"github\.event_name == 'workflow_dispatch' && inputs\.overnight$",
    re.MULTILINE,
)


LOGO = 'images/VST_Compatible_Logo_Steinberg.png'


def jobs(text):
    """Top-level job names and their text, from a workflow file."""
    body = text.split('\njobs:\n', 1)[1]
    parts = re.split(r'^  ([A-Za-z0-9_-]+):\n', body, flags=re.MULTILINE)
    return dict(zip(parts[1::2], parts[2::2]))


class Classification(unittest.TestCase):
    def setUp(self):
        # What a changed guide holds, before and after the change; None
        # stands for a page that cannot be read.
        self.guides = {}
        patcher = mock.patch.object(ci_scope, 'versions', self.guides.get)
        patcher.start()
        self.addCleanup(patcher.stop)
        # The image files other guides show: the VST logo, as on every page
        # that names VST (CI-84).
        patcher = mock.patch.object(ci_scope, 'other_guides_images', return_value={LOGO})
        patcher.start()
        self.addCleanup(patcher.stop)

    def test_kinds(self):
        cases = {
            'docs/develop/testing.md': 'documentation',
            'docs/use/images/host.png': 'packaged',
            'docs/use/presets.md': 'packaged',
            'docs/benchmarks/2026-10-18-m5-max.csv': 'documentation',
            'tests/native/benchmarks/kernels.cpp': 'code',
            'tests/native/benchmarks/callback_scenarios.sh': 'code',
            'TODO.md': 'documentation',
            'CHANGELOG.md': 'documentation',
            'tests/fuzz/README.md': 'documentation',
            '.github/pull_request_template.md': 'documentation',
            'README.md': 'code',
            'docs/use/first-filter.md': 'code',
            'docs/historical/convolver-4.4/index.html': 'code',
            'docs/review-2026-10/archive-documentation.json': 'code',
            # The files kept from releases, Markdown included, and their checks (CI-42).
            'tests/upgrade/0.13.2/package/presets/README.md': 'upgrade',
            'tests/upgrade/0.13.2/expected/echo-44100-mono.wav': 'upgrade',
            'tests/upgrade/objects/aa/0123456789abcdef': 'upgrade',
            'tests/upgrade/README.md': 'upgrade',
            'tests/upgrade/run_upgrade.py': 'upgrade',
            'tests/upgrade/store.py': 'upgrade',
            'tests/upgrade/vst3_render.cpp': 'upgrade',
            # The headless Ardour test (HOST-9); the fixtures it imports are
            # code (below).
            'tests/plugins/ardour_tests.py': 'ardour',
            'tests/plugins/ardour_session.lua': 'ardour',
            # The newest Ardour's build for it (HOST-25).
            'tests/plugins/ardour_build.py': 'ardour',
            '.github/actions/ardour/action.yml': 'ardour',
            # The REAPER script jrp runs by hand, and its tests (HOST-11).
            'scripts/reaper_check.py': 'manual',
            'tests/reaper_check_tests.py': 'manual',
            # The maintenance scripts jrp runs by hand, and their tests (CI-56).
            'scripts/maintenance/delete_merged_branches.py': 'manual',
            'scripts/maintenance/workspace.sh': 'manual',
            'tests/maintenance_tests.py': 'manual',
            # The host doctor jrp runs before a host test, and its tests (HOST-14).
            'scripts/maintenance/host_doctor.py': 'manual',
            'tests/host_doctor_tests.py': 'manual',
            # The signing-secrets script jrp runs by hand, and its tests (REL-25).
            'scripts/maintenance/signing_secrets.py': 'manual',
            'tests/signing_secrets_tests.py': 'manual',
            # The record checks and the fragment folder, and the version
            # helper (DOC-20).
            'scripts/check_repository.py': 'records',
            'scripts/fold_changes.py': 'records',
            'tests/documentation_links_tests.py': 'records',
            'scripts/version_source.py': 'versioning',
            'tests/versioning_tests.py': 'versioning',
            'changes/DOC-20.md': 'documentation',
            'portable/third_party/ooura/README.md': 'packaged',
            'portable/engine.cpp': 'code',
            'COPYING': 'code',
            'VERSION': 'code',
            '.github/workflows/lint.yml': 'workflow:lint',
            '.github/workflows/regression.yml': 'workflow:regression',
            '.github/actions/use-every-cpu/action.yml': 'code',
            'scripts/ci_scope.py': 'code',
            'docsearch.txt': 'code',
            'plugins/au/effect.hpp': 'format:au',
            'plugins/au/README.md': 'documentation',
            'tests/au/harness_test.cpp': 'format:au',
            'plugins/vst3/CMakeLists.txt': 'format:vst3',
            'tests/vst3/preset_format_tests.cpp': 'format:vst3',
            'tests/vst3/fft_symbols.py': 'code',
            'plugins/lv2/plugin.cpp': 'format:lv2',
            'plugins/editor/mac/diagnostic_view.mm': 'format:editor',
            'plugins/editor/mac/view_layout.h': 'format:editor',
            # The Linux window is the VST3 workflow's alone (PLUG-112).
            'plugins/window/program.cpp': 'format:window',
            'plugins/window/qt6/main.cpp': 'format:window',
            'plugins/window/CMakeLists.txt': 'format:window',
            'tests/window/faces_test.py': 'format:window',
            # Only the macOS window is the VST3 and Audio Unit builds' alone.
            'plugins/editor/windows/view.cpp': 'code',
            'plugins/identities.json': 'code',
            'plugins/audio_guard.hpp': 'code',
            'tests/plugins/fixtures.py': 'code',
            'tests/auxiliary.py': 'code',
            # Release files only the candidates use (CI-34), and the few others use too.
            'scripts/release/candidate.py': 'release',
            'tests/release/package_smoke.py': 'release',
            'packaging/macos/Distribution.xml': 'release',
            'packaging/windows/installer.nsi': 'release',
            'packaging/trademarks/README.md': 'documentation',
            'scripts/release/resolve.py': 'code',
            'scripts/release/contract.py': 'code',
            'packaging/release-policy.json': 'code',
            'packaging/trademarks/vst.json': 'code',
            '.github/workflows/release.yml': 'workflow:release',
        }
        for path, kind in cases.items():
            with self.subTest(path=path):
                self.assertEqual(ci_scope.classify(path), kind)

    def test_decisions(self):
        self.assertEqual(ci_scope.decide(['TODO.md', 'docs/develop/build.md']), {'build': False, 'package': False})
        self.guides['docs/use/presets.md'] = ['<!-- executable-example -->\n']
        self.assertEqual(ci_scope.decide(['TODO.md', 'docs/use/presets.md']), {'build': False, 'package': True})
        # Ordinary code builds the candidates only on main or by hand (CI-34).
        self.assertEqual(ci_scope.decide(['TODO.md', 'portable/engine.cpp']), {'build': True, 'package': False})
        self.assertEqual(ci_scope.decide(['portable/engine.cpp', 'cmake/X.cmake']), {'build': True, 'package': True})
        self.assertEqual(ci_scope.decide(['scripts/release/candidate.py']), {'build': False, 'package': True})
        self.assertEqual(ci_scope.decide(['packaging/trademarks/README.md']), {'build': False, 'package': False})
        # An empty list is unusual (a merge that changes nothing); test everything.
        self.assertEqual(ci_scope.decide([]), {'build': True, 'package': True})
        self.assertEqual(ci_scope.decide([], 'release'), {'build': True, 'package': True})

    def test_first_use_pages(self):
        """A page whose marked commands examples.first_use runs builds
        everything only when those commands change (CI-35)."""
        block = '<!-- first-use-example -->\n```sh\n./build/convolver --filter {} --output out.wav\n```\n'
        before = '# Convolver\n\n' + block.format('a.cfg')
        self.guides['README.md'] = [before.replace('# Convolver', '# Convolver\n\nDownload it.'), before]
        self.assertEqual(ci_scope.decide(['README.md']), {'build': False, 'package': False})
        self.guides['README.md'] = [before.replace('a.cfg', 'b.cfg'), before]
        self.assertEqual(ci_scope.decide(['README.md']), {'build': True, 'package': False})
        # A new or removed page, or one that cannot be read, counts as changed.
        self.guides['README.md'] = [before]
        self.assertEqual(ci_scope.decide(['README.md']), {'build': True, 'package': False})
        self.guides['README.md'] = None
        self.assertEqual(ci_scope.decide(['README.md']), {'build': True, 'package': False})
        # The packaged first-filter guide stays a packaged page when only its prose changes.
        self.guides['docs/use/first-filter.md'] = [before + 'More.\n', before]
        self.assertEqual(ci_scope.page_kind('docs/use/first-filter.md'), 'packaged')
        self.assertEqual(ci_scope.decide(['docs/use/first-filter.md']), {'build': False, 'package': False})
        # The other pages tests read still always run everything.
        self.assertEqual(ci_scope.page_kind('docs/review-2026-10/archive-documentation.json'), 'code')

    def test_first_use_marker_matches_the_test(self):
        """COMMANDED and the marker are the ones examples.first_use reads."""
        fixtures = (ROOT / 'tests/plugins/fixtures.py').read_text(encoding='utf-8')
        block = re.search(r'^DOCUMENTED = \((.*?)\)$', fixtures, re.MULTILINE | re.DOTALL).group(1)
        self.assertEqual(tuple(re.findall(r"REPOSITORY / '([^']+)'", block)), ci_scope.COMMANDED)
        marker = re.search(r"^MARKER = '([^']+)'$", fixtures, re.MULTILINE).group(1)
        # The block pattern documented_commands() puts after re.escape(MARKER).
        block = re.search(r"re\.escape\(MARKER\) \+ r'([^']+)'", fixtures).group(1)
        self.assertEqual(ci_scope.FIRST_USE.pattern, marker + block)
        for page in ci_scope.COMMANDED:
            with self.subTest(page=page):
                self.assertTrue(ci_scope.FIRST_USE.findall((ROOT / page).read_text(encoding='utf-8')))

    def test_format_decisions(self):
        def runs(paths):
            # The candidate workflow reads package; the others read build.
            return {
                workflow
                for workflow in ci_scope.WORKFLOWS
                if ci_scope.decide(paths, workflow)['package' if workflow == 'release' else 'build']
            }

        everything = set(ci_scope.WORKFLOWS)
        builds = everything - {'release'}
        # Code the fuzz targets are not built from skips them too (CI-34).
        unfuzzed = everything - {'fuzz'}
        others = builds - {'fuzz'}
        # A format's own code runs its workflows; the candidates, which package
        # the VST3 plug-in, the Audio Unit and LV2, build for it only on main or
        # by hand (CI-34).
        self.assertEqual(runs(['plugins/au/effect.hpp', 'tests/au/harness_test.cpp', 'TODO.md']), {'au'})
        self.assertEqual(runs(['plugins/lv2/plugin.cpp']), {'lv2'})
        self.assertEqual(runs(['plugins/vst3/processor.cpp']), {'vst3'})
        self.assertEqual(runs(['plugins/au/effect.hpp', 'plugins/lv2/plugin.cpp']), {'au', 'lv2'})
        # What a format puts into its bundle builds the candidates too.
        self.assertEqual(runs(['plugins/au/Info.plist.in']), {'au', 'release'})
        self.assertEqual(runs(['plugins/vst3/CMakeLists.txt']), {'vst3', 'release'})
        self.assertEqual(runs(['plugins/lv2/CMakeLists.txt']), {'lv2', 'release'})
        self.assertEqual(runs(['plugins/lv2/generate_ttl.py']), {'lv2', 'release'})
        # The macOS window, which both the VST3 plug-in and the Audio Unit show
        # (CI-26), and which the candidates package.
        self.assertEqual(runs(['plugins/editor/mac/setting_rows.mm']), {'vst3', 'au', 'release'})
        self.assertEqual(
            runs(['plugins/editor/mac/setting_rows.mm', 'tests/au/editor_tests.mm']), {'vst3', 'au', 'release'}
        )
        # The Linux window (VST3-13): the VST3 workflow builds it, and the
        # candidates, whose Linux package carries its programs and tests
        # them with Ubuntu 22.04's Qt 6 and GTK 4.
        self.assertEqual(runs(['plugins/window/program.cpp', 'tests/window/window_tests.cpp']), {'vst3', 'release'})
        self.assertEqual(runs(['plugins/window/CMakeLists.txt', 'plugins/window/qt6/main.cpp']), {'vst3', 'release'})
        self.assertEqual(runs(['tests/window/faces_test.py']), {'vst3', 'release'})
        self.assertEqual(runs(['plugins/vst3/editor_linux.cpp']), {'vst3'})
        self.assertEqual(runs(['plugins/window/holder.cpp', 'plugins/lv2/plugin.cpp']), {'vst3', 'lv2', 'release'})
        self.assertEqual(
            runs(['plugins/window/holder.cpp', 'portable/host.cpp']), runs(['portable/host.cpp']) | {'release'}
        )
        # ROBUST-18: the preset reader's target is built from the identities
        # and the host code, so those run the fuzz targets too.
        self.assertEqual(runs(['plugins/editor/mac/setting_rows.mm', 'plugins/identities.json']), everything)
        self.assertEqual(runs(['plugins/editor/mac/setting_rows.mm', 'portable/host.cpp']), everything)
        self.assertEqual(runs(['plugins/editor/mac/setting_rows.mm', 'portable/filter_file.cpp']), unfuzzed)
        self.assertEqual(runs(['plugins/editor/mac/setting_rows.mm', 'portable/state.cpp']), everything)
        self.assertEqual(runs(['plugins/au/effect.hpp', 'docs/use/plugins.md']), {'au', 'release'})
        self.guides['docs/use/plugins.md'] = ['Prose only.\n', 'Changed prose.\n']
        self.assertEqual(runs(['plugins/au/effect.hpp', 'docs/use/plugins.md']), {'au'})
        self.assertEqual(runs(['.github/workflows/fuzz.yml']), {'fuzz'})
        self.assertEqual(runs(['.github/workflows/release.yml']), {'release'})
        self.assertEqual(runs(['.github/workflows/lint.yml']), set())
        self.assertEqual(runs(['plugins/au/effect.hpp', 'portable/engine.cpp']), builds)
        self.assertEqual(runs(['plugins/au/effect.hpp', 'tests/plugins/harness.hpp']), others)
        self.assertEqual(runs(['tests/vst3/fft_symbols.py']), others)
        self.assertEqual(runs(['tests/vst3/fft_symbols.py', '.github/workflows/fuzz.yml']), builds)
        # Release files: only the candidates, unless other workflows use them too.
        self.assertEqual(runs(['scripts/release/candidate.py', 'tests/release/package_smoke.py']), {'release'})
        self.assertEqual(runs(['packaging/macos/Distribution.xml', 'TODO.md']), {'release'})
        self.assertEqual(runs(['scripts/release/resolve.py']), unfuzzed)
        self.assertEqual(runs(['packaging/release-policy.json']), unfuzzed)
        self.assertEqual(runs(['scripts/release/candidate.py', 'plugins/au/effect.hpp']), {'au', 'release'})
        # The files kept from releases run the native, VST3, LV2 and Audio
        # Unit workflows, whose upgrade.cli, vst3.upgrade, lv2.upgrade and
        # Audio Unit state check read them (CI-42, COMPAT-1).
        upgrade = {'regression', 'vst3', 'lv2', 'au'}
        self.assertEqual(runs(['tests/upgrade/0.13.2/expected/echo-44100-mono.wav']), upgrade)
        self.assertEqual(runs(['tests/upgrade/0.14.0/manifest.json', 'tests/upgrade/README.md', 'TODO.md']), upgrade)
        self.assertEqual(runs(['tests/upgrade/run_upgrade.py', 'tests/upgrade/vst3_render.cpp']), upgrade)
        self.assertEqual(runs(['tests/upgrade/run_upgrade.py', 'plugins/au/effect.hpp']), upgrade)
        self.assertEqual(runs(['tests/upgrade/run_upgrade.py', 'plugins/lv2/plugin.cpp']), upgrade)
        self.assertEqual(runs(['tests/upgrade/run_upgrade.py', 'portable/engine.cpp']), builds)
        self.assertEqual(runs(['tests/upgrade/run_upgrade.py', 'cmake/X.cmake']), everything)
        # The headless Ardour test runs only where it runs: the VST3 and LV2
        # workflows (HOST-9).
        ardour = {'vst3', 'lv2'}
        self.assertEqual(runs(['tests/plugins/ardour_tests.py', 'tests/plugins/ardour_reopen.lua']), ardour)
        self.assertEqual(runs(['tests/plugins/ardour_session.lua', 'plugins/au/effect.hpp']), ardour | {'au'})
        self.assertEqual(runs(['tests/plugins/ardour_tests.py', 'tests/plugins/harness.hpp']), others)
        # The REAPER script and its tests run only in lint's pre-commit (HOST-11).
        self.assertEqual(runs(['scripts/reaper_check.py', 'tests/reaper_check_tests.py', 'TODO.md']), set())
        self.assertEqual(runs(['scripts/reaper_check.py', 'plugins/au/effect.hpp']), {'au'})
        self.assertEqual(ci_scope.decide(['plugins/au/effect.hpp'], 'release'), {'build': False, 'package': False})
        self.assertEqual(ci_scope.decide(['plugins/lv2/plugin.cpp'], 'release'), {'build': False, 'package': False})
        self.assertEqual(ci_scope.decide(['cmake/X.cmake'], 'release'), {'build': True, 'package': True})
        # Without a workflow name, build says whether any workflow but the candidates builds.
        self.assertEqual(ci_scope.decide(['plugins/au/effect.hpp']), {'build': True, 'package': False})
        self.assertEqual(ci_scope.decide(['.github/workflows/lint.yml']), {'build': False, 'package': False})

    def test_candidates(self):
        """What the packages are built from or hold builds the candidates on a
        pull request; other code does not (CI-34)."""
        build = (
            'CMakeLists.txt',
            'cmake/ConvolverPluginPackaging.cmake',
            'cmake/FindConvolverFFTW.cmake',
            'VERSION',
            'COPYING',
            'examples/first-use/stereo/filter.wav',
            'examples/plugin-presets/stereo.vstpreset',
            'portable/third_party/ooura/fftsg.c',
            'plugins/identities.json',
            'plugins/editor/mac/view_layout.h',
            'plugins/vst3/NOTICE.txt.in',
            'plugins/au/GPL-3.0.txt',
            'tests/plugins/fixtures.py',
            'scripts/trademarks.py',
            'tests/au/bundle_tests.py',
            'tests/vst3/package_probe.cpp',
            '.gitattributes',
            '.github/actions/newest-compiler/action.yml',
            'scripts/release/candidate.py',
            'scripts/release/resolve.py',
            'tests/release/macos_installer.py',
            'packaging/release-policy.json',
            'packaging/trademarks/vst.json',
            '.github/workflows/release.yml',
            'docs/use/images/host.png',
            'examples/plugin-presets/README.md',
        )
        skip = (
            'portable/engine.cpp',
            'portable/host.cpp',
            'include/convolver/engine.hpp',
            'plugins/vst3/processor.cpp',
            'plugins/vst3/editor.mm',
            'plugins/au/effect.cpp',
            'plugins/lv2/plugin.cpp',
            'tests/consumer/CMakeLists.txt',
            'tests/native/engine_tests.cpp',
            'tests/plugins/harness.hpp',
            '.github/workflows/vst3.yml',
            '.github/actions/use-every-cpu/action.yml',
            'CMakePresets.json',
            'TODO.md',
            'docs/develop/testing.md',
            # Markdown that nothing packages is documentation, wherever it is.
            'packaging/trademarks/README.md',
            'examples/host-audio/README.md',
        )
        for path in build:
            with self.subTest(path=path):
                self.assertTrue(ci_scope.candidates([path]))
        for path in skip:
            with self.subTest(path=path):
                self.assertFalse(ci_scope.candidates([path]))

    def test_publishing_files_build_no_candidates(self):
        """CI-62: the release evidence and the script that prepares a release
        run publish.yml's dry run and lint only, and the script's tests lint
        only, as candidate.py reads none of them; a change beside them that
        the packages use still builds."""
        for path in (
            'packaging/evidence/1.0.0.json',
            'scripts/release/prepare_release.py',
            'tests/release/prepare_release_tests.py',
        ):
            with self.subTest(path=path):
                self.assertFalse(ci_scope.candidates([path]))
                self.assertEqual(ci_scope.needed([path]), set())
        self.assertTrue(ci_scope.candidates(['scripts/release/prepare_release.py', 'scripts/release/candidate.py']))
        # publish.yml's dry run reads the evidence and runs the script, lint's
        # pre-commit runs the tests, and candidate.py reads none of them.
        workflow = (ROOT / '.github/workflows/publish.yml').read_text(encoding='utf-8')
        hooks = (ROOT / '.pre-commit-config.yaml').read_text(encoding='utf-8')
        packaging = (ROOT / 'scripts/release/candidate.py').read_text(encoding='utf-8')
        self.assertIn('- packaging/evidence/**', workflow)
        self.assertIn('- scripts/release/prepare_release.py', workflow)
        self.assertIn('entry: python tests/release/prepare_release_tests.py', hooks)
        for name in ('packaging/evidence', 'prepare_release'):
            self.assertNotIn(name, packaging)

    def test_fuzz_targets(self):
        """A pull request runs the fuzz targets only when it changes what they
        are built from, or the fuzz workflow (CI-34)."""
        fuzz = (
            'tests/fuzz/fuzz_config_text.cpp',
            'tests/fuzz/replay_main.cpp',
            'tests/fuzz/seeds/host_state/identity',
            'tests/fuzz/regressions/ir_file/sample-rate-out-of-range.wav',
            'tests/fuzz/scheduler_tests.py',
            'scripts/fuzz_campaigns.sh',
            'scripts/ci_scope.py',
            '.github/actions/use-every-cpu/action.yml',
            '.github/actions/newest-compiler/action.yml',
            '.github/workflows/fuzz.yml',
            'CMakeLists.txt',
            'cmake/FindConvolverSndFile.cmake',
            'portable/config_parse.cpp',
            'portable/sound_files.hpp',
            'portable/io.cpp',
            'portable/state.cpp',
            'portable/engine.cpp',
            'portable/kernels.inc',
            'include/convolver/host.hpp',
            'portable/host.cpp',  # Brought in by the preset reader (ROBUST-18).
            'portable/presets.cpp',
            'portable/host_report_text.cpp',
        )
        skip = (
            'tests/fuzz/README.md',  # Documentation.
            'portable/filter_file.cpp',
            'portable/gain_rules.cpp',
            'portable/host_report.cpp',
            'portable/host_report_codec.cpp',
            'portable/main.cpp',
            'portable/inspection.cpp',
            'portable/fft_ooura.cpp',  # Not the runner's FFT backend.
            'portable/third_party/ooura/fftsg.cpp',
            'include/convolver/inspection.hpp',
            'tests/native/engine_tests.cpp',
            'tests/plugins/harness.hpp',
            'tests/compatibility/README.md',
            'historical/Common/foo.cpp',
            'scripts/release/resolve.py',
            'plugins/vst3/processor.cpp',
            '.github/workflows/regression.yml',
            'CMakePresets.json',
            'VERSION',
            'TODO.md',
        )
        for path in fuzz:
            with self.subTest(path=path):
                self.assertIn('fuzz', ci_scope.needed([path]))
                self.assertTrue(ci_scope.decide([path], 'fuzz')['build'])
        for path in skip:
            with self.subTest(path=path):
                self.assertNotIn('fuzz', ci_scope.needed([path]))
                self.assertFalse(ci_scope.decide([path], 'fuzz')['build'])
        # One fuzzed file among others runs them; nothing listed, or no list, runs everything.
        self.assertIn('fuzz', ci_scope.needed(['portable/filter_file.cpp', 'TODO.md', 'portable/state.cpp']))
        self.assertIn('fuzz', ci_scope.needed(['plugins/lv2/plugin.cpp', '.github/workflows/fuzz.yml']))
        self.assertEqual(ci_scope.needed([]), set(ci_scope.WORKFLOWS))
        # Other code still runs every other workflow.
        self.assertEqual(ci_scope.needed(['portable/filter_file.cpp']), set(ci_scope.WORKFLOWS) - {'fuzz', 'release'})

    def test_fuzzed_entries_exist_and_hold_their_includes(self):
        """Every FUZZED entry exists, and the sources it lists include no
        repository header it leaves out. The fuzz workflow checks the rest,
        the files the linker brings in, from the targets themselves."""
        include = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.MULTILINE)
        for entry in ci_scope.FUZZED:
            with self.subTest(entry=entry):
                self.assertTrue((ROOT / entry).exists())
        for source, text in tracked():
            if not ci_scope.matches(source, ci_scope.FUZZED) or not source.endswith(('.cpp', '.hpp', '.inc', '.h')):
                continue
            for name in include.findall(text):
                for base in (ROOT / source).parent, ROOT / 'portable', ROOT / 'include':
                    header = (base / name).resolve()
                    if header.is_file():
                        relative = header.relative_to(ROOT).as_posix()
                        with self.subTest(source=source, header=relative):
                            self.assertTrue(ci_scope.matches(relative, ci_scope.FUZZED))
                        break

    def test_only_an_image_change_needs_the_other_guides(self):
        page = 'docs/use/install.md'
        image = '![window](images/window.png)'
        self.guides[page] = [image, 'More prose. ' + image]
        self.assertFalse(ci_scope.guide_needs_candidates(page))
        ci_scope.other_guides_images.assert_not_called()

        self.guides[page] = [image, 'No image.']
        self.assertTrue(ci_scope.guide_needs_candidates(page))
        ci_scope.other_guides_images.assert_called_once_with(page)

    def test_guides(self):
        """A guide in docs/use/ builds the candidates only when the change
        alters a command they run, or an image file no other guide shows
        (CI-34, CI-81, CI-84)."""
        page = 'docs/use/install.md'
        example = '<!-- executable-example -->\n```sh\n./bin/convolver --compare a.wav b.wav\n```\n'
        refused = (
            '<!-- refused-example -->\n```sh\n./bin/convolver --filter f --input i --output o\n```\n'
            '\nIt prints:\n\n```text\nconvolver: refused\n```\n'
        )
        image = 'Prose with ![a logo](images/logo.png).\n'
        cases = [
            (['Prose.\n', 'Changed prose.\n'], False),
            (['Prose.\n'], False),  # Added or deleted.
            (['<!-- executable-example -->\n```sh\nconvolver\n```\n', 'Prose.\n'], True),  # Removed.
            (['Prose.\n', '<!-- refused-example -->\n'], True),  # Added.
            ([image], True),  # Only packaging checks images.
            (['<img src="images/logo.png" alt="">\n', 'Prose.\n'], True),
            (None, True),  # Cannot be read: build them.
            # CI-81: prose around unchanged examples and images builds nothing.
            (['Intro.\n\n' + example + image, 'Introduction.\n\n' + example + image], False),
            (['Intro.\n\n' + refused, 'Introduction.\n\n' + refused], False),
            ([image.replace('a logo', 'the logo'), image], False),  # Alt text is not checked.
            ([example.replace('b.wav', 'c.wav'), example], True),  # A changed command.
            ([refused.replace('refused\n```', 'refuses\n```'), refused], True),  # A changed quoted message.
            ([refused.replace('refused-', 'executable-'), refused], True),  # Now expected to work.
            ([image.replace('logo.png', 'mark.png'), image], True),  # Another image file.
            # CI-114: another way of writing the same address, as package_docs reads them.
            ([image.replace('(images/logo.png)', '( <images/logo.png> "A title")'), image], False),
            (['<img src="images/it\'s.png">\n', '<img src="images/its.png">\n'], True),  # Cut at no other quote.
            (['<img src="images/it\'s.png">\n', '<img src="images/it\'d.png">\n'], True),
            ([example + example, example], True),  # One example more.
            (['<!-- executable-example -->\nNo block.\n', '<!-- executable-example -->\n'], False),
            (['<!-- executable-example -->\nNo block.\n', 'No block.\n'], True),  # A marker removed.
            # CI-84: an image another guide already shows is packaged and
            # checked there, so a new page or a new logo builds nothing.
            ([f'Prose.\n\n<img src="{LOGO}" alt="VST Compatible logo">\n'], False),  # A new page.
            ([f'Prose.\n\n<img src="{LOGO}" alt="">\n', 'Prose.\n'], False),  # The logo added.
            ([f'![logo]({LOGO})\n' + image, f'![logo]({LOGO})\n'], True),  # And a file of its own.
            ([example + f'![logo]({LOGO})\n'], True),  # A new page with a command.
            (['<img alt="no source">\n', 'Prose.\n'], True),  # An image the check cannot read.
            (['<img alt="no source">\nMore.\n', '<img alt="no source">\n'], False),  # Unchanged.
            (['<img alt="no source">\n'], True),  # A new page with an image the check cannot read.
        ]
        for texts, build in cases:
            with self.subTest(texts=texts):
                self.guides[page] = texts
                self.assertEqual(ci_scope.candidates([page]), build)
                self.assertEqual(ci_scope.decide([page, 'TODO.md'], 'release')['package'], build)
        # Pages outside docs/use/ and images build them whatever they hold.
        self.guides['examples/plugin-presets/README.md'] = ['Prose.\n']
        self.assertTrue(ci_scope.candidates(['examples/plugin-presets/README.md']))
        self.assertTrue(ci_scope.candidates(['docs/use/images/host.png']))
        # Only docs/use/*.md are guides; Markdown in a subfolder is packaged
        # as it is (install(DIRECTORY docs/use/images/)), so it builds them.
        self.guides['docs/use/images/notes.md'] = ['Prose.\n']
        self.assertTrue(ci_scope.candidates(['docs/use/images/notes.md']))

    def test_portable_code(self):
        """CI-84: which changes leave a ready pull request on Linux and the
        Apple silicon VST3 job, and which run every platform."""
        portable = [
            ['portable/engine.cpp'],
            ['include/convolver/engine.hpp', 'tests/native/engine_tests.cpp'],
            ['plugins/vst3/processor.cpp', 'tests/vst3/adapter_tests.cpp'],
            ['plugins/lv2/plugin.cpp', 'tests/lv2/plugin_tests.py'],
            ['tests/plugins/ardour_tests.py'],
            ['portable/host.cpp', 'TODO.md', 'docs/develop/ci.md', 'scripts/reaper_check.py'],
            # The Linux window (PLUG-112), its build file included: the
            # Linux jobs alone build any of it.
            ['plugins/window/program.cpp', 'plugins/window/qt6/main.cpp', 'tests/window/faces_test.py'],
            ['plugins/window/CMakeLists.txt', 'plugins/vst3/editor_linux.cpp', 'tests/vst3/x11_host.cpp'],
        ]
        everywhere = [
            ['portable/audio_toolbox.cpp'],  # macOS alone builds it.
            ['portable/file_stamp.cpp'],
            ['portable/fft_accelerate.cpp'],
            ['tests/native/audio_toolbox_tests.cpp'],
            ['plugins/vst3/editor_win.cpp'],  # Windows alone.
            ['tests/vst3/editor_tests.mm'],
            ['tests/vst3/vsthost.ps1'],
            ['tests/vst3/view_host.hpp'],  # Only the macOS and Windows window tests.
            ['tests/native/editor_log.hpp'],  # Set apart for Windows, and in its window test.
            ['plugins/au/effect.cpp'],
            ['plugins/editor/mac/view.mm'],
            ['CMakeLists.txt'],  # The build configuration.
            ['tests/native/CMakeLists.txt'],
            ['cmake/ConvolverPluginPackaging.cmake'],
            ['.github/workflows/vst3.yml'],  # CI.
            ['.github/actions/newest-compiler/action.yml'],
            ['scripts/ci_scope.py'],
            ['portable/third_party/pffft/pffft.c'],  # Shipped and packaged.
            ['tests/plugins/fixtures.py'],
            ['plugins/vst3/moduleinfo_reader.cpp'],
            ['plugins/vst3/install_probe.cpp'],
            ['tests/vst3/fft_symbols.py'],  # The LV2 tests run it too.
            ['tests/upgrade/README.md'],  # Files kept from releases.
            ['scripts/release/candidate.py'],
            ['portable/engine.cpp', 'portable/audio_toolbox.cpp'],
        ]
        for paths in portable:
            with self.subTest(paths=paths):
                self.assertTrue(ci_scope.light(paths))
        for paths in everywhere:
            with self.subTest(paths=paths):
                self.assertFalse(ci_scope.light(paths))
        self.assertFalse(ci_scope.light([]))  # Nothing listed: everything runs.
        # The Linux window's files build the candidates, of which the Linux
        # one alone packages them (VST3-13): still the Linux jobs alone.
        window = ['plugins/window/qt6/main.cpp', 'tests/window/faces_test.py']
        self.assertTrue(ci_scope.candidates(window) and ci_scope.light(window))
        self.assertFalse(ci_scope.light([*window, 'tests/plugins/fixtures.py']))

    def test_files_one_platform_builds_are_listed(self):
        """A file in PORTABLE named for one platform, or for code only one
        builds, must count as platform-specific (CI-84)."""
        named = re.compile(r'(^|[_-])(win|win32|windows|mac|macos|apple)([_.-]|$)|accelerate|audio_toolbox|vdsp')
        tracked = subprocess.run(
            ['git', 'ls-files', *ci_scope.PORTABLE], cwd=ROOT, env=CLEAN, check=True, capture_output=True, text=True
        ).stdout.splitlines()
        for path in tracked:
            if path.startswith('tests/fuzz/seeds/') or not named.search(PurePosixPath(path).name.lower()):
                continue
            with self.subTest(path=path):
                self.assertTrue(ci_scope.platform(path) or 'window_model' in path, path)

    def test_example_markers_match_the_packaged_check(self):
        """Every guide whose commands the candidates' documentation check runs
        is one the scope counts as marked, and some guides are."""
        spec = importlib.util.spec_from_file_location(
            'documentation_examples', ROOT / 'tests/release/documentation_examples.py'
        )
        examples = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(examples)
        texts = {page: page.read_text(encoding='utf-8') for page in sorted((ROOT / 'docs/use').glob('*.md'))}
        run = [page for page, text in texts.items() if examples.EXAMPLE.search(text)]
        self.assertTrue(run)
        for page in run:
            with self.subTest(page=page.name):
                self.assertRegex(texts[page], ci_scope.EXAMPLE)
                # CI-81: the scope compares what the check reads, block for block.
                read = [match.groups('') for match in examples.EXAMPLE.finditer(texts[page])]
                self.assertEqual(ci_scope.EXAMPLE_BLOCK.findall(texts[page]), read)

    def test_packaged_sources_build_the_candidates(self):
        """Every source file that only packaging builds or reads, and every
        file the release scripts read outside their folders, builds the
        candidates."""
        named = set()
        texts = [(ROOT / 'cmake/ConvolverPluginPackaging.cmake').read_text(encoding='utf-8')]
        # Blocks that only a CONVOLVER_PACKAGE_PLUGINS build configures.
        for cmake in sorted(ROOT.glob('plugins/*/CMakeLists.txt')):
            texts += re.findall(
                r'^if\([^\n]*CONVOLVER_PACKAGE_PLUGINS[^\n]*$(.*?)^endif\(\)',
                cmake.read_text(encoding='utf-8'),
                re.MULTILINE | re.DOTALL,
            )
        for text in texts:
            named |= set(re.findall(r'\$\{PROJECT_SOURCE_DIR\}/([^"\s)]+)', text))
        self.assertIn('COPYING', named)
        self.assertIn('tests/vst3/package_probe.cpp', named)
        for script in sorted([*ROOT.glob('scripts/release/*.py'), *ROOT.glob('tests/release/*.py')]):
            # What only publishing reads (CI-62) is no input of the candidates.
            if str(script.relative_to(ROOT)) in ci_scope.PUBLISH_ONLY:
                continue
            named |= set(re.findall(r"\bROOT / '([^']+)'", script.read_text(encoding='utf-8')))
        self.assertIn('tests/au/bundle_tests.py', named)
        # SOURCE_COMMIT is written into the source archive. The include
        # directory and the import path are not read whole; the files they
        # are used for are named one by one.
        for pattern in sorted(named - {'SOURCE_COMMIT', 'portable', 'scripts'}):
            path = pattern.replace('*', 'guide').replace('${release_test}', 'manifest')
            if (ROOT / path).is_dir():
                path = path.rstrip('/') + '/file'
            with self.subTest(path=path):
                self.assertTrue(ci_scope.candidates([path]))

    def test_documentation_the_build_tests_reads(self):
        """Pages that CTest entries read must never count as documentation only."""
        fixtures = (ROOT / 'tests/plugins/fixtures.py').read_text(encoding='utf-8')
        block = re.search(r'^DOCUMENTED = \((.*?)\)$', fixtures, re.MULTILINE | re.DOTALL).group(1)
        documented = re.findall(r"REPOSITORY / '([^']+)'", block)
        self.assertTrue(documented)
        regressions = (ROOT / 'tests/regression/documentation_regressions.py').read_text(encoding='utf-8')
        records = re.findall(r"^[A-Z]+ = Path\('([^']+)'\)", regressions, re.MULTILINE)
        self.assertEqual(len(records), 3)
        # The archive is a folder; any file in it counts.
        records = [r if r.endswith('.json') else r + '/index.html' for r in records]
        for path in documented + records:
            with self.subTest(path=path):
                self.assertEqual(ci_scope.classify(path), 'code')

    def test_packaged_documentation(self):
        packaging = (ROOT / 'cmake/ConvolverPluginPackaging.cmake').read_text(encoding='utf-8')
        installed = re.findall(r'\$\{PROJECT_SOURCE_DIR\}/([^"\s]+\.md)', packaging)
        self.assertIn('docs/use/*.md', installed)
        for pattern in installed:
            path = pattern.replace('*', 'guide')
            with self.subTest(path=path):
                self.assertNotEqual(ci_scope.classify(path), 'documentation')


class Workflows(unittest.TestCase):
    def test_pull_request_workflows_are_gated(self):
        """A workflow that builds on pull requests must start with the scope job,
        or limit itself with a paths filter, so documentation-only pull requests
        skip it. Every other job needs scope or a job that does."""
        for workflow in sorted(WORKFLOWS.glob('*.yml')):
            text = workflow.read_text(encoding='utf-8')
            trigger = re.search(r'^  pull_request:\n((?:    .*\n)*)', text, re.MULTILINE)
            if workflow.name in UNGATED or not trigger or 'paths' in trigger.group(1):
                continue
            with self.subTest(workflow=workflow.name):
                found = jobs(text)
                self.assertIn('scope', found)
                self.assertIn(workflow.stem, ci_scope.WORKFLOWS)
                self.assertIn(
                    f'python3 scripts/ci_scope.py --workflow {workflow.stem} --github-output "$GITHUB_OUTPUT"',
                    found['scope'],
                )
                self.assertIn('fetch-depth: 2', found['scope'])
                for name, body in found.items():
                    if name == 'scope':
                        continue
                    needs = re.search(r'^    needs: (\S+|\[[a-z0-9_, -]+\])$', body, re.MULTILINE)
                    self.assertIsNotNone(needs, f'{name} must need scope or another job')
                    if needs.group(1) == 'scope':
                        gate = (
                            ADVISORY_GATE
                            if (workflow.name, name) in ADVISORY
                            else BY_HAND_GATE
                            if (workflow.name, name) in BY_HAND
                            else OVERNIGHT_GATE
                            if (workflow.name, name) in OVERNIGHT
                            else AU_GATE
                            if (workflow.stem, name) == ('au', 'sdk')
                            else RESPONSIVENESS_GATE
                            if (workflow.stem, name) == ('release', 'responsiveness')
                            else GATE
                        )
                        self.assertRegex(body, gate, name)
                    # A job that runs despite a skipped dependency would undo the gate,
                    # unless it asks for the success of every job it needs besides
                    # scope, which is how a job gets past a skipped job further up
                    # its chain (such as check-signed in an unsigned release run).
                    if OVERRIDE.search(body):
                        needed = [job.strip() for job in needs.group(1).strip('[]').split(',')]
                        others = [job for job in needed if job != 'scope']
                        self.assertTrue(others, name)
                        for job in others:
                            self.assertIn(f"needs.{job}.result == 'success'", body, name)

    def test_host_checks_run_only_by_hand_and_on_schedule(self):
        """The headless Jalv and Carla jobs (HOST-23) never run for pull
        requests or pushes to main: only when started by hand, as the
        overnight full CI and the release tag runs start them, and weekly."""
        for workflow_name, job in sorted(BY_HAND):
            with self.subTest(workflow=workflow_name, job=job):
                body = jobs((WORKFLOWS / workflow_name).read_text(encoding='utf-8'))[job]
                guard = re.search(r'^    if: (?:>-\n      )?(.*(?:\n      .*)*)$', body, re.MULTILINE)
                self.assertIsNotNone(guard, job)
                condition = ' '.join(guard.group(1).split())
                self.assertTrue(
                    condition.endswith("(github.event_name == 'workflow_dispatch' || github.event_name == 'schedule')")
                    or condition == "github.event_name == 'workflow_dispatch' || github.event_name == 'schedule'",
                    condition,
                )

    def test_overnight_jobs_run_only_when_asked(self):
        """The overnight full CI's own jobs (CI-108..CI-111) run only when a
        run started by hand sets the overnight input, which each workflow
        declares as a boolean that is off unless set. The clean machines also
        run on a release tag's manual candidate run (REL-47), and on nothing
        else; the smoke test's rehearsal also runs when asked for by itself
        (HOST-31)."""
        for workflow_name, job in sorted(OVERNIGHT):
            with self.subTest(workflow=workflow_name, job=job):
                text = (WORKFLOWS / workflow_name).read_text(encoding='utf-8')
                body = jobs(text)[job]
                guard = re.search(r'^    if: (?:>-\n      )?(.*(?:\n      .*)*)$', body, re.MULTILINE)
                self.assertIsNotNone(guard, job)
                condition = ' '.join(guard.group(1).split())
                if (workflow_name, job) == ('release.yml', 'clean-machines'):
                    self.assertIn(
                        "github.event_name == 'workflow_dispatch' && "
                        "(inputs.overnight || startsWith(github.ref, 'refs/tags/v'))",
                        condition,
                    )
                elif (workflow_name, job) == ('release.yml', 'smoke-rehearsal'):
                    # HOST-31: also when a run started by hand asks for the
                    # rehearsal itself; never on a release tag, nor with
                    # signing, whose packages have other names.
                    self.assertIn(
                        "github.event_name == 'workflow_dispatch' && "
                        "(inputs.overnight || inputs.rehearse_smoke != 'no') && "
                        "!startsWith(github.ref, 'refs/tags/') && !inputs.sign_macos",
                        condition,
                    )
                    self.assertIn("        options: ['no', window, reaper]\n        default: 'no'\n", text)
                    # REAPER's evaluation copy only when a run started by
                    # hand asks for it, never in the night (jrp, 29 December
                    # 2026): the night's rehearsal is the window alone.
                    by_hand = "inputs.rehearse_smoke == 'reaper' && !inputs.overnight"
                    installs = re.search(r'      - name: REAPER, [^\n]*\n        if: ([^\n]*)\n', body)
                    self.assertIsNotNone(installs)
                    self.assertEqual(installs.group(1), by_hand)
                    self.assertIn(f"REAPER_FLAG: ${{{{ {by_hand} && '--reaper' || '' }}}}\n", body)
                    self.assertEqual(body.count('--reaper'), 1, 'REAPER is named to the rehearsal in one place')
                    self.assertEqual(len(re.findall(r'brew install[^\n]*reaper', body)), 1)
                else:
                    self.assertIn("github.event_name == 'workflow_dispatch' && inputs.overnight", condition)
                declared = text.split('  workflow_dispatch:\n', 1)[1].split('\n\n', 1)[0]
                overnight = declared.split('      overnight:\n', 1)[1]
                self.assertIn('        type: boolean\n        default: false', overnight)

    def test_the_packages_in_reaper_are_played_by_hand_only(self):
        """HOST-31, step 6: the Linux and Windows packages' upgrade in REAPER
        runs only when a rehearsal with REAPER is started by hand, and not
        in the overnight full CI or on a release tag (jrp, 29 December
        2026: REAPER's evaluation copy on those machines by hand only).
        The night's own request must not ask for REAPER either."""
        text = (WORKFLOWS / 'release.yml').read_text(encoding='utf-8')
        body = jobs(text)['package-in-reaper']
        guard = re.search(r'^    if: >-\n      (.*(?:\n      .*)*)$', body, re.MULTILINE)
        self.assertIsNotNone(guard)
        self.assertEqual(
            ' '.join(guard.group(1).split()),
            "github.event_name == 'workflow_dispatch' && inputs.rehearse_smoke == 'reaper' && !inputs.overnight && "
            "!startsWith(github.ref, 'refs/tags/') && needs.candidates.result == 'success' && !cancelled()",
        )
        self.assertIn('    needs: [scope, candidates]\n', body)
        nightly = (ROOT / 'scripts' / 'nightly.py').read_text(encoding='utf-8')
        self.assertIn("    'release': {'overnight': 'true'},\n", nightly)
        self.assertNotIn('rehearse_smoke', nightly)

    def test_scope_jobs_carry_and_limit_drafts(self):
        """Every gated workflow's scope job can read earlier runs, marks a full
        run with PROVING_STEP (CI-53), and a draft pull request starts no
        macOS or Windows job (CI-54): such a job is gated on full, needs one
        that is, or takes its matrix from the scope job."""
        for workflow in sorted(WORKFLOWS.glob('*.yml')):
            if workflow.stem not in ci_scope.WORKFLOWS:
                continue
            text = workflow.read_text(encoding='utf-8')
            found = jobs(text)
            with self.subTest(workflow=workflow.name):
                self.assertIn('types: [opened, synchronize, reopened, ready_for_review]', text)
                scope = found['scope']
                self.assertIn('      actions: read\n', scope)
                self.assertIn('      checks: read\n', scope)
                self.assertIn('GITHUB_TOKEN: ${{ github.token }}', scope)
                self.assertIn(f"      - name: '{ci_scope.PROVING_STEP}'\n", scope)
                self.assertIn("        if: steps.scope.outputs.proving == 'true'\n", scope)
                self.assertIn('      full: ${{ steps.scope.outputs.full }}\n', scope)
                limited = {name for name, body in found.items() if FULL_GATE.search(body)}
                if workflow.stem == 'au' and AU_GATE.search(found['sdk']):
                    limited.add('sdk')
                for name, body in found.items():
                    runner = re.search(r'^    runs-on: (.+)$', body, re.MULTILINE).group(1)
                    # A manual-only job, and an unconditional job that needs it,
                    # already skip every pull request, regardless of their matrix
                    # (signing; REL-44's responsiveness, whose condition is folded).
                    manual = "    if: github.event_name == 'workflow_dispatch' && inputs.sign_macos"
                    if manual in body.splitlines() or MANUAL_ONLY.search(body):
                        continue
                    if not re.search(r'^    if:', body, re.MULTILINE):
                        dependency = re.search(r'^    needs: ([-a-z0-9_]+)$', body, re.MULTILINE)
                        if dependency and manual in found[dependency.group(1)].splitlines():
                            continue
                    if runner == '${{ matrix.os }}':
                        matrix = SCOPED_MATRIX.search(body)
                        self.assertIsNotNone(matrix, f'{name} must take its matrix from the scope job')
                        self.assertIn(f'--matrix {matrix.group(1)}=', scope)
                        self.assertIn(
                            f'      {matrix.group(1)}: ${{{{ steps.scope.outputs.{matrix.group(1)} }}}}', scope
                        )
                    elif not runner.startswith('ubuntu'):
                        needs = re.search(r'^    needs: (.+)$', body, re.MULTILINE).group(1).strip('[]')
                        self.assertTrue(
                            name in limited or limited & {need.strip() for need in needs.split(',')},
                            f'{name} runs on {runner}, so a draft must skip it',
                        )

    def test_jobs_skipped_when_they_passed_on_the_same_code(self):
        """CI-147: RERUN_SKIPS names each job as GitHub shows it, every such
        job asks the scope job whether it passed already, and no other job
        does. Every scope job leaves the artifact a later run looks for."""
        for name in ci_scope.WORKFLOWS:
            text = (WORKFLOWS / f'{name}.yml').read_text(encoding='utf-8')
            found = jobs(text)
            skips = ci_scope.RERUN_SKIPS.get(name, {})
            with self.subTest(workflow=name):
                self.assertIn('          name: ${{ steps.scope.outputs.code }}\n', found['scope'])
                self.assertIn('          retention-days: 30  # As long as this run can be run again.\n', found['scope'])
                self.assertEqual('      passed: ${{ steps.scope.outputs.passed }}\n' in found['scope'], bool(skips))
                asking = {job for job, body in found.items() if 'outputs.passed' in body and job != 'scope'}
                self.assertEqual(asking, set(skips))
                if skips:  # Every job a pull request runs: main() relies on it.
                    by_hand = {job for file, job in BY_HAND | OVERNIGHT | ADVISORY if file == f'{name}.yml'}
                    others = {'regression': {'windows'}}.get(name, set())
                    self.assertEqual(set(found) - {'scope'} - by_hand - others, set(skips))
            for job, names in skips.items():
                with self.subTest(workflow=name, job=job):
                    self.assertIn(f"!contains(needs.scope.outputs.passed, '{job}')", found[job])
                    # contains() looks inside one string of job names.
                    self.assertEqual([other for other in skips if job in other], [job])
                    shown = re.search(r'^    name: (.+)$', found[job], re.MULTILINE)
                    if names is None:
                        self.assertEqual(shown.group(1), '${{ matrix.name }}')
                        self.assertIn(f'--matrix {job}=', found['scope'])
                    elif shown and shown.group(1) == '${{ matrix.name }}':
                        self.assertEqual(
                            tuple(
                                re.findall(
                                    r'^          - name: (.+)$', found[job].split('    steps:\n')[0], re.MULTILINE
                                )
                            ),
                            names,
                        )
                    else:
                        self.assertEqual((shown.group(1) if shown else job,), names)

    def test_au_pffft_steps(self):
        """CI-115: the PFFFT build can run alone, after the same setup."""
        workflow = jobs((WORKFLOWS / 'au.yml').read_text(encoding='utf-8'))
        self.assertIn('      pffft: ${{ steps.scope.outputs.pffft }}', workflow['scope'])
        au = workflow['au']
        self.assertIn('    needs: [scope, sdk]', au)
        self.assertIn('      FULL: ${{ needs.scope.outputs.full }}', au)
        steps = {s.splitlines()[0]: s for s in au.split('      - name: ')[1:]}
        for name in (
            'Configure',
            'Build the component, CLI and tests',
            'AU adapter and PLUG-2 harness',
            'Install for this user',
            'auval (strict)',
            'pluginval',
            'Remove the installed Release component',
            'FFTW for the fallback build',
            'Configure the ThreadSanitizer build (Debug)',
        ):
            self.assertIn("env.FULL == 'true'", steps[name], name)
        build = steps['Build the component, CLI and tests']
        self.assertIn('--target convolver_au_suite convolver_preset_tool', build)
        self.assertEqual(au.count('tests/au/avaudioengine_render.swift'), 1)
        self.assertIn('-L au', steps['AU adapter and PLUG-2 harness'])
        configure = steps['Configure the PFFFT build (Release)']
        self.assertIn("steps.setup.outcome == 'success' && needs.scope.outputs.pffft == 'true'", configure)
        self.assertNotIn('github.event_name', configure)
        self.assertIn('convolver_au_suite', steps['Build the PFFFT AU tests'])
        self.assertIn('-L au', steps['AU tests (Release, PFFFT)'])

    def test_scoped_matrices_parse(self):
        """Each matrix listed in a scope job is JSON once its comment lines go,
        names a runner for every entry, and keeps a Linux entry for drafts."""
        for workflow in sorted(WORKFLOWS.glob('*.yml')):
            scope = jobs(workflow.read_text(encoding='utf-8')).get('scope', '')
            for name, variable in re.findall(r'--matrix ([a-z0-9]+)=([A-Z0-9_]+)', scope):
                with self.subTest(workflow=workflow.name, matrix=name):
                    block = re.search(rf'^          {variable}: \|\n((?:            .*\n)+)', scope, re.MULTILINE)
                    self.assertIsNotNone(block)
                    text = block.group(1)
                    every = ci_scope.matrix(text, full=True)
                    drafts = ci_scope.matrix(text, full=False)
                    self.assertTrue(all(entry.get('os') for entry in every))
                    if name in ci_scope.RERUN_SKIPS.get(workflow.stem, {}):  # CI-147.
                        self.assertEqual(len({entry['name'] for entry in every}), len(every))
                    self.assertTrue(drafts)
                    self.assertTrue(all(entry['os'].startswith('ubuntu') for entry in drafts))
                    self.assertLess(len(drafts), len(every))
                    # CI-84: jrp chose one runner beyond Linux for portable code.
                    ready = [entry for entry in every if entry.get('ready')]
                    expected = [('macos-latest', 'AUTO', None)] if (workflow.name, name) == ('vst3.yml', 'vst3') else []
                    self.assertEqual([(entry['os'], entry.get('fft'), entry.get('arch')) for entry in ready], expected)

    def test_documented_dispatch_loop_matches_publication_gate(self):
        guide = (ROOT / 'docs/develop/releasing.md').read_text(encoding='utf-8')
        match = re.search(r'for w in ([a-z0-9 ]+); do gh workflow run', guide)
        self.assertIsNotNone(match)
        documented = [name for name in match[1].split() if name != 'release']
        gate = runpy.run_path(str(ROOT / 'scripts/release/tag_ci.py'))
        self.assertCountEqual(gate['REQUIRED_WORKFLOWS'], documented)

    def test_publish_checks_same_candidate_before_prepare_and_draft(self):
        workflow = jobs((WORKFLOWS / 'publish.yml').read_text(encoding='utf-8'))
        prepare, draft = workflow['prepare'], workflow['draft']
        check = 'python3 scripts/release/tag_ci.py "$TAG" "$SHA" "$RUN_ID"'
        self.assertIn('sha=$(jq -er .head_sha build/run.json)', prepare)
        self.assertIn('echo "sha=$sha" >> "$GITHUB_OUTPUT"', prepare)
        self.assertIn('sha: ${{ steps.run.outputs.sha }}', prepare)
        for job, source in [(prepare, 'steps.run'), (draft, 'needs.prepare')]:
            self.assertIn('TAG: ${{ ' + source + '.outputs.tag }}', job)
            self.assertIn('SHA: ${{ ' + source + '.outputs.sha }}', job)
            self.assertIn('RUN_ID: ${{ ' + source + '.outputs.run_id }}', job)
            self.assertEqual(job.count(check), 1)
        self.assertLess(prepare.index(check), prepare.index('python scripts/release/prepare_release.py'))
        self.assertIn('needs: [prepare, clean-machines]', draft)
        self.assertIn('persist-credentials: false', draft)
        self.assertIn('ref: ${{ github.sha }}', draft)
        self.assertIn(check + '\n          (cd build/candidate && gh release create', draft)

    def test_publish_dry_run_keeps_drafts_off_macos_and_windows(self):
        """CI-97: a draft's dry run runs the Linux clean machines alone, and
        marking it ready, a release and the real run keep them all (one
        rehearsal found real failures on every one)."""
        text = (WORKFLOWS / 'publish.yml').read_text(encoding='utf-8')
        self.assertIn('    types: [opened, synchronize, reopened, ready_for_review]\n    paths:', text)
        workflow = jobs(text)
        prepare, clean = workflow['prepare'], workflow['clean-machines']
        self.assertIn('machines: ${{ steps.left.outputs.machines || steps.machines.outputs.machines }}', prepare)
        self.assertIn('include: ${{ fromJSON(needs.prepare.outputs.machines) }}', clean)
        # One list for the release's draft and the overnight run (CI-110).
        self.assertIn('jq -c "$filter" tests/release/clean_machines.json', prepare)
        machines = json.loads((ROOT / 'tests/release/clean_machines.json').read_text(encoding='utf-8'))
        release = jobs((WORKFLOWS / 'release.yml').read_text(encoding='utf-8'))
        self.assertIn('jq -c . tests/release/clean_machines.json', release['collect'])
        self.assertIn('include: ${{ fromJSON(needs.collect.outputs.machines) }}', release['clean-machines'])
        self.assertEqual(len(machines), 13)
        self.assertEqual({machine['container'] != '' for machine in machines if 'ubuntu' in machine['os']}, {True})
        self.assertEqual({machine['container'] for machine in machines if 'ubuntu' not in machine['os']}, {''})
        self.assertIn("DRAFT: ${{ github.event_name == 'pull_request' && github.event.pull_request.draft }}", prepare)
        step = re.search(r'        run: \|\n((?:          .*\n)+)', prepare[prepare.index('id: machines') :])[1]
        script = '\n'.join(line[10:] for line in step.splitlines())
        if not shutil.which('jq'):
            self.skipTest('jq is not installed')
        for draft, count in (('true', 8), ('false', 13)):
            with self.subTest(draft=draft), tempfile.TemporaryDirectory() as temporary:
                output = Path(temporary) / 'output'
                environment = dict(
                    CLEAN,
                    DRAFT=draft,
                    GITHUB_OUTPUT=str(output),
                    GITHUB_STEP_SUMMARY=str(Path(temporary) / 'summary'),
                )
                subprocess.run(['bash', '-ec', script], env=environment, check=True, cwd=ROOT)
                chosen = json.loads(output.read_text(encoding='utf-8').split('=', 1)[1])
                self.assertEqual(len(chosen), count)
                self.assertTrue(all(machine['os'] == 'ubuntu-latest' for machine in chosen[:4]))

    def test_publish_reuses_the_candidate_runs_clean_machines(self):
        """REL-50: a release runs only the clean machines that did not pass
        in the candidate run, which ran them on the same files; a pull
        request's dry run runs every one it lists, and asking runs them all.
        With none left the job is skipped, which does not skip the draft."""
        text = (WORKFLOWS / 'publish.yml').read_text(encoding='utf-8')
        workflow = jobs(text)
        prepare, clean, draft = workflow['prepare'], workflow['clean-machines'], workflow['draft']
        self.assertIn("if: needs.prepare.outputs.machines != '[]'", clean)
        self.assertIn("(needs.clean-machines.result == 'success' || needs.clean-machines.result == 'skipped')", draft)
        self.assertIn("needs.prepare.result == 'success'", draft)
        self.assertIn('rerun_clean_machines:\n        description:', text)
        self.assertIn('if: ${{ !inputs.rerun_clean_machines }}', prepare)
        self.assertIn('      - scripts/release/evidence.py\n', text)
        left = prepare[prepare.index('id: left') :]
        step = re.search(r'        run: \|\n((?:          .*\n)+)', left)[1]
        script = '\n'.join(line[10:] for line in step.splitlines())
        if not shutil.which('jq'):
            self.skipTest('jq is not installed')
        machines = json.loads((ROOT / 'tests/release/clean_machines.json').read_text(encoding='utf-8'))
        for event, expected in (('workflow_dispatch', [machines[0]]), ('pull_request', None)):
            with self.subTest(event=event), tempfile.TemporaryDirectory() as temporary:
                folder = Path(temporary)
                (folder / 'build').mkdir()
                # evidence.py, as it answers for a run that passed every
                # machine but the first.
                fake = folder / 'bin' / 'python3'
                fake.parent.mkdir()
                answer = json.dumps({'run': [machines[0]], 'reused': [m['name'] for m in machines[1:]]})
                fake.write_text(f"#!/bin/sh\ncat <<'EOF'\n{answer}\nEOF\n", encoding='utf-8')
                fake.chmod(0o755)
                output, summary = folder / 'output', folder / 'summary'
                environment = dict(
                    CLEAN,
                    PATH=f'{fake.parent}{os.pathsep}{CLEAN.get("PATH", "")}',
                    EVENT=event,
                    RUN_ID='7',
                    REPO='o/r',
                    MACHINES=json.dumps(machines),
                    GITHUB_OUTPUT=str(output),
                    GITHUB_STEP_SUMMARY=str(summary),
                )
                subprocess.run(['bash', '-ec', script], env=environment, check=True, cwd=folder)
                written = output.read_text(encoding='utf-8') if output.exists() else ''
                said = summary.read_text(encoding='utf-8')
                if expected is None:
                    self.assertEqual(written, '')
                    self.assertIn('A release would reuse these clean machines from run 7', said)
                else:
                    self.assertEqual(json.loads(written.split('=', 1)[1]), expected)
                    self.assertIn('so not run again (REL-50): Ubuntu 24.04,', said)

    def test_every_named_workflow_exists(self):
        for name in ci_scope.WORKFLOWS:
            with self.subTest(workflow=name):
                self.assertTrue((WORKFLOWS / f'{name}.yml').is_file())
        for workflows in ci_scope.FORMAT_WORKFLOWS.values():
            self.assertLessEqual(workflows, set(ci_scope.WORKFLOWS))


# Files outside a format's folders that name its files (as plugins/NAME/,
# tests/NAME/ or a relative NAME/ path) or its CMake option, and why that does
# not make them depend on the format (CI-13). Documentation, historical code
# and the format's own workflow are not checked. The candidates build and
# package the VST3 plug-in and the Audio Unit, but since CI-34 a pull request
# changing only their code builds them only when started by hand; main,
# the weekly run and manual runs still do.
FORMAT_REFERENCES = {
    'vst3': {
        'CMakeLists.txt': 'adds plugins/vst3 only with CONVOLVER_BUILD_VST3',
        'CMakePresets.json': 'local presets; CI uses only core-only (checked below)',
        'cmake/ConvolverDebugSymbols.cmake': 'a comment',
        'cmake/ConvolverPluginPackaging.cmake': 'packages the VST3 build, in the candidates (CI-34)',
        'scripts/release/candidate.py': 'the candidates (CI-34: main, weekly, by hand)',
        'tests/release/source_build.py': 'a local check of the source archive; CI does not run it',
        'tests/identities_tests.py': 'Lint runs it for every pull request',
        'tests/native/preset_tests.cpp': 'a comment',
        'tests/release/package_smoke.py': 'runs the VST3 validator in the candidates (CI-34: main, weekly, by hand)',
        'scripts/release/installers.py': "finds the VST3 build's moduleinfo.json reader, in the candidates (REL-31)",
        'tests/release/windows_installer.py': 'imports moduleinfo_fixture.py, which builds the candidates (REL-31)',
        'tests/release/clean_machine.py': 'runs the VST3 validator on installed Windows packages (CI-88)',
        'tests/release/windows_side_by_side.py': 'opens installed packages in VSTHost, in the candidates (REL-56)',
        '.github/workflows/release.yml': "restores the VSTHost archives the VST3 jobs cache, for REL-56's job",
        'scripts/release/responsiveness.py': "times the candidate source's VST3 build, on manual tag runs (REL-44)",
        'plugins/window/CMakeLists.txt': "a comment; the Linux window is the VST3 workflow's too (PLUG-112)",
        'tests/window/scripted_program.cpp': 'a comment',
        'tests/window/faces_test.py': 'a comment',
        'tests/window/desktop_try.sh': "builds the VST3 plug-in with the Linux window on a person's desktop (PLUG-112)",
    },
    'au': {
        'CMakeLists.txt': 'adds plugins/au only with CONVOLVER_BUILD_AU',
        'cmake/ConvolverPluginPackaging.cmake': 'packages the Audio Unit on macOS, in the candidates (CI-34)',
        'scripts/release/candidate.py': 'the candidates (CI-34: main, weekly, by hand)',
        'tests/release/package_smoke.py': "runs au.bundle's checks on the package, in the candidates",
        'tests/release/macos_installer.py': "runs au.bundle's checks on the installed component, in the candidates",
        '.github/workflows/publish.yml': 'a dry-run trigger path (macOS clean machines); runs only on its own paths',
        'tests/release/source_build.py': 'a local check of the source archive; CI does not run it',
        'scripts/release/responsiveness.py': "times the candidate source's Audio Unit, on manual tag runs (REL-44)",
        'plugins/window/messages.hpp': 'a comment',
    },
    'editor': {
        'plugins/vst3/CMakeLists.txt': 'compiles the window on macOS; editor changes run VST3',
        'plugins/vst3/editor.hpp': 'a comment',
        'plugins/vst3/editor.mm': 'shows the window; VST3 code',
        'tests/vst3/editor_tests.mm': 'tests the window; VST3 code',
        'plugins/au/CMakeLists.txt': 'compiles the window; editor changes run the Audio Unit',
        'plugins/au/view_factory.mm': 'shows the window; Audio Unit code',
        'tests/au/editor_tests.mm': 'tests the window; Audio Unit code',
        'tests/native/freed_window.h': 'only those two tests include it',
        'scripts/check_repository.py': 'a comment',
        'tests/repository_checks_tests.py': 'made-up paths in its own test repository',
    },
    'window': {
        'CMakeLists.txt': 'adds plugins/window only with CONVOLVER_BUILD_LINUX_WINDOW, which vst3.yml and the '
        'Linux candidate set',
        '.github/workflows/vst3.yml': "builds and tests it in its Linux window job: the window's own workflow",
        'scripts/release/candidate.py': 'sets that option for a platform whose policy ships window programs; '
        "the window's files build the candidates (candidates())",
        'cmake/ConvolverPluginPackaging.cmake': 'lists its programs among the packaged ones, in the candidates',
        'tests/release/candidate_tests.py': 'tests that; release files',
        'tests/release/source_build.py': 'sets that option for a rebuild of a system whose packages ship window '
        'programs; a release file',
        'tests/release/jobs_tests.py': 'tests that; release files',
        'plugins/vst3/CMakeLists.txt': 'links and tests the window with that option; VST3 code',
        'plugins/vst3/editor_linux.cpp': 'the view that starts the window program; VST3 code',
        'tests/vst3/editor_linux_tests.cpp': "tests the view with the window's scripted program; VST3 code",
        'tests/vst3/x11_host.cpp': 'a comment; VST3 code',
        'tests/release/package_smoke.py': "runs the window's headless test on the packaged plug-in, in the "
        "candidates, which the window's files build (candidates()); a release file",
        'tests/vst3/package_probe.cpp': 'a comment; built only in the candidates',
        'scripts/check_repository.py': 'a comment',
    },
    'lv2': {
        'CMakeLists.txt': 'adds plugins/lv2 only with CONVOLVER_BUILD_LV2',
        'cmake/ConvolverPluginPackaging.cmake': 'packages the LV2 bundle on Linux, in the candidates (CI-34)',
        'scripts/release/candidate.py': 'the candidates (CI-34: main, weekly, by hand)',
        'tests/release/source_build.py': 'a local check of the source archive; CI does not run it',
        'tests/release/lv2_bundle.py': "imports generate_ttl.py in the candidates' package checks",
        'tests/release/lv2_bundle_tests.py': 'tests that; release files',
        '.github/workflows/publish.yml': 'a dry-run trigger path; runs only on its own paths and by hand from main',
        'tests/repository_checks_tests.py': 'made-up paths in its own test repository',
        'tests/identities_tests.py': 'a comment naming an LV2 specification file',
        '.pre-commit-config.yaml': "runs the Jalv test's host-free parts, which build nothing (HOST-23)",
    },
}

# A published release's retained upgrade-test folder or object store (COMPAT-1,
# TEST-27). Its records name the build's files, compile options included, but
# nothing builds from them, they are never edited, and a change under
# tests/upgrade/ runs every format's workflow anyway (UPGRADE_WORKFLOWS in
# scripts/ci_scope.py).
RETAINED = re.compile(r'tests/upgrade/(?:\d+\.\d+\.\d+|objects)/')


@functools.lru_cache(maxsize=1)
def tracked():
    """Tracked files that a build or workflow may read, with their text.

    Cached once for the test run so the isolation tests do not re-read tracked
    source files repeatedly, and skips retained release snapshots under
    tests/upgrade/<version>/ and tests/upgrade/objects/ (immutable fixtures
    that no workflow executes and whose folder already triggers every format
    workflow).
    """
    listed = (
        subprocess.run(['git', 'ls-files', '-z'], cwd=ROOT, env=CLEAN, check=True, capture_output=True)
        .stdout.decode()
        .split('\0')
    )
    items = []
    for path in filter(None, listed):
        if (
            path.startswith(('docs/', 'historical/'))
            or path.endswith('.md')
            or RETAINED.match(path)
            or not (ROOT / path).is_file()
        ):
            continue
        try:
            items.append((path, (ROOT / path).read_text(encoding='utf-8')))
        except UnicodeDecodeError:
            continue
    return tuple(items)


class FormatIsolation(unittest.TestCase):
    """A pull request that changes only one format's files runs only that
    format's workflows, so nothing else may build or read those files."""

    def test_only_listed_files_name_a_format(self):
        stripped = []
        for path, contents in tracked():
            if RETAINED.match(path) or path in ('scripts/ci_scope.py', 'tests/ci_scope_tests.py'):
                continue
            text = contents
            for shared in ci_scope.SHARED:
                text = text.replace(shared, '')
            stripped.append((path, text))
        for name, folders in ci_scope.FORMATS.items():
            # A relative path such as parents[1] / 'vst3/x.py' counts too; a
            # URL path such as github.com/lv2/lv2 does not.
            pattern = (
                r'(?:plugins|tests)/' + name + r'\b|(?<![\w./-])' + name + r'/|CONVOLVER_BUILD_' + name.upper() + r'\b'
            )
            # The window's users include its headers by bare name, through
            # an include directory, so its file names count too.
            if name == 'editor':
                names = sorted(path.name for folder in folders for path in (ROOT / folder).iterdir())
                pattern += r'|\b(?:' + '|'.join(map(re.escape, names)) + r')\b'
            # The Linux window's CMake option has a name of its own.
            if name == 'window':
                pattern += r'|CONVOLVER_BUILD_LINUX_WINDOW\b'
            pattern = re.compile(pattern)
            own = (*folders, f'.github/workflows/{name}.yml')
            found = {path for path, text in stripped if not path.startswith(own) and pattern.search(text)}
            with self.subTest(format=name):
                self.assertEqual(found, set(FORMAT_REFERENCES[name]))

    def test_ci_uses_only_the_core_preset(self):
        for workflow in sorted(WORKFLOWS.glob('*.yml')):
            presets = set(re.findall(r'--preset[ =](\S+)', workflow.read_text(encoding='utf-8')))
            with self.subTest(workflow=workflow.name):
                self.assertLessEqual(presets, {'core-only'})


# Files outside the release folders that name a release file other than those
# in RELEASE_SHARED, and why that does not make them use it (CI-34).
# Documentation, historical code and the candidate workflow are not checked.
RELEASE_REFERENCES = {
    '.pre-commit-config.yaml': 'Lint runs the trademark check for every pull request',
    '.github/workflows/publish.yml': 'runs only on its own paths and by hand from main',
    'scripts/trademarks.py': 'Lint runs it; also a candidate trigger, as the package checks import it',
    'tests/identities_tests.py': 'Lint runs it for every pull request (also CTest identities)',
    'cmake/ConvolverDebugSymbols.cmake': 'a comment',
    'cmake/ConvolverPluginPackaging.cmake': 'used only with CONVOLVER_PACKAGE_PLUGINS, in the candidates',
    'cmake/ConvolverVersionText.cmake': 'a comment; included only by the packaging, in the candidates',
    'tests/vst3/package_probe.cpp': 'a comment',
    'tests/window/headless_module.py': "a comment; package_smoke.py runs it in the candidates, which the window's "
    'files build (candidates())',
    'tests/versioning_tests.py': 'writes those paths in a scratch repository; reads no release file',
    'scripts/version_source.py': 'names them only as the version scope; reads no release file',
    'scripts/maintenance/signing_secrets.py': "run by hand; Lint's pre-commit runs its tests for every pull request",
    'scripts/build_user_site.py': "Lint's pre-commit builds the user-guide website for every pull request (DOC-64)",
    '.github/workflows/site.yml': 'publishes the user-guide website from main; not gated by ci_scope.py',
    'scripts/smoke/rehearsal.py': "reads the smoke test's results with evidence.py's own reader (HOST-31); "
    "Lint's pre-commit runs its tests for every pull request",
    'tests/smoke_trial_tests.py': "the rehearsal's tests, which Lint's pre-commit runs for every pull request",
}


class ReleaseIsolation(unittest.TestCase):
    """A pull request that changes only release files runs only the
    candidate workflow, so no other workflow may use them."""

    def test_only_listed_files_name_a_release_file(self):
        pattern = re.compile(r'(?:scripts/release|tests/release|packaging)/[\w./-]*')
        own = (*ci_scope.RELEASE, '.github/workflows/release.yml', 'scripts/ci_scope.py', 'tests/ci_scope_tests.py')
        found = set()
        for path, contents in tracked():
            if path.startswith(own):
                continue
            names = {name.rstrip('.') for name in pattern.findall(contents)}
            if names - set(ci_scope.RELEASE_SHARED):
                found.add(path)
        self.assertEqual(found, set(RELEASE_REFERENCES))

    def test_shared_helpers_build_everything_and_their_test_nothing(self):
        # CI-93: the release scripts, ci_scope.py and others import
        # scripts/helpers.py, so a change to it builds every workflow and the
        # candidates; its test runs only in Lint's pre-commit.
        self.assertEqual(ci_scope.decide(['scripts/helpers.py']), {'build': True, 'package': True})
        self.assertIn('release', ci_scope.needed(['scripts/helpers.py']))
        self.assertEqual(ci_scope.needed(['tests/helpers_tests.py']), set())

    def test_shared_release_scripts_import_only_shared_ones(self):
        """A release module that a shared one imports is used by other
        workflows too, so it must be shared."""
        modules = {path.stem for path in (ROOT / 'scripts/release').glob('*.py')}
        for shared in ci_scope.RELEASE_SHARED:
            if not shared.endswith('.py'):
                continue
            text = (ROOT / shared).read_text(encoding='utf-8')
            imported = set(re.findall(r'^(?:import|from) (\w+)', text, re.MULTILINE)) & modules
            with self.subTest(module=shared):
                for name in imported:
                    self.assertIn(f'scripts/release/{name}.py', ci_scope.RELEASE_SHARED)


# Files outside tests/upgrade/ that name its files, and the workflows whose
# builds they put them in (CI-42). Documentation, historical code and this
# script and its tests are not checked.
UPGRADE_REFERENCES = {
    'CMakeLists.txt': 'registers upgrade.cli wherever the CLI is built',
    'plugins/vst3/CMakeLists.txt': 'registers vst3.upgrade and vst3.unload (store.py) and builds convolver_vst3_render',
    'plugins/lv2/CMakeLists.txt': 'registers lv2.upgrade and builds convolver_lv2_render',
    '.github/workflows/au.yml': 'restores the Audio Unit state with run_upgrade.py --au-render',
    '.gitattributes': 'keeps the version folders byte for byte; builds nothing',
    '.markdownlint-cli2.yaml': 'Lint leaves the version folders alone',
    '.pre-commit-config.yaml': 'Lint leaves the version folders alone',
    'tests/identities_tests.py': "skips the version folders' release-made files; Lint runs it for every pull request",
}


class UpgradeIsolation(unittest.TestCase):
    """A pull request that changes only the files kept from releases runs
    the native, VST3, LV2 and Audio Unit workflows, so only the tests those workflows
    run may read them (CI-42)."""

    def test_only_the_vst3_and_lv2_workflows_run_the_ardour_test(self):
        pattern = re.compile(r'\bardour_(?:tests|session|reopen|harness_tests|build)\b|actions/ardour\b')
        own = (*ci_scope.ARDOUR, 'scripts/ci_scope.py', 'tests/ci_scope_tests.py')
        found = {path for path, contents in tracked() if not path.startswith(own) and pattern.search(contents)}
        # Lint runs the harness tests through pre-commit for every pull request.
        self.assertEqual(found, {'.github/workflows/vst3.yml', '.github/workflows/lv2.yml', '.pre-commit-config.yaml'})

    def test_hand_run_scripts_skip_the_builds_but_keep_their_tests(self):
        # jrp, 28 November 2026: a change to a hand-run script or its test
        # must skip the build matrix and still run the focused test, which
        # only Lint's pre-commit does. Each pre-commit hook: its entry and
        # its files pattern.
        config = (ROOT / '.pre-commit-config.yaml').read_text(encoding='utf-8')
        hooks = re.findall(r'^\s+entry: (.+)\n(?:\s+(?!- id:)\S.*\n)*?\s+files: (.+)$', config, re.MULTILINE)
        for path in (*ci_scope.MANUAL, *ci_scope.HOST_CHECKS):
            with self.subTest(path=path):
                self.assertEqual(ci_scope.needed([path]), set())
                running = [entry for entry, files in hooks if re.search(files.strip(), path)]
                self.assertTrue(
                    any(re.search(r'\btests/\w+_tests\.py\b', entry) for entry in running),
                    f'no pre-commit hook runs a test when {path} changes',
                )

    def test_no_workflow_runs_the_manual_host_scripts(self):
        pattern = re.compile(r'\breaper_check(?:_tests)?\b')
        own = (*ci_scope.MANUAL, 'scripts/ci_scope.py', 'tests/ci_scope_tests.py')
        found = {path for path, contents in tracked() if path not in own and pattern.search(contents)}
        # Only lint's pre-commit runs their tests.
        self.assertEqual(found, {'.pre-commit-config.yaml'})

    def test_record_checks_build_nothing_and_versioning_runs_native(self):
        # DOC-20: #257 changed only these and still ran every plug-in workflow.
        self.assertEqual(ci_scope.needed([*ci_scope.RECORD_CHECKS, 'changes/DOC-20.md', 'AGENTS.md']), set())
        self.assertEqual(ci_scope.needed([*ci_scope.VERSIONING, *ci_scope.RECORD_CHECKS]), {'regression'})
        self.assertEqual(
            ci_scope.needed(['scripts/version_source.py', '.github/workflows/version.yml']), {'regression'}
        )
        # Code beside them still runs every plug-in workflow.
        self.assertIn('vst3', ci_scope.needed(['scripts/fold_changes.py', 'portable/engine.cpp']))

    def test_only_lint_runs_the_record_checks(self):
        pattern = re.compile(
            r'\b(?:check_repository|check_doc_links|fold_changes|repository_checks_tests|documentation_links_tests)\b'
        )
        own = (*ci_scope.RECORD_CHECKS, 'scripts/ci_scope.py', 'tests/ci_scope_tests.py')
        found = {path for path, contents in tracked() if path not in own and pattern.search(contents)}
        # Lint also runs the large-file check on a pull request's merge commit (CI-58).
        self.assertEqual(found, {'.pre-commit-config.yaml', '.github/workflows/lint.yml'})

    def test_only_ctest_pre_commit_and_the_version_workflow_run_the_version_helper(self):
        pattern = re.compile(r'\b(?:version_source|versioning_tests)\b')
        own = (*ci_scope.VERSIONING, 'scripts/ci_scope.py', 'tests/ci_scope_tests.py')
        found = {path for path, contents in tracked() if path not in own and pattern.search(contents)}
        self.assertEqual(found, {'CMakeLists.txt', '.pre-commit-config.yaml', '.github/workflows/version.yml'})

    def test_only_listed_files_name_the_upgrade_files(self):
        # A relative path such as parents[1] / 'upgrade/x' counts too.
        pattern = re.compile(
            r'tests/upgrade\b|(?<![\w./-])upgrade/|\brun_upgrade\b|\b(?:vst3|lv2)_render\.cpp\b|\bcapture(?:_lv2|_au)?\.py\b'
        )
        own = (*ci_scope.UPGRADE, 'scripts/ci_scope.py', 'tests/ci_scope_tests.py')
        found = {path for path, contents in tracked() if not path.startswith(own) and pattern.search(contents)}
        self.assertEqual(found, set(UPGRADE_REFERENCES))

    def test_the_tests_that_read_them(self):
        """upgrade.cli is registered with the CLI, which the native jobs
        build, vst3.upgrade with the VST3 plug-in and lv2.upgrade with the
        LV2 plug-in; no other CTest entry runs the checker."""
        registered = {}
        for path in UPGRADE_REFERENCES:
            text = (ROOT / path).read_text(encoding='utf-8')
            for name, body in re.findall(r'add_test\(NAME (\S+) (.*?)\)\n', text, re.DOTALL):
                if 'run_upgrade.py' in body:
                    registered[name] = path
        self.assertEqual(
            registered,
            {
                'upgrade.cli': 'CMakeLists.txt',
                'vst3.upgrade': 'plugins/vst3/CMakeLists.txt',
                'lv2.upgrade': 'plugins/lv2/CMakeLists.txt',
            },
        )
        self.assertLessEqual(ci_scope.UPGRADE_WORKFLOWS, set(ci_scope.WORKFLOWS))


def run_git(repository, *args):
    options = ('user.name=t', 'user.email=t@example.com', 'commit.gpgsign=false', 'core.hooksPath=/dev/null')
    subprocess.run(
        ['git', *(part for option in options for part in ('-c', option)), *args],
        cwd=repository,
        env=CLEAN,
        check=True,
        capture_output=True,
    )


class Command(unittest.TestCase):
    def run_script(self, *args, cwd=ROOT, event='pull_request'):
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / 'output'
            # Not the event of a CI run that runs these tests: a draft's would
            # answer full=false.
            environment = {key: value for key, value in CLEAN.items() if not key.startswith('GITHUB_')}
            environment.update({key: value for key, value in os.environ.items() if key == 'MATRIX'})
            environment['GITHUB_EVENT_NAME'] = event
            stdout = io.StringIO()
            here = Path.cwd()
            os.chdir(cwd)
            try:
                # The code's name changes with every commit; SameCode tests it.
                with mock.patch.dict(os.environ, environment, clear=True), mock.patch.object(
                    ci_scope, 'tested_code', return_value=None
                ), contextlib.redirect_stdout(stdout):
                    status = ci_scope.main(['--github-output', str(output), *args])
            finally:
                os.chdir(here)
            self.assertEqual(status, 0)
            return output.read_text(encoding='utf-8'), stdout.getvalue()

    def test_cli_subprocess_entrypoint(self):
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / 'output'
            environment = {key: value for key, value in CLEAN.items() if not key.startswith('GITHUB_')}
            environment['GITHUB_EVENT_NAME'] = 'pull_request'
            result = subprocess.run(
                [sys.executable, str(SCRIPT), '--github-output', str(output), 'TODO.md'],
                cwd=ROOT,
                env=environment,
                capture_output=True,
                text=True,
                check=True,
            )
            self.assertEqual(
                output.read_text(encoding='utf-8'), 'build=false\npackage=false\nfull=true\nproving=false\n'
            )
            self.assertIn('Only documentation changed', result.stdout)

    def test_explicit_paths(self):
        written, printed = self.run_script('TODO.md', 'docs/develop/build.md')
        self.assertEqual(written, 'build=false\npackage=false\nfull=true\nproving=false\n')
        self.assertIn('Only documentation changed', printed)

    def test_push_and_manual_runs_test_everything(self):
        for event in ('push', 'workflow_dispatch', 'schedule'):
            with self.subTest(event=event):
                self.assertEqual(self.run_script(event=event)[0], 'build=true\npackage=true\nfull=true\nproving=true\n')

    def test_fuzz_workflow_answer(self):
        # Portable code: a ready pull request runs Linux and the ready entries
        # (CI-84), so full=false and nothing is proved for later pushes.
        written, printed = self.run_script('--workflow', 'fuzz', 'portable/filter_file.cpp')
        self.assertEqual(written, 'build=false\npackage=false\nfull=false\nproving=false\n')
        self.assertIn('The fuzz targets do not run', printed)
        written, printed = self.run_script('--workflow', 'fuzz', 'portable/config_parse.cpp')
        self.assertEqual(written, 'build=true\npackage=false\nfull=false\nproving=false\n')
        self.assertNotIn('The fuzz targets do not run', printed)
        written, printed = self.run_script('--workflow', 'fuzz', 'portable/config_parse.cpp', 'cmake/x.cmake')
        self.assertEqual(written, 'build=true\npackage=true\nfull=true\nproving=true\n')

    def test_ready_portable_pull_requests_add_the_apple_silicon_vst3_job(self):
        """CI-84 (jrp, 6 December 2026): a ready pull request that changes only
        portable code runs the Linux entries and those marked ready; any other
        code runs every entry."""
        matrix = '[{"os": "ubuntu-latest"}, {"os": "macos-latest", "ready": true}, {"os": "windows-latest"}]'
        cases = [
            (['portable/engine.cpp', 'TODO.md'], ['ubuntu-latest', 'macos-latest'], 'false'),
            (['plugins/vst3/processor.cpp'], ['ubuntu-latest', 'macos-latest'], 'false'),
            (['plugins/vst3/editor_win.cpp'], ['ubuntu-latest', 'macos-latest', 'windows-latest'], 'true'),
            (
                ['portable/engine.cpp', 'tests/vst3/vsthost.ps1'],
                ['ubuntu-latest', 'macos-latest', 'windows-latest'],
                'true',
            ),
            (['tests/native/CMakeLists.txt'], ['ubuntu-latest', 'macos-latest', 'windows-latest'], 'true'),
        ]
        for paths, runners, full in cases:
            with self.subTest(paths=paths), mock.patch.dict(os.environ, {'MATRIX': matrix}):
                written, printed = self.run_script('--workflow', 'vst3', '--matrix', 'vst3=MATRIX', *paths)
                outputs = dict(line.split('=', 1) for line in written.splitlines())
                self.assertEqual([entry['os'] for entry in json.loads(outputs['vst3'])], runners)
                self.assertEqual(outputs['full'], full)
                self.assertEqual('Apple silicon VST3 job' in printed, full == 'false')

    def test_fuzz_sources(self):
        """--fuzz-sources passes for the listed sources, ignores files outside
        the repository's tracked ones, and fails for an unlisted repository
        file or a list with no harness in it."""

        def check(*lines):
            stdout, stderr = io.StringIO(), io.StringIO()
            here = Path.cwd()
            os.chdir(ROOT)
            try:
                with contextlib.ExitStack() as stack:
                    stack.enter_context(mock.patch.dict(os.environ, CLEAN, clear=True))
                    stack.enter_context(
                        mock.patch.object(sys, 'stdin', io.StringIO(''.join(line + '\n' for line in lines)))
                    )
                    stack.enter_context(contextlib.redirect_stdout(stdout))
                    stack.enter_context(contextlib.redirect_stderr(stderr))
                    code = ci_scope.main(['--fuzz-sources', '-'])
            finally:
                os.chdir(here)
            return subprocess.CompletedProcess(
                [str(SCRIPT), '--fuzz-sources', '-'], code, stdout.getvalue(), stderr.getvalue()
            )

        harnesses = sorted(str(path) for path in (ROOT / 'tests/fuzz').glob('fuzz_*.cpp'))
        self.assertEqual(len(harnesses), 6)
        # ROBUST-18: fuzz_campaigns.sh passes each target its seeds and its
        # regressions folder, and libFuzzer stops when either is missing.
        for harness in harnesses:
            name = Path(harness).stem[len('fuzz_') :]
            for folder in ('seeds', 'regressions'):
                with self.subTest(harness=name, folder=folder):
                    self.assertTrue((ROOT / 'tests/fuzz' / folder / name).is_dir())
        listed = (*harnesses, str(ROOT / 'portable/state.cpp'), 'include/convolver/host.hpp')
        outside = ('/usr/include/c++/13/string', str(ROOT / 'build-fuzz/<stdin>'), '<stdin>')
        result = check(*listed, *outside)
        self.assertEqual(result.returncode, 0, result.stderr)
        result = check(*listed, str(ROOT / 'portable/filter_file.cpp'))
        self.assertEqual(result.returncode, 1)
        self.assertIn('  portable/filter_file.cpp', result.stderr)
        self.assertNotIn('state.cpp', result.stderr)
        # A file the build wrote (a generated header) has inputs FUZZED may
        # not name, unless FUZZED_GENERATED names it (ROBUST-18: the
        # identities header the preset reader includes).
        with tempfile.TemporaryDirectory(dir=ROOT) as temporary:
            written = Path(temporary) / 'generated' / 'other_generated.hpp'
            written.parent.mkdir()
            written.write_text('// generated\n', encoding='utf-8')
            result = check(*listed, str(written))
            self.assertEqual(result.returncode, 1)
            self.assertIn('written by the build', result.stderr)
            self.assertIn(written.relative_to(ROOT).as_posix(), result.stderr)
            identities = Path(temporary) / 'generated' / 'convolver_identities.hpp'
            identities.write_text('// generated\n', encoding='utf-8')
            self.assertEqual(check(*listed, str(identities)).returncode, 0)
            with mock.patch.object(ci_scope, 'FUZZED_GENERATED', ('other_generated.hpp',)):
                self.assertEqual(ci_scope.fuzz_sources([*listed, str(written)], ROOT), ([], [], []))
        # Every harness must be there: a list from fewer targets, or none, fails.
        result = check(*listed[1:])
        self.assertEqual(result.returncode, 1)
        self.assertIn('  tests/fuzz/' + Path(harnesses[0]).name, result.stderr)
        self.assertEqual(check().returncode, 1)

    def test_pull_request_merge_commit(self):
        with tempfile.TemporaryDirectory() as temporary:
            repository = Path(temporary)
            git = partial(run_git, repository)
            git('init', '-q', '-b', 'main')
            (repository / 'engine.cpp').write_text('base\n', encoding='utf-8')
            git('add', '.')
            git('commit', '-q', '-m', 'base')
            git('checkout', '-q', '-b', 'topic')
            (repository / 'docs').mkdir()
            (repository / 'docs/guide.md').write_text('guide\n', encoding='utf-8')
            (repository / 'docs/guidé.md').write_text('non-ASCII name\n', encoding='utf-8')
            git('add', '.')
            git('commit', '-q', '-m', 'docs')
            # Code that reached main after the branch started is not the pull request's change.
            git('checkout', '-q', 'main')
            (repository / 'engine.cpp').write_text('newer\n', encoding='utf-8')
            git('commit', '-q', '-am', 'main moves on')
            git('merge', '-q', '--no-ff', '-m', 'merge', 'topic')
            written, printed = self.run_script(cwd=repository)
            self.assertEqual(written, 'build=false\npackage=false\nfull=true\nproving=false\n')
            self.assertIn('documentation docs/guide.md', printed)
            self.assertIn('documentation docs/guidé.md', printed)
            self.assertNotIn('engine.cpp', printed)
            # Without a merge commit the changes are unknown, so everything runs.
            git('checkout', '-q', 'topic')
            written, printed = self.run_script(cwd=repository)
            self.assertEqual(written, 'build=true\npackage=true\nfull=true\nproving=true\n')
            self.assertIn('cannot list the changed files', printed)

    def test_other_guides_images_come_from_the_tree_and_the_base(self):
        """An image counts as shown elsewhere only if another guide shows it
        before and after the change, so two new guides cannot excuse each
        other (CI-84)."""

        with tempfile.TemporaryDirectory() as temporary:
            repository = Path(temporary)
            git = partial(run_git, repository)
            guides = repository / 'docs/use'
            guides.mkdir(parents=True)
            (guides / 'old.md').write_text(f'![logo]({LOGO})\n', encoding='utf-8')
            git('init', '-q', '-b', 'main')
            git('add', '.')
            git('commit', '-q', '-m', 'base')
            git('checkout', '-q', '-b', 'topic')
            for name in ('one.md', 'two.md'):
                (guides / name).write_text(f'![logo]({LOGO})\n![new](images/new.png)\n', encoding='utf-8')
            git('add', '.')
            git('commit', '-q', '-m', 'two guides')
            git('checkout', '-q', 'main')
            git('merge', '-q', '--no-ff', '-m', 'merge', 'topic')
            here = Path.cwd()
            os.chdir(repository)
            try:
                with mock.patch.dict(os.environ, CLEAN, clear=True):
                    self.assertEqual(ci_scope.other_guides_images('docs/use/one.md'), {LOGO})
                    self.assertEqual(ci_scope.other_guides_images('docs/use/old.md'), set())
                    # Without a base, nothing counts as shown elsewhere.
                    git('checkout', '-q', 'topic~1')
                    self.assertEqual(ci_scope.other_guides_images('docs/use/one.md'), set())
            finally:
                os.chdir(here)

    def test_guide_examples_read_from_both_sides_of_the_merge(self):
        """A guide's runnable commands are looked for in the base and in the
        merged page, so removing the last one still builds the candidates."""
        with tempfile.TemporaryDirectory() as temporary:
            repository = Path(temporary)
            git = partial(run_git, repository)

            def merged(page, text):
                git('checkout', '-q', '-B', 'topic', 'main')
                if text is None:
                    git('rm', '-q', page)
                elif isinstance(text, bytes):
                    (repository / page).write_bytes(text)
                else:
                    (repository / page).write_text(text, encoding='utf-8')
                git('add', '-A')
                git('commit', '-q', '-m', 'edit')
                git('checkout', '-q', '--detach', 'main')
                git('merge', '-q', '--no-ff', '-m', 'merge', 'topic')
                return self.run_script('--workflow', 'release', cwd=repository)[0]

            git('init', '-q', '-b', 'main')
            (repository / 'docs/use').mkdir(parents=True)
            (repository / 'docs/use/prose.md').write_text('Prose.\n', encoding='utf-8')
            (repository / 'docs/use/marked.md').write_text(
                '<!-- executable-example -->\n```sh\nconvolver\n```\n', encoding='utf-8'
            )
            git('add', '.')
            git('commit', '-q', '-m', 'base')
            self.assertEqual(
                merged('docs/use/prose.md', 'Changed prose.\n'),
                'build=false\npackage=false\nfull=true\nproving=false\n',
            )
            self.assertEqual(
                merged('docs/use/marked.md', 'No commands now.\n'),
                'build=true\npackage=true\nfull=true\nproving=true\n',
            )
            self.assertEqual(
                merged('docs/use/prose.md', '<!-- refused-example -->\n```sh\nconvolver\n```\n'),
                'build=true\npackage=true\nfull=true\nproving=true\n',
            )
            self.assertEqual(
                merged('docs/use/added.md', 'New prose.\n'), 'build=false\npackage=false\nfull=true\nproving=false\n'
            )
            self.assertEqual(
                merged('docs/use/marked.md', None), 'build=true\npackage=true\nfull=true\nproving=true\n'
            )  # Deleted.
            self.assertEqual(
                merged('docs/use/prose.md', None), 'build=false\npackage=false\nfull=true\nproving=false\n'
            )
            # A page that cannot be read counts as marked, even when the other side is prose.
            self.assertEqual(
                merged('docs/use/prose.md', b'\xff<!-- prose -->\n'),
                'build=true\npackage=true\nfull=true\nproving=true\n',
            )


class CarryForward(unittest.TestCase):
    """CI-53: a push carries a passed result forward when nothing the workflow
    needs changed since its last full run; CI-54: drafts run Linux only."""

    REPOSITORY = 'owner/name'
    BASE = 'a' * 40
    HEAD = 'b' * 40
    MAIN = 'c' * 40  # The main commit both runs merge the branch into.

    def setUp(self):
        environment = {
            'GITHUB_TOKEN': 'token',
            'GITHUB_REPOSITORY': self.REPOSITORY,
            'GITHUB_RUN_ID': '99',
            'GITHUB_RUN_ATTEMPT': '1',
            'GITHUB_REF': 'refs/heads/main',
            'GITHUB_SHA': self.HEAD,
        }
        patcher = mock.patch.dict(os.environ, environment)
        patcher.start()
        self.addCleanup(patcher.stop)
        self.runs = [
            self.run_record(99, self.HEAD),  # This run: never compared with.
            self.run_record(7, self.BASE, proving=False),  # Carried or draft-limited.
            self.run_record(5, self.BASE),
        ]
        self.comparison = {'status': 'ahead', 'files': [{'filename': 'TODO.md'}]}
        self.comparisons = {}  # 'old...new': answer, where it differs.
        self.contents = {}  # (path, commit): text, as GitHub returns it.
        self.requests = []
        patcher = mock.patch.object(ci_scope, 'github', self.github)
        patcher.start()
        self.addCleanup(patcher.stop)
        # Nothing recorded for this code unless a test says so (CI-147).
        patcher = mock.patch.object(ci_scope, 'tested_code', lambda workflow, pffft=True: None)
        patcher.start()
        self.addCleanup(patcher.stop)
        self.merged_into = self.MAIN
        self.real_pull_request_base = ci_scope.pull_request_base
        patcher = mock.patch.object(ci_scope, 'pull_request_base', lambda: self.merged_into)
        patcher.start()
        self.addCleanup(patcher.stop)

    def run_record(self, number, sha, *, proving=True, tested=MAIN, conclusion='success'):
        return {
            'id': number,
            'conclusion': conclusion,
            'head_sha': sha,
            'html_url': f'https://example.invalid/{number}',
            'head_repository': {'full_name': self.REPOSITORY},
            'proving': proving,
            'tested': tested,
            'status': 'completed',
            'updated_at': self.ended(number),
        }

    @staticmethod
    def ended(number):
        """Each run's jobs end a minute after those of the run before."""
        return f'2027-01-01T01:{number % 60:02}:00Z'

    def github(self, path):
        self.requests.append(path)
        if '/contents/' in path:
            # A file at a commit (CI-69): its text, None for a file the
            # commit lacks (404), or an exception to raise.
            name, _, ref = path.split('/contents/')[1].partition('?ref=')
            text = self.contents.get((name, ref))
            if isinstance(text, Exception):
                raise text
            if text is None:
                raise urllib.error.HTTPError(path, 404, 'Not Found', None, None)
            content = base64.b64encode(text.encode('utf-8')).decode('ascii')
            return {'type': 'file', 'encoding': 'base64', 'content': content}
        if '/compare/' in path:
            return self.comparisons.get(path.split('/compare/')[1], self.comparison)
        if '/check-runs/' in path:
            # The scope job's notices; its id is the run's number times ten.
            number = int(path.split('/check-runs/')[1].split('/')[0]) // 10
            run = next(run for run in self.runs if run['id'] == number)
            notes = [{'title': 'Something else', 'message': 'x'}]
            if run['tested']:
                notes.append({'title': ci_scope.BASE_TITLE, 'message': run['tested'] + '\n'})
            if run.get('reused'):
                notes.append({'title': ci_scope.REUSED_TITLE, 'message': f'run {run["reused"]} passed in full on'})
            return notes
        if path.endswith('/artifacts?per_page=100'):
            return {'artifacts': []}
        if path.endswith('/jobs?filter=all&per_page=100'):
            number = int(path.split('/runs/')[1].split('/')[0])
            run = next(run for run in self.runs if run['id'] == number)
            conclusion = 'success' if run['proving'] else 'skipped'
            steps = [{'name': 'Run actions/checkout@v7', 'conclusion': 'success'}]
            steps.append({'name': ci_scope.PROVING_STEP, 'conclusion': conclusion})
            scope = {'name': 'scope', 'id': number * 10, 'steps': steps}
            built = 'skipped' if run.get('reused') else run['conclusion']
            sdk = {'name': 'sdk', 'id': 1, 'conclusion': built, 'steps': []}
            sdk |= {'started_at': self.ended(number), 'completed_at': self.ended(number)}
            return {'total_count': 2, 'jobs': [sdk, scope]}
        if re.search(r'/runs/\d+$', path):
            return next(run for run in self.runs if path.endswith(f'/{run["id"]}'))
        event = 'push' if 'branch=main&' in path else 'pull_request'
        return {'total_count': len(self.runs), 'workflow_runs': [{**run, 'event': event} for run in self.runs]}

    def pull_request(self, *, draft=False, repository=REPOSITORY):
        return {
            'pull_request': {
                'draft': draft,
                'head': {'ref': 'topic', 'sha': self.HEAD, 'repo': {'full_name': repository}},
            }
        }

    def test_compares_with_the_last_full_passed_run(self):
        paths, run = ci_scope.carried_from('vst3', 'pull_request', self.pull_request())
        self.assertEqual((paths, run['id']), (['TODO.md'], 5))
        self.assertIn('/workflows/vst3.yml/runs?branch=topic&created=', self.requests[0])
        self.assertTrue(self.requests[-1].endswith(f'/compare/{self.BASE}...{self.HEAD}'))
        self.requests.clear()
        paths, run = ci_scope.carried_from('vst3', 'push', {})
        self.assertEqual(run['id'], 5)
        self.assertIn('/workflows/vst3.yml/runs?branch=main&created=', self.requests[0])
        self.assertFalse(any('/check-runs/' in path for path in self.requests))
        # A run of another repository's branch of the same name is passed over.
        self.runs[2]['head_repository'] = {'full_name': 'fork/name'}
        self.runs.append(self.run_record(3, self.BASE))
        _, run = ci_scope.carried_from('vst3', 'pull_request', self.pull_request())
        self.assertEqual(run['id'], 3)
        # The same commit (a pull request marked ready again): nothing changed.
        self.comparison = {'status': 'identical', 'files': []}
        self.assertEqual(ci_scope.carried_from('vst3', 'pull_request', self.pull_request())[0], [])

    def test_a_newer_failure_hides_an_older_pass(self):
        """jrp's sequence, 23 November 2026: full run 5 passes, full run 8
        fails, and a push that changes only TODO.md must not carry run 5's
        result: CI fetches tools and SDKs as it runs, so the failure can be
        real although no file the workflow needs changed."""
        self.runs.insert(1, self.run_record(8, self.HEAD, conclusion='failure'))
        for event, payload in (('pull_request', self.pull_request()), ('push', {})):
            paths, reason = ci_scope.carried_from('vst3', event, payload)
            self.assertIsNone(paths)
            self.assertIn('run 8 on', reason)
        self.runs[1]['conclusion'] = 'timed_out'
        self.assertIsNone(ci_scope.carried_from('vst3', 'pull_request', self.pull_request())[0])
        # A cancelled run (a newer push replaced it) hides nothing.
        self.runs[1]['conclusion'] = 'cancelled'
        self.assertEqual(ci_scope.carried_from('vst3', 'pull_request', self.pull_request())[1]['id'], 5)
        # Once the workflow passes in full again, that pass stands.
        self.runs[1]['conclusion'] = 'failure'
        self.runs.insert(1, self.run_record(9, self.HEAD))
        self.assertEqual(ci_scope.carried_from('vst3', 'pull_request', self.pull_request())[1]['id'], 9)
        # A pass that did not run in full (carried, or a draft's) does not.
        self.runs[1]['proving'] = False
        self.assertIn('run 8 on', ci_scope.carried_from('vst3', 'pull_request', self.pull_request())[1])

    def test_a_reused_pass_hides_no_failure_that_ended_after_it(self):
        """CI-147: run 9 reused a full pass in seconds while the older run 8
        was still going, which then failed."""
        self.runs.insert(1, dict(self.run_record(9, self.HEAD), reused=5))
        self.assertEqual(ci_scope.carried_from('vst3', 'push', {})[1]['id'], 9)
        self.runs.insert(2, self.run_record(8, self.HEAD, conclusion='failure'))
        paths, reason = ci_scope.carried_from('vst3', 'push', {})
        self.assertIsNone(paths)
        self.assertIn('run 8 on main failed', reason)
        # A run that ran its jobs after the failure ends it.
        self.runs.insert(2, self.run_record(10, self.HEAD, proving=False))
        self.assertEqual(ci_scope.carried_from('vst3', 'push', {})[1]['id'], 9)

    def test_renames_count_both_names(self):
        self.comparison['files'] = [{'filename': 'docs/new.md', 'previous_filename': 'portable/old.cpp'}]
        paths, _ = ci_scope.carried_from('regression', 'pull_request', self.pull_request())
        self.assertEqual(paths, ['docs/new.md', 'portable/old.cpp'])

    def test_nothing_carried(self):
        def why(event='pull_request', payload=None):
            paths, reason = ci_scope.carried_from('vst3', event, self.pull_request() if payload is None else payload)
            self.assertIsNone(paths)
            return reason

        self.assertIn('another repository', why(payload=self.pull_request(repository='fork/name')))
        self.assertIn('carry nothing', why('workflow_dispatch'))
        for status in ('diverged', 'behind'):
            self.comparison['status'] = status
            self.assertIn('not an ancestor', why())
        self.comparison = {'status': 'ahead', 'files': [{'filename': f'f{n}'} for n in range(300)]}
        self.assertIn('more than 299 files', why())
        self.runs[2]['proving'] = False
        self.assertIn('no full passed run', why())
        with mock.patch.dict(os.environ, {'GITHUB_RUN_ATTEMPT': '2'}):
            self.assertIn('re-ran', why())
        with mock.patch.dict(os.environ, {'GITHUB_TOKEN': ''}):
            self.assertIn('no token', why())
        with mock.patch.object(ci_scope, 'github', side_effect=OSError('refused')):
            self.assertIn('could not look up', why())
        self.runs[2]['proving'] = True
        self.comparison = {'status': 'ahead', 'files': [{'filename': 'TODO.md'}]}
        self.merged_into = None
        self.assertIn('tests against is unknown', why())
        self.merged_into = self.MAIN
        self.runs[2]['tested'] = None
        self.assertIn('recorded no main commit', why())

    def test_main_moved_since_the_full_run(self):
        """jrp's sequence, 23 November 2026: a code change passes in full,
        main moves on, and a documentation follow-up on the pull request
        carries the earlier result, which tested the branch with the earlier
        main, only when nothing that landed on main needs the workflow."""
        moved = 'd' * 40
        self.merged_into = moved
        on_main = f'{self.MAIN}...{moved}'

        def carried(*files, status='ahead'):
            self.comparisons[on_main] = {'status': status, 'files': [{'filename': name} for name in files]}
            return ci_scope.carried_from('vst3', 'pull_request', self.pull_request())

        # A shared header on main: it counts as changed, so VST3 runs.
        paths, _ = carried('include/convolver/engine.hpp', 'VERSION')
        self.assertEqual(paths, ['TODO.md', 'include/convolver/engine.hpp'])
        self.assertTrue(self.requests[-1].endswith(f'/compare/{on_main}'))
        # Documentation and the version bot's VERSION on main: it stands.
        self.assertEqual(carried('docs/use/limits.md', 'VERSION')[0], ['TODO.md', 'docs/use/limits.md'])
        # main rewritten, or too much to list: nothing is carried.
        self.assertIn('on main since run 5, cccccccccccc is not an ancestor', carried(status='diverged')[1])
        self.assertIn('more than 299 files', carried(*(f'f{n}' for n in range(300)))[1])
        # main() runs VST3 for the header and records the new main commit.
        self.comparisons[on_main] = {'status': 'ahead', 'files': [{'filename': 'include/convolver/engine.hpp'}]}
        with tempfile.TemporaryDirectory() as temporary:
            output, payload = Path(temporary) / 'output', Path(temporary) / 'event.json'
            payload.write_text(json.dumps(self.pull_request()), encoding='utf-8')
            stdout = io.StringIO()
            environment = {'GITHUB_EVENT_PATH': str(payload), 'GITHUB_STEP_SUMMARY': ''}
            with mock.patch.dict(os.environ, environment), mock.patch.object(
                # Code one platform builds: a full run, which records the base.
                ci_scope,
                'changed_files',
                return_value=['portable/audio_toolbox.cpp', 'TODO.md'],
            ), mock.patch('sys.stdout', stdout):
                ci_scope.main(['--event', 'pull_request', '--workflow', 'vst3', '--github-output', str(output)])
            answer = dict(line.split('=', 1) for line in output.read_text(encoding='utf-8').splitlines())
        self.assertEqual((answer['build'], answer['proving']), ('true', 'true'))
        self.assertIn(f'::notice title={ci_scope.BASE_TITLE}::{moved}\n', stdout.getvalue())

    def test_pull_request_base(self):
        merge = subprocess.CompletedProcess([], 0, stdout=f'{self.HEAD} {self.MAIN} {self.BASE}\n')
        single = subprocess.CompletedProcess([], 0, stdout=f'{self.HEAD} {self.MAIN}\n')
        real = self.real_pull_request_base
        with mock.patch.object(subprocess, 'run', return_value=merge):
            self.assertEqual(real(), self.MAIN)
        with mock.patch.object(subprocess, 'run', return_value=single):
            self.assertIsNone(real())
        with mock.patch.object(subprocess, 'run', side_effect=OSError('no git')):
            self.assertIsNone(real())

    def answer(self, event, changed, since, workflow='vst3', *, draft=False):
        """What main() writes for a run, given the pull request's files and
        those changed since the last full run (None: nothing to carry)."""
        with tempfile.TemporaryDirectory() as temporary:
            output, payload = Path(temporary) / 'output', Path(temporary) / 'event.json'
            payload.write_text(
                json.dumps(self.pull_request(draft=draft) if event == 'pull_request' else {}), encoding='utf-8'
            )
            run = dict(
                self.run_record(5, self.BASE), compared=[self.BASE] + ([self.MAIN] if event == 'pull_request' else [])
            )
            carried = (since, run) if since is not None else (None, 'no run')
            environment = {'GITHUB_EVENT_PATH': str(payload), 'GITHUB_STEP_SUMMARY': ''}
            with mock.patch.dict(os.environ, environment), mock.patch.object(
                ci_scope, 'changed_files', return_value=changed
            ), mock.patch.object(ci_scope, 'carried_from', return_value=carried), mock.patch('sys.stdout'):
                ci_scope.main(['--event', event, '--workflow', workflow, '--github-output', str(output)])
            return dict(line.split('=', 1) for line in output.read_text(encoding='utf-8').splitlines())

    def test_au_pffft_scope(self):
        """CI-115: portable DSP adds just PFFFT. A full AU job can add it too."""

        def scope(paths, since=None, *, draft=False):
            return self.answer('pull_request', paths, since, 'au', draft=draft)

        engine = ['portable/engine.cpp']
        editor = ['tests/au/editor_tests.mm']
        for path in (
            *engine,
            'include/convolver/engine.hpp',
            'portable/partitions.cpp',
            'portable/fft.hpp',
            'portable/fft_setup_cache.hpp',
            'portable/fft_pffft.cpp',
            'portable/fft_fftw.cpp',
            'portable/fft_ooura_transform.hpp',
            'portable/fft_future.cpp',
            'portable/attenuation.cpp',
            'portable/figure_cache.hpp',
            'portable/kernels.inc',
            'portable/kernels_avx2.cpp',
            'portable/routed_kernels.hpp',
            'portable/host_processor.cpp',
            'tests/plugins/harness.cpp',
            'tests/plugins/harness.hpp',
            'tests/native/oracle.hpp',
        ):
            with self.subTest(path=path):
                result = scope([path, 'docs/develop/ci.md'])
                self.assertEqual(
                    (result['build'], result['full'], result['pffft'], result['proving']),
                    ('true', 'false', 'true', 'false'),
                )

        for paths in (
            editor + engine,
            ['portable/fft_accelerate.cpp'],
            ['portable/third_party/ooura/fftsg.cpp'],
            ['cmake/ConvolverPffft.cmake'],
            ['CMakePresets.json'],
            ['CMakeLists.txt'],
            ['plugins/au/CMakeLists.txt'],
            ['packaging/release-policy.json'],
            ['.github/workflows/au.yml'],
            [],
            None,
        ):
            with self.subTest(paths=paths):
                result = scope(paths)
                self.assertEqual((result['full'], result['pffft'], result['proving']), ('true', 'true', 'true'))

        for paths in (
            editor,
            ['plugins/editor/mac/setting_rows.mm'],
            ['portable/window_model.cpp'],
            ['portable/host_report.cpp'],
            ['portable/host_report_codec.cpp'],
            ['portable/config_parse.cpp'],
            # CI-122: native tests the AU suite does not build.
            ['tests/native/fft_tests.cpp'],
            ['tests/native/engine_tests.cpp'],
            ['tests/native/pffft_allocation/pffft.c'],
            ['tests/native/transition_stress.cpp'],
            ['TODO.md'],
            ['docs/develop/fft-backends.md'],
            ['plugins/vst3/processor.cpp'],
        ):
            with self.subTest(paths=paths):
                self.assertEqual(scope(paths)['pffft'], 'false')
        self.assertEqual(scope(editor)['full'], 'true')
        self.assertEqual(scope(['portable/fft_pffft.cpp'], ['portable/fft_pffft.cpp'])['pffft'], 'true')
        for paths in (engine, editor + engine, None):
            result = scope(paths, draft=True)
            self.assertEqual((result['full'], result['pffft']), ('false', 'false'))

        self.assertEqual(scope(editor + engine, ['TODO.md'])['pffft'], 'false')
        self.assertEqual(scope(editor + engine, engine)['pffft'], 'true')
        for event in ('push', 'workflow_dispatch', 'schedule'):
            self.assertEqual(self.answer(event, None, None, 'au')['pffft'], 'true')
        self.assertEqual(self.answer('push', None, ['TODO.md'], 'au')['pffft'], 'false')

    def test_pull_request_decisions(self):
        # Code that one platform alone builds, so a ready pull request runs
        # every platform; portable code is below (CI-84).
        code = ['portable/audio_toolbox.cpp']
        # Only documentation since the last full run: the result stands.
        self.assertEqual(
            self.answer('pull_request', code, ['TODO.md']),
            {'build': 'false', 'package': 'false', 'full': 'true', 'proving': 'false'},
        )
        # Nothing changed at all (marked ready again, say): it stands too.
        self.assertEqual(self.answer('pull_request', code, [])['build'], 'false')
        # Another format's files: this workflow's result stands, that one runs.
        self.assertEqual(self.answer('pull_request', code, ['plugins/au/adapter.mm'])['build'], 'false')
        self.assertEqual(self.answer('pull_request', code, ['plugins/au/adapter.mm'], 'au')['build'], 'true')
        # Candidate-only files since then: the candidates run, this
        # workflow's result stands although the pull request needs both.
        both = ['portable/host.cpp', 'scripts/release/candidate.py']
        self.assertEqual(self.answer('pull_request', both, ['scripts/release/candidate.py'])['build'], 'false')
        self.assertEqual(
            self.answer('pull_request', both, ['scripts/release/candidate.py'], 'release')['package'], 'true'
        )
        # Code since then runs, and later pushes compare with it.
        self.assertEqual(self.answer('pull_request', code, code)['proving'], 'true')
        # No run to compare with: as before CI-53.
        self.assertEqual(self.answer('pull_request', code, None)['proving'], 'true')
        # A draft builds, on Linux only, and proves nothing for later pushes.
        self.assertEqual(
            self.answer('pull_request', code, code, draft=True),
            {'build': 'true', 'package': 'false', 'full': 'false', 'proving': 'false'},
        )
        # A page whose first-use commands a test runs counts as code once
        # carried unless its commands can be compared with the carried
        # commits (CI-96, below), whatever page_kind() says when comparing
        # with main: here GitHub has no earlier text.
        with mock.patch.object(ci_scope, 'commands_changed', return_value=False):
            self.assertEqual(self.answer('pull_request', code, ['README.md'])['build'], 'true')
        # A pull request this workflow does not need stays skipped.
        self.assertEqual(self.answer('pull_request', ['TODO.md'], code)['build'], 'false')
        # A ready pull request with portable code alone builds, without every
        # platform, so later pushes do not compare with it (CI-84).
        portable = ['portable/host.cpp']
        self.assertEqual(
            self.answer('pull_request', portable, portable),
            {'build': 'true', 'package': 'false', 'full': 'false', 'proving': 'false'},
        )

    def test_main_runs_everything_after_code(self):
        """jrp, 21 November 2026: main keeps the full run when code or tests
        change; a merge of documentation alone runs Lint."""
        self.assertEqual(self.answer('push', None, ['TODO.md', 'docs/develop/build.md'])['build'], 'false')
        self.assertEqual(self.answer('push', None, ['TODO.md'], 'release')['package'], 'false')
        # The version bot's commit after the previous merge is always there.
        self.assertEqual(self.answer('push', None, ['VERSION', 'CHANGELOG.md'])['build'], 'false')
        changes = (
            ['plugins/au/adapter.mm'],
            ['tests/plugins/fixtures.py'],
            ['portable/host.cpp'],
            # No workflow but Lint runs these, yet they are code and tests.
            ['scripts/reaper_check.py'],
            ['tests/reaper_check_tests.py'],
            ['.github/workflows/lint.yml'],
            ['.github/workflows/publish.yml'],
            ['README.md', 'VERSION'],
        )
        for since in changes:
            with self.subTest(since=since):
                self.assertEqual(
                    self.answer('push', None, since),
                    {'build': 'true', 'package': 'true', 'full': 'true', 'proving': 'true'},
                )
        self.assertEqual(self.answer('push', None, None)['proving'], 'true')

    def test_main_builds_the_candidates_only_when_a_pull_request_would(self):
        """CI-101 (jrp, 19 December 2026): after a merge, main builds the
        candidates only when the files changed since their last full run
        would build them on a pull request; every other workflow keeps the
        full post-merge run after code, and the overnight full CI builds the
        candidates each night that code changed."""
        skipped = {'build': 'false', 'package': 'false', 'full': 'true', 'proving': 'false'}
        built = {'build': 'true', 'package': 'true', 'full': 'true', 'proving': 'true'}
        for since in (
            ['portable/host.cpp'],
            ['portable/host.cpp', 'VERSION', 'TODO.md'],
            ['plugins/au/adapter.mm'],
            ['tests/native/engine_tests.cpp'],
            ['.github/workflows/vst3.yml'],
            ['VERSION'],
        ):
            with self.subTest(since=since):
                self.assertEqual(self.answer('push', None, since, 'release'), skipped)
                # The other workflows still run in full after code.
                if any(ci_scope.page_kind(path) != 'documentation' for path in since if path != 'VERSION'):
                    self.assertEqual(self.answer('push', None, since, 'vst3'), built)
        for since in (
            ['portable/host.cpp', 'CMakeLists.txt'],
            ['packaging/release-policy.json'],
            ['scripts/release/candidate.py'],
            ['plugins/editor/mac/window.mm'],
            ['.github/workflows/release.yml'],
        ):
            with self.subTest(since=since):
                self.assertEqual(self.answer('push', None, since, 'release'), built)
        # No full run of the candidates on main to compare with (the last
        # one failed, say): they build.
        self.assertEqual(self.answer('push', None, None, 'release'), built)
        # Started by hand (the overnight full CI does so), on a schedule or
        # on a tag: everything, as before.
        for event in ('workflow_dispatch', 'schedule'):
            self.assertEqual(self.answer(event, None, ['portable/host.cpp'], 'release')['package'], 'true')
        self.assertTrue(ci_scope.main_carries(['portable/host.cpp'], [self.BASE], workflow='release'))
        self.assertFalse(ci_scope.main_carries(['portable/host.cpp'], [self.BASE]))

    def test_ready_portable_log_says_how_to_run_the_other_platforms(self):
        """CI-122: a ready portable pull request's scope log says where the
        platforms it skips run, and how to run them sooner, in every
        workflow, also when it adds the Audio Unit PFFFT suite."""

        def log(workflow, path):
            printed = io.StringIO()
            with tempfile.TemporaryDirectory() as temporary:
                payload = Path(temporary) / 'event.json'
                payload.write_text(json.dumps(self.pull_request()), encoding='utf-8')
                environment = {'GITHUB_EVENT_PATH': str(payload), 'GITHUB_STEP_SUMMARY': ''}
                with mock.patch.dict(os.environ, environment), mock.patch('sys.stdout', printed):
                    ci_scope.main(['--event', 'pull_request', '--workflow', workflow, path])
            return printed.getvalue()

        hint = 'The other platforms run on main after the merge; to run them sooner, start the workflows by hand'
        for workflow, path in (
            ('vst3', 'portable/engine.cpp'),
            ('au', 'portable/engine.cpp'),
            ('vst3', 'portable/config_parse.cpp'),
        ):
            with self.subTest(workflow=workflow, path=path):
                text = log(workflow, path)
                self.assertIn('this ready pull request runs the Linux jobs', text)
                self.assertIn(hint, text)
        self.assertIn('also select the Audio Unit Release PFFFT suite', log('vst3', 'portable/engine.cpp'))
        self.assertIn('Audio Unit (CI-115): Release PFFFT only.', log('au', 'portable/engine.cpp'))

    def test_main_says_why_the_candidates_wait_for_the_night(self):
        """The scope log of a skipped post-merge candidate run says that code
        changed, why the candidates did not build and how to build them."""
        run = dict(self.run_record(5, self.BASE), compared=[self.BASE])

        def log(since):
            printed = io.StringIO()
            with mock.patch.dict(os.environ, {'GITHUB_EVENT_PATH': '', 'GITHUB_STEP_SUMMARY': ''}), mock.patch.object(
                ci_scope, 'carried_from', return_value=(since, run)
            ), mock.patch('sys.stdout', printed):
                ci_scope.main(['--event', 'push', '--workflow', 'release'])
            return printed.getvalue()

        text = log(['portable/host.cpp', 'VERSION'])
        self.assertIn('the result of run 5 stands', text)
        self.assertIn('Code changed since run 5, but nothing the candidates are built from', text)
        self.assertIn('builds them on main each night that code changed since its last full pass', text)
        # Code from an earlier merge, then documentation: the note names the
        # run it counts from, as the code is not this merge's.
        self.assertIn('Code changed since run 5', log(['portable/host.cpp', 'docs/develop/ci.md', 'VERSION']))
        self.assertIn('start "Plug-in distribution candidates" by hand on main', text)
        # Documentation alone: the result stands as before, with no such note.
        text = log(['TODO.md', 'VERSION'])
        self.assertIn('the result of run 5 stands', text)
        self.assertNotIn('CI-101', text)

    def test_a_guide_is_compared_with_the_commits_whose_results_are_carried(self):
        """CI-69: the last full run's guide showed an image, the next commit
        removed it and the last changed only prose. The candidates last ran
        on the page with the image, so they must run again: comparing with
        HEAD^1, which already lacked it, carried the result forward."""
        guide = 'docs/use/guide.md'
        with tempfile.TemporaryDirectory() as temporary:
            repository = Path(temporary)
            cwd = Path.cwd()
            os.chdir(repository)  # carried_versions() reads the page as checked out
            self.addCleanup(os.chdir, cwd)

            def commit(text, message):
                (repository / 'docs' / 'use').mkdir(parents=True, exist_ok=True)
                (repository / guide).write_text(text, encoding='utf-8')
                for args in (['add', '.'], ['commit', '-q', '-m', message]):
                    run_git(repository, *args)

            run_git(repository, 'init', '-q', '-b', 'main')
            with_image = '# Guide\n\n![The window](images/window.png)\n'
            commit(with_image, 'the full run passed here')
            commit('# Guide\n\nThe window.\n', 'image removed')
            commit('# Guide\n\nThe window, reworded.\n', 'prose only')
            self.assertFalse(ci_scope.guide_needs_candidates(guide), 'HEAD^1 alone lacks the image')

            self.contents[(guide, self.BASE)] = with_image
            self.assertFalse(ci_scope.main_carries([guide], [self.BASE]), 'the candidates must run again')
            self.assertEqual(self.answer('push', None, [guide], 'release')['package'], 'true')
            # A pull request: the image only in the main commit the earlier run merged into.
            self.contents[(guide, self.BASE)] = '# Guide\n'
            self.contents[(guide, self.MAIN)] = with_image
            self.assertTrue(
                ci_scope.decide([guide], 'release', ci_scope.carried_kind, [self.BASE, self.MAIN])['package']
            )
            # Through main(): a pull request the candidates run for, with only the guide changed since.
            needs = ['scripts/release/candidate.py', guide]
            self.assertEqual(self.answer('pull_request', needs, [guide], 'release')['build'], 'true')
            self.contents[(guide, self.MAIN)] = '# Guide\n'
            self.assertEqual(self.answer('pull_request', needs, [guide], 'release')['build'], 'false')
            # CI-81: the image in every text, with only the prose changed, carries the result.
            commit(with_image + 'Reworded.\n', 'prose beside the image')
            self.contents[(guide, self.BASE)] = with_image
            self.contents[(guide, self.MAIN)] = with_image + 'Other prose.\n'
            self.assertFalse(
                ci_scope.decide([guide], 'release', ci_scope.carried_kind, [self.BASE, self.MAIN])['package']
            )
            # Another image file in the main commit alone builds them.
            self.contents[(guide, self.MAIN)] = with_image.replace('window.png', 'door.png')
            self.assertTrue(
                ci_scope.decide([guide], 'release', ci_scope.carried_kind, [self.BASE, self.MAIN])['package']
            )
            commit('# Guide\n\nThe window, reworded.\n', 'prose only again')
            self.contents[(guide, self.BASE)] = '# Guide\n'
            self.contents[(guide, self.MAIN)] = with_image
            self.assertFalse(ci_scope.decide([guide], 'release', ci_scope.carried_kind, [self.BASE])['package'])

            # No image or example then or now: the result stands; a page new since then too.
            self.contents[(guide, self.MAIN)] = '# Guide\n'
            self.assertTrue(ci_scope.main_carries([guide], [self.BASE, self.MAIN]))
            del self.contents[(guide, self.BASE)], self.contents[(guide, self.MAIN)]
            self.assertTrue(ci_scope.main_carries([guide], [self.BASE]))
            # The earlier text cannot be read: the candidates run.
            for failure in (OSError('refused'), urllib.error.HTTPError('', 500, 'Server Error', None, None)):
                with self.subTest(failure=failure):
                    self.contents[(guide, self.BASE)] = failure
                    self.assertFalse(ci_scope.main_carries([guide], [self.BASE]))
            with mock.patch.dict(os.environ, {'GITHUB_TOKEN': ''}):
                self.assertFalse(ci_scope.main_carries([guide], [self.BASE]))
            # Answers that are not a whole file: one over 1 MB, a link, a folder.
            for answer in ({'type': 'file', 'encoding': 'none', 'content': ''}, {'type': 'symlink'}, []):
                with self.subTest(answer=answer), mock.patch.object(ci_scope, 'github', return_value=answer):
                    self.assertFalse(ci_scope.main_carries([guide], [self.BASE]))

    def test_a_commanded_page_is_compared_with_the_commits_whose_results_are_carried(self):
        """CI-96: DOC-80 (#590) and the 1.2.7 records (#599) changed
        documentation, README.md the only page in COMMANDED among it, yet
        each merge reran every workflow on main because a carried page in
        COMMANDED counted as code. Its first-use commands are
        now compared with its text at the carried commits, as a guide's
        examples are (CI-69)."""
        page = 'README.md'
        now = Path(page).read_text(encoding='utf-8')
        commands = ci_scope.FIRST_USE.search(now)
        self.assertIsNotNone(commands, 'README.md has no marked first-use commands')
        prose = now.replace('\n', '\nEarlier prose.\n', 1)
        changed = now[: commands.start(1)] + 'convolver --help\n' + now[commands.start(1) :]
        kind = ci_scope.classify(page)

        # The same commands at the earlier run's commit and its main commit: documentation.
        self.contents[(page, self.BASE)] = prose
        self.contents[(page, self.MAIN)] = prose
        self.assertEqual(ci_scope.carried_kind(page, [self.BASE, self.MAIN]), 'documentation')
        self.assertTrue(ci_scope.main_carries([page, 'VERSION', 'TODO.md'], [self.BASE]))
        code = ['portable/audio_toolbox.cpp']
        self.assertEqual(self.answer('pull_request', code, [page, 'TODO.md'])['build'], 'false')
        self.assertEqual(self.answer('push', None, [page, 'VERSION'])['build'], 'false')
        self.assertEqual(self.answer('push', None, [page, 'VERSION'], 'release')['package'], 'false')
        # The page in docs/use/ is packaged too: with its commands the same
        # it counts as a guide, whose examples and images decide the candidates.
        guide = 'docs/use/first-filter.md'
        text = Path(guide).read_text(encoding='utf-8')
        self.contents[(guide, self.BASE)] = text.replace('\n', '\nEarlier prose.\n', 1)
        self.contents[(guide, self.MAIN)] = text
        self.assertEqual(ci_scope.carried_kind(guide, [self.BASE, self.MAIN]), 'packaged')
        self.assertTrue(ci_scope.main_carries([guide], [self.BASE, self.MAIN]))
        altered = text + '\n<!-- executable-example -->\n```sh\nconvolver --version\n```\n'
        self.assertEqual(ci_scope.FIRST_USE.findall(altered), ci_scope.FIRST_USE.findall(text))
        self.contents[(guide, self.MAIN)] = altered
        self.assertEqual(ci_scope.carried_kind(guide, [self.BASE, self.MAIN]), 'packaged')
        self.assertFalse(ci_scope.main_carries([guide], [self.BASE, self.MAIN]), 'its example changed')
        self.assertEqual(ci_scope.carried_kind(guide, []), 'code')

        # Commands changed at either commit, a page missing from one, a
        # text that cannot be read, or no commits: code, as before.
        for base, main in ((changed, prose), (prose, changed), (None, prose), (OSError('refused'), prose)):
            with self.subTest(base=base, main=main):
                self.contents[(page, self.BASE)] = base
                self.contents[(page, self.MAIN)] = main
                self.assertEqual(ci_scope.carried_kind(page, [self.BASE, self.MAIN]), kind)
                self.assertEqual(self.answer('pull_request', code, [page])['build'], 'true')
        self.contents[(page, self.BASE)] = changed
        self.assertFalse(ci_scope.main_carries([page, 'VERSION'], [self.BASE]))
        self.assertEqual(self.answer('push', None, [page, 'VERSION'])['proving'], 'true')
        self.assertEqual(ci_scope.carried_kind(page), kind)
        with mock.patch.dict(os.environ, {'GITHUB_TOKEN': ''}):
            self.contents[(page, self.BASE)] = prose
            self.assertEqual(ci_scope.carried_kind(page, [self.BASE]), kind)

    def test_carried_kinds_reads_each_page_once(self):
        self.contents[('README.md', self.BASE)] = Path('README.md').read_text(encoding='utf-8')
        kind = ci_scope.carried_kinds([self.BASE])
        for _ in range(3):
            self.assertEqual(kind('README.md'), 'documentation')
        self.assertEqual(sum('/contents/README.md' in path for path in self.requests), 1)
        # A push to main asks main_carries() with the same answers.
        self.assertEqual(self.answer('push', None, ['README.md', 'VERSION'])['build'], 'false')
        self.assertEqual(sum('/contents/README.md' in path for path in self.requests), 2)

    def test_carried_from_names_the_commits_relied_on(self):
        _, run = ci_scope.carried_from('vst3', 'pull_request', self.pull_request())
        self.assertEqual(run['compared'], [self.BASE, self.MAIN])
        _, run = ci_scope.carried_from('vst3', 'push', {})
        self.assertEqual(run['compared'], [self.BASE])

    def test_draft_matrices(self):
        text = '[\n  # A comment\n  {"os": "ubuntu-latest"},\n  {"os": "macos-latest"},\n  {"os": "windows-2022"}\n]'
        self.assertEqual(
            ci_scope.matrix(text, full=True), [{'os': 'ubuntu-latest'}, {'os': 'macos-latest'}, {'os': 'windows-2022'}]
        )
        self.assertEqual(ci_scope.matrix(text, full=False), [{'os': 'ubuntu-latest'}])
        ready = text.replace('"macos-latest"}', '"macos-latest", "ready": true}')
        self.assertEqual(ci_scope.matrix(ready, full=False), [{'os': 'ubuntu-latest'}])
        self.assertEqual(
            ci_scope.matrix(ready, full=False, ready=True),
            [{'os': 'ubuntu-latest'}, {'os': 'macos-latest', 'ready': True}],
        )
        self.assertFalse(ci_scope.full_run('pull_request', self.pull_request(draft=True)))
        self.assertTrue(ci_scope.full_run('pull_request', self.pull_request()))
        self.assertTrue(ci_scope.full_run('push', {}))


class SameCode(unittest.TestCase):
    """CI-147: what passed on identical code shortly before is not run again."""

    REPOSITORY = 'owner/name'
    MATRIX = json.dumps(
        [
            {'os': 'ubuntu-latest', 'name': 'linux'},
            {'os': 'macos-latest', 'name': 'mac', 'ready': True},
            {'os': 'windows-latest', 'name': 'windows'},
        ]
    )
    SANITIZERS = ci_scope.RERUN_SKIPS['vst3']['sanitizers']
    LINUX = dict.fromkeys(('linux', 'Ardour (headless)', *SANITIZERS), 'success')
    EVERY = dict.fromkeys((*LINUX, 'mac', 'windows'), 'success')

    def setUp(self):
        environment = {
            'GITHUB_TOKEN': 'token',
            'GITHUB_REPOSITORY': self.REPOSITORY,
            'GITHUB_RUN_ID': '99',
            'GITHUB_RUN_ATTEMPT': '1',
            'GITHUB_STEP_SUMMARY': '',
            'GITHUB_REF': 'refs/heads/main',
            'GITHUB_SHA': 'b' * 40,
            'MATRIX': self.MATRIX,
        }
        self.runs = {}  # By number; of the same code unless they name other.
        self.on_main = []  # The workflow's newest runs on main.
        self.add_main(1, hours=20)
        self.requests = []
        self.changed = ['TODO.md']  # Since any earlier run.
        self.real_carried_from = ci_scope.carried_from
        self.real_tested_code = ci_scope.tested_code
        for patcher in (
            mock.patch.dict(os.environ, environment),
            mock.patch.object(ci_scope, 'github', self.github),
            mock.patch.object(ci_scope, 'carried_from', return_value=(None, 'no run')),
            mock.patch.object(ci_scope, 'pull_request_base', return_value='c' * 40),
            mock.patch.object(ci_scope, 'tested_code', self.code_here),
        ):
            patcher.start()
            self.addCleanup(patcher.stop)

    # This checkout's, worked out once.
    code_here = staticmethod(functools.cache(ci_scope.tested_code))

    def add(self, number, *, conclusion='success', proving=False, jobs=(), hours=1, **other):
        """A run whose jobs, {name: conclusion}, ended HOURS ago. Given the
        number of an earlier run, a later attempt of it: its jobs come after
        those of the attempts before."""
        ended = (dt.datetime.now(dt.timezone.utc) - dt.timedelta(hours=hours)).strftime('%Y-%m-%dT%H:%M:%SZ')
        listed = [
            {'id': number, 'name': name, 'conclusion': what, 'started_at': ended, 'completed_at': ended}
            for name, what in dict(jobs).items()
        ]
        before = self.runs.get(number, {'jobs': [], 'run_attempt': 0})
        self.runs[number] = {
            'id': number,
            'conclusion': conclusion,
            'status': 'completed' if conclusion else 'in_progress',
            'event': 'pull_request',
            'path': '.github/workflows/vst3.yml',
            'updated_at': ended,
            'run_attempt': before['run_attempt'] + 1,
            'html_url': f'https://example.invalid/{number}',
            'proving': proving,
            'jobs': before['jobs'] + listed,
            'fork': False,
            'code': 'this',
            'head_sha': 'a' * 40,
            'head_repository': {'full_name': self.REPOSITORY},
            **other,
        }
        return self.runs[number]

    def add_full(self, number, **other):
        """A run that ran every job, and passed."""
        return self.add(number, proving=True, **{'jobs': self.EVERY, **other})

    def add_hung(self, number, note='The job has exceeded the maximum execution time of 60m0s', **other):
        """A run with a job that lasted until it was cancelled."""
        run = self.add(number, **{'hours': 0.5, 'conclusion': 'cancelled', 'jobs': {'linux': 'cancelled'}, **other})
        run['jobs'][0]['started_at'] = '2026-12-31T00:00:00Z'
        run['note'] = note
        return run

    def add_main(self, number, **other):
        """A run on main, of other code."""
        self.on_main.append(self.add(number, **{'code': 'other', 'event': 'push', 'jobs': self.EVERY, **other}))

    def github(self, path):
        self.requests.append(path)
        if '/artifacts?name=' in path:
            code = 'other' if '-other&' in path else 'this'
            return {
                'artifacts': [
                    {
                        'workflow_run': {
                            'id': run['id'],
                            'repository_id': 1,
                            'head_repository_id': 2 if run['fork'] else 1,
                        },
                    }
                    for run in self.runs.values()
                    if run['code'] == code
                ]
            }
        if '/workflows/' in path:
            pulls = [run for run in self.runs.values() if run['event'] == 'pull_request']
            runs = pulls if 'branch=topic&' in path else [self.runs[run['id']] for run in self.on_main]
            # A hundred to a page, of no more than GitHub lists.
            first = 100 * (int(path.rpartition('&page=')[2]) - 1)
            return {'total_count': len(runs), 'workflow_runs': runs[first : first + 100] if first < 1000 else []}
        if '/compare/' in path:
            return {'status': 'ahead', 'files': [{'filename': name} for name in self.changed]}
        number = int(re.search(r'/(?:check-)?runs/(\d+)', path).group(1))
        run = self.runs[number]
        if '/check-runs/' in path:
            notes = [{'title': ci_scope.BASE_TITLE, 'message': 'c' * 40}, {'title': '', 'message': run.get('note')}]
            if run.get('reused'):
                notes.append({'title': ci_scope.REUSED_TITLE, 'message': f'run {run["reused"]} passed in full on'})
            return notes
        if '/artifacts?' in path:
            return {'artifacts': [{'name': f'tested-vst3-{run["code"]}'}] if run['code'] else []}
        if not path.endswith('/jobs?filter=all&per_page=100'):
            return run
        step = {'name': ci_scope.PROVING_STEP, 'conclusion': 'success' if run['proving'] else 'skipped'}
        scope = {'id': number, 'name': 'scope', 'conclusion': 'success', 'steps': [step], 'run_attempt': 2}
        # An earlier attempt's, and a job that was left out.
        first = {'id': number, 'name': 'scope', 'conclusion': 'success', 'steps': [], 'run_attempt': 1}
        skipped = {'id': number, 'name': 'matrix.name', 'conclusion': 'skipped', 'completed_at': run['updated_at']}
        jobs = [dict(job) for job in run['jobs']]
        return {'total_count': len(jobs) + 3, 'jobs': [first, scope, skipped, *jobs]}

    def carrying(self):
        """With CI-53's rule as well, which looks first."""
        return mock.patch.multiple(ci_scope, carried_from=self.real_carried_from)

    def answer(self, event='pull_request', changed=('portable/audio_toolbox.cpp',), *, draft=False, workflow='vst3'):
        """What main() writes, and prints, for a run that builds."""
        head = {'ref': 'topic', 'sha': 'b' * 40, 'repo': {'full_name': self.REPOSITORY}}
        with tempfile.TemporaryDirectory() as temporary:
            output, payload = Path(temporary) / 'output', Path(temporary) / 'event.json'
            payload.write_text(
                json.dumps({'pull_request': {'draft': draft, 'head': head}} if event == 'pull_request' else {}),
                encoding='utf-8',
            )
            printed = io.StringIO()
            here = Path.cwd()
            os.chdir(ROOT)
            try:
                with mock.patch.dict(os.environ, {'GITHUB_EVENT_PATH': str(payload)}), mock.patch.object(
                    ci_scope, 'changed_files', return_value=list(changed)
                ), contextlib.redirect_stdout(printed):
                    arguments = ['--event', event, '--workflow', workflow, '--github-output', str(output)]
                    ci_scope.main([*arguments, '--matrix', f'{workflow}=MATRIX'])
            finally:
                os.chdir(here)
            written = dict(line.split('=', 1) for line in output.read_text(encoding='utf-8').splitlines())
        written['entries'] = [entry['name'] for entry in json.loads(written.pop(workflow))]
        return written, printed.getvalue()

    def built(self, event='push'):
        """Whether the workflow runs, in whichever order GitHub lists the
        same runs."""
        found = []
        for _ in range(2):
            found.append(self.answer(event)[0]['build'] == 'true')
            self.runs = dict(reversed(self.runs.items()))
            self.on_main.reverse()
        self.assertEqual(*found)
        return found[0]

    def test_a_full_pass_of_the_same_code_stands(self):
        """jrp, 1 January 2027: main does not repeat what its pull request
        passed in full on identical code, and nor does a pull request."""
        self.add_full(5)
        for event in ('push', 'pull_request'):
            with self.subTest(event=event):
                written, printed = self.answer(event)
                self.assertEqual((written['build'], written['package']), ('false', 'false'))
                # A later push compares with this commit, whose code passed.
                self.assertEqual(written['proving'], 'true')
                # Only a run that has jobs to show is recorded.
                self.assertNotIn('code', written)
                self.assertIn('::notice title=CI-147 reused::run 5 passed in full', printed)

    def test_manual_and_scheduled_runs_never_reuse(self):
        self.add_full(5)
        for event in ('workflow_dispatch', 'schedule'):
            written, _ = self.answer(event)
            self.assertEqual((written['build'], written['full']), ('true', 'true'))
            self.assertEqual(len(written['entries']), 3)
            self.assertNotIn('code', written)
        self.assertEqual(self.requests, [])

    def test_main_repeats_what_no_full_run_passed(self):
        """A merge whose pull request ran Linux and one Mac runs everything."""
        self.add(5, jobs={**self.LINUX, 'mac': 'success'})
        written, printed = self.answer('push')
        self.assertEqual((written['build'], written['proving']), ('true', 'true'))
        self.assertEqual(written['entries'], ['linux', 'mac', 'windows'])
        self.assertNotIn('passed', written)
        self.assertRegex(written['code'], r'^tested-vst3-[0-9a-f]{64}$')
        self.assertIn('no full pass of this code', printed)

    def test_main_runs_after_a_failure_on_main(self):
        """Until the workflow has passed there since, whatever started the
        runs."""
        self.add_full(5)
        for event in ('push', 'workflow_dispatch', 'schedule'):
            with self.subTest(event=event):
                self.on_main.clear()
                self.add_main(1, hours=20)
                self.add_main(2, hours=8, event=event, jobs={'mac': 'failure'}, conclusion='failure')
                self.assertIn('run 2 on main failed', self.answer('push')[1])
                # Runs that skipped their jobs recover nothing: a merge of
                # documentation, or one that reused a full pass while the
                # failing run was still going.
                self.add_main(3, hours=9, jobs={})
                self.add_main(4, hours=7, jobs={}, proving=True)
                self.add_main(6, hours=6, conclusion='cancelled', jobs=self.LINUX)
                self.assertTrue(self.built())
                # Nor does a newer merge that ended before the failure, or
                # whose jobs ended partly before it.
                self.add_main(7, hours=8.5)
                self.assertTrue(self.built())
                self.add(7, hours=7.5, event='push', jobs={'mac': 'success'})
                self.assertTrue(self.built())
                self.add_main(8, hours=5)
                self.assertFalse(self.built())
        # A job that failed counts before its run ends, and in one cancelled.
        for conclusion in (None, 'cancelled'):
            self.on_main[:] = [self.runs[8]]
            self.add_main(9, hours=4, conclusion=conclusion, jobs={'mac': 'failure'})
            self.assertIn('run 9 on main failed', self.answer('push')[1])
            del self.runs[9]
        # A failed run being run again is no longer listed as failed.
        self.on_main[:] = [self.runs[8]]
        self.add_main(9, hours=0, conclusion=None, jobs={}, run_attempt=2)
        self.assertIn('run 9 on main is being run again', self.answer('push')[1])
        # Nothing but skips, or nothing at all, shows no pass.
        for numbers in ((4, 3), ()):
            self.on_main[:] = [self.runs[number] for number in numbers]
            self.assertIn('shows a pass there', self.answer('push')[1])
        # A fork's branch called main says nothing about main.
        self.on_main[:] = [self.runs[8]]
        fork = {'event': 'pull_request', 'head_repository': {'full_name': 'fork/name'}}
        self.add_main(10, hours=1, conclusion='failure', **fork)
        self.assertFalse(self.built())
        # It concerns main alone.
        self.on_main.clear()
        self.assertFalse(self.built('pull_request'))

    def test_any_run_on_main_can_end_a_failure(self):
        """jrp's cases, 2 January 2027: it is not the newest run that counts,
        but the one whose jobs ended last."""
        self.add_full(5)
        self.on_main.clear()
        # Run 10 starts first and ends last, after run 30 failed.
        self.add_main(10, hours=4)
        self.add_main(20, hours=8)
        self.add_main(30, hours=6, conclusion='failure', jobs={'mac': 'failure'})
        self.assertFalse(self.built())
        # A retry replaces its run's own failure, which ended before a night's.
        self.on_main.clear()
        self.add_main(20, hours=9, conclusion='failure', jobs={'mac': 'failure'})
        self.add_main(30, hours=8, conclusion='failure', jobs={'mac': 'failure'})
        self.assertTrue(self.built())
        self.add(20, hours=4, code='other', event='push', jobs=self.EVERY)
        self.assertFalse(self.built())
        # Not when it left a job as it was before the night failed.
        self.runs[20]['jobs'] = []
        self.add(20, hours=9, code='other', event='push', jobs=self.LINUX)
        self.add(20, hours=4, code='other', event='push', jobs={'mac': 'success'})
        self.assertTrue(self.built())

    def test_an_old_run_on_main_run_again(self):
        """jrp's cases, 2 January 2027: GitHub lists it where it was."""
        self.add_full(5)
        self.on_main.clear()
        for number in range(400, 100, -1):
            self.add_main(number, hours=number / 20)
        self.assertFalse(self.built())
        # The failure is on the third page.
        self.add(101, hours=3, code='other', event='push', conclusion='failure', jobs={'mac': 'failure'})
        self.assertIn('run 101 on main failed', self.answer('push')[1])
        # A pass since ends it, wherever it is listed.
        self.add(102, hours=2, code='other', event='push', jobs=self.EVERY)
        self.assertFalse(self.built())
        # A retry still going, which GitHub last updated before that pass.
        self.add(150, hours=7, code='other', event='push', conclusion=None, jobs={})
        self.assertIn('run 150 on main is being run again', self.answer('push')[1])
        # More runs than GitHub lists.
        self.on_main[:] = [self.runs[102]] * 1001
        self.assertIn('GitHub listed 1 of the 1001 runs on main', self.answer('push')[1])

    def test_nothing_stands_while_the_same_code_is_run_again(self):
        self.add_full(5)
        self.add(5, hours=0, conclusion=None, proving=True, jobs={})
        for event in ('push', 'pull_request'):
            self.assertTrue(self.built(event))
            self.assertIn('run 5 on the same code is being run again', self.answer(event)[1])

    def test_full_passes_that_do_not_stand(self):
        failed = {'linux': 'failure'}
        cases = {
            'failed since': lambda: (self.add_full(5), self.add(6, hours=0.5, conclusion='failure', jobs=failed)),
            'a job failed since, in a cancelled run': lambda: (
                self.add_full(5),
                self.add(6, hours=0.5, conclusion='cancelled', jobs=failed),
            ),
            'a job failed since, in an unfinished run': lambda: (
                self.add_full(5),
                self.add(6, hours=0.5, conclusion=None, jobs=failed),
            ),
            'a later run failed without a failed job': lambda: (
                self.add_full(5),
                self.add(6, hours=0.5, conclusion='startup_failure'),
            ),
            'too old': lambda: self.add_full(5, hours=25),
            'a fork': lambda: self.add_full(5, fork=True),
            'another workflow': lambda: self.add_full(5, path='.github/workflows/lv2.yml'),
            'by hand': lambda: self.add_full(5, event='workflow_dispatch'),
            'this run': lambda: self.add_full(99),
            'unfinished': lambda: self.add(5, conclusion=None, proving=True, jobs=self.LINUX),
            'cancelled': lambda: self.add(5, conclusion='cancelled', proving=True, jobs=self.LINUX),
            'a job hung since': lambda: (self.add_full(5), self.add_hung(6)),
            'more runs than are inspected': lambda: [self.add_full(5 + n) for n in range(21)],
            'more jobs than a page lists': lambda: self.add_full(5, jobs={**self.EVERY, 'x': 'success'}),
        }
        listed = self.github

        def paged(path):
            answer = listed(path)
            if any(job['name'] == 'x' for job in answer.get('jobs', []) if isinstance(job, dict) and 'jobs?' in path):
                return {**answer, 'total_count': 101}
            return answer

        for name, prepare in cases.items():
            for event in ('push', 'pull_request'):
                with self.subTest(name, event=event), mock.patch.object(ci_scope, 'github', paged):
                    self.runs = {1: self.runs[1]}
                    prepare()
                    self.assertTrue(self.built(event))
        self.runs = {1: self.runs[1]}
        self.add_full(5)
        with mock.patch.dict(os.environ, {'GITHUB_RUN_ATTEMPT': '2'}):
            self.assertTrue(self.built())
        for answer in (OSError('refused'), ValueError('not JSON'), [{}], [{'artifacts': None}], [None]):
            with mock.patch.object(ci_scope, 'github', side_effect=answer):
                written, printed = self.answer('push')
                self.assertEqual(written['build'], 'true')
                self.assertIn('could not look up', printed)

    def test_a_job_that_a_push_cancelled_has_no_verdict(self):
        """However long it ran: only one stopped at its time limit failed."""
        self.add_full(5)
        self.add_hung(6, note='The operation was canceled.')
        self.assertFalse(self.built())
        self.on_main.append(self.add_hung(7, code='other', event='schedule'))
        self.assertTrue(self.built())

    def test_a_carried_result_rests_on_the_jobs_it_reused(self):
        """CI-53 looks first, and must not skip what CI-147 would run: the
        run it compares with may have left jobs to others."""
        rest = {'mac': 'success', 'windows': 'success'}
        with self.carrying():
            self.add(10, hours=60, jobs=self.LINUX)
            self.add(20, hours=50, proving=True, jobs=rest)
            # Only files it does not need changed: it stands, of any age.
            self.changed = ['plugins/lv2/adapter.cpp']
            self.assertFalse(self.built('pull_request'))
            self.assertIn('the result of run 20 stands (CI-53)', self.answer()[1])
            # A retry of the draft's run failed on that code since.
            self.add(10, hours=4, conclusion='failure', jobs={'linux': 'failure'})
            self.assertTrue(self.built('pull_request'))
            self.assertIn('no standing pass on the code of run 20 for linux', self.answer()[1])
            self.add(10, hours=3, jobs={'linux': 'success'})
            self.assertFalse(self.built('pull_request'))
            # Nothing shows the jobs it reused.
            del self.runs[10]
            self.assertTrue(self.built('pull_request'))

    def test_a_repaired_failure_stops_nothing(self):
        """The same code pushed again repeats the one job that failed."""
        with self.carrying():
            self.changed = ['plugins/lv2/adapter.cpp']
            self.add(20, hours=50, proving=True, conclusion='failure', jobs={**self.EVERY, 'mac': 'failure'})
            self.assertTrue(self.built('pull_request'))
            self.add(21, hours=49, proving=True, jobs={'mac': 'success'})
            self.assertFalse(self.built('pull_request'))
            # A failure of other code on the branch since does, until it
            # passes in full again; one before the pass does not.
            self.add(19, hours=55, code='other', conclusion='failure', jobs={'mac': 'failure'})
            self.assertFalse(self.built('pull_request'))
            self.add(19, hours=40, code='other', conclusion='cancelled', jobs={'mac': 'failure'})
            self.assertTrue(self.built('pull_request'))
            self.add_full(22, hours=39)
            self.assertFalse(self.built('pull_request'))

    def test_main_carries_no_reused_result_that_failed_since(self):
        """A merge that reused a whole pull request run names that run."""
        rest = {'mac': 'success', 'windows': 'success'}
        with self.carrying():
            self.add(10, hours=60, code='other', jobs=self.LINUX)
            self.add(20, hours=50, code='other', proving=True, jobs=rest)
            self.add_main(30, hours=49, jobs={}, proving=True, code=None, reused=20)
            self.assertFalse(self.built())
            self.assertIn('the result of run 30 stands (CI-53)', self.answer('push')[1])
            self.add(10, hours=4, code='other', conclusion='failure', jobs={'linux': 'failure'})
            self.assertTrue(self.built())
            self.add(10, hours=3, code='other', jobs={'linux': 'success'})
            self.assertFalse(self.built())
            # A failed night counts, as for CI-147.
            self.add_main(40, hours=2, event='workflow_dispatch', conclusion='failure', jobs={'mac': 'failure'})
            self.assertTrue(self.built())
            self.add_main(41, hours=1.5, jobs={}, proving=True, code=None, reused=20)
            self.assertTrue(self.built())
            self.add_main(42, hours=1, event='schedule')
            self.assertFalse(self.built())
            # A run that names no run it reused proves nothing.
            self.on_main[:] = [self.runs[1]]
            self.add_main(43, hours=1, jobs={}, proving=True, code=None)
            self.assertTrue(self.built())

    def test_the_newest_verdict_decides_in_every_history(self):
        """A draft's Linux pass and a ready run that reuses it, then every
        pair of later Linux results, from retries of older and newer runs:
        whichever ended last decides, for both rules alike, in whichever
        order the runs were created and GitHub lists them."""
        rest = {'mac': 'success', 'windows': 'success'}
        later = list(itertools.product((9, 10, 25), ('success', 'failure')))
        with self.carrying():
            for first, second in itertools.product(later, repeat=2):
                for changed in (['TODO.md'], ['portable/host.cpp']):
                    with self.subTest(first=first, second=second, changed=changed):
                        self.changed = changed
                        self.runs = {1: self.runs[1]}
                        self.add(10, hours=5, jobs=self.LINUX)
                        self.add(20, hours=4, proving=True, jobs=rest)
                        for hours, (number, what) in ((3, first), (2, second)):
                            self.add(number, hours=hours, conclusion=what, jobs={'linux': what})
                        failed = second[1] == 'failure'
                        self.assertEqual(self.built(), failed)
                        self.assertEqual(self.built('pull_request'), failed)
                        if failed:
                            self.assertEqual(self.answer()[0]['entries'], ['linux'])

    def test_a_reused_job_keeps_its_own_verdict_and_age(self):
        """Draft run 10 passes Linux, and ready run 20 runs the rest. Main
        needs both: run 20 alone does not show that Linux still passes."""
        rest = {'mac': 'success', 'windows': 'success'}
        self.add(10, hours=4, conclusion='cancelled', jobs=self.LINUX)
        self.assertEqual(self.answer()[0]['entries'], ['mac', 'windows'])
        self.add(20, hours=2, proving=True, jobs=rest)
        self.assertFalse(self.built())
        # Someone runs 10 again, and Linux fails.
        self.add(10, hours=1, conclusion='failure', jobs={'linux': 'failure'})
        self.assertTrue(self.built())
        self.assertEqual(self.answer()[0]['entries'], ['linux'])
        # A later pass supersedes that failure, also in an older run.
        self.add(9, hours=0.5, jobs={'linux': 'success'})
        self.assertFalse(self.built())
        # Linux passed more than a day ago, the rest since.
        self.runs = {1: self.runs[1]}
        self.add(10, hours=25, jobs=self.LINUX)
        self.add(20, hours=23, proving=True, jobs=rest)
        self.assertTrue(self.built())
        # Nothing shows the Linux jobs at all.
        del self.runs[10]
        self.assertTrue(self.built())

    def test_marking_ready_keeps_the_drafts_linux_results(self):
        """The draft's run is cancelled as the ready one starts: the jobs it
        had finished count, those it had not run again."""
        self.add(5, conclusion='cancelled', jobs=self.LINUX)
        written, printed = self.answer()
        self.assertEqual(written['entries'], ['mac', 'windows'])
        self.assertEqual(written['passed'].split(), ['ardour', 'sanitizers'])
        self.assertEqual((written['build'], written['full'], written['proving']), ('true', 'true', 'true'))
        self.assertIn('::notice title=CI-147 reused::passed on the same code in run 5: Ardour (headless);', printed)
        for name in self.LINUX:
            self.assertIn(f'  {name} (run 5, https://example.invalid/5)', printed)
        # One unfinished sanitizer entry: that job runs again, whole.
        del self.runs[5]
        self.add(5, conclusion='cancelled', jobs={**self.LINUX, self.SANITIZERS[1]: 'cancelled'})
        written, printed = self.answer()
        self.assertEqual(written['passed'].split(), ['ardour'])
        self.assertNotIn(f'  {self.SANITIZERS[0]} (run', printed)
        # Nothing left of the matrix: its job is skipped, as GitHub refuses
        # an empty one.
        written, _ = self.answer(draft=True)
        self.assertEqual((written['entries'], written['passed'].split()), ([], ['ardour', 'vst3']))

    def test_a_run_with_no_job_left(self):
        """It prepares nothing for them (the VST3 SDK), and is recorded only
        when it completes a full pass, for main to find."""
        self.add(5, jobs=self.EVERY)
        written, printed = self.answer(draft=True)
        self.assertEqual((written['build'], written['proving']), ('false', 'false'))
        self.assertNotIn('code', written)
        self.assertIn('This workflow (vst3) is skipped.', printed)
        written, _ = self.answer()
        self.assertEqual((written['build'], written['proving']), ('false', 'true'))
        self.assertIn('code', written)
        self.add(6, proving=True)
        self.assertFalse(self.built())
        # The native Windows job is not among those left out one by one.
        del self.runs[6]
        self.runs[5]['path'] = '.github/workflows/regression.yml'
        for draft, build in ((True, 'false'), (False, 'true')):
            with mock.patch.dict(ci_scope.RERUN_SKIPS, {'regression': {'regression': None}}):
                self.assertEqual(self.answer(workflow='regression', draft=draft)[0]['build'], build)
        # An Audio Unit run without a Mac job.
        for draft, changed in ((True, 'portable/audio_toolbox.cpp'), (False, 'portable/host_report.cpp')):
            self.assertNotIn('code', self.answer(changed=[changed], workflow='au', draft=draft)[0])

    def test_the_code_a_run_tests(self):
        """The name changes with any file but documentation, which the
        candidates alone package, and the version bot's VERSION."""
        with tempfile.TemporaryDirectory() as temporary, mock.patch.dict(os.environ, CLEAN, clear=True):
            root = Path(temporary)

            def git(*arguments):
                subprocess.run(['git', *arguments], cwd=root, check=True, capture_output=True, env=CLEAN)

            def names(**files):
                for name, text in files.items():
                    (root / name.replace('_', '.', 1)).write_text(text, encoding='utf-8')
                git('add', '-A')
                git('-c', 'user.name=t', '-c', 'user.email=t@example.invalid', 'commit', '-qm', 'x', '--allow-empty')
                here = Path.cwd()
                os.chdir(root)
                try:
                    return self.real_tested_code('vst3'), self.real_tested_code('release')
                finally:
                    os.chdir(here)

            git('init', '-q')
            names(a_cpp='1', TODO_md='1', VERSION='1')
            first = names()
            # A commit that changes VERSION itself (a pull request's merge
            # commit, say) counts it; one on top of the bot's does not.
            self.assertNotEqual(names(VERSION='2')[0], first[0])
            self.assertEqual(names(), first)
            documented = names(TODO_md='2')
            self.assertEqual(documented[0], first[0])
            self.assertNotEqual(documented[1], first[1])
            # README.md's commands are run by a build test.
            self.assertNotEqual(names(README_md='1')[0], first[0])
            self.assertNotEqual(names(a_cpp='2')[0], first[0])
            # Without VERSION nothing can be built, so nothing is looked up.
            (root / 'VERSION').unlink()
            self.assertEqual(names(), (None, None))
            names(VERSION='2')
            self.assertEqual(self.real_tested_code('au')[:10], 'tested-au-')
            self.assertEqual(self.real_tested_code('au', pffft=False)[:24], 'tested-au-without-pffft-')
        with mock.patch.object(ci_scope, 'git', side_effect=ci_scope.GitError('no commit')):
            self.assertIsNone(self.real_tested_code('vst3'))

    def test_an_audio_unit_run_without_pffft_does_not_stand_for_main(self):
        """main always runs the PFFFT suite (CI-115), so a pull request run
        that left it out has another name."""
        name = self.answer('push', workflow='au')[0]['code']
        self.assertRegex(name, r'^tested-au-[0-9a-f]{64}$')
        window = self.answer(changed=['tests/au/editor_tests.mm'], workflow='au')[0]['code']
        self.assertEqual(window, name.replace('tested-au-', 'tested-au-without-pffft-'))
        engine = self.answer(changed=['portable/engine.cpp', 'tests/au/editor_tests.mm'], workflow='au')[0]['code']
        self.assertEqual(engine, name)


if __name__ == '__main__':
    unittest.main()
