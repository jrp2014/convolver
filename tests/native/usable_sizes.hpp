// SPDX-License-Identifier: GPL-2.0-or-later
// TEST-8 (jrp's review of 1.4.70): the window sizes, in points or units of
// 1/96 inch, at which the macOS (au.editor) and Windows (vst3.editor)
// window tests check that the window is usable: the opening size, a few
// common ones up to an ultra-wide screen, and one a host forces smaller
// than the least, where only Bypass need stay in view and the rest scrolls.
#pragma once
#include <array>
namespace convolver::test {
struct UsableSize {
    int width = 0;
    int height = 0;
    bool forced = false;
};
inline constexpr std::array usable_sizes{UsableSize{560, 640}, UsableSize{760, 680},
                                         UsableSize{1280, 800}, UsableSize{3440, 1440},
                                         UsableSize{420, 360, true}};
} // namespace convolver::test
