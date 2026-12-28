// SPDX-License-Identifier: GPL-2.0-or-later
#include "file_pair.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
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
    const auto slash = path.find_last_of("/\\");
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

// A number in a name that may be a sample rate, with its unit: "48000",
// "48k", "44.1 kHz", "44k1".
struct RateWord {
    std::size_t at = 0, end = 0;
    double value = 0; // As written: in kHz below 1000, otherwise in Hz.
    // 44 and 44.1 are both 44100 Hz.
    bool matches(int rate) const {
        if (value >= 1000)
            return static_cast<int>(value) == rate;
        const auto hertz = std::lround(value * 1000);
        return hertz == rate || (hertz % 1000 == 0 && hertz == rate / 1000 * 1000);
    }
};
std::vector<RateWord> rate_words(std::string_view name) {
    const auto text = lowered(name);
    const auto digit_at = [&](std::size_t i) { return i < text.size() && digit(text[i]); };
    std::vector<RateWord> words;
    for (std::size_t i = 0; i < text.size();) {
        if (!digit(text[i])) {
            ++i;
            continue;
        }
        RateWord word{i, i, 0};
        for (; digit_at(i); ++i)
            word.value = std::min(word.value * 10 + (text[i] - '0'), 1e9);
        const bool point = i < text.size() && (text[i] == '.' || text[i] == 'k');
        if (point && digit_at(i + 1) && !digit_at(i + 2)) {
            word.value += (text[i + 1] - '0') / 10.0;
            i += 2;
        }
        word.end = i;
        const auto unit = i < text.size() && text[i] == ' ' ? i + 1 : i;
        for (const std::string_view name_of_unit : {"khz", "hz", "k"}) {
            const auto after = unit + name_of_unit.size();
            if (text.compare(unit, name_of_unit.size(), name_of_unit) == 0 &&
                (after == text.size() || !lower(text[after]))) {
                word.end = i = after;
                break;
            }
        }
        words.push_back(word);
    }
    return words;
}
bool usual_rate(const RateWord& word) {
    constexpr std::array rates{32000,  44100,  48000,  88200,  96000, 176400,
                               192000, 352800, 384000, 705600, 768000};
    return std::ranges::any_of(rates, [&](int rate) { return word.matches(rate); });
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
SideWord side_word(std::string_view filename) {
    const auto name = stem(filename);
    if (const auto found = side_at_end(name); found.side != Side::none)
        return found;
    auto end = name.size();
    while (end && closing(name[end - 1]))
        --end;
    const auto rates = rate_words(name);
    if (!rates.empty() && rates.back().end == end && usual_rate(rates.back()))
        return side_at_end(trimmed(name.substr(0, rates.back().at)));
    return {};
}
} // namespace

Side side_of(std::string_view filename) {
    return side_word(filename).side;
}
std::string other_side(std::string_view filename) {
    const auto word = side_word(filename);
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
std::string without_side(std::string_view filename) {
    const auto word = side_word(filename);
    if (word.side == Side::none)
        return std::string(filename);
    auto rest = filename.substr(word.at + word.size);
    while (!rest.empty() && closing(rest.front()))
        rest.remove_prefix(1);
    return std::string(trimmed(filename.substr(0, word.at))) + std::string(rest);
}
std::string without_rate(std::string_view text) {
    const auto words = rate_words(text);
    const auto found = std::ranges::find_if(words.rbegin(), words.rend(), usual_rate);
    if (found == words.rend())
        return std::string(text);
    auto before = trimmed(text.substr(0, found->at)), after = text.substr(found->end);
    while (!after.empty() && (closing(after.front()) || (before.empty() && mark(after.front()))))
        after.remove_prefix(1);
    return std::string(before) + std::string(after);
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
    for (auto at = path.find(joint); at != std::string_view::npos; at = path.find(joint, at + 1)) {
        const auto left = path.substr(0, at), right = path.substr(at + joint.size());
        if (!sound_file_name(name_of(left)) || !sound_file_name(name_of(right)))
            continue;
        const auto folder = left.substr(0, left.size() - name_of(left).size());
        return FilePair{std::string(left), name_of(right) == right
                                               ? std::string(folder) + std::string(right)
                                               : std::string(right)};
    }
    return std::nullopt;
}
std::string chosen_name(std::string_view path) {
    const auto pair = split_pair(path);
    if (!pair) {
        while (path.size() > 1 && (path.back() == '/' || path.back() == '\\'))
            path.remove_suffix(1); // A folder's.
        return std::string(name_of(path));
    }
    const auto left = name_of(pair->left), right = name_of(pair->right);
    const auto shared = without_side(left);
    const auto ending = extension(shared);
    if (side_of(left) == Side::left && other_side(left) == right && !ending.empty() &&
        !stem(shared).empty())
        return std::string(stem(shared)) + " (L + R)" + std::string(ending);
    return std::string(left) + std::string(joint) + std::string(right);
}
std::string shown_path(const std::string& path) {
    const auto pair = split_pair(path);
    if (!pair)
        return path;
    return pair->left.substr(0, pair->left.size() - name_of(pair->left).size()) + chosen_name(path);
}
} // namespace convolver::detail
