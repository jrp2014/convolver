# SPDX-License-Identifier: GPL-2.0-or-later
"""Scratch-only Windows before/after probe on ROBUST-15."""

import subprocess
from pathlib import Path

test = ['ctest', '--test-dir', 'build', '-C', 'Release', '-V', '-R', '^vst3\\.adapter$']
before = subprocess.run(test, capture_output=True, text=True, errors='replace', check=False)
print(before.stdout, flush=True)
assert (
    before.returncode != 0
    and 'FAILED chosen_file_on_wider_bus: the report does not name the list entry:' in before.stdout
)
p = Path('tests/vst3/adapter_tests.cpp')
s = p.read_text()
old = '    for (const auto& [label, value] : shown(c.report()).reference)'
new = """    const auto report = c.report();
    require(report.has_value(), "the controller returned no report for the chosen list");
    std::cout << "named report: " << report->reference.size() << " reference rows\\n";
    for (const auto& [label, value] : report->reference)
        std::cout << "reference: " << label << ": " << value << "\\n";
    for (const auto& [label, value] : report->reference)"""
assert s.count(old) == 1
p.write_text(s.replace(old, new))
subprocess.run(['cmake', '--build', 'build', '--config', 'Release', '--target', 'convolver_vst3_tests'], check=True)
after = subprocess.run(test, capture_output=True, text=True, errors='replace', check=False)
print(after.stdout, flush=True)
assert after.returncode == 0 and 'reference: List entry: ' in after.stdout
