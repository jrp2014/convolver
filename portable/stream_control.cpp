// SPDX-License-Identifier: GPL-2.0-or-later
#include "stream_control.hpp"
#include "convolver/io.hpp"
#include "decimal_text.hpp"
#include "output_settings.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <sstream>

namespace convolver {
namespace {
// V1 is flat but for two arrays, "outputs" of flat objects and "soloed" of
// numbers. Keys and enum spellings are literal ASCII.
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
constexpr auto bad = "Invalid control object";
// Takes one object from the front of `s`, and the spaces around it. A value
// that starts with a bracket is taken to the next closing one, as no array
// holds another; elements() reads it. Only an output's may be empty.
Fields object(std::string_view& s, bool may_be_empty = false) {
    spaces(s);
    if (!take(s, '{'))
        throw std::invalid_argument(bad);
    Fields fields;
    spaces(s);
    if (may_be_empty && take(s, '}'))
        return fields;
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
        const auto array = s.starts_with('[') ? s.find(']') : s.npos;
        auto value = s.substr(0, array == s.npos ? s.find_first_of(" \t,}") : array + 1);
        if (value.empty() || !fields.emplace(key, value).second)
            throw std::invalid_argument(bad);
        s.remove_prefix(value.size());
        spaces(s);
    } while (take(s, ','));
    if (!take(s, '}'))
        throw std::invalid_argument(bad);
    spaces(s);
    return fields;
}
Fields parse(std::string_view s) {
    if (s.size() > max_control_request || s.find_first_of("\n\r") != s.npos)
        throw std::invalid_argument(bad);
    auto fields = object(s);
    if (!s.empty())
        throw std::invalid_argument(bad);
    return fields;
}
// Calls `element` for each one of the array `s`, to take it from the front.
template <class Element> void elements(std::string_view s, const Element& element) {
    if (!take(s, '['))
        throw std::invalid_argument(bad);
    spaces(s);
    if (!s.starts_with(']'))
        do {
            spaces(s);
            element(s);
            spaces(s);
        } while (take(s, ','));
    if (!take(s, ']') || !s.empty())
        throw std::invalid_argument(bad);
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
constexpr auto unknown = "Unknown setting or invalid value";
bool boolean(std::string_view value) {
    if (value != "true" && value != "false")
        throw std::invalid_argument(unknown);
    return value == "true";
}
std::size_t index(std::string_view value, std::size_t count, const char* error) {
    if (value.find_first_not_of("0123456789") != value.npos)
        throw std::invalid_argument(error);
    return static_cast<std::size_t>(number(value, 0, static_cast<double>(count - 1)));
}
// One object for each output, in order. What an object leaves out is neutral,
// and so is every output past the last object.
std::vector<HostOutputSettings> output_settings(std::string_view value, std::size_t outputs) {
    std::vector<HostOutputSettings> all;
    elements(value, [&](std::string_view& s) {
        if (all.size() == outputs)
            throw std::invalid_argument("More output settings than outputs");
        auto& o = all.emplace_back();
        const auto fields = object(s, true);
        for (const auto& [key, text] : fields) {
            if (key == "trim_db")
                o.trim_db = number(text, min_output_trim_db, 0);
            else if (key == "delay_ms")
                o.delay_ms = number(text, 0, max_output_delay_ms);
            else if (key == "inverted")
                o.inverted = boolean(text);
            else if (key == "muted")
                o.muted = boolean(text);
            else
                throw std::invalid_argument(unknown);
        }
    });
    return all;
}
std::vector<std::size_t> soloed(std::string_view value, std::size_t outputs) {
    std::vector<std::size_t> all;
    elements(value, [&](std::string_view& s) {
        const auto text = s.substr(0, s.find_first_of(" \t,]"));
        all.push_back(index(text, outputs, "Invalid output index"));
        s.remove_prefix(text.size());
    });
    std::ranges::sort(all);
    const auto repeated = std::ranges::unique(all);
    all.erase(repeated.begin(), repeated.end());
    return all;
}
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
    out << R"(],"outputs":[)";
    for (std::size_t i = 0; i < meters.outputs.size(); ++i) {
        const auto& all = active_.outputs.settings;
        const auto o = all && i < all->size() ? (*all)[i] : HostOutputSettings{};
        if (i)
            out << ',';
        out << R"({"trim_db":)" << o.trim_db << R"(,"delay_ms":)" << o.delay_ms << R"(,"inverted":)"
            << o.inverted << R"(,"muted":)" << o.muted << '}';
    }
    out << R"(],"soloed":[)";
    for (std::size_t i = 0; i < active_.outputs.soloed.size(); ++i) {
        if (i)
            out << ',';
        out << active_.outputs.soloed[i];
    }
    out << R"(],"never_unfiltered":)" << active_.outputs.never_unfiltered.value_or(false) << '}';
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
            else if (key == "bypass")
                proposed.bypass = boolean(value);
            else if (key == "outputs")
                proposed.outputs.settings = output_settings(value, layout_.outputs);
            else if (key == "soloed")
                proposed.outputs.soloed = soloed(value, layout_.outputs);
            else if (key == "never_unfiltered")
                proposed.outputs.never_unfiltered = boolean(value);
            else if (key == "gain_mode") {
                auto mode = std::find(modes.begin(), modes.end(), value);
                if (mode == modes.end())
                    throw std::invalid_argument("Invalid gain mode");
                proposed.settings.gain_mode = static_cast<GainMode>(mode - modes.begin());
            } else if (key == "load")
                proposed.filter = index(value, files_.size(), "Invalid filter index");
            else
                throw std::invalid_argument(unknown);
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
    // First, and with the filter that comes with them, so that the one before
    // it keeps its mutes until it has gone (HostProcessor::set_outputs()).
    if (queued_.outputs != active_.outputs)
        detail::give_outputs(processor_, queued_.outputs, active_.outputs,
                             processor_.publications() + (replacement_ ? 1 : 0));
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
