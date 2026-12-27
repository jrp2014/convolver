// SPDX-License-Identifier: GPL-2.0-or-later
#include "stream_control.hpp"
#include "convolver/io.hpp"
#include "decimal_text.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <sstream>

namespace convolver {
namespace {
// V1 is deliberately flat. Keys and enum spellings are literal ASCII.
// Validate the entire line before opening files or handing anything over.
using Fields = std::map<std::string_view, std::string_view>;
void spaces(std::string_view& s) {
    s.remove_prefix(std::min(s.size(), s.find_first_not_of(" \t")));
}
bool take(std::string_view& s, char c) {
    if (s.empty() || s.front() != c)
        return false;
    s.remove_prefix(1);
    return true;
}
Fields parse(std::string_view s) {
    constexpr auto bad = "Invalid control object";
    if (s.size() > 4096 || s.find_first_of("\n\r") != s.npos)
        throw std::invalid_argument(bad);
    spaces(s);
    if (!take(s, '{'))
        throw std::invalid_argument(bad);
    Fields fields;
    do {
        spaces(s);
        if (!take(s, '"'))
            throw std::invalid_argument(bad);
        const auto end = s.find('"');
        if (end == s.npos)
            throw std::invalid_argument(bad);
        auto key = s.substr(0, end);
        s.remove_prefix(end + 1);
        spaces(s);
        if (!take(s, ':'))
            throw std::invalid_argument(bad);
        spaces(s);
        auto value = s.substr(0, s.find_first_of(" \t,}"));
        if (value.empty() || !fields.emplace(key, value).second)
            throw std::invalid_argument(bad);
        s.remove_prefix(value.size());
        spaces(s);
    } while (take(s, ','));
    if (!take(s, '}'))
        throw std::invalid_argument(bad);
    spaces(s);
    if (!s.empty())
        throw std::invalid_argument(bad);
    return fields;
}
double number(std::string_view text, double low, double high) {
    auto s = text;
    auto digits = [&] {
        const auto n = std::min(s.size(), s.find_first_not_of("0123456789"));
        if (!n)
            throw std::invalid_argument("Expected digits");
        s.remove_prefix(n);
    };
    take(s, '-');
    if (!take(s, '0'))
        digits();
    if (take(s, '.'))
        digits();
    if (take(s, 'e') || take(s, 'E')) {
        if (!take(s, '+'))
            take(s, '-');
        digits();
    }
    auto result = detail::decimal_value(text);
    if (!s.empty() || !result || !std::isfinite(*result) || *result < low || *result > high)
        throw std::invalid_argument("Number outside range");
    return *result;
}
constexpr std::array<std::string_view, 3> modes = {R"("manual")", R"("estimated")",
                                                   R"("clip-safe")"};
} // namespace

StreamControl::StreamControl(HostProcessor& processor, HostLayout layout,
                             std::vector<std::filesystem::path> files)
    : processor_(processor), layout_(layout), files_(std::move(files)) {
    if (files_.empty())
        throw std::invalid_argument("A filter is required");
}

std::string StreamControl::status() {
    // Only the pump can clear pending, after processing the first block.
    // If it cleared while we sampled the meters, read the new snapshot.
    bool waiting = pending_.load();
    auto meters = processor_.meters();
    if (waiting && !pending_.load()) {
        waiting = false;
        meters = processor_.meters();
    }
    if (!waiting)
        active_ = queued_;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::boolalpha << std::setprecision(17) << R"({"ok":true,"revision":)"
        << active_.revision << R"(,"pending":)" << waiting << R"(,"filter":)" << active_.filter
        << R"(,"gain_db":)" << active_.settings.gain_db << R"(,"gain_mode":)"
        << modes[static_cast<std::size_t>(active_.settings.gain_mode)] << R"(,"mix":)"
        << active_.settings.mix << R"(,"bypass":)" << active_.bypass << R"(,"frames":)"
        << meters.frames << R"(,"peaks":[)";
    for (std::size_t i = 0; i < meters.outputs.size(); ++i) {
        if (i)
            out << ',';
        out << meters.outputs[i].peak;
    }
    out << R"(],"levels":[)";
    for (std::size_t i = 0; i < meters.outputs.size(); ++i) {
        if (i)
            out << ',';
        out << meters.outputs[i].level;
    }
    out << "]}";
    return out.str();
}

std::string StreamControl::request(std::string_view line) {
    try {
        const auto fields = parse(line);
        if (fields.size() == 1 && fields.begin()->first == "status" &&
            fields.begin()->second == "true")
            return status();
        if (pending_.load())
            return R"({"ok":false,"error":"Update pending"})";
        active_ = queued_;
        State proposed = active_;
        for (auto [key, value] : fields) {
            if (key == "gain_db")
                proposed.settings.gain_db = number(value, min_gain_db, max_gain_db);
            else if (key == "mix")
                proposed.settings.mix = number(value, 0, 1);
            else if (key == "bypass" && (value == "true" || value == "false"))
                proposed.bypass = value == "true";
            else if (key == "gain_mode") {
                auto mode = std::find(modes.begin(), modes.end(), value);
                if (mode == modes.end())
                    throw std::invalid_argument("Invalid gain mode");
                proposed.settings.gain_mode = static_cast<GainMode>(mode - modes.begin());
            } else if (key == "load") {
                if (value.find_first_not_of("0123456789") != value.npos)
                    throw std::invalid_argument("Invalid filter index");
                proposed.filter = static_cast<std::size_t>(
                    number(value, 0, static_cast<double>(files_.size() - 1)));
            } else
                throw std::invalid_argument("Unknown setting or invalid value");
        }
        if (fields.contains("load")) {
            try {
                auto playback = filter_playback(load_configuration(
                    files_.at(proposed.filter),
                    ConfigurationSelection{layout_.sample_rate, layout_.inputs, layout_.outputs}));
                playback.gains = filter_gains(*playback.filter);
                // EDGE-4: the group's settings are the new filter's.
                playback.settings = proposed.settings;
                replacement_ = processor_.prepare(playback);
            } catch (const std::exception&) {
                return R"({"ok":false,"error":"Cannot load filter for this stream"})";
            }
        }
        ++proposed.revision;
        auto response =
            std::string(R"({"ok":true,"queued":)") + std::to_string(proposed.revision) + "}";
        queued_ = proposed;
        pending_.store(true);
        return response;
    } catch (const std::invalid_argument& e) {
        // Only the fixed ASCII messages above are returned to the client.
        return std::string(R"({"ok":false,"error":")") + e.what() + R"("})";
    }
}
void StreamControl::begin_block() noexcept {
    applying_ = pending_.load();
    if (!applying_)
        return;
    if (replacement_) {
        processor_.publish(std::move(*replacement_));
        replacement_.reset();
    }
    processor_.set_gain_db(queued_.settings.gain_db);
    processor_.set_gain_mode(queued_.settings.gain_mode);
    processor_.set_mix(queued_.settings.mix);
    processor_.set_bypass(queued_.bypass);
}
void StreamControl::end_block() noexcept {
    if (applying_)
        pending_.store(false);
}
} // namespace convolver
