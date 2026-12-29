// SPDX-License-Identifier: GPL-2.0-or-later
#include "file_pair.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace convolver::detail {
namespace {
constexpr std::string_view joint = " + ";
// ASCII alone, whatever the locale: the words and marks looked for are.
constexpr bool digit(char c) noexcept {
    return c >= '0' && c <= '9';
}
constexpr bool lower(char c) noexcept {
    return c >= 'a' && c <= 'z';
}
constexpr char lowered(char c) noexcept {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
}
std::string lowered(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), [](char c) { return lowered(c); });
    return out;
}
constexpr bool mark(char c) noexcept {
    return std::string_view(" _-.([").find(c) != std::string_view::npos;
}
constexpr bool closing(char c) noexcept {
    return c == ')' || c == ']';
}
std::string_view name_of(std::string_view path) {
#ifdef _WIN32
    const auto slash = path.find_last_of("/\\");
#else
    const auto slash = path.rfind('/'); // A backslash can be in a name here.
#endif
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}
// The name's ending with its dot, or nothing ("Hall" and ".hidden").
std::string_view extension(std::string_view name) {
    const auto dot = name.rfind('.');
    return dot == std::string_view::npos || dot == 0 ? std::string_view() : name.substr(dot);
}
std::string_view stem(std::string_view name) {
    return name.substr(0, name.size() - extension(name).size());
}

// A number in a name, with its unit: a usual sample rate ("48000", "48k",
// "44.1 kHz", "44k1", "44"), the size of a sample ("24bit", "32 bit float",
// "float32"), or something else.
struct Number {
    enum class Kind { rate, sample_size, other };
    std::size_t at = 0, end = 0;
    Kind kind = Kind::other;
    bool bare_size = false; // 16, 24, 32 or 64 with nothing that says which.
};
bool usual_rate(double value) { // As written: in kHz below 1000, otherwise in Hz.
    constexpr std::array rates{32000,  44100,  48000,  88200,  96000, 176400,
                               192000, 352800, 384000, 705600, 768000};
    return std::ranges::any_of(rates, [&](int rate) {
        if (value >= 1000)
            return std::lround(value) == rate;
        const auto hertz = std::lround(value * 1000); // 44 and 44.1 are both 44100 Hz.
        return hertz == rate || (hertz % 1000 == 0 && hertz == rate / 1000 * 1000);
    });
}
std::vector<Number> numbers_in(std::string_view name) {
    const auto text = lowered(name);
    const auto digit_at = [&](std::size_t i) { return i < text.size() && digit(text[i]); };
    const auto letter_at = [&](std::size_t i) { return i < text.size() && lower(text[i]); };
    // Where one of `words` ends that is at `from`, or after one mark there.
    const auto word = [&](std::size_t from, auto words) -> std::optional<std::size_t> {
        for (const auto at : {from, from + (from < text.size() && mark(text[from]) ? 1u : 0u)})
            for (const std::string_view w : words)
                if (at <= text.size() && text.compare(at, w.size(), w) == 0 &&
                    !letter_at(at + w.size()))
                    return at + w.size();
        return std::nullopt;
    };
    // Where a sample type begins that ends at `end`, or one mark before it:
    // "float32", "PCM_24", "s32".
    const auto type_before = [&](std::size_t end) -> std::optional<std::size_t> {
        if (end && mark(text[end - 1]))
            --end;
        for (const std::string_view w : {"float", "pcm", "int", "fp", "f", "s"})
            if (std::string_view(text).substr(0, end).ends_with(w) &&
                (end == w.size() || mark(text[end - w.size() - 1])))
                return end - w.size();
        return std::nullopt;
    };
    std::vector<Number> numbers;
    for (std::size_t i = 0; i < text.size();) {
        if (!digit(text[i])) {
            ++i;
            continue;
        }
        Number number{i, i, Number::Kind::other};
        double value = 0;
        for (; digit_at(i); ++i)
            value = std::min(value * 10 + (text[i] - '0'), 1e9);
        const bool size = (value == 16 || value == 24 || value == 32 || value == 64) &&
                          !word(i, std::array{"khz", "hz", "k"});
        if (const auto type = size ? type_before(number.at) : std::nullopt) {
            number.at = *type;
            number.kind = Number::Kind::sample_size;
            i = word(i, std::array{"bits", "bit", "b"}).value_or(i);
        } else if (const auto bits =
                       size ? word(i, std::array{"bits", "bit", "b", "float", "fp", "f", "int"})
                            : std::nullopt) {
            i = word(*bits, std::array{"float", "fp", "int"}).value_or(*bits);
            number.kind = Number::Kind::sample_size;
        } else {
            const auto digits = i;
            const bool point = i < text.size() && (text[i] == '.' || text[i] == 'k');
            if (point && digit_at(i + 1) && !digit_at(i + 2)) {
                value += (text[i + 1] - '0') / 10.0;
                i += 2;
            }
            i = word(i, std::array{"khz", "hz", "k"}).value_or(i);
            number.bare_size = size && i == digits;
            if (usual_rate(value))
                number.kind = Number::Kind::rate;
        }
        number.end = i;
        numbers.push_back(number);
    }
    // "48000_32": beside a rate, a 32 alone is a sample's size, not 32 kHz.
    if (std::ranges::any_of(
            numbers, [](const Number& n) { return n.kind == Number::Kind::rate && !n.bare_size; }))
        for (auto& number : numbers)
            if (number.bare_size)
                number.kind = Number::Kind::sample_size;
    return numbers;
}
// `text` without the spaces and marks it ends with.
std::string_view trimmed(std::string_view text) {
    while (!text.empty() && mark(text.back()))
        text.remove_suffix(1);
    return text;
}

struct SideWord {
    Side side = Side::none;
    std::size_t at = 0, size = 0;
};
SideWord side_at_end(std::string_view text) {
    auto end = text.size();
    while (end && closing(text[end - 1]))
        --end;
    const auto word = lowered(text.substr(0, end));
    for (const auto& [name, side] : {std::pair<std::string_view, Side>{"left", Side::left},
                                     {"right", Side::right},
                                     {"l", Side::left},
                                     {"r", Side::right}}) {
        if (!word.ends_with(name))
            continue;
        const auto at = end - name.size();
        const bool capital = text[at] != word[at];
        if (at == 0 || mark(text[at - 1]) ||
            (capital && (lower(text[at - 1]) || digit(text[at - 1]))))
            return {side, at, name.size()};
    }
    return {};
}
// Which side a stem ends with, before any sample rate and sample size.
SideWord side_in(std::string_view name) {
    const auto numbers = numbers_in(name);
    auto last = numbers.rbegin();
    auto text = name;
    for (;;) {
        const auto found = side_at_end(text);
        if (found.side != Side::none) {
            // One of the four mono files of a true-stereo response ("L-R",
            // "LtoR", "L2R"): which side it plays on is not the whole of it.
            const auto whole = text.substr(0, found.at);
            auto before = trimmed(whole);
            const auto words = lowered(before);
            for (const std::string_view to : {"to", "2"})
                if (words.ends_with(to)) {
                    const auto first = before.substr(0, before.size() - to.size());
                    // Apart from both sides or from neither: "R2 L" is room 2.
                    if ((trimmed(first).size() < first.size()) == (before.size() < whole.size()))
                        before = trimmed(first);
                    break;
                }
            return side_at_end(before).side == Side::none ? found : SideWord{};
        }
        auto end = text.size();
        while (end && closing(text[end - 1]))
            --end;
        if (last == numbers.rend() || last->end != end || last->kind == Number::Kind::other)
            return {};
        text = trimmed(name.substr(0, last->at));
        ++last;
    }
}
// `name` without the part from `at` to `end` and the marks around it.
std::string without(std::string_view name, std::size_t at, std::size_t end) {
    const auto before = trimmed(name.substr(0, at));
    auto after = name.substr(end);
    while (!after.empty() && (closing(after.front()) || (before.empty() && mark(after.front()))))
        after.remove_prefix(1);
    return std::string(before) + std::string(after);
}
std::string without_side(std::string_view name) {
    const auto word = side_in(name);
    return word.side == Side::none ? std::string(name)
                                   : without(name, word.at, word.at + word.size);
}
} // namespace

Side side_of(std::string_view filename) {
    return side_in(stem(filename)).side;
}
std::string other_side(std::string_view filename) {
    const auto word = side_in(stem(filename));
    if (word.side == Side::none)
        return {};
    std::string other = word.size == 1              ? (word.side == Side::left ? "r" : "l")
                        : (word.side == Side::left) ? "right"
                                                    : "left";
    const auto spelled = filename.substr(word.at, word.size);
    const auto capital = [](char c) { return c >= 'A' && c <= 'Z'; };
    const auto raise = [](char c) { return static_cast<char>(c - ('a' - 'A')); };
    if (std::ranges::all_of(spelled, capital))
        std::ranges::transform(other, other.begin(), raise);
    else if (capital(spelled.front()))
        other.front() = raise(other.front());
    return std::string(filename.substr(0, word.at)) + other +
           std::string(filename.substr(word.at + word.size));
}
std::string filter_name(std::string_view filename, bool pair) {
    std::string name(stem(filename));
    const auto numbers = numbers_in(name);
    const auto rate =
        std::ranges::find(numbers.rbegin(), numbers.rend(), Number::Kind::rate, &Number::kind);
    const auto side = pair ? side_in(name) : SideWord{};
    // The later of the two first, so that the other stays where it is.
    const auto take_rate = [&] {
        if (rate != numbers.rend())
            name = without(name, rate->at, rate->end);
    };
    const bool rate_first = rate != numbers.rend() && rate->at > side.at;
    if (rate_first)
        take_rate();
    if (side.side != Side::none)
        name = without(name, side.at, side.at + side.size);
    if (!rate_first)
        take_rate();
    return name;
}
bool sound_file_name(std::string_view filename) {
    constexpr std::array<std::string_view, 17> endings{
        ".wav",  ".wave", ".aif",  ".aiff", ".aifc", ".caf", ".w64", ".rf64", ".bw64",
        ".flac", ".ogg",  ".opus", ".mp3",  ".m4a",  ".au",  ".snd", ".amb"};
    return std::ranges::find(endings, lowered(extension(filename))) != endings.end();
}

std::string pair_path(const FilePair& pair) {
    const auto name = name_of(pair.right);
    const auto folder = [](std::string_view path) {
        return path.substr(0, path.size() - name_of(path).size());
    };
    return pair.left + std::string(joint) +
           (folder(pair.left) == folder(pair.right) ? std::string(name) : pair.right);
}
std::optional<FilePair> split_pair(std::string_view path) {
    // A name can hold the joint itself: a left file and its own right one
    // come before the first two names of sound files.
    std::optional<FilePair> first;
    for (auto at = path.find(joint); at != std::string_view::npos; at = path.find(joint, at + 1)) {
        const auto left = path.substr(0, at), right = path.substr(at + joint.size());
        if (!sound_file_name(name_of(left)) || !sound_file_name(name_of(right)))
            continue;
        const auto folder = left.substr(0, left.size() - name_of(left).size());
        FilePair pair{std::string(left), name_of(right) == right
                                             ? std::string(folder) + std::string(right)
                                             : std::string(right)};
        if (side_of(name_of(left)) == Side::left && other_side(name_of(left)) == name_of(right))
            return pair;
        if (!first)
            first = std::move(pair);
    }
    return first;
}
std::string chosen_name(std::string_view path) {
    const auto pair = split_pair(path);
    if (!pair) {
        while (path.size() > 1 && name_of(path).empty())
            path.remove_suffix(1); // A folder's last separator.
        return std::string(name_of(path));
    }
    const auto left = name_of(pair->left), right = name_of(pair->right);
    const auto shared = without_side(stem(left));
    if (side_of(left) == Side::left && other_side(left) == right && !shared.empty())
        return shared + " (L + R)" + std::string(extension(left));
    return std::string(left) + std::string(joint) + std::string(right);
}
std::string shown_path(const std::string& path) {
    const auto pair = split_pair(path);
    if (!pair)
        return path;
    return pair->left.substr(0, pair->left.size() - name_of(pair->left).size()) + chosen_name(path);
}
} // namespace convolver::detail
