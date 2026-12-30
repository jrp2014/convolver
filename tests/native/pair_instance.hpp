// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-4: filters, banks and a HostInstance that plays them, as every plug-in
// does, for the tests of a pair of filters.
#include "convolver/host.hpp"
#include "host_instance.hpp"
#include "require.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace convolver::test::pairs {
using ::convolver::test::require;
using Kind = HostRequestKind;
inline constexpr HostLayout stereo{48000, 2, 2};
inline constexpr std::uint32_t A = 0, B = 1, C = 2, F = 5;

// `gain` on each channel, `late` frames after the input.
inline Configuration level(float gain, int rate = 48000, std::size_t late = 0,
                           std::size_t channels = 2) {
    Configuration c{rate, channels, channels, 0, {}, {}, {}};
    std::vector<float> taps(late + 1);
    taps.back() = gain;
    for (std::size_t i = 0; i < channels; ++i)
        c.paths.push_back({taps, {{i, 1}}, {{i, 1}}});
    return c;
}
inline HostSlot slot(std::uint32_t letter, Configuration c, std::string source = {}) {
    HostSlot s;
    s.letter = letter;
    s.filter = std::make_shared<const Configuration>(std::move(c));
    s.source = std::move(source);
    return s;
}
// `quieter` than half scale at 48 kHz and, at 96 kHz, by 6 dB more.
inline HostSlot list_slot(std::uint32_t letter, float gain, std::string label = "a\nb.cfg") {
    HostSlot s;
    s.letter = letter;
    s.kind = HostSlotHead::Kind::list;
    HostList list;
    list.push_back(
        {1, false, false, std::move(label), std::make_shared<const Configuration>(level(gain))});
    list.push_back({2, false, false, "96.cfg",
                    std::make_shared<const Configuration>(level(gain / 2, 96000, 10))});
    s.list = std::make_shared<const HostList>(std::move(list));
    return s;
}
inline HostBank pair(HostSlot plays, HostSlot other) {
    HostBank b;
    b.playing = plays.letter;
    b.partner = other.letter;
    b.match_levels = true;
    b.slots.push_back(std::move(plays));
    b.slots.push_back(std::move(other));
    std::ranges::sort(b.slots, {}, &HostSlot::letter);
    return b;
}
inline HostBank alone(HostSlot s) {
    HostBank b;
    b.playing = s.letter;
    b.delays_known = s.delay_ms != 0;
    b.slots.push_back(std::move(s));
    return b;
}
inline HostState state(HostBank b, std::string name = {}) {
    HostState s;
    s.bank = std::make_shared<const HostBank>(std::move(b));
    s.preset_name = std::move(name);
    return s;
}
inline HostState state(Configuration c, std::string name = {}) {
    HostState s;
    s.configuration = std::move(c);
    s.preset_name = std::move(name);
    return s;
}
inline bool near_db(double value, double expected, double within = .1) {
    return std::abs(20 * std::log10(std::abs(value) / std::abs(expected))) < within;
}

// An instance playing, driven as VST3 and the Audio Unit do.
struct Instance {
    HostInstance core{16, "Test #1"};
    HostSettings settings;
    HostLayout host;
    std::vector<float> last; // The first output of the last call.
    explicit Instance(HostSettings chosen = {}, const HostLayout& layout = stereo)
        : settings(chosen), host(layout) {
        start(layout);
    }
    void start(const HostLayout& layout) {
        host = layout;
        core.stop(true);
        require(core.start(layout, 512, settings, false), "the instance did not start");
    }
    HostChange load(HostState s, HostRequest r) {
        const auto kind = r.kind;
        const auto done = core.install(std::move(s), r, host);
        core.log_accepted(done, host, kind, settings, false);
        return done.change;
    }
    HostChange load(HostState s, Kind kind = Kind::restore) {
        HostRequest r;
        r.kind = kind;
        return load(std::move(s), r);
    }
    HostChange choose(HostState s, const std::string& path, bool reloaded = false) {
        HostRequest r;
        r.kind = Kind::chosen_file;
        r.source = HostFilterSource::file;
        r.path = path;
        r.reloaded = reloaded;
        return load(std::move(s), r);
    }
    HostFilter& filter() {
        return core.filter;
    }
    HostProcessor& playing() {
        return *core.host();
    }
    // 1 on every input; the last frame of the first output.
    float heard(std::size_t frames = 512) {
        const std::vector<float> ones(frames, 1);
        std::vector<std::vector<float>> played(host.outputs, std::vector<float>(frames));
        const std::vector<const float*> in(host.inputs, ones.data());
        std::vector<float*> out;
        for (auto& c : played)
            out.push_back(c.data());
        require(playing().process(in, out, frames), "a call was refused");
        core.settling.played();
        last = played[0];
        return last.back();
    }
    // What the adapter gives the processor on the audio thread.
    void give(const HostSettings& s) {
        settings = s;
        playing().set_gain_db(s.gain_db);
        playing().set_mix(s.mix);
        playing().set_gain_mode(s.gain_mode);
        playing().set_match_loudness(s.match_loudness);
    }
    float settled() {
        for (int i = 0; i < 12; ++i)
            heard();
        return heard();
    }
    // The filter not heard now, once it is.
    float other() {
        const auto beside = playing().slots().beside;
        require(beside && playing().select(*beside), "there is no other filter");
        return settled();
    }
    std::vector<std::byte> saved() {
        return encode_host_state(core.filter.snapshot().view());
    }
    HostBank bank() {
        const auto s = decode_host_state(saved());
        require(s.bank != nullptr, "no bank was saved");
        return *s.bank;
    }
    std::string log() {
        std::string all;
        for (const auto& [line, problem] : core.lines.take())
            all += line + "\n";
        return all;
    }
};
inline void require_text(const std::string& text, const std::string& part) {
    require(text.find(part) != std::string::npos, "missing \"" + part + "\" in: " + text);
}
inline HostSettings with_gain(double db, GainMode mode = GainMode::set, std::size_t latency = 0) {
    HostSettings s;
    s.gain_db = db;
    s.gain_mode = mode;
    s.latency = latency;
    return s;
}
inline const HostSlot& in(const HostBank& b, std::uint32_t letter) {
    const auto found = std::ranges::find(b.slots, letter, &HostSlot::letter);
    require(found != b.slots.end(), "a slot is missing");
    return *found;
}
} // namespace convolver::test::pairs
