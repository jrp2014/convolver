# SPDX-License-Identifier: GPL-2.0-or-later
"""Slice both production WM_PAINT bodies into the trial fixture."""

import subprocess
from pathlib import Path

source = 'plugins/vst3/editor_win.cpp'
baseline = subprocess.check_output(['git', 'show', f'b7c06509:{source}'], encoding='utf-8')
changed = Path(source).read_text(encoding='utf-8')
out = Path('build/paint-generated')
out.mkdir(parents=True, exist_ok=True)
for label, text in [('before', baseline), ('after', changed)]:
    start = text.index('// The separators.', text.index('case WM_PAINT:'))
    end = text.index('EndPaint(hwnd_', start)
    (out / f'{label}.inc').write_text(text[start:end], encoding='utf-8')
start = changed.index('class StatusPen {')
(out / 'pen.inc').write_text(changed[start : changed.index('\n};', start) + 3], encoding='utf-8')
start = baseline.index('COLORREF blend(')
(out / 'blend.inc').write_text(baseline[start : baseline.index('\n}', start) + 2], encoding='utf-8')
