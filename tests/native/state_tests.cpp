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
#include <limits>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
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
void operator delete(void* q) noexcept {
    allocated_now -= convolver::test::free_counted(q);
}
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

// PERF-53: both decoders must round-trip the intact state before we accept
// matching refusals for every truncation and single-bit change.
void check_decoders(const std::vector<std::byte>& good, const char* message) {
    const auto stream = [](std::span<const std::byte> bytes, std::size_t declared) {
        return encode_host_state(decode_host_state(declared, [&](std::span<std::byte> part) {
            if (part.size() > bytes.size())
                throw std::invalid_argument("truncated");
            std::memcpy(part.data(), bytes.data(), part.size());
            bytes = bytes.subspan(part.size());
        }));
    };
    require(encode_host_state(decode_host_state(good)) == good && stream(good, good.size()) == good,
            message);
    const auto agree = [&](std::span<const std::byte> candidate, std::size_t declared) {
        std::optional<std::vector<std::byte>> in_memory, streamed;
        try {
            if (declared == candidate.size())
                in_memory = encode_host_state(decode_host_state(candidate));
        } catch (const std::exception&) {
        }
        try {
            streamed = stream(candidate, declared);
        } catch (const std::exception&) {
        }
        require(in_memory == streamed, message);
    };
    const auto whole = std::span<const std::byte>(good);
    for (std::size_t n = 0; n < good.size(); ++n) {
        agree(whole.first(n), n);
        agree(whole.first(n), good.size()); // Declared whole, ends early.
    }
    auto damaged = good;
    for (auto& byte : damaged)
        for (int bit = 0; bit < 8; ++bit) {
            const auto mask = std::byte{static_cast<unsigned char>(1u << bit)};
            byte ^= mask;
            agree(damaged, damaged.size());
            byte ^= mask;
        }
}
// Version 7 (EDGE-4, EDGE-20, EDGE-12): its words written by hand, so the
// layout is checked against the documentation and not against the encoder.
struct Wire {
    std::vector<std::byte> bytes;
    std::map<std::string, std::size_t> fields; // Where each named one begins.
    Wire& mark(const std::string& name) {
        fields[name] = bytes.size();
        return *this;
    }
    // The same state with one field replaced.
    std::vector<std::byte> with(const std::string& name, const std::vector<std::byte>& v) const {
        auto changed = bytes;
        std::ranges::copy(v, changed.begin() + static_cast<std::ptrdiff_t>(fields.at(name)));
        return changed;
    }
    Wire& word(std::uint32_t v) {
        for (int i = 0; i < 4; ++i)
            bytes.push_back(std::byte{static_cast<unsigned char>(v >> (8 * i))});
        return *this;
    }
    Wire& number(double v) {
        const auto bits = std::bit_cast<std::uint64_t>(v);
        return word(static_cast<std::uint32_t>(bits)).word(static_cast<std::uint32_t>(bits >> 32));
    }
    Wire& text(std::string_view t) {
        word(static_cast<std::uint32_t>(t.size()));
        for (const auto c : t)
            bytes.push_back(std::byte{static_cast<unsigned char>(c)});
        while (bytes.size() % 4)
            bytes.push_back(std::byte{0});
        return *this;
    }
};
std::vector<std::byte> read_again(const std::vector<std::byte>& bytes) {
    return encode_host_state(decode_host_state(bytes, HostBanks::read));
}
std::shared_ptr<const Configuration> one_path(std::vector<float> impulse, int rate = 48000) {
    return std::make_shared<const Configuration>(
        Configuration{rate, 1, 1, 0, {}, {}, {{std::move(impulse), {{0, 1.f}}, {{0, 1.f}}}}});
}
HostSlot filter_slot(std::uint32_t letter, std::shared_ptr<const Configuration> filter) {
    HostSlot s;
    s.letter = letter;
    s.filter = std::move(filter);
    return s;
}
HostState bank_state(HostBank bank) {
    HostState state;
    state.bank = std::make_shared<const HostBank>(std::move(bank));
    return state;
}
bool same_bank(const HostBank& a, const HostBank& b) {
    return static_cast<const HostBankHead&>(a) == static_cast<const HostBankHead&>(b) &&
           std::ranges::equal(a.slots, b.slots, [](const HostSlot& x, const HostSlot& y) {
               return static_cast<const HostSlotHead&>(x) == static_cast<const HostSlotHead&>(y) &&
                      x.loudness == y.loudness && (x.filter != nullptr) == (y.filter != nullptr) &&
                      (!x.filter || same_configuration(*x.filter, *y.filter)) &&
                      (x.list != nullptr) == (y.list != nullptr) &&
                      (!x.list || list_identity(*x.list) == list_identity(*y.list));
           });
}
// A bank that uses every field: a filter, a list and No filter, with gaps
// between the letters.
HostState full_bank() {
    using Kind = HostSlotHead::Kind;
    using Loudness = HostLoudness::State;
    HostBank bank;
    bank.playing = 3;
    bank.partner = 1;
    bank.match_levels = bank.match_timing = bank.delays_known = true;
    auto b = filter_slot(1, one_path({.5f, -1.f, 0x1p-15f}));
    b.reference = b.preset_name = true;
    b.offset_db = -1.5;
    b.delay_ms = 25.125;
    b.name = "Room";
    b.source = "Room \xc3\xa9.wav";
    b.loudness = {{Loudness::measured, -3.25}};
    HostSlot d;
    d.letter = 3;
    d.kind = Kind::list;
    d.entry = 1;
    // A label with a newline is one version 6 saves, so version 7 does too.
    d.list = std::make_shared<const HostList>(
        HostList{{1, false, false, "44.1\nkHz", one_path({1.f}, 44100)},
                 {4, false, false, "48.cfg", one_path({0x1p-23f, 0.f})}});
    d.loudness = {{Loudness::silent, 0}, {Loudness::measured, 2}};
    HostSlot h;
    h.letter = 7;
    h.kind = Kind::no_filter;
    bank.slots = {b, d, h};
    auto state = bank_state(std::move(bank));
    state.bypass = true;
    state.settings = HostSettings{-6, .5, 0, GainMode::estimate};
    state.preset_name = "Evening";
    state.outputs = {{"Left", -24, 50, true, false}, {"", 0, .0125, false, true}};
    state.never_unfiltered = true;
    return state;
}
Wire full_bank_wire() {
    Wire w;
    const auto routes = [&] {
        for (int i = 0; i < 2; ++i)
            w.word(1).word(0).word(0x3f800000);
    };
    const auto filter = [&](std::uint32_t rate) {
        w.word(rate).word(1).word(1).word(0).word(0).word(0).word(1);
    };
    w.word(0x53564e43).word(7).mark("flags").word(2 | 8 | 32 | 64 | 128 | 256);
    w.mark("preset name length").text("Evening").number(-6).number(.5).word(0).word(1);
    w.mark("slots").word(3).mark("playing").word(3).mark("partner").word(1);
    w.mark("matching").word(7);
    w.mark("B letter").word(1).mark("B kind").word(1).mark("B marks").word(3);
    w.mark("B entry").word(0).mark("B offset").number(-1.5).mark("B delay").number(25.125);
    w.mark("B name length").text("Room").mark("B source length").text("Room \xc3\xa9.wav");
    w.word(3).mark("D kind").word(2).mark("D marks").word(0).mark("D entry").word(1);
    w.number(0).number(0).text("").text("");
    w.mark("H letter").word(7).mark("H kind").word(3).mark("H marks").word(0);
    w.mark("H entry").word(0).number(0).number(0).text("").mark("H source length").text("");
    w.mark("outputs").word(2).mark("name length").text("Left").mark("trim").number(-24);
    w.mark("output delay").number(50).mark("output flags").word(1);
    w.text("").number(0).number(.0125).word(2);
    w.mark("measured").word(1).mark("loudness").number(-3.25);
    filter(48000);
    // 16-bit: 0x4000, 0x8000, 1, and two bytes of padding.
    w.mark("taps").word(3).mark("packing").word(1).word(0x80004000).mark("padding").word(1);
    routes();
    w.mark("entries").word(2).word(1).word(0).text("44.1\nkHz");
    w.mark("silent").word(2).mark("no loudness").number(0);
    filter(44100);
    w.word(1).word(0).word(0x3f800000); // 1.0 is past the integers' range.
    routes();
    w.word(4).word(0).text("48.cfg").word(1).number(2);
    filter(48000);
    // 24-bit: 1, 0, and two bytes of padding.
    w.word(2).mark("packing 24").word(2).word(1).mark("padding 24").word(0);
    routes();
    return w;
}
void version_7_layout() {
    const auto state = full_bank();
    const auto wire = full_bank_wire().bytes;
    require(encode_host_state(state) == wire, "version-7 wire encoding");
    require(encoded_host_state_size(state) == wire.size(), "version-7 size counted");
    const auto read = decode_host_state(wire, HostBanks::read);
    require(read.bank && same_bank(*read.bank, *state.bank) && read.outputs == state.outputs &&
                read.never_unfiltered == true && read.bypass && read.preset_name == "Evening" &&
                read.settings && read.settings->gain_mode == GainMode::estimate &&
                !read.configuration && !read.list,
            "version-7 wire decoding");
    // The names come from the start alone, with none of the filters there.
    const auto start = std::span(wire).first(std::min(wire.size(), host_state_header_bytes));
    const auto header = decode_host_state_header(start, wire.size(), HostBanks::read);
    require(header.bank == static_cast<const HostBankHead&>(*state.bank) &&
                header.slots.size() == 3 && header.slots[0].name == "Room" && header.outputs &&
                header.never_unfiltered == true && header.preset_name == "Evening",
            "version-7 header");
    // No plug-in plays a bank yet, so what they call refuses it as newer.
    for (const auto refuse :
         {+[](const std::vector<std::byte>& b) { (void)decode_host_state(b); },
          +[](const std::vector<std::byte>& b) { (void)decode_host_state_header(b, b.size()); }}) {
        try {
            refuse(wire);
            throw std::runtime_error("a plug-in read a bank");
        } catch (const NewerHostState&) {
        }
    }
}
// Every truncation is refused, and every changed bit is refused or read as a
// state that reads back as itself, with the same verdict from a stream.
void version_7_damage() {
    const auto good = full_bank_wire().bytes;
    const auto agree = [](std::span<const std::byte> bytes, std::size_t declared) {
        std::optional<std::vector<std::byte>> in_memory, streamed;
        if (bytes.size() == declared) {
            try {
                in_memory = encode_host_state(decode_host_state(bytes, HostBanks::read));
            } catch (const std::invalid_argument&) {
            }
        }
        try {
            auto left = bytes;
            streamed = encode_host_state(decode_host_state(
                declared,
                [&](std::span<std::byte> part) {
                    if (part.size() > left.size())
                        throw std::invalid_argument("truncated");
                    std::ranges::copy(left.first(part.size()), part.begin());
                    left = left.subspan(part.size());
                },
                HostBanks::read));
        } catch (const std::invalid_argument&) {
        }
        require(in_memory == streamed, "version-7 decoders disagree");
        if (in_memory)
            require(read_again(*in_memory) == *in_memory, "version 7 reads back as itself");
        return in_memory.has_value();
    };
    for (std::size_t n = 0; n < good.size(); ++n) {
        require(!agree(std::span(good).first(n), n), "a version-7 state cut short accepted");
        (void)agree(std::span(good).first(n), good.size());
    }
    auto damaged = good;
    for (auto& byte : damaged)
        for (int bit = 0; bit < 8; ++bit) {
            const auto mask = std::byte{static_cast<unsigned char>(1u << bit)};
            byte ^= mask;
            (void)agree(damaged, damaged.size());
            byte ^= mask;
        }
    damaged.push_back(std::byte{0});
    require(!agree(damaged, damaged.size()), "bytes after a version-7 state accepted");
}
// What the writer refuses, one fault at a time; read_slots() makes the same
// check, which the wire faults below reach.
void version_7_refusals() {
    const auto refused = [](auto change, const char* what) {
        const auto good = full_bank();
        auto bank = *good.bank;
        change(bank);
        auto state = good;
        state.bank = std::make_shared<const HostBank>(std::move(bank));
        bool wrote = false;
        try {
            encode_host_state(view_of(state), [&](std::span<const std::byte>) { wrote = true; });
        } catch (const std::invalid_argument&) {
            require(!wrote, what);
            return;
        }
        throw std::runtime_error(std::string("accepted: ") + what);
    };
    refused([](HostBank& b) { b.slots.clear(); }, "no slot");
    refused([](HostBank& b) { std::swap(b.slots[0], b.slots[1]); }, "letters out of order");
    refused([](HostBank& b) { b.slots[1].letter = 1; }, "a letter twice");
    refused([](HostBank& b) { b.slots[2].letter = 8; }, "a letter past H");
    refused([](HostBank& b) { b.playing = 2; }, "an unlisted slot playing");
    refused([](HostBank& b) { b.partner = 2; }, "an unlisted partner");
    refused([](HostBank& b) { b.partner = b.playing; }, "a slot compared with itself");
    refused([](HostBank& b) { b.partner.reset(); }, "several slots and no partner");
    refused([](HostBank& b) { b.slots[1].reference = true; }, "two references");
    refused(
        [](HostBank& b) {
            b.slots[0].reference = false;
            b.slots[2].reference = true;
        },
        "No filter as the reference");
    refused([](HostBank& b) { b.slots[2].source = "x.wav"; }, "No filter with a file");
    refused([](HostBank& b) { b.slots[1].preset_name = true; }, "a preset's name, and none");
    refused([](HostBank& b) { b.slots[0].entry = 1; }, "an entry of a filter");
    refused([](HostBank& b) { b.slots[1].entry = 2; }, "an entry past the list");
    refused(
        [](HostBank& b) {
            b.delays_known = false;
            b.slots[0].delay_ms = 0;
        },
        "an entry whose delay nobody worked out");
    refused([](HostBank& b) { b.slots[0].offset_db = .1; }, "an offset that raises");
    refused([](HostBank& b) { b.slots[0].offset_db = NAN; }, "an offset that is not a number");
    refused([](HostBank& b) { b.slots[0].delay_ms = 2000.1; }, "a delay past 2 s");
    refused([](HostBank& b) { b.slots[0].delay_ms = -1; }, "a negative delay");
    refused([](HostBank& b) { b.delays_known = false; }, "a delay nobody worked out");
    refused([](HostBank& b) { b.slots[0].name = "a\nb"; }, "a control character in a name");
    refused([](HostBank& b) { b.slots[0].name = std::string(201, 'a'); }, "a long name");
    refused([](HostBank& b) { b.slots[0].source = "\xff"; }, "a source that is not UTF-8");
    refused([](HostBank& b) { b.slots[0].source = std::string(256, 'a'); }, "a long source");
    refused([](HostBank& b) { b.slots[0].filter = nullptr; }, "a filter that is missing");
    refused([](HostBank& b) { b.slots[2].filter = b.slots[0].filter; }, "No filter with a filter");
    refused([](HostBank& b) { b.slots[1].loudness.pop_back(); }, "a figure short");
    refused(
        [](HostBank& b) {
            b.slots = {b.slots[2]};
            b.playing = 7;
            b.partner.reset();
            b.match_levels = b.match_timing = false;
        },
        "No filter alone");
    refused(
        [](HostBank& b) {
            b.slots = {b.slots[1]};
            b.partner.reset();
        },
        "one slot matched");
    refused(
        [](HostBank& b) {
            b.slots = {b.slots[1]};
            b.match_levels = b.match_timing = false;
        },
        "one slot and a partner");
    refused(
        [](HostBank& b) {
            b.slots = {b.slots[0]};
            b.playing = 1;
            b.partner.reset();
            b.match_levels = b.match_timing = false;
        },
        "one slot with its preset's name");
    refused([](HostBank& b) { b.slots[0].filter = one_path({NAN}); }, "a filter that is damaged");
    refused(
        [](HostBank& b) {
            b.slots[1].list = std::make_shared<const HostList>(HostList{
                {2, false, false, "a", one_path({1.f})}, {1, false, false, "b", one_path({1.f})}});
        },
        "a list that is damaged");
    refused(
        [](HostBank& b) {
            b.slots[1] = b.slots[2];
            b.slots[1].letter = 3;
        },
        "No filter twice");
    auto state = full_bank();
    state.failed = true;
    rejects([&] { (void)encode_host_state(state); });
    state = full_bank();
    state.configuration = *one_path({1.f});
    rejects([&] { (void)encode_host_state(state); });
    state = full_bank();
    state.list = state.bank->slots[1].list;
    rejects([&] { (void)encode_host_state(state); });
    const HostOutputSettings bad_outputs[] = {
        {"", -24.1},   {"", .1},          {"", NAN}, {"", 0, -.1},
        {"", 0, 50.1}, {"", 0, INFINITY}, {"a\tb"},  {std::string(65, 'a')}};
    for (const auto& o : bad_outputs) {
        state = {};
        state.outputs = {o};
        rejects([&] { (void)encode_host_state(state); });
    }
    state.outputs->clear();
    rejects([&] { (void)encode_host_state(state); });
    state.outputs->resize(max_host_outputs + 1);
    rejects([&] { (void)encode_host_state(state); });
    state.outputs->resize(max_host_outputs);
    require(read_again(encode_host_state(state)) == encode_host_state(state), "256 outputs");
}
// What a reader takes and refuses, each field of a whole state replaced in
// turn by a value at its limit or one step past it.
void version_7_fields() {
    const auto wire = full_bank_wire();
    const auto reads = [](const std::vector<std::byte>& bytes) {
        try {
            (void)decode_host_state(bytes, HostBanks::read);
            return true;
        } catch (const std::invalid_argument&) {
            return false;
        }
    };
    const auto words = [&](const char* field, std::vector<std::uint32_t> good,
                           std::vector<std::uint32_t> bad) {
        for (const auto v : good)
            require(reads(wire.with(field, Wire{}.word(v).bytes)),
                    std::string(field) + " refused: " + std::to_string(v));
        for (const auto v : bad)
            require(!reads(wire.with(field, Wire{}.word(v).bytes)),
                    std::string(field) + " accepted: " + std::to_string(v));
    };
    const auto numbers = [&](const char* field, std::vector<double> good, std::vector<double> bad) {
        bad.insert(bad.end(), {NAN, INFINITY, -INFINITY});
        for (const auto v : good)
            require(reads(wire.with(field, Wire{}.number(v).bytes)),
                    std::string(field) + " refused: " + std::to_string(v));
        for (const auto v : bad)
            require(!reads(wire.with(field, Wire{}.number(v).bytes)),
                    std::string(field) + " accepted: " + std::to_string(v));
    };
    const auto past = [](double limit) {
        return std::nextafter(limit, limit > 0 ? INFINITY : -INFINITY);
    };
    const auto above_zero = std::numeric_limits<double>::denorm_min();
    const std::uint32_t flags = 2 | 8 | 32 | 64 | 128 | 256;
    words("flags", {flags, flags & ~2U, flags & ~256U, flags & ~384U},
          {flags | 1, flags | 4, flags | 16, flags | 512, flags | 0x80000000, flags & ~128U});
    words("slots", {3}, {0, 1, 2, 4, 9});
    words("playing", {3, 7}, {0, 1, 8});
    words("partner", {1, 7}, {0, 3, 8, 9});
    words("matching", {4, 5, 6, 7}, {3, 0, 8 | 7}); // Without bit 2 no delay may stand.
    words("B letter", {1}, {0, 2, 3, 8});           // The partner has to be there.
    words("H letter", {4, 7}, {3, 8});
    words("B kind", {1}, {0, 2, 3, 4});
    words("D kind", {2}, {0, 1, 3, 4});
    words("H kind", {3}, {0, 1, 2, 4});
    words("B marks", {0, 1, 2, 3}, {4});
    words("D marks", {0}, {1, 2}); // B is the reference, and D has no name.
    words("H marks", {0}, {1});
    words("B entry", {0}, {1});
    words("D entry", {0, 1}, {2});
    words("H entry", {0}, {1});
    numbers("B offset", {0, -200}, {above_zero, past(-200)});
    numbers("B delay", {0, 2000}, {-above_zero, past(2000)});
    words("preset name length", {7}, {0, 201});
    words("B name length", {4}, {201});
    words("B source length", {11}, {256});
    words("outputs", {2}, {0, 1, 257});
    words("name length", {4}, {65});
    numbers("trim", {-24, 0}, {above_zero, past(-24)});
    numbers("output delay", {0, 50}, {-above_zero, past(50)});
    words("output flags", {0, 1, 2, 3}, {4});
    words("measured", {1}, {0, 2, 3}); // Any but 1 has a figure that is not zero.
    numbers("loudness", {-100, 200}, {past(-100), past(200)});
    words("silent", {0, 1, 2}, {3});
    numbers("no loudness", {0}, {-0., above_zero, -5});
    words("taps", {3}, {0xffffffff, 0x80000001, 1});
    words("packing", {1}, {0, 2, 3});
    words("packing 24", {2}, {1, 3});
    words("padding", {1, 2}, {0x10001, 0x80000001});
    words("padding 24", {0, 1}, {0x10000, 0x80000000});
    words("entries", {2}, {0, 1, 3, 257});
    // A control character in each name, and one that is not UTF-8.
    for (const char* length :
         {"preset name length", "B name length", "B source length", "name length"})
        for (const char bad : {'\n', '\x7f', '\xff'}) {
            auto bytes = wire.bytes;
            bytes[wire.fields.at(length) + 4] = std::byte{static_cast<unsigned char>(bad)};
            require(!reads(bytes), std::string("accepted: a bad ") + length);
        }

    // One slot: no partner, matching or preset's name of its own; it keeps a
    // delay. And the flags of a state without a bank.
    const auto alone = [](std::uint32_t partner, std::uint32_t matching, std::uint32_t marks,
                          std::uint32_t kind, double delay) {
        Wire w;
        w.word(0x53564e43).word(7).word(32).text("").word(1).word(2).word(partner).word(matching);
        w.word(2).word(kind).word(marks).word(0).number(0).number(delay).text("C").text("");
        if (kind == 1)
            w.word(0).number(0).word(48000).word(1).word(1).word(0).word(0).word(0).word(1);
        if (kind == 1)
            w.word(1).word(0).word(0x3f800000).word(1).word(0).word(0x3f800000);
        if (kind == 1)
            w.word(1).word(0).word(0x3f800000);
        return w.bytes;
    };
    require(reads(alone(8, 0, 1, 1, 0)) && reads(alone(8, 4, 0, 1, 25)), "one slot");
    require(!reads(alone(2, 0, 0, 1, 0)) && !reads(alone(3, 0, 0, 1, 0)), "one slot, a partner");
    require(!reads(alone(8, 1, 0, 1, 0)) && !reads(alone(8, 2, 0, 1, 0)), "one slot matched");
    require(!reads(alone(8, 0, 2, 1, 0)), "one slot with its preset's name");
    require(!reads(alone(8, 0, 0, 1, 25)) && !reads(alone(8, 0, 0, 1, -0.)),
            "a delay nobody worked out");
    require(!reads(alone(8, 0, 0, 3, 0)), "No filter alone");
    const auto bare = [](std::uint32_t with) {
        return Wire{}.word(0x53564e43).word(7).word(with).text("").bytes;
    };
    for (const std::uint32_t none : {0U, 2U, 4U, 256U, 129U, 144U, 640U})
        require(!reads(bare(none)), "flags that cannot be");
    require(decode_host_state(bare(128), HostBanks::read).never_unfiltered == false &&
                decode_host_state(bare(128 | 256 | 4), HostBanks::read).failed,
            "the box alone");
    auto more = bare(128);
    more.push_back(std::byte{0});
    rejects([&] { (void)decode_host_state_header(more, more.size(), HostBanks::read); });
}
// Each field at its least, greatest and default, and what the writer brings
// into range rather than refuse to save.
void version_7_ranges() {
    using Loudness = HostLoudness::State;
    HostBank bank;
    bank.playing = 0;
    bank.partner = 7;
    bank.delays_known = true;
    for (std::uint32_t letter = 0; letter < 8; ++letter) {
        auto s = filter_slot(letter, one_path({.25f}));
        s.name = std::string(max_preset_name_bytes, 'n');
        s.source = std::string(max_slot_source_bytes, 's');
        s.offset_db = letter % 2 ? min_slot_offset_db : 0;
        s.delay_ms = letter % 2 ? max_slot_delay_ms : 0;
        s.loudness = {{Loudness::measured, letter % 2 ? min_loudness_db : max_loudness_db}};
        bank.slots.push_back(std::move(s));
    }
    auto state = bank_state(bank);
    state.preset_name = std::string(max_preset_name_bytes, 'p');
    state.settings = HostSettings{};
    const auto bytes = encode_host_state(state);
    require(same_bank(*decode_host_state(bytes, HostBanks::read).bank, bank),
            "every field at its ends");
    // The preset name's 204 bytes and the settings' 24 are in the room kept.
    require(largest_host_state_size(view_of(state)) == bytes.size() - 228 +
                                                           host_settings_room_bytes + 4 +
                                                           (4 + max_output_name_bytes + 20),
            "with names at their longest only the outputs can grow");
    const auto header = decode_host_state_header(std::span(bytes).first(host_state_header_bytes),
                                                 bytes.size(), HostBanks::read);
    require(header.slots.size() == 8 && header.slots[7].source.size() == max_slot_source_bytes,
            "the longest header fits in what a reader takes");

    bank.slots.resize(2);
    bank.partner = 1;
    const auto stored = [&](double offset, HostLoudness loudness) {
        bank.slots[1].offset_db = offset;
        bank.slots[1].loudness = {loudness};
        const auto read = decode_host_state(encode_host_state(bank_state(bank)), HostBanks::read);
        return std::pair(read.bank->slots[1].offset_db, read.bank->slots[1].loudness.front());
    };
    require(stored(-INFINITY, {}).first == -200, "an offset without end is saved at its limit");
    require(stored(-1000, {Loudness::measured, 240}) == std::pair(-200., HostLoudness{}) &&
                stored(0, {Loudness::measured, -101}).second == HostLoudness{Loudness::silent, 0} &&
                stored(0, {Loudness::measured, NAN}).second == HostLoudness{} &&
                stored(0, {Loudness::silent, 5}).second == HostLoudness{Loudness::silent, 0},
            "figures past the range are saved within it");
    require(slot_source_name("a\nb\x7f.wav") == "a b .wav" && slot_source_name("\xff").empty() &&
                slot_source_name("").empty() &&
                slot_source_name(std::string(254, 'a') + "\xc3\xa9") == std::string(254, 'a'),
            "a file's name as a source");
}
// One filter or list beside output settings is read as the filter or list it
// was, unless its slot says something.
void version_7_alone() {
    HostState state;
    state.configuration = *one_path({.1f, .2f});
    state.outputs = {{"", -3}};
    state.preset_name = "Name";
    const auto beside = encode_host_state(state);
    auto read = decode_host_state(beside, HostBanks::read);
    require(decode_host_state_header(beside, beside.size(), HostBanks::read).outputs,
            "the header of a state with output settings");
    HostState empty; // An empty instance can hold them too.
    empty.outputs = state.outputs;
    const auto only = encode_host_state(empty);
    require(decode_host_state_header(only, only.size(), HostBanks::read).outputs &&
                decode_host_state(only, HostBanks::read).outputs == state.outputs,
            "output settings alone");
    require(read.configuration && !read.bank && read.outputs == state.outputs &&
                !read.never_unfiltered && read.preset_name == "Name" &&
                same_configuration(*read.configuration, *state.configuration),
            "a filter beside output settings");
    state.configuration.reset();
    state.list = full_bank().bank->slots[1].list;
    read = decode_host_state(encode_host_state(state), HostBanks::read);
    require(read.list && !read.bank && list_identity(*read.list) == list_identity(*state.list),
            "a list beside output settings");
    HostBank bank;
    bank.playing = 2;
    bank.slots = {filter_slot(2, one_path({.5f}))};
    read = decode_host_state(encode_host_state(bank_state(bank)), HostBanks::read);
    require(read.bank && read.bank->playing == 2 && !read.bank->partner, "one filter as slot C");
    bank = {};
    bank.delays_known = true;
    bank.slots = {filter_slot(0, one_path({.5f}))};
    bank.slots[0].offset_db = -6;
    bank.slots[0].delay_ms = 25;
    read = decode_host_state(encode_host_state(bank_state(bank)), HostBanks::read);
    require(read.bank && read.bank->slots[0].offset_db == -6 && read.bank->slots[0].delay_ms == 25,
            "a filter alone keeps its offset and delay");
    bank.slots[0].offset_db = bank.slots[0].delay_ms = 0;
    read = decode_host_state(encode_host_state(bank_state(bank)), HostBanks::read);
    require(read.bank && read.bank->delays_known, "a delay worked out to be nothing");
    bank.delays_known = false;
    bank.slots[0].loudness = {{HostLoudness::State::measured, -2}};
    read = decode_host_state(encode_host_state(bank_state(bank)), HostBanks::read);
    require(read.bank && read.bank->slots[0].loudness == bank.slots[0].loudness,
            "a filter alone keeps its loudness");
    // Nothing of version 7, nothing changed in what is written.
    state = {};
    state.configuration = *one_path({.5f});
    require(encode_host_state(state)[4] == std::byte{1}, "an ordinary state is still version 1");
}
// EDGE-12: an impulse is packed only when every sample comes back bit for bit.
void version_7_packing() {
    const auto packed_as = [](std::vector<float> impulse) {
        HostState state;
        state.configuration = *one_path(impulse);
        state.never_unfiltered = false;
        const auto bytes = encode_host_state(state);
        const auto again = decode_host_state(bytes, HostBanks::read);
        require(again.configuration->paths[0].impulse.size() == impulse.size() &&
                    std::memcmp(again.configuration->paths[0].impulse.data(), impulse.data(),
                                impulse.size() * 4) == 0,
                "a packed impulse changed");
        // The packing comes just after the only length there is of its size.
        const auto length = Wire{}.word(static_cast<std::uint32_t>(impulse.size())).bytes;
        const auto rest = std::span(bytes).subspan(12 + 4 + 16 + 40 + 12 + 28);
        require(std::ranges::equal(rest.first(4), length), "the impulse's place");
        return std::to_integer<int>(rest[4]);
    };
    std::vector<float> every16, some24;
    for (int v = -32768; v < 32768; ++v)
        every16.push_back(static_cast<float>(v) / 32768.f);
    std::uint32_t seed = 1;
    for (int i = 0; i < 100000; ++i) {
        seed = seed * 1664525U + 1013904223U;
        some24.push_back(static_cast<float>(static_cast<int>(seed >> 8) - 0x800000) / 0x1p23f);
    }
    some24.push_back(-1.f);
    some24.push_back(0x7fffff / 0x1p23f);
    require(packed_as(every16) == 1 && packed_as(some24) == 2, "integers are packed");
    for (std::size_t n = 1; n <= 9; ++n) // Every padding.
        require(packed_as({every16.end() - static_cast<std::ptrdiff_t>(n), every16.end()}) == 1 &&
                    packed_as({some24.end() - static_cast<std::ptrdiff_t>(n), some24.end()}) == 2,
                "short impulses are packed");
    for (const float odd : {-0.f, 1.f, 0x1p-24f, -1.0000001f, 1e30f, 1e-40f, -1e-40f}) {
        auto mixed = every16;
        mixed[100] = odd;
        require(packed_as(mixed) == 0, "a sample no integer holds keeps the impulse as floats");
    }
}
// PLUG-12: an accepted state can always be saved, whatever is renamed later.
void version_7_limit() {
    const auto state_of = [](std::size_t taps) {
        HostState state;
        state.configuration = *one_path(std::vector<float>(taps, .1f));
        state.outputs = {{"", -1}};
        return state;
    };
    const auto fixed = largest_host_state_size(view_of(state_of(1))) - 4;
    const auto most = (max_host_state_bytes - fixed) / 4;
    auto state = state_of(most);
    require(host_state_size_error(state).problem.empty(), "the largest filter with outputs");
    state.preset_name = std::string(max_preset_name_bytes, 'p');
    state.settings = HostSettings{-3, 1, 0, GainMode::no_clipping};
    state.outputs->front() = {std::string(max_output_name_bytes, 'o'), -1, 1};
    require(encoded_host_state_size(state) <= max_host_state_bytes, "and with every name");
    state = state_of(most + 1);
    const auto refused = host_state_size_error(state);
    require(refused.problem.find("the filter is too large to save") != std::string::npos &&
                !refused.cause.empty() && !refused.fix.empty(),
            "one sample more");
    // The same filter with nothing of version 7 is accepted as it is today,
    // and so is the largest there is; a second filter beside that is not.
    state.outputs.reset();
    require(host_state_size_error(state).problem.empty(), "the filter alone");
    const auto alone = encoded_host_state_size(state) - (most + 1) * 4;
    const auto taps = (max_host_state_bytes - host_settings_room_bytes - alone) / 4;
    state.configuration->paths[0].impulse.assign(taps, .1f);
    require(host_state_size_error(state).problem.empty(), "the largest filter alone");
    HostBank bank;
    bank.partner = 1;
    bank.slots = {filter_slot(0, std::make_shared<const Configuration>(*state.configuration)),
                  filter_slot(1, one_path({.5f}))};
    require(host_state_size_error(bank_state(bank)).problem.find("together") != std::string::npos,
            "a second filter beside the largest");
    bank.slots[0].filter = one_path({.5f});
    require(host_state_size_error(bank_state(bank)).problem.empty(), "two short filters");
}
// Whatever is renamed, set or cleared later, the state is never larger than
// largest_host_state_size() said, from names that begin short.
void version_7_growth() {
    const auto wide = std::make_shared<const Configuration>(
        Configuration{48000, 1, 5, 0, {}, {}, {{{.1f}, {{0, 1.f}}, {{4, 1.f}}}}});
    HostBank bank;
    bank.partner = 1;
    bank.slots = {filter_slot(0, one_path({.1f})), HostSlot{}};
    bank.slots[1].letter = 1;
    bank.slots[1].kind = HostSlotHead::Kind::list;
    bank.slots[1].list = std::make_shared<const HostList>(
        HostList{{1, false, false, "a", one_path({.1f}, 44100)}, {2, false, false, "b", wide}});
    const auto grown = [](HostBank b, std::size_t outputs) {
        for (auto& s : b.slots) {
            s.name = std::string(max_preset_name_bytes, 'n');
            s.source = std::string(max_slot_source_bytes, 's');
        }
        auto state = bank_state(std::move(b));
        state.outputs.emplace(outputs, HostOutputSettings{std::string(64, 'o'), -1, 1});
        state.settings = HostSettings{};
        state.preset_name = std::string(max_preset_name_bytes, 'p');
        return encoded_host_state_size(state) - 228 + host_settings_room_bytes;
    };
    auto state = bank_state(bank);
    require(largest_host_state_size(view_of(state)) == grown(bank, 5),
            "settings for the list's widest entry");
    state.outputs.emplace(9);
    require(largest_host_state_size(view_of(state)) == grown(bank, 9),
            "settings stored past the filter's outputs");
}
// EDGE-12: a filter that fits only packed stays in version 7 when a bank's
// last name or the box is cleared, so what was accepted still opens.
void version_7_packed_alone() {
    const auto filter = one_path(std::vector<float>(20U * 1024 * 1024, .5f));
    HostBank bank;
    bank.slots = {filter_slot(0, filter)};
    bank.slots[0].name = "Hall";
    require(host_state_size_error(bank_state(bank)).empty(), "80 MiB of floats, 40 MiB packed");
    bank.slots[0].name.clear();
    const auto bytes = encode_host_state(bank_state(bank));
    const auto read = decode_host_state(bytes, HostBanks::read);
    require(read.configuration && host_state_size_error(read).empty() &&
                encoded_host_state_size(read) == bytes.size() && encode_host_state(read) == bytes,
            "still saved, and opened again");
    HostState floats; // Sized as version 1 would write it.
    floats.configuration = *one_path(std::vector<float>(20U * 1024 * 1024, .1f));
    require(!host_state_size_error(floats).empty(), "a filter that fits neither way");
    rejects([&] { (void)encode_host_state(floats); });
}
// Version 8 (EDGE-14, EDGE-26, EDGE-13): version 7 or earlier with three more
// words after the Gain mode, written only for a setting not at its default.
void version_8_layout() {
    auto state = full_bank();
    auto wire = full_bank_wire();
    state.settings->match_loudness = state.settings->report_filter_delay = true;
    state.settings->width = 1.5;
    Wire added;
    added.word(3).number(1.5);
    // The added words come just before "slots", so nothing else moves.
    auto bytes = wire.with("flags", Wire{}.word(2 | 8 | 32 | 64 | 128 | 256 | 512).bytes);
    bytes[4] = std::byte{8};
    bytes.insert(bytes.begin() + static_cast<std::ptrdiff_t>(wire.fields.at("slots")),
                 added.bytes.begin(), added.bytes.end());
    require(encode_host_state(state) == bytes && encoded_host_state_size(state) == bytes.size(),
            "version-8 wire encoding beside a bank");
    const auto read = decode_host_state(bytes, HostBanks::read);
    require(read.settings == state.settings && read.bank && same_bank(*read.bank, *state.bank) &&
                read.outputs == state.outputs && read.never_unfiltered == true,
            "version-8 wire decoding beside a bank");
    // A plug-in's host takes the settings from the start of the state.
    const auto header = decode_host_state_header(
        std::span(bytes).first(std::min(bytes.size(), host_state_header_bytes)), bytes.size(),
        HostBanks::read);
    require(header.settings == state.settings && header.slots.size() == 3, "version-8 header");

    // The longest header still fits in what a reader takes.
    auto longest = full_bank();
    auto bank = *longest.bank;
    bank.slots.clear();
    for (std::uint32_t letter = 0; letter < 8; ++letter) {
        bank.slots.push_back(filter_slot(letter, one_path({.25f})));
        bank.slots.back().name = std::string(max_preset_name_bytes, 'n');
        bank.slots.back().source = std::string(max_slot_source_bytes, 's');
    }
    bank.playing = 0;
    longest.bank = std::make_shared<const HostBank>(bank);
    longest.preset_name = std::string(max_preset_name_bytes, 'p');
    longest.settings->width = 0;
    const auto long_bytes = encode_host_state(longest);
    require(decode_host_state_header(std::span(long_bytes).first(host_state_header_bytes),
                                     long_bytes.size(), HostBanks::read)
                    .slots.size() == 8,
            "the longest version-8 header fits in what a reader takes");
}
// Each kind of state with each setting: read back as it was, and with every
// setting at its default written exactly as before.
void version_8_contents() {
    std::vector<HostState> states(5);
    states[1].configuration = *one_path({.1f, .2f});
    states[2].failed = true;
    states[3].list =
        std::make_shared<const HostList>(HostList{{1, false, false, "44.1", one_path({1.f}, 44100)},
                                                  {4, false, false, "48", one_path({.5f})}});
    states[4].configuration = *one_path({.1f, .2f});
    states[4].outputs = {{"Left", -3}};
    states[4].never_unfiltered = true;
    for (auto& state : states)
        for (const std::string name : {"", "Halls"})
            for (const auto mode : {GainMode::set, GainMode::no_clipping}) {
                state.preset_name = name;
                state.settings = HostSettings{-6, .5, 256, mode};
                const auto before = encode_host_state(state);
                require(std::to_integer<int>(before[4]) < 8, "defaults keep the older version");
                for (const auto& [match, width, delay] :
                     {std::tuple(true, 1., false), std::tuple(false, 0., false),
                      std::tuple(false, 2., false), std::tuple(false, 1., true),
                      std::tuple(true, .25, true)}) {
                    auto changed = state;
                    changed.settings->match_loudness = match;
                    changed.settings->width = width;
                    changed.settings->report_filter_delay = delay;
                    const auto bytes = encode_host_state(changed);
                    require(std::to_integer<int>(bytes[4]) == 8 &&
                                encoded_host_state_size(changed) == bytes.size(),
                            "a setting not at its default is written as version 8");
                    auto back = decode_host_state(bytes, HostBanks::read);
                    require(back.settings == changed.settings && back.failed == state.failed &&
                                back.preset_name == name && back.outputs == state.outputs &&
                                back.never_unfiltered == state.never_unfiltered &&
                                encode_host_state(back) == bytes,
                            "version 8 reads back as it was");
                    // With the settings back at their defaults it is the
                    // state it was before, filter and all.
                    back.settings = state.settings;
                    require(encode_host_state(back) == before, "version 8 keeps the rest");
                }
            }
    // No settings, as in a preset of a filter alone: none are made up.
    require(!decode_host_state(encode_host_state(HostState{})).settings, "none recorded");
}
void version_8_damage() {
    HostState small;
    small.configuration = *one_path({.5f});
    small.settings = HostSettings{-6, .5, 256, GainMode::set};
    small.settings->width = .5;
    const auto good = encode_host_state(small);
    check_decoders(good, "version-8 decoders disagree");
    // Magic, version, flags, name length, then the settings' five words and
    // the Gain mode: the added words begin at byte 40.
    const auto refused = [&](std::size_t at, const std::vector<std::byte>& words) {
        auto bad = good;
        std::ranges::copy(words, bad.begin() + static_cast<std::ptrdiff_t>(at));
        rejects([&] { (void)decode_host_state(bad); });
        rejects([&] { (void)decode_host_state_header(bad, bad.size()); });
    };
    require(decode_host_state(good).settings->width == .5, "the added words are where they are");
    refused(40, Wire{}.word(4).bytes);           // An unknown setting.
    refused(40, Wire{}.word(0).number(1).bytes); // All at their defaults.
    for (const double width : {-.01, 2.01, double(NAN), double(INFINITY)})
        refused(44, Wire{}.number(width).bytes);
    refused(4, Wire{}.word(5).bytes);    // The flag in an older version.
    refused(8, Wire{}.word(8).bytes);    // Version 8 without its flag.
    refused(8, Wire{}.word(512).bytes);  // Or without settings.
    refused(8, Wire{}.word(1544).bytes); // An unknown flag.
    refused(4, Wire{}.word(9).bytes);    // Newer still.
    for (const auto& [match, width] : {std::pair(true, 2.01), std::pair(false, double(NAN))}) {
        auto bad = small;
        bad.settings->match_loudness = match;
        bad.settings->width = width;
        rejects([&] { (void)encode_host_state(bad); });
    }
}
int main() {
    try {
        version_8_layout();
        version_8_contents();
        version_8_damage();
        version_7_layout();
        version_7_damage();
        version_7_refusals();
        version_7_fields();
        version_7_ranges();
        version_7_alone();
        version_7_packing();
        version_7_limit();
        version_7_growth();
        version_7_packed_alone();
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
        require(std::ranges::equal(encoded, wire), "version-1 wire encoding compatibility");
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
        require(std::ranges::equal(failed_bytes, std::as_bytes(std::span(failed_wire))),
                "version-2 failed-load wire encoding");
        const auto failed_back = decode_host_state(failed_bytes);
        require(failed_back.failed && failed_back.bypass && !failed_back.configuration,
                "version-2 failed-load decoding");
        require(std::to_integer<int>(encoded[4]) == 1 &&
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
        require(std::ranges::equal(set_bytes, std::as_bytes(std::span(set_wire))),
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
        require(std::ranges::equal(moded_bytes, std::as_bytes(std::span(moded_wire))),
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
        require(std::ranges::equal(echo_bytes, std::as_bytes(std::span(echo_wire))),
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
        require(odd_bytes.size() == encoded.size() + 12 &&
                    decode_host_state(odd_bytes).preset_name == "Halls" &&
                    !decode_host_state(odd_bytes).settings,
                "version-5 preset name padded, without settings");
        require(std::to_integer<int>(encoded[4]) == 1 &&
                    std::to_integer<int>(moded_bytes[4]) == 4 && restored.preset_name.empty(),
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
        long_name.insert(long_name.end(), 201, 'a');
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
                    defaults_bytes.size() == encoded.size() + 20,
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
        require(!restored.settings, "older states hold no settings");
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
        for (const unsigned char format : std::to_array<unsigned char>({9, 0xff})) {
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
        auto failed_with_filter = encoded;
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
            // PLUG-38: same_configuration() says two filters are the same
            // exactly when their encodings are, a signed zero (route gain and
            // impulse tap) included.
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
            std::vector<std::pair<Configuration, std::vector<std::byte>>> filters;
            for (const auto& each : {filter, negative_zero, zero, delayed, other_rate, longer,
                                     zero_tap, negative_zero_tap})
                filters.emplace_back(each, encode_host_state(HostState{each}));
            for (const auto& [a, a_bytes] : filters)
                for (const auto& [b, b_bytes] : filters)
                    require(same_configuration(a, b) == (a_bytes == b_bytes),
                            "same_configuration() and the encodings disagree");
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
        // PERF-53: a state with a name, settings and a filter.
        {
            HostState two_way{Configuration{48000, 2, 2, 0, {1, 0}, {0, 2}, {}}, false};
            two_way.configuration->paths = {{{0.5f, -0.25f, 1.f}, {{0, 1.f}}, {{1, -0.f}}},
                                            {{0.75f}, {{1, 0.5f}}, {{0, 1.f}}}};
            two_way.settings = HostSettings{-6, 0.25, 512, GainMode::no_clipping};
            two_way.preset_name = "Room";
            check_decoders(encode_host_state(two_way), "streamed and in-memory decoding disagree");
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
            require(encode_host_state(back) == wire_bytes, "a decoded list differs");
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
            require(encode_host_state(renamed_back) == encode_host_state(renamed) &&
                        (*renamed_back.list)[0].ambisonic &&
                        (*renamed_back.list)[0].label == "\xce\xa9.wav",
                    "a named version-6 state");
            const auto named_bytes = encode_host_state(renamed);
            const auto named_header = decode_host_state_header(named_bytes, named_bytes.size());
            require(named_header.preset_name == "Rooms" && named_header.settings &&
                        named_header.settings->latency == 256,
                    "a named version-6 header");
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
            check_decoders(wire_bytes, "a list streamed and in memory disagree");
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
