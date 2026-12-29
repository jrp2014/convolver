// SPDX-License-Identifier: GPL-2.0-or-later
#include "stream_control.hpp"
#include "comparison.hpp"
#include "comparison_edit.hpp"
#include "convolver/io.hpp"
#include "decimal_text.hpp"
#include "output_settings.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <limits>
#include <map>
#include <sstream>
#include <utility>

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
    std::size_t result = 0;
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end || result >= count ||
        (value.size() > 1 && value.front() == '0'))
        throw std::invalid_argument(error);
    return result;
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
// EDGE-4: "A" is slot 0 and "B" slot 1.
std::size_t slot(std::string_view value) {
    if (value != R"("A")" && value != R"("B")")
        throw std::invalid_argument("Expected slot A or B");
    return value == R"("B")" ? 1 : 0;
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

HostPlayback stream_playback(const std::filesystem::path& file, const HostLayout& layout) {
    auto playback = filter_playback(load_configuration(
        file, ConfigurationSelection{layout.sample_rate, layout.inputs, layout.outputs}));
    playback.gains = filter_gains(*playback.filter);
    playback.level_db =
        playback.filter->sample_rate > 40 ? pink_level_db(*playback.filter) : std::nullopt;
    return playback;
}

StreamControl::StreamControl(HostProcessor& processor, HostLayout layout,
                             std::vector<std::filesystem::path> files, const HostPlayback& first)
    : processor_(processor), layout_(layout), files_(std::move(files)) {
    if (files_.empty())
        throw std::invalid_argument("A filter is required");
    queued_.slots[0] = Held{0, first.gains, first.level_db};
}

std::array<HostSideLevel, 2> StreamControl::levels(const State& state) {
    std::array<HostSideLevel, 2> sides;
    for (std::size_t i = 0; i < sides.size(); ++i)
        if (const auto& held = state.slots[i])
            sides[i] = {applied_gain_db(state.settings, held->gains), held->offset_db, 0,
                        held->level_db};
    if (state.match_levels)
        match_sides(sides);
    return sides;
}

std::string StreamControl::status() {
    // Only the pump can clear pending, after processing the first block.
    // If it cleared while we sampled the meters, read the new snapshot.
    bool waiting = pending_.load();
    auto meters = processor_.meters();
    auto unheard = processor_.waiting_frames();
    if (waiting && !pending_.load()) {
        waiting = false;
        meters = processor_.meters();
        unheard = processor_.waiting_frames();
    }
    const auto& current = waiting ? previous_ : queued_;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::boolalpha << std::setprecision(17) << R"({"ok":true,"revision":)"
        << current.revision << R"(,"pending":)" << waiting << R"(,"filter":)"
        << current.slots[current.plays]->file << R"(,"gain_db":)" << current.settings.gain_db
        << R"(,"gain_mode":)" << modes[static_cast<std::size_t>(current.settings.gain_mode)]
        << R"(,"mix":)" << current.settings.mix << R"(,"bypass":)" << current.bypass
        << R"(,"frames":)" << meters.frames << R"(,"peaks":[)";
    const auto readings = [&](float HostOutputMeter::* field) {
        for (std::size_t i = 0; i < meters.outputs.size(); ++i) {
            if (i)
                out << ',';
            out << meters.outputs[i].*field;
        }
    };
    readings(&HostOutputMeter::peak);
    out << R"(],"levels":[)";
    readings(&HostOutputMeter::level);
    out << R"(],"outputs":[)";
    for (std::size_t i = 0; i < meters.outputs.size(); ++i) {
        const auto& all = current.outputs.settings;
        const auto o = all && i < all->size() ? (*all)[i] : HostOutputSettings{};
        if (i)
            out << ',';
        out << R"({"trim_db":)" << o.trim_db << R"(,"delay_ms":)" << o.delay_ms << R"(,"inverted":)"
            << o.inverted << R"(,"muted":)" << o.muted << '}';
    }
    out << R"(],"soloed":[)";
    for (std::size_t i = 0; i < current.outputs.soloed.size(); ++i) {
        if (i)
            out << ',';
        out << current.outputs.soloed[i];
    }
    out << R"(],"never_unfiltered":)" << current.outputs.never_unfiltered.value_or(false)
        << R"(,"playing":")" << slot_letter(static_cast<std::uint32_t>(current.plays))
        << R"(","waiting_frames":)" << unheard.value_or(0) << R"(,"match_levels":)"
        << current.match_levels << R"(,"slots":{)";
    const auto sides = levels(current);
    for (std::size_t i = 0; i < sides.size(); ++i) {
        if (i)
            out << ',';
        out << '"' << slot_letter(static_cast<std::uint32_t>(i)) << R"(":)";
        if (!current.slots[i]) {
            out << "null";
            continue;
        }
        out << R"({"filter":)" << current.slots[i]->file << R"(,"matched_db":)" << sides[i].match_db
            << R"(,"plays_at_db":)";
        if (const auto total = sides[i].total_db())
            out << *total << '}';
        else
            out << "null}";
    }
    const auto faults = processor_.faults();
    out << R"(},"input_faults":)" << faults.rejected_input << R"(,"output_faults":)"
        << faults.output_overflow << '}';
    return out.str();
}

std::string StreamControl::request(std::string_view line) {
    try {
        auto fields = parse(line);
        if (fields.size() == 1 && fields.begin()->first == "status" &&
            fields.begin()->second == "true")
            return status();
        if (pending_.load())
            return R"({"ok":false,"error":"Update pending"})";
        // The sender's choice was made on what it saw at that revision, which
        // another client may have changed since.
        if (const auto seen = fields.extract("revision")) {
            if (fields.empty())
                throw std::invalid_argument("A revision goes with a change");
            if (index(seen.mapped(), std::numeric_limits<std::size_t>::max(),
                      "Send the revision as the exact whole number from a reply") !=
                queued_.revision)
                throw std::invalid_argument("Settings changed since that revision");
        }
        State proposed = queued_;
        std::optional<std::size_t> load, into, play, removed;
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
                load = index(value, files_.size(), "Invalid filter index");
            else if (key == "slot")
                into = slot(value);
            else if (key == "play")
                play = slot(value);
            else if (key == "remove")
                removed = slot(value);
            else if (key == "match_levels")
                proposed.match_levels = boolean(value);
            else
                throw std::invalid_argument(unknown);
        }
        if (into && !load)
            throw std::invalid_argument("A slot goes with a load");
        if (removed) {
            if (fields.size() != 1)
                throw std::invalid_argument("Send remove alone");
            remove(proposed, *removed);
        }
        const auto target = into.value_or(queued_.plays);
        proposed.plays = play.value_or(proposed.plays);
        const bool heard = load && target == proposed.plays;
        if (!proposed.slots[proposed.plays] && !heard)
            throw std::invalid_argument("No filter in that slot");
        // Settings act on the filter heard now, which plays on while the other
        // waits, unless they come with that filter (HostPlayback::settings).
        if (play && proposed.plays != queued_.plays && !heard && fields.size() != 1)
            throw std::invalid_argument("Send play alone, or with a load into its slot");
        if (heard && proposed.match_levels != queued_.match_levels)
            throw std::invalid_argument("Send match_levels before the load");
        if (load) {
            try {
                auto playback = stream_playback(files_.at(*load), layout_);
                auto& held = proposed.slots[target];
                held = Held{*load, playback.gains, playback.level_db,
                            held && held->file == *load ? held->offset_db : 0};
                playback.offset_db = held->offset_db;
                // EDGE-4: the group's settings are the new filter's.
                if (heard)
                    playback.settings = proposed.settings;
                replacement_ = processor_.prepare(playback, target);
                replaced_ = target;
            } catch (const std::exception&) {
                return R"({"ok":false,"error":"Cannot load filter for this stream"})";
            }
        }
        ++proposed.revision;
        auto response =
            std::string(R"({"ok":true,"queued":)") + std::to_string(proposed.revision) + "}";
        previous_ = std::move(queued_);
        queued_ = std::move(proposed);
        pending_.store(true);
        return response;
    } catch (const std::invalid_argument& e) {
        // Only the fixed ASCII messages above are returned to the client.
        return std::string(R"({"ok":false,"error":")") + e.what() + R"("})";
    }
}
void StreamControl::remove(State& state, std::size_t slot) {
    const auto kept = slot ^ 1;
    if (!state.slots[slot] || !state.slots[kept])
        throw std::invalid_argument(state.slots[slot] ? "The only filter cannot be removed"
                                                      : "No filter in that slot");
    // As in the plug-ins' windows, the end of a comparison changes no level:
    // Gain takes over what matching took off.
    const auto side = levels(state)[kept];
    auto& held = *state.slots[kept];
    HostPlayback alone;
    alone.settings =
        into_gain(held.offset_db, side, side.offset_db + side.match_db, state.settings);
    state.settings = alone.settings.value_or(state.settings);
    alone.gains = held.gains;
    alone.level_db = held.level_db; // For the next filter beside it.
    alone.match_levels = true;
    alone.offset_db = held.offset_db;
    alone.playing = kept == state.plays;
    alone.compared = !alone.playing;
    alone.left_alone = true;
    state.slots[slot].reset();
    state.plays = kept;
    left_alone_ = std::move(alone);
}
void StreamControl::begin_block() noexcept {
    applying_ = pending_.load();
    if (!applying_)
        return;
    // First, and with the filter that comes with them, so that the one before
    // it keeps its mutes until it has gone (HostProcessor::set_outputs()). That
    // one is in the slot to be heard or, while another waits, in the one heard.
    if (queued_.outputs != previous_.outputs) {
        const bool replaces =
            replacement_ && (replaced_ == queued_.plays || replaced_ == processor_.playing_slot());
        detail::give_outputs(processor_, queued_.outputs, previous_.outputs,
                             processor_.publications() + (replaces ? 1 : 0));
    }
    processor_.set_match_levels(queued_.match_levels);
    if (settled_) {
        // The processor holds the filter left alone at its level until it sees
        // the settings that go with it, for up to a second. They came with the
        // removal: what this group says is new, also when it is the old Gain.
        processor_.clear_faults();
        processor_.keep(*settled_);
        settled_.reset();
    }
    if (left_alone_) {
        // keep() has a filter that met a fault prepared again. Here it plays
        // on: status() counts the faults, and nothing else shows them.
        processor_.clear_faults();
        processor_.keep(*left_alone_);
        settled_ = std::exchange(left_alone_, std::nullopt);
        settled_->settings.reset();
        settled_->playing = true;
        settled_->compared = settled_->left_alone = false;
    }
    if (replacement_) {
        processor_.publish(std::move(*replacement_));
        replacement_.reset();
    }
    if (queued_.plays != previous_.plays)
        processor_.select(queued_.plays);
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
