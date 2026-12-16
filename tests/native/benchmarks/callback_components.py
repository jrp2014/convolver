# SPDX-License-Identifier: GPL-2.0-or-later
"""Temporary PERF-68 experiment. Only patch a disposable checkout before building."""

from pathlib import Path


def change(path, old, new):
    file = Path(path)
    source = file.read_text()
    if source.count(old) != 1:
        raise ValueError(old)
    file.write_text(source.replace(old, new))


engine = 'portable/engine.cpp'
bench = 'tests/native/benchmarks/callback_peaks.cpp'
# One Release executable. Change only between complete workloads.
# 0 full, 1 forward only, 2 inverse only, 3 inverse copy at the original deadline.
change(engine, 'namespace convolver {', 'int component = 0;\nnamespace convolver {')
change(engine, 'bool inverse_ready = false;', 'bool inverse_ready = false, late_copy = false;')
change(
    engine,
    '        if (stage.done + stage.transform_cost > stage.due(stage.boundary + 1))',
    """
        if ((component==1 && copy!=0) || (component>=2 && copy==0))
            return false;
        if (stage.done + stage.transform_cost > stage.due(stage.boundary + 1))""",
)
change(
    engine,
    '                        const float* data = stage.transform_sum();',
    """
                        if (component==3) {
                            stage.late_copy = true;
                            return;
                        }
                        const float* data = stage.transform_sum();""",
)
change(
    engine,
    '                if (stage.inverse_ready) {',
    """
                if (stage.late_copy) {
                    const float* data = stage.transform_sum();
                    std::copy_n(data, stage.block, stage.re.data());
                    std::copy_n(data+stage.block, stage.block, stage.im.data());
                    stage.done += stage.transform_cost;
                    stage.late_copy = false;
                    stage.inverse_ready = true;
                }
                if (stage.inverse_ready) {""",
)
change(bench, 'namespace {', 'extern int component;\nnamespace {')
change(bench, 'trial, int(order),', 'trial, component,')
change(bench, 'for (auto index : {1, 3, 4, 5, 6, 9})', 'for (auto index : {1, 3, 4, 5, 9})')
change(
    bench,
    'measure(cases[index], false, cycles, Order((j + trial - 1) % 4), trial);',
    """
                {
                    component = (j + trial - 1) % 4;
                    measure(cases[index], false, cycles, Order::balanced, trial);
                }""",
)
change(
    bench,
    '        for (const auto& c : cases)',
    """
        for (component = 0; component < 4; ++component)
        for (const auto& c : cases)""",
)
