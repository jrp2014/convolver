# SPDX-License-Identifier: GPL-2.0-or-later
# ruff: noqa: S101, PTH123
"""Scratch: count which of the plug-in element's COM calls come from a thread other than its window's."""

import re
import sys

path = sys.argv[1]
with open(path, encoding='utf-8') as f:
    text = f.read()
text = '#include <atomic>\n#include <cstdio>\n' + text
a = text.index('class Element final')
b = text.index('constexpr UINT_PTR element_subclass')
element = text[a:b]
seen = []


def count(match):
    seen.append(match.group(1))
    return match.group(0) + f'\n        scratch_call({len(seen) - 1});'


element = re.sub(r'STDMETHODCALLTYPE (\w+)\([^)]*\) override \{', count, element)
names = ', '.join(f'"{n}"' for n in seen)
counts = f"""  private:
    static constexpr const char* scratch_names[] = {{{names}}};
    inline static std::atomic<int> scratch_here[{len(seen)}]{{}}, scratch_else[{len(seen)}]{{}};
    const DWORD scratch_thread = GetCurrentThreadId();
    void scratch_call(int which) {{
        (GetCurrentThreadId() == scratch_thread ? scratch_here : scratch_else)[which]++;
    }}

  public:
    static void scratch_report() {{
        for (int i = 0; i < {len(seen)}; ++i)
            std::fprintf(stderr, "SCRATCH calls %s: %d on the window's thread, %d on others\\n", scratch_names[i],
                         scratch_here[i].load(), scratch_else[i].load());
    }}
"""
assert element.count('  private:\n    ~Element()') == 1
element = element.replace('  private:\n    ~Element()', counts + '\n  private:\n    ~Element()')
text = text[:a] + element + 'const int scratch_at_exit = std::atexit(Element::scratch_report);\n' + text[b:]
with open(path, 'w', encoding='utf-8', newline='\n') as f:
    f.write(text)
