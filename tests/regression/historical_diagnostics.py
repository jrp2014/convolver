#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Test recovered stream-error classification against real iostream states.

Extract only the ordered bad/fail clauses; parsing and Windows I/O are not run.
"""

import re
import subprocess
import tempfile
from pathlib import Path

from harness_build import compile_harness

ROOT = Path(__file__).resolve().parents[2]


def main():
    methods = []
    for index, name in enumerate(('channelpaths.cpp', 'convolution.cpp')):
        text = (ROOT / 'historical/convolution' / name).read_text(encoding='utf-8')
        clause = r'else if \(config_?\(\)\.(?:fail|bad)\(\)\)\s*\{.*?\}'
        pattern = clause + r'\s*' + clause
        clauses = re.search(pattern, text, re.DOTALL).group()
        clauses = clauses.replace('config_()', 'stream').replace('config()', 'stream')
        clauses = re.sub(
            r'throw (?:channelPaths|convolutionList)Exception\("([^"]+)", \w+\);', r'return "\1";', clauses
        )
        methods.append(
            'std::string classify' + str(index) + '(std::istream& stream) { if(false) {} ' + clauses + ' return "ok"; }'
        )
    code = (
        '#include <sstream>\n#include <iostream>\n#include <string>\n'
        + '\n'.join(methods)
        + r"""
int main() {
    int count=0;
    for(auto classify : {classify0, classify1}) {
        for(auto state : {std::ios::goodbit, std::ios::failbit, std::ios::badbit,
                          std::ios::iostate(std::ios::badbit | std::ios::failbit)}) {
            std::istringstream stream;
            stream.setstate(state);
            const auto got=classify(stream);
            const auto expected=(state & std::ios::badbit) ? "Fatal" : (state & std::ios::failbit) ? "Bad" : "ok";
            if(got.find(expected)!=0) {std::cerr<<got<<" expected "<<expected<<'\n'; return 1;}
            ++count;
        }
    }
    std::cout<<"PASS "<<count<<" historical diagnostic cases\n";
}
"""
    )
    with tempfile.TemporaryDirectory(prefix='convolver-diagnostics-') as tmp:
        cpp = Path(tmp) / 'test.cpp'
        exe = Path(tmp) / 'test'
        cpp.write_text(code, encoding='utf-8')
        compile_harness([cpp], exe)
        return subprocess.run([str(exe)], check=False).returncode


if __name__ == '__main__':
    raise SystemExit(main())
