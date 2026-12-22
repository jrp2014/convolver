# SPDX-License-Identifier: GPL-2.0-or-later
# ruff: noqa: S101, PLW0603, PTH123
"""Scratch: say on stderr which step runs and how long the listener took to start."""

import re
import sys

path = sys.argv[1]
with open(path, encoding='utf-8', newline='') as f:
    text = f.read()


def once(old, new):
    global text
    assert text.count(old) == 1, (old, text.count(old))
    text = text.replace(old, new)


text = '#include <cstdio>\n#include <cstdlib>\n' + text
once(
    '        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);\n        IUIAutomation5* automation',
    '        const auto scratch_from = std::chrono::steady_clock::now();\n'
    '        if (GetEnvironmentVariableA("SCRATCH_DELAY", nullptr, 0))\n'
    '            Sleep(3000);\n'
    '        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);\n'
    '        IUIAutomation5* automation',
)
once(
    '        started_ = true;\n        {\n',
    '        std::fprintf(stderr, "SCRATCH listener %lld ms\\n",\n'
    '                     static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(\n'
    '                         std::chrono::steady_clock::now() - scratch_from).count()));\n'
    '        started_ = true;\n        {\n',
)
head, tail = text[: text.index('\nint main(')], text[text.index('\nint main(') :]
tail = re.sub(
    r'\n        (\w+)\((.*)\);(?=\n        (\w+\(|std::cout))',
    r'\n        std::fprintf(stderr, "SCRATCH step \1\\n");\n        \1(\2);',
    tail,
)
text = head + tail
with open(path, 'w', encoding='utf-8', newline='') as f:
    f.write(text)
