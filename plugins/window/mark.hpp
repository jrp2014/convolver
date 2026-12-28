// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-13: the symbol beside the status word, for every face of the Linux
// window program, with no toolkit in it: its shape, the one the macOS window
// has for the same status, and its colour on the desktop's own background.
// The word is always written beside it, so neither is the only signal.
#pragma once
#include "messages.hpp"
#include <vector>

namespace convolver::window {
struct Point {
    double x = 0, y = 0;
};
// The symbol in a square of side 1 with its top left at 0, 0. A face draws
// the outline, filled or as a line `mark_line` wide, then the strokes, as
// wide and with round ends and joins: in the background's colour on a filled
// outline, so that they are cut out of it, and in the symbol's own elsewhere.
struct MarkShape {
    // A circle about the middle with this radius; 0 for none.
    double circle = 0;
    std::vector<Point> corners; // A closed outline in place of a circle.
    bool filled = false;
    std::vector<std::vector<Point>> strokes; // Each a line through its points.
    bool empty() const noexcept {
        return circle <= 0 && corners.empty() && strokes.empty();
    }
};
inline constexpr double mark_line = 0.1;
MarkShape mark_shape(Mark mark);

// A colour's parts, 0 to 1 (sRGB).
struct Colour {
    double red = 0, green = 0, blue = 0;
};
// WCAG's contrast of two colours, 1 to 21.
double contrast(const Colour& one, const Colour& other);
// What a symbol has at least against its background, as text would.
inline constexpr double least_contrast = 4.5;
// The colour for `tone` where the desktop writes `text` on `background`: the
// macOS window's green, red or orange for a light or a dark window, or a
// quieter shade of the text's own colour. One that would have less than
// least_contrast on a theme's background is taken towards the text's colour
// until it has it; on a theme whose text has less itself it is the text's.
Colour mark_colour(Tone tone, const Colour& text, const Colour& background);
} // namespace convolver::window
