// SPDX-License-Identifier: GPL-2.0-or-later
#include "convolver/host.hpp"
#include "counted_allocation.hpp"
#include "host_log.hpp"
#include "require.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <iostream>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
// PERF-53: the bytes allocated now and at most since peak_from(), each
// allocation carrying its size in front of it. Single-threaded.
std::size_t allocated_now = 0, allocated_peak = 0;
void* operator new(std::size_t n) {
    auto* p = convolver::test::allocate_counted(n, n);
    allocated_now += n;
    allocated_peak = allocated_now > allocated_peak ? allocated_now : allocated_peak;
    return p;
}
// GCC warns that free() here mismatches the operator new above once this
// delete is inlined; both use malloc's heap, so the pair matches.
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
void operator delete(void* q) noexcept {
    allocated_now -= convolver::test::free_counted(q);
}
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic pop
#endif
#include "replaced_allocation.hpp"
std::size_t peak_from() noexcept {
    allocated_peak = allocated_now;
    return allocated_now;
}
using namespace convolver;
using ::convolver::test::require;
template <class F> void rejects(F f) {
    try {
        f();
    } catch (const std::exception&) {
        return;
    }
    throw std::runtime_error("invalid state accepted");
}
int main() {
    try {
        // Literal version-1 wire fixture: independently checks both directions,
        // including nontrivial rate and IEEE-754 coefficient bytes.
        const auto fixture = std::to_array<unsigned char>(
            {0x43, 0x4e, 0x56, 0x53, 1, 0, 0, 0, 1,    0,    0, 0, 0x80, 0xbb, 0,   0, 1, 0, 0,
             0,    1,    0,    0,    0, 0, 0, 0, 0,    0,    0, 0, 0,    0,    0,   0, 0, 1, 0,
             0,    0,    1,    0,    0, 0, 0, 0, 0x80, 0x3f, 1, 0, 0,    0,    0,   0, 0, 0, 0,
             0,    0x80, 0x3f, 1,    0, 0, 0, 0, 0,    0,    0, 0, 0,    0x80, 0x3f});
        const auto wire = std::as_bytes(std::span(fixture));
        const HostState identity{
            Configuration{48000, 1, 1, 0, {}, {}, {{{1.f}, {{0, 1.f}}, {{0, 1.f}}}}}, false};
        const auto encoded = encode_host_state(identity);
        require(std::equal(encoded.begin(), encoded.end(), wire.begin(), wire.end()),
                "version-1 wire encoding compatibility");
        const auto restored = decode_host_state(wire);
        require(!restored.bypass && restored.configuration->sample_rate == 48000 &&
                    restored.configuration->paths[0].impulse == std::vector<float>{1.f} &&
                    restored.configuration->paths[0].inputs[0].gain == 1.f &&
                    restored.configuration->paths[0].outputs[0].gain == 1.f,
                "version-1 wire decoding compatibility");
        // Version 2 adds only flag 4, a saved failed load; everything else is
        // still written as version 1 so older builds read it.
        HostState failed;
        failed.failed = true;
        failed.bypass = true;
        const auto failed_bytes = encode_host_state(failed);
        const auto failed_wire =
            std::to_array<unsigned char>({0x43, 0x4e, 0x56, 0x53, 2, 0, 0, 0, 6, 0, 0, 0});
        require(std::equal(failed_bytes.begin(), failed_bytes.end(),
                           std::as_bytes(std::span(failed_wire)).begin(),
                           std::as_bytes(std::span(failed_wire)).end()),
                "version-2 failed-load wire encoding");
        const auto failed_back = decode_host_state(failed_bytes);
        require(failed_back.failed && failed_back.bypass && !failed_back.configuration,
                "version-2 failed-load decoding");
        require(std::to_integer<int>(encode_host_state(identity)[4]) == 1 &&
                    std::to_integer<int>(encode_host_state(HostState{})[4]) == 1,
                "states without a failed load must stay version 1");
        auto contradictory = failed;
        contradictory.configuration = identity.configuration;
        rejects([&] { (void)encode_host_state(contradictory); });
        for (auto bad :
             {std::to_array<unsigned char>({0x43, 0x4e, 0x56, 0x53, 1, 0, 0, 0, 4, 0, 0, 0}),
              std::to_array<unsigned char>({0x43, 0x4e, 0x56, 0x53, 2, 0, 0, 0, 8, 0, 0, 0}),
              // Version 2 without the failed flag is never written.
              std::to_array<unsigned char>({0x43, 0x4e, 0x56, 0x53, 2, 0, 0, 0, 0, 0, 0, 0}),
              std::to_array<unsigned char>({0x43, 0x4e, 0x56, 0x53, 2, 0, 0, 0, 2, 0, 0, 0}),
              // Version 3 without its settings words.
              std::to_array<unsigned char>({0x43, 0x4e, 0x56, 0x53, 3, 0, 0, 0, 0, 0, 0, 0})})
            rejects([&] { (void)decode_host_state(std::as_bytes(std::span(bad))); });
        // VST3-4: version 3 adds the settings after the flags (gain and mix
        // as doubles, low word first, then the latency), and is written
        // whenever the state holds them (PLUG-35: defaults included).
        HostState set;
        set.bypass = true;
        set.settings = HostSettings{-6.5, .25, 1024};
        const auto set_bytes = encode_host_state(set);
        const auto set_wire = std::to_array<unsigned char>(
            {0x43, 0x4e, 0x56, 0x53, 3, 0, 0,    0,    2, 0, 0, 0, // Magic, version, bypass.
             0,    0,    0,    0,    0, 0, 0x1a, 0xc0,             // Gain -6.5 dB.
             0,    0,    0,    0,    0, 0, 0xd0, 0x3f,             // Mix 0.25.
             0,    4,    0,    0});                                // Latency 1024.
        require(std::equal(set_bytes.begin(), set_bytes.end(),
                           std::as_bytes(std::span(set_wire)).begin(),
                           std::as_bytes(std::span(set_wire)).end()),
                "version-3 settings wire encoding");
        const auto set_back = decode_host_state(set_bytes);
        require(set_back.bypass && !set_back.failed && !set_back.configuration &&
                    set_back.settings == set.settings,
                "version-3 settings decoding");
        auto set_filter = set;
        set_filter.configuration = identity.configuration;
        const auto set_filter_back = decode_host_state(encode_host_state(set_filter));
        require(set_filter_back.settings == set.settings &&
                    set_filter_back.configuration->sample_rate == 48000 &&
                    set_filter_back.configuration->paths[0].impulse == std::vector<float>{1.f},
                "version-3 settings with a filter");
        auto set_failed = set;
        set_failed.failed = true;
        const auto set_failed_back = decode_host_state(encode_host_state(set_failed));
        require(set_failed_back.failed && set_failed_back.settings == set.settings,
                "version-3 settings with a failed load");
        // PLUG-10: version 4 is version 3 with the gain mode after the
        // latency, written only when the mode is not Set (jrp, 12 November
        // 2026); the Set value of Gain is kept beside it.
        auto moded = set;
        moded.settings->gain_mode = GainMode::no_clipping;
        const auto moded_bytes = encode_host_state(moded);
        auto moded_wire = std::vector<unsigned char>(set_wire.begin(), set_wire.end());
        moded_wire[4] = 4;
        moded_wire.insert(moded_wire.end(), {2, 0, 0, 0}); // Clip-safe.
        require(std::equal(moded_bytes.begin(), moded_bytes.end(),
                           std::as_bytes(std::span(moded_wire)).begin(),
                           std::as_bytes(std::span(moded_wire)).end()),
                "version-4 gain mode wire encoding");
        require(decode_host_state(moded_bytes).settings == moded.settings,
                "version-4 gain mode decoding");
        auto moded_filter = moded;
        moded_filter.configuration = identity.configuration;
        moded_filter.settings = HostSettings{};
        moded_filter.settings->gain_mode = GainMode::estimate;
        const auto moded_filter_back = decode_host_state(encode_host_state(moded_filter));
        require(moded_filter_back.settings == moded_filter.settings &&
                    moded_filter_back.configuration->paths[0].impulse == std::vector<float>{1.f},
                "version-4 gain mode with a filter and otherwise default settings");
        // Set is never written as version 4, and a mode out of range is damage.
        for (const unsigned char bad_mode : std::to_array<unsigned char>({0, 3, 0xff})) {
            auto bytes_bad = moded_bytes;
            bytes_bad[32] = std::byte{bad_mode};
            rejects([&] { (void)decode_host_state(bytes_bad); });
        }
        rejects([&] {
            auto truncated = moded_bytes;
            truncated.resize(32);
            (void)decode_host_state(truncated);
        });
        // PLUG-53 (jrp, 26 November 2026): version 5 is written only for a
        // state with a preset name: after the flags, the name's length and
        // its bytes padded to whole words, then the settings when flag 8 is
        // set (with any gain mode), then the filter.
        HostState echo;
        echo.preset_name = "Echo";
        const auto echo_wire = std::to_array<unsigned char>(
            {0x43, 0x4e, 0x56, 0x53, 5, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 'E', 'c', 'h', 'o'});
        const auto echo_bytes = encode_host_state(echo);
        require(std::equal(echo_bytes.begin(), echo_bytes.end(),
                           std::as_bytes(std::span(echo_wire)).begin(),
                           std::as_bytes(std::span(echo_wire)).end()),
                "version-5 preset name wire encoding");
        require(decode_host_state(echo_bytes).preset_name == "Echo",
                "version-5 preset name decoding");
        auto named = identity;
        named.preset_name = "Stereo \xC3\xA9"
                            "cho";                  // 12 bytes: no padding.
        named.settings = HostSettings{-3, .5, 256}; // Set, written in version 5.
        const auto named_back = decode_host_state(encode_host_state(named));
        require(named_back.preset_name == named.preset_name &&
                    named_back.settings == named.settings &&
                    named_back.configuration->paths[0].impulse == std::vector<float>{1.f} &&
                    encode_host_state(named_back) == encode_host_state(named),
                "version-5 preset name with settings and a filter");
        auto odd = identity;
        odd.preset_name = "Halls"; // 5 bytes: three zero bytes of padding.
        const auto odd_bytes = encode_host_state(odd);
        require(odd_bytes.size() == encode_host_state(identity).size() + 12 &&
                    decode_host_state(odd_bytes).preset_name == "Halls" &&
                    !decode_host_state(odd_bytes).settings,
                "version-5 preset name padded, without settings");
        require(std::to_integer<int>(encode_host_state(identity)[4]) == 1 &&
                    std::to_integer<int>(moded_bytes[4]) == 4 &&
                    decode_host_state(encode_host_state(identity)).preset_name.empty(),
                "a state without a preset name must keep its older version");
        // The settings flag only in version 5; padding that is not zero, an
        // empty name, one longer than 200 bytes, invalid UTF-8 or a control
        // character is damage; an unstorable name is never written.
        auto settings_flag_v4 = moded_bytes;
        settings_flag_v4[8] = std::byte{8};
        rejects([&] { (void)decode_host_state(settings_flag_v4); });
        auto padding = odd_bytes;
        padding[16 + 5] = std::byte{'x'};
        rejects([&] { (void)decode_host_state(padding); });
        for (const auto& bad_wire :
             {std::vector<unsigned char>{0x43, 0x4e, 0x56, 0x53, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                         0},
              std::vector<unsigned char>{0x43, 0x4e, 0x56, 0x53, 5, 0, 0,    0,    0, 0,
                                         0,    0,    2,    0,    0, 0, 0xC3, 0x28, 0, 0},
              std::vector<unsigned char>{0x43, 0x4e, 0x56, 0x53, 5, 0, 0,   0,    0, 0,
                                         0,    0,    2,    0,    0, 0, 'a', '\t', 0, 0},
              std::vector<unsigned char>{0x43, 0x4e, 0x56, 0x53, 5, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0,
                                         'E', 'c'}})
            rejects([&] { (void)decode_host_state(std::as_bytes(std::span(bad_wire))); });
        auto long_name = std::vector<unsigned char>{0x43, 0x4e, 0x56, 0x53, 5,   0, 0, 0,
                                                    0,    0,    0,    0,    201, 0, 0, 0};
        long_name.resize(long_name.size() + 204, 'a');
        long_name.resize(long_name.size() - 3);
        long_name.insert(long_name.end(), {0, 0, 0});
        rejects([&] { (void)decode_host_state(std::as_bytes(std::span(long_name))); });
        HostState longest;
        longest.preset_name = std::string(max_preset_name_bytes, 'a');
        require(decode_host_state(encode_host_state(longest)).preset_name == longest.preset_name,
                "a 200-byte preset name must round-trip");
        for (const std::string& bad : {std::string(max_preset_name_bytes + 1, 'a'),
                                       std::string("a\tb"), std::string("\xC3\x28")}) {
            require(!storable_preset_name(bad) && storable_preset_name("Stereo echo"),
                    "storable preset names");
            HostState unstorable;
            unstorable.preset_name = bad;
            rejects([&] { (void)encode_host_state(unstorable); });
        }
        // PLUG-35: settings at the defaults are recorded too (version 3), so
        // a preset saved at the defaults is told apart from one without
        // settings; a state without settings keeps the older versions.
        auto defaults = identity;
        defaults.settings = HostSettings{};
        const auto defaults_bytes = encode_host_state(defaults);
        require(std::to_integer<int>(defaults_bytes[4]) == 3 &&
                    defaults_bytes.size() == encode_host_state(identity).size() + 20,
                "default settings must be written as version 3");
        const auto defaults_back = decode_host_state(defaults_bytes);
        require(defaults_back.settings == HostSettings{} &&
                    defaults_back.configuration->paths[0].impulse == std::vector<float>{1.f} &&
                    encode_host_state(defaults_back) == defaults_bytes,
                "default settings must round-trip as version 3");
        auto failed_defaults = failed;
        failed_defaults.settings = HostSettings{};
        const auto failed_defaults_back = decode_host_state(encode_host_state(failed_defaults));
        require(std::to_integer<int>(encode_host_state(failed_defaults)[4]) == 3 &&
                    failed_defaults_back.failed && failed_defaults_back.settings == HostSettings{},
                "default settings with a failed load must be written as version 3");
        require(!decode_host_state(encode_host_state(identity)).settings,
                "older states hold no settings");
        for (const HostSettings bad :
             {HostSettings{max_gain_db + 1, 1, 256}, HostSettings{0, 1.5, 256},
              HostSettings{0, 1, 300}, HostSettings{NAN, 1, 256}, HostSettings{0, INFINITY, 256},
              HostSettings{0, 1, 256, static_cast<GainMode>(gain_mode_count)}}) {
            // The writer must not start a project the reader would refuse.
            auto invalid = identity;
            invalid.settings = bad;
            bool wrote = false;
            rejects([&] {
                encode_host_state(view_of(invalid),
                                  [&](std::span<const std::byte>) { wrote = true; });
            });
            require(!wrote, "invalid settings reached the host stream");
            if (bad.gain_mode != GainMode::set)
                continue; // Invalid mode words are covered separately above.
            // Written with the settings in range, then damaged on the wire.
            auto bytes_bad = set_bytes;
            const auto patch = [&](std::size_t at, std::uint64_t bits, int words) {
                for (int b = 0; b < 4 * words; ++b)
                    bytes_bad[at + static_cast<std::size_t>(b)] =
                        std::byte{static_cast<unsigned char>(bits >> (8 * b))};
            };
            patch(12, std::bit_cast<std::uint64_t>(bad.gain_db), 2);
            patch(20, std::bit_cast<std::uint64_t>(bad.mix), 2);
            patch(28, bad.latency, 1);
            rejects([&] { (void)decode_host_state(bytes_bad); });
        }
        // PLUG-8: a newer state version is told apart from damaged state.
        for (const unsigned char format : std::to_array<unsigned char>({7, 0xff})) {
            const auto newer =
                std::to_array<unsigned char>({0x43, 0x4e, 0x56, 0x53, format, 0, 0, 0, 0, 0, 0, 0});
            try {
                (void)decode_host_state(std::as_bytes(std::span(newer)));
                throw std::runtime_error("newer state version accepted");
            } catch (const NewerHostState& e) {
                const std::string why = e.what();
                require(why.find("newer version of Convolver") != std::string::npos &&
                            why.find("state version " + std::to_string(format)) !=
                                std::string::npos,
                        "newer state version not explained");
            }
        }
        for (auto other : {std::to_array<unsigned char>({0x43, 0x4e, 0x56, 0x53, 0, 0, 0, 0}),
                           std::to_array<unsigned char>({1, 2, 3, 4, 1, 0, 0, 0})}) {
            try {
                (void)decode_host_state(std::as_bytes(std::span(other)));
                throw std::runtime_error("malformed state accepted");
            } catch (const NewerHostState&) {
                throw std::runtime_error("malformed state reported as newer");
            } catch (const std::invalid_argument&) {
            }
        }
        auto failed_with_filter = encode_host_state(identity);
        failed_with_filter[4] = std::byte{2};
        failed_with_filter[8] = std::byte{5};
        rejects([&] { (void)decode_host_state(failed_with_filter); });
        failed_with_filter[8] = std::byte{1};
        rejects([&] { (void)decode_host_state(failed_with_filter); });
        HostState state;
        state.bypass = true;
        state.configuration =
            Configuration{48000,
                          2,
                          2,
                          3,
                          {1, 2},
                          {3, 4},
                          {{{1, .5f, -.25f}, {{0, .75f}, {1, -1.f}}, {{1, .5f}}}}};
        auto bytes = encode_host_state(state);
        auto decoded = decode_host_state(bytes);
        auto& c = *decoded.configuration;
        require(decoded.bypass && c.sample_rate == 48000 && c.channel_mask == 3, "state metadata");
        require(c.input_delays == std::vector<std::size_t>{1, 2} &&
                    c.output_delays == std::vector<std::size_t>{3, 4},
                "state delays");
        require(c.paths[0].impulse == std::vector<float>{1, .5f, -.25f} &&
                    c.paths[0].inputs[1].gain == -1.f && c.paths[0].outputs[0].channel == 1,
                "state routing/coefficients");
        for (std::size_t n = 0; n < bytes.size(); ++n)
            rejects([&] { decode_host_state(std::span(bytes).first(n)); });
        auto corrupt = bytes;
        corrupt[0] = std::byte{0};
        rejects([&] { decode_host_state(corrupt); });
        corrupt = bytes;
        corrupt.push_back(std::byte{0});
        rejects([&] { decode_host_state(corrupt); });
        corrupt = bytes;
        for (std::size_t i = 8; i < 12; ++i)
            corrupt[i] = std::byte{255};
        rejects([&] { decode_host_state(corrupt); });
        // DIAG-29: each refusal says what is wrong in the user's words, with
        // a Cause and Fix, and never in the codec's own terms.
        const auto message = [](const std::vector<std::byte>& damaged) {
            try {
                (void)decode_host_state(damaged);
            } catch (const std::exception& e) {
                return state_read_message(e);
            }
            throw std::runtime_error("damaged state accepted");
        };
        const auto plain = [](const Advice& a, const std::string& words) {
            return a.problem == "the saved project or preset could not be read: " + words &&
                   !a.cause.empty() && !a.fix.empty() &&
                   (a.problem + a.cause + a.fix).find("host state") == std::string::npos;
        };
        const auto cut = message(std::vector(bytes.begin(), bytes.end() - 1));
        require(plain(cut, "it ends before all of its data") &&
                    cut.cause.find("cut short") != std::string::npos,
                "a state cut short says so");
        corrupt = bytes;
        corrupt[0] = std::byte{0};
        require(plain(message(corrupt), "it was not saved by Convolver"),
                "another plug-in's state");
        corrupt = bytes;
        corrupt.push_back(std::byte{0});
        require(plain(message(corrupt), "it holds more data than its filter takes"),
                "a state with more data");
        corrupt = bytes;
        corrupt[8] = std::byte{255};
        require(plain(message(corrupt), "its record of what it holds is damaged"),
                "a state with damaged flags");
        corrupt = bytes;
        corrupt[4] = std::byte{0};
        require(plain(message(corrupt), "its version number, 0, is not one Convolver writes"),
                "a state with version 0");
        try {
            (void)decode_host_state(max_host_state_bytes + 1, [](std::span<std::byte>) {});
            throw std::runtime_error("a state above the limit accepted");
        } catch (const std::length_error& e) {
            require(plain(state_read_message(e), "it is larger than Convolver's limit of 64 MiB"),
                    "a state above the limit");
        }
        state.configuration->paths[0].impulse[0] = NAN;
        rejects([&] { encode_host_state(state); });
        require(!decode_host_state(encode_host_state({})).configuration, "default state");
        // PLUG-58 (jrp's review of 7bd024f, §2.2): the header a VST3
        // controller reads alone says what the whole state says before its
        // filter, read from the whole state or from its start, in every
        // version; and for a state with no filter, so all header, it accepts
        // exactly what decode_host_state() accepts, whichever byte changes
        // (apart from one that marks a filter, which it does not read).
        {
            const auto agrees = [](const HostStateHeader& h, const HostState& s) {
                return h.bypass == s.bypass && h.failed == s.failed && h.settings == s.settings &&
                       h.preset_name == s.preset_name && h.filter == s.configuration.has_value();
            };
            const Configuration one{48000, 1, 1, 0, {}, {}, {{{.5f, .25f}, {{0, 1}}, {{0, 1}}}}};
            std::vector<HostState> states;
            for (const bool filter : {false, true})
                for (const bool bypass : {false, true})
                    for (const int kind : {0, 1, 2, 3}) { // None, Set, Estimated, named.
                        HostState s;
                        if (filter)
                            s.configuration = one;
                        else
                            s.failed = kind == 0;
                        s.bypass = bypass;
                        if (kind >= 1)
                            s.settings = HostSettings{
                                -6, .5, 512, kind == 1 ? GainMode::set : GainMode::estimate};
                        if (kind == 3)
                            s.preset_name = std::string(max_preset_name_bytes, 'h');
                        states.push_back(s);
                    }
            for (const auto& s : states) {
                const auto state_bytes = encode_host_state(s);
                const auto start =
                    std::span(state_bytes)
                        .first(std::min(state_bytes.size(), host_state_header_bytes));
                require(agrees(decode_host_state_header(state_bytes, state_bytes.size()), s) &&
                            agrees(decode_host_state_header(start, state_bytes.size()), s),
                        "the header does not say what the state says before its filter");
                // A start longer than the state, or a size past the limit,
                // is refused even when a filter follows the header.
                rejects(
                    [&] { (void)decode_host_state_header(state_bytes, state_bytes.size() - 1); });
                rejects([&] { (void)decode_host_state_header(start, max_host_state_bytes + 1); });
                if (s.configuration)
                    continue;
                for (std::size_t i = 0; i < state_bytes.size(); ++i)
                    for (const auto value : {0x00, 0x01, 0x10, 0x7f, 0xff}) {
                        auto changed = state_bytes;
                        changed[i] = static_cast<std::byte>(value);
                        std::optional<HostState> whole;
                        try {
                            whole = decode_host_state(changed);
                        } catch (const std::exception&) {
                        }
                        std::optional<HostStateHeader> header;
                        try {
                            header = decode_host_state_header(changed, changed.size());
                        } catch (const std::exception&) {
                        }
                        // A change that marks a filter leaves the header
                        // whole; only the full decode finds it missing.
                        if (header && header->filter && !whole)
                            continue;
                        require(whole.has_value() == header.has_value() &&
                                    (!whole || agrees(*header, *whole)),
                                "the header and the whole state differ on a changed byte");
                    }
                for (std::size_t n = 0; n < state_bytes.size(); ++n)
                    rejects([&] {
                        (void)decode_host_state_header(std::span(state_bytes).first(n), n);
                    });
                auto longer = state_bytes;
                longer.push_back(std::byte{0});
                rejects([&] { (void)decode_host_state_header(longer, longer.size()); });
            }
        }
        {
            // VST3-31 (jrp's review of 7bd024f, §2.1): same_host_state()
            // says two states are the same exactly when their encodings are,
            // across every field the state keeps: each version, a signed
            // zero (route gain, impulse tap and setting), a gain mode that
            // changes the version, a name, bypass, failed and a shared
            // filter.
            const Configuration filter{
                48000, 1, 1, 0, {}, {}, {{{1.f, .5f}, {{0, 1.f}}, {{0, 1.f}}}}};
            auto negative_zero = filter;
            negative_zero.paths[0].inputs[0].gain = -0.f;
            auto zero = filter;
            zero.paths[0].inputs[0].gain = 0.f;
            auto delayed = filter;
            delayed.output_delays = {3};
            auto other_rate = filter;
            other_rate.sample_rate = 44100;
            auto longer = filter;
            longer.paths[0].impulse.push_back(0.f);
            // PERF-30: taps are compared by their bytes in one pass, so a
            // signed zero in the impulse still tells two filters apart.
            auto zero_tap = filter;
            zero_tap.paths[0].impulse[1] = 0.f;
            auto negative_zero_tap = filter;
            negative_zero_tap.paths[0].impulse[1] = -0.f;
            const auto shared = std::make_shared<const Configuration>(filter);
            const HostSettings fresh_settings{};
            auto minus_zero_gain = fresh_settings;
            minus_zero_gain.gain_db = -0.0;
            auto estimated = fresh_settings;
            estimated.gain_mode = GainMode::estimate;
            auto clip_safe = fresh_settings;
            clip_safe.gain_mode = GainMode::no_clipping;
            auto later = fresh_settings;
            later.latency = 512;
            auto half = fresh_settings;
            half.mix = .5;
            std::vector<HostState> states;
            for (const auto* chosen : std::initializer_list<const Configuration*>{
                     nullptr, &filter, &negative_zero, &zero, &delayed, &other_rate, &longer,
                     &zero_tap, &negative_zero_tap})
                for (const std::optional<HostSettings>& settings :
                     {std::optional<HostSettings>{}, std::optional{fresh_settings},
                      std::optional{minus_zero_gain}, std::optional{estimated},
                      std::optional{clip_safe}, std::optional{later}, std::optional{half}})
                    for (const char* name : {"", "Room", "Hall"})
                        for (const bool bypass : {false, true}) {
                            HostState entry;
                            if (chosen)
                                entry.configuration = *chosen;
                            entry.settings = settings;
                            entry.preset_name = name;
                            entry.bypass = bypass;
                            states.push_back(std::move(entry));
                        }
            HostState failed_state;
            failed_state.failed = true;
            states.push_back(failed_state);
            std::vector<std::vector<std::byte>> encodings;
            for (const auto& entry : states)
                encodings.push_back(encode_host_state(entry));
            for (std::size_t i = 0; i < states.size(); ++i)
                for (std::size_t j = 0; j < states.size(); ++j)
                    require(same_host_state(view_of(states[i]), view_of(states[j])) ==
                                (encodings[i] == encodings[j]),
                            "same_host_state() and the encodings disagree");
            // The same filter shared (a plug-in's snapshot) and a copy of it.
            const HostStateView borrowed(shared.get(), false, false, fresh_settings, "Room");
            HostState copied;
            copied.configuration = filter;
            copied.settings = fresh_settings;
            copied.preset_name = "Room";
            require(same_host_state(borrowed, view_of(copied)) &&
                        same_host_state(view_of(copied), borrowed),
                    "a shared filter and its copy are not the same state");
        }
        // PERF-53: a state written through a callback, or into storage of
        // its size, is the same bytes, and the streamed encoder holds no copy
        // of the filter; one decoded through a callback holds the filter once.
        {
            constexpr std::size_t taps = std::size_t{1} << 20;
            Configuration big{48000, 1, 2, 0, {}, {}, {}};
            FilterPath path;
            path.inputs = {{0, 1.f}};
            path.outputs = {{0, 1.f}, {1, -0.5f}};
            path.impulse.resize(taps);
            std::uint32_t seed = 12345;
            for (auto& v : path.impulse) {
                seed = 1664525 * seed + 1013904223;
                v = static_cast<float>(seed >> 8) / 16777216.f - .5f;
            }
            big.paths.push_back(std::move(path));
            HostState big_state{big, false};
            big_state.settings = HostSettings{-3, 0.5, 256, GainMode::estimate};
            big_state.preset_name = "Hall";
            const auto big_bytes = encode_host_state(big_state);
            const std::size_t filter_bytes = taps * sizeof(float);
            std::size_t at = 0;
            bool same = true;
            auto start = peak_from();
            encode_host_state(view_of(big_state), [&](std::span<const std::byte> part) {
                same =
                    same && part.size() <= big_bytes.size() - at &&
                    std::equal(part.begin(), part.end(), big_bytes.begin() + static_cast<long>(at));
                at += part.size();
            });
            const auto encode_peak = allocated_peak - start;
            require(same && at == big_bytes.size(), "the streamed encoding differs");
            require(encode_peak < filter_bytes / 64, "the streamed encoder copied the filter");
            std::vector<std::byte> into(big_bytes.size());
            encode_host_state(view_of(big_state), into);
            require(into == big_bytes, "the encoding into storage differs");
            into.pop_back();
            rejects([&] { encode_host_state(view_of(big_state), into); });
            at = 0;
            const HostStateRead from_bytes = [&](std::span<std::byte> part) {
                if (part.size() > big_bytes.size() - at)
                    throw std::invalid_argument("truncated");
                std::memcpy(part.data(), big_bytes.data() + at, part.size());
                at += part.size();
            };
            start = peak_from();
            auto restored_whole = decode_host_state(big_bytes.size(), from_bytes);
            const auto decode_peak = allocated_peak - start;
            require(at == big_bytes.size() && encode_host_state(restored_whole) == big_bytes,
                    "the streamed decoding differs");
            require(decode_peak < filter_bytes + filter_bytes / 64,
                    "the streamed decoder held the filter more than once");
            std::cout << "PERF-53: a " << filter_bytes << "-byte filter's state ("
                      << big_bytes.size() << " bytes): streamed encoding allocated at most "
                      << encode_peak << " bytes, streamed decoding " << decode_peak << '\n';
            // A declared size over the limit is refused before anything is read.
            bool asked = false;
            rejects([&] {
                static_cast<void>(decode_host_state(max_host_state_bytes + 1,
                                                    [&](std::span<std::byte>) { asked = true; }));
            });
            require(!asked, "a streamed state over the limit was read");
        }
        // PERF-53: decoding through a callback refuses exactly what decoding
        // bytes in memory refuses, for every truncation and every flipped bit
        // of a state with a name, settings and a filter, and for a stream
        // that ends before the size it declared.
        {
            HostState two_way{Configuration{48000, 2, 2, 0, {1, 0}, {0, 2}, {}}, false};
            two_way.configuration->paths = {{{0.5f, -0.25f, 1.f}, {{0, 1.f}}, {{1, -0.f}}},
                                            {{0.75f}, {{1, 0.5f}}, {{0, 1.f}}}};
            two_way.settings = HostSettings{-6, 0.25, 512, GainMode::no_clipping};
            two_way.preset_name = "Room";
            const auto good = encode_host_state(two_way);
            const auto agree = [&](std::span<const std::byte> candidate, std::size_t declared) {
                std::optional<std::vector<std::byte>> in_memory, streamed;
                try {
                    if (declared == candidate.size())
                        in_memory = encode_host_state(decode_host_state(candidate));
                } catch (const std::exception&) {
                }
                std::size_t at = 0;
                try {
                    streamed = encode_host_state(
                        decode_host_state(declared, [&](std::span<std::byte> part) {
                            if (part.size() > candidate.size() - at)
                                throw std::invalid_argument("truncated");
                            std::memcpy(part.data(), candidate.data() + at, part.size());
                            at += part.size();
                        }));
                } catch (const std::exception&) {
                }
                require(in_memory == streamed, "streamed and in-memory decoding disagree");
            };
            const auto whole = std::span<const std::byte>(good);
            for (std::size_t n = 0; n <= good.size(); ++n) {
                agree(whole.first(n), n);
                agree(whole.first(n), good.size()); // Declared whole, ends early.
            }
            auto damaged = good;
            for (std::size_t i = 0; i < damaged.size(); ++i)
                for (int bit = 0; bit < 8; ++bit) {
                    damaged[i] ^= std::byte{static_cast<unsigned char>(1u << bit)};
                    agree(damaged, damaged.size());
                    damaged[i] ^= std::byte{static_cast<unsigned char>(1u << bit)};
                }
        }
        // EDGE-1 (jrp, 7 December 2026): version 6, a configuration list kept
        // whole, from a literal fixture of words: unnamed, no settings, two
        // entries, the second a sound file at position 3.
        {
            const std::vector<std::uint32_t> words{
                0x53564e43, 6, 16, 0, 2,
                // Position 1, a .cfg, label "a.cfg", then its filter.
                1, 0, 5, 0x66632e61, 0x67, 48000, 1, 1, 0, 0, 0, 1, 1, 0x3f800000, 1, 0, 0x3f800000,
                1, 0, 0x3f800000,
                // Position 3, a sound file, label "b.wav".
                3, 1, 5, 0x61772e62, 0x76, 44100, 1, 1, 0, 0, 0, 1, 1, 0x3f000000, 1, 0, 0x3f800000,
                1, 0, 0x3f800000};
            std::vector<std::byte> wire_bytes;
            for (const auto w : words)
                for (int i = 0; i < 4; ++i)
                    wire_bytes.push_back(static_cast<std::byte>((w >> (8 * i)) & 0xff));
            const auto one = [](int rate, float tap) {
                return std::make_shared<const Configuration>(
                    Configuration{rate, 1, 1, 0, {}, {}, {{{tap}, {{0, 1.f}}, {{0, 1.f}}}}});
            };
            HostState listed;
            listed.list = std::make_shared<const HostList>(
                HostList{{1, false, false, "a.cfg", one(48000, 1.f)},
                         {3, true, false, "b.wav", one(44100, .5f)}});
            const auto listed_bytes = encode_host_state(listed);
            require(listed_bytes == wire_bytes, "version-6 wire encoding");
            require(encoded_host_state_size(listed) == wire_bytes.size(), "version-6 size");
            const auto back = decode_host_state(wire_bytes);
            require(back.list && !back.configuration && back.list->size() == 2 &&
                        (*back.list)[0].label == "a.cfg" && (*back.list)[1].position == 3 &&
                        (*back.list)[1].sound_file && !(*back.list)[1].ambisonic &&
                        (*back.list)[1].filter->sample_rate == 44100 &&
                        (*back.list)[1].filter->paths[0].impulse == std::vector<float>{.5f},
                    "version-6 wire decoding");
            require(same_host_state(view_of(back), view_of(listed)), "a decoded list differs");
            const auto header = decode_host_state_header(wire_bytes, wire_bytes.size());
            require(header.list && !header.filter && header.preset_name.empty(),
                    "version-6 header");
            // Named, with settings, B-format: read back whole, header too.
            HostState renamed = listed;
            renamed.preset_name = "Rooms";
            renamed.settings = HostSettings{-3, .5, 256, GainMode::estimate};
            renamed.list = std::make_shared<const HostList>(
                HostList{{1, true, true, "\xce\xa9.wav", one(48000, 1.f)},
                         {2, false, false, "b.cfg", one(48000, .25f)}});
            const auto renamed_back = decode_host_state(encode_host_state(renamed));
            require(same_host_state(view_of(renamed_back), view_of(renamed)) &&
                        (*renamed_back.list)[0].ambisonic &&
                        (*renamed_back.list)[0].label == "\xce\xa9.wav",
                    "a named version-6 state");
            const auto named_bytes = encode_host_state(renamed);
            const auto named_header = decode_host_state_header(named_bytes, named_bytes.size());
            require(named_header.preset_name == "Rooms" && named_header.settings &&
                        named_header.settings->latency == 256,
                    "a named version-6 header");
            require(!same_host_state(view_of(renamed_back), view_of(listed)),
                    "different lists compared equal");
            // Refused when written: a list with a filter, a failed load or
            // fewer than two entries; B-format without a sound file; an empty
            // label; positions not increasing.
            const auto refuses_to_write = [&](HostState bad) {
                rejects([&] { (void)encode_host_state(bad); });
            };
            HostState with_filter = listed;
            with_filter.configuration = *one(48000, 1.f);
            refuses_to_write(with_filter);
            HostState failed_list = listed;
            failed_list.failed = true;
            refuses_to_write(failed_list);
            const auto with_entries = [&](HostList entries) {
                HostState s = listed;
                s.list = std::make_shared<const HostList>(std::move(entries));
                return s;
            };
            refuses_to_write(with_entries({{1, false, false, "a.cfg", one(48000, 1.f)}}));
            refuses_to_write(with_entries({{1, false, true, "a.cfg", one(48000, 1.f)},
                                           {2, false, false, "b.cfg", one(48000, 1.f)}}));
            refuses_to_write(with_entries({{1, false, false, "", one(48000, 1.f)},
                                           {2, false, false, "b.cfg", one(48000, 1.f)}}));
            refuses_to_write(with_entries({{2, false, false, "a.cfg", one(48000, 1.f)},
                                           {2, false, false, "b.cfg", one(48000, 1.f)}}));
            // Refused when read: each word of the fixture changed as below.
            const auto refuses_to_read = [&](std::size_t word, std::uint32_t value) {
                auto bad = wire_bytes;
                for (std::size_t i = 0; i < 4; ++i)
                    bad[4 * word + i] = static_cast<std::byte>((value >> (8 * i)) & 0xff);
                rejects([&] { (void)decode_host_state(bad); });
            };
            refuses_to_read(1, 5);           // Flag 16 in version 5.
            refuses_to_read(2, 0);           // Version 6 without flag 16.
            refuses_to_read(2, 17);          // A list and a filter.
            refuses_to_read(2, 20);          // A list and a failed load.
            refuses_to_read(4, 1);           // One entry.
            refuses_to_read(4, 257);         // More than 256.
            refuses_to_read(25, 1);          // Position 1 again.
            refuses_to_read(6, 4);           // An unknown kind.
            refuses_to_read(6, 2);           // B-format without a sound file.
            refuses_to_read(7, 0);           // An empty label.
            refuses_to_read(7, 256);         // A label longer than 255 bytes.
            refuses_to_read(9, 0x6700);      // Padding that is not zero.
            refuses_to_read(10, 7000000);    // An entry's rate above the limit.
            refuses_to_read(41, 0x3f000000); // A sound file not as read (gain .5).
            {
                auto trailing = wire_bytes;
                trailing.insert(trailing.end(), 4, std::byte{0});
                rejects([&] { (void)decode_host_state(trailing); });
                auto truncated = wire_bytes;
                truncated.resize(truncated.size() - 4);
                rejects([&] { (void)decode_host_state(truncated); });
            }
            // In memory and from a stream, every cut and every flipped bit is
            // read the same way.
            const auto agree = [&](std::span<const std::byte> in) {
                std::optional<std::vector<std::byte>> in_memory, streamed;
                try {
                    in_memory = encode_host_state(decode_host_state(in));
                } catch (const std::exception&) {
                }
                std::size_t at = 0;
                try {
                    streamed = encode_host_state(
                        decode_host_state(in.size(), [&](std::span<std::byte> part) {
                            if (part.size() > in.size() - at)
                                throw std::invalid_argument("truncated");
                            std::memcpy(part.data(), in.data() + at, part.size());
                            at += part.size();
                        }));
                } catch (const std::exception&) {
                }
                require(in_memory == streamed, "a list streamed and in memory disagree");
            };
            for (std::size_t n = 0; n <= wire_bytes.size(); ++n)
                agree(std::span<const std::byte>(wire_bytes).first(n));
            auto flipped = wire_bytes;
            for (std::size_t i = 0; i < flipped.size(); ++i)
                for (int bit = 0; bit < 8; ++bit) {
                    flipped[i] ^= std::byte{static_cast<unsigned char>(1u << bit)};
                    agree(flipped);
                    flipped[i] ^= std::byte{static_cast<unsigned char>(1u << bit)};
                }
            // The size limit: the room for the name and settings counts once
            // for the whole list, and every entry's position, kind and label
            // count as samples do. Exactly at the limit fits; one sample more
            // does not.
            const auto sized = [&](std::size_t taps) {
                Configuration long_one{48000, 1, 1, 0, {}, {}, {{{}, {{0, 1.f}}, {{0, 1.f}}}}};
                long_one.paths[0].impulse.assign(taps, .001f);
                return with_entries({{1, false, false, "a.cfg", one(48000, 1.f)},
                                     {2, false, false, "long.cfg",
                                      std::make_shared<const Configuration>(std::move(long_one))}});
            };
            const auto base = encoded_host_state_size(sized(0));
            // The size counted for the limit: the state without its header
            // (the name's length word) plus the room.
            const auto taps = (max_host_state_bytes - host_settings_room_bytes - (base - 4)) / 4;
            require(host_state_size_error(sized(taps)).empty(), "a list exactly at the limit");
            const auto over = host_state_size_error(sized(taps + 1));
            require(over.problem.starts_with("the list is too large to save") &&
                        over.fix.find("Choose a smaller list") != std::string::npos,
                    "a list one sample over the limit: " + over.problem);
        }
        std::cout << "state codec passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
