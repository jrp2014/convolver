// SPDX-License-Identifier: GPL-2.0-or-later
#include "mark.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace convolver::window {
namespace {
constexpr Point middle{0.5, 0.5};
constexpr double outer = 0.47; // A filled circle's radius.
constexpr double ring = 0.42;  // An open one's, to the middle of its line.

Point around(double degrees, double radius) {
    const double turn = degrees * std::numbers::pi / 180;
    return {middle.x + radius * std::cos(turn), middle.y + radius * std::sin(turn)};
}
double linear(double part) {
    return part <= 0.04045 ? part / 12.92 : std::pow((part + 0.055) / 1.055, 2.4);
}
double luminance(const Colour& c) {
    return 0.2126 * linear(c.red) + 0.7152 * linear(c.green) + 0.0722 * linear(c.blue);
}
// `one` with `part` of `other` in it.
Colour mixed(const Colour& one, const Colour& other, double part) {
    const auto mix = [part](double a, double b) { return a + (b - a) * part; };
    return {mix(one.red, other.red), mix(one.green, other.green), mix(one.blue, other.blue)};
}
} // namespace

MarkShape mark_shape(Mark mark) {
    MarkShape shape;
    switch (mark) {
    case Mark::none:
        break;
    case Mark::active: // A tick on a disc.
        shape.circle = outer;
        shape.filled = true;
        shape.strokes = {{{0.29, 0.52}, {0.44, 0.67}, {0.71, 0.35}}};
        break;
    case Mark::failed: // A cross on an octagon.
        for (int corner = 0; corner < 8; ++corner)
            shape.corners.push_back(around(22.5 + 45 * corner, 0.5));
        shape.filled = true;
        shape.strokes = {{{0.34, 0.34}, {0.66, 0.66}}, {{0.66, 0.34}, {0.34, 0.66}}};
        break;
    case Mark::waiting: // A clock.
        shape.circle = ring;
        shape.strokes = {{{0.5, 0.26}, {0.5, 0.52}, {0.67, 0.61}}};
        break;
    case Mark::fault: // An exclamation mark on a triangle.
        shape.corners = {{0.5, 0.05}, {0.99, 0.93}, {0.01, 0.93}};
        shape.filled = true;
        shape.strokes = {{{0.5, 0.39}, {0.5, 0.62}}, {{0.5, 0.785}, {0.5, 0.79}}};
        break;
    case Mark::bypassed: // A pause sign in a ring.
        shape.circle = ring;
        shape.strokes = {{{0.39, 0.35}, {0.39, 0.65}}, {{0.61, 0.35}, {0.61, 0.65}}};
        break;
    case Mark::empty: { // A broken ring.
        constexpr int dashes = 8;
        for (int dash = 0; dash < dashes; ++dash) {
            std::vector<Point> line;
            for (int part = 0; part <= 3; ++part)
                line.push_back(around(360.0 / dashes * dash - 90 + 6.0 * (part - 1.5), ring));
            shape.strokes.push_back(std::move(line));
        }
        break;
    }
    }
    return shape;
}

double contrast(const Colour& one, const Colour& other) {
    const double a = luminance(one), b = luminance(other);
    return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
}

Colour mark_colour(Tone tone, const Colour& text, const Colour& background) {
    const bool light = luminance(background) >= luminance(text);
    Colour colour;
    switch (tone) { // The macOS window's shades (positive_colour() and the rest).
    case Tone::plain:
        colour = mixed(text, background, 0.35);
        break;
    case Tone::positive:
        colour = light ? Colour{0.11, 0.45, 0.20} : Colour{0.19, 0.86, 0.36};
        break;
    case Tone::failure:
        colour = light ? Colour{0.80, 0.00, 0.07} : Colour{1.00, 0.45, 0.42};
        break;
    case Tone::warning:
        colour = light ? Colour{0.75, 0.19, 0.00} : Colour{1.00, 0.62, 0.04};
        break;
    }
    constexpr int steps = 16;
    for (int step = 0; step < steps; ++step) {
        const Colour now = mixed(colour, text, static_cast<double>(step) / steps);
        if (contrast(now, background) >= least_contrast)
            return now;
    }
    return text;
}
} // namespace convolver::window
