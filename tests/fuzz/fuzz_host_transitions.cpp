// SPDX-License-Identifier: GPL-2.0-or-later
// ROBUST-1: filter changes and the controls around them, in any order,
// through the layer every plug-in format shares. The input is a sequence of
// operations, one byte choosing each and the bytes after it its values:
// loads of filters built from the bytes (direct and FFT lengths, routes,
// gains and delays, nonfinite taps among them) published while audio plays,
// restores of the filter that plays, callbacks of every size up to the block
// with any input (nonfinite and out-of-range samples included), resets,
// bypass, Gain, Mix and Gain mode, mutes and collections, as adapters make
// them, and a second filter beside the first (EDGE-4): filled, chosen,
// matched and removed, by itself, as a project's bank of two to eight, which the
// host switches, or as a window does it. Checks: what is
// accepted is saved and reopens the same, process() accepts every callback
// the processor was built for, every output sample is finite, and from a
// reset (or the start) until input other than zero arrives the output is
// exactly silent, whatever was published meanwhile. A load may be refused;
// nothing may throw from the audio side. Single-threaded: the threads' contract is
// native.playing_processor's and the adapters' tests'.
#include "comparison_edit.hpp"
#include "convolver/host.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace {
using namespace convolver;

// The input's bytes in order, then zeros.
class Bytes {
  public:
    Bytes(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}
    std::uint8_t next() noexcept {
        return at_ < size_ ? data_[at_++] : 0;
    }
    bool done() const noexcept {
        return at_ >= size_;
    }

  private:
    const std::uint8_t* data_;
    std::size_t size_, at_ = 0;
};

// A sample or tap: mostly ordinary values, sometimes the edges of float.
float value(Bytes& b) {
    const auto v = b.next();
    switch (v) {
    case 250:
        return std::numeric_limits<float>::quiet_NaN();
    case 251:
        return std::numeric_limits<float>::infinity();
    case 252:
        return -std::numeric_limits<float>::max();
    case 253:
        return std::numeric_limits<float>::denorm_min();
    case 254:
        return 1e30f;
    case 255:
        return -0.f;
    default:
        return (static_cast<float>(v) - 125.f) / 64.f;
    }
}

// Filter lengths either side of the direct sum's reach and the first FFT
// stages, and a long one.
constexpr std::size_t lengths[] = {1, 2, 63, 64, 65, 257, 1500, 9000};

Configuration filter(Bytes& b, std::size_t inputs, std::size_t outputs) {
    Configuration c;
    c.sample_rate = 48000;
    c.input_channels = inputs;
    c.output_channels = outputs;
    if (b.next() & 1) {
        c.input_delays.resize(inputs);
        for (auto& d : c.input_delays)
            d = b.next() % 40;
        c.output_delays.resize(outputs);
        for (auto& d : c.output_delays)
            d = b.next() % 40;
    }
    const std::size_t paths = 1 + b.next() % 4;
    for (std::size_t k = 0; k < paths; ++k) {
        FilterPath p;
        const auto length = lengths[b.next() % std::size(lengths)];
        p.impulse.resize(length);
        // A few taps from the input, the rest a decaying pattern, so long
        // filters stay cheap to describe.
        const std::size_t given = std::min<std::size_t>(length, 1 + b.next() % 8);
        for (std::size_t t = 0; t < given; ++t)
            p.impulse[t * (length / given)] = value(b);
        for (std::size_t t = 0; t < length; t += 97)
            p.impulse[t] += 0.01f / static_cast<float>(1 + t);
        const float gains[] = {1.f, 0.5f, -1.f, 0.f, -0.f, 0.25f, 2.f, 1e-6f};
        p.inputs.push_back({b.next() % inputs, gains[b.next() % std::size(gains)]});
        if (b.next() & 1)
            p.inputs.push_back({b.next() % inputs, gains[b.next() % std::size(gains)]});
        p.outputs.push_back({b.next() % outputs, gains[b.next() % std::size(gains)]});
        c.paths.push_back(std::move(p));
    }
    return c;
}

void check(bool ok) {
    if (!ok)
        std::abort();
}
} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    Bytes b(data, size);
    const std::size_t inputs = 1 + b.next() % 2, outputs = 1 + b.next() % 2;
    constexpr std::size_t blocks[] = {1, 17, 64, 256, 512};
    const auto capacity = b.next();
    const std::size_t block = capacity == 255 ? 4096 : blocks[capacity % std::size(blocks)];
    HostSettings settings;
    const auto timing = b.next();
    settings.latency = host_latencies[timing % host_latencies.size()];
    settings.report_filter_delay = timing >= 128; // EDGE-13
    const HostLayout host{48000, inputs, outputs};

    HostFilter accepted(8);
    std::optional<HostProcessor> processor;
    std::optional<HostState> last; // The state last saved, to restore again.
    // An empty instance plays its input, as an adapter starts one.
    processor.emplace(unfiltered_playback(host, false, true), block, settings);
    const auto install = [&](const HostPlayback& p) {
        if (!processor->same_filter_delay(p)) { // EDGE-13: as HostInstance does.
            processor.emplace(p, block, p.settings.value_or(settings));
            return;
        }
        if (!processor->keep(p))
            processor->replace(p);
    };
    const auto load = [&](HostState state, HostRequestKind kind = HostRequestKind::restore,
                          bool beside = false) {
        try {
            HostRequest request;
            request.kind = kind;
            request.reloaded = kind == HostRequestKind::chosen_file && size % 2;
            request.beside = beside;
            // Of one file, so that one read again can stay beside the one before.
            if (kind == HostRequestKind::chosen_file) {
                request.source = HostFilterSource::file;
                request.path = "a.cfg";
                request.followed = size % 4 == 3;
            }
            if (kind == HostRequestKind::edited)
                request.before = settings;
            accepted.load(std::move(state), host, install, request, &*processor);
        } catch (const std::exception&) {
            // Refused: the filter that played plays on.
            return false;
        }
        // What is accepted can be saved, and is saved the same once reopened.
        const auto saved = encode_host_state(accepted.snapshot().view());
        auto reopened = decode_host_state(saved);
        check(encode_host_state(reopened) == saved);
        // Two versions of a file are never saved together.
        const auto held = accepted.others() + (accepted.partner() ? 2 : 1) -
                          (accepted.comparison().before ? 1 : 0);
        check((reopened.bank ? reopened.bank->slots.size() : 1) == held);
        // What a host restores is what Convolver saved, with the figures it
        // worked out: the state as first given would have a pair's worked out
        // again at every restore (TEST-36).
        last = std::move(reopened);
        return true;
    };
    // EDGE-4: a bank as a project holds one: each filter new, or one of those
    // held now, in any slots.
    unsigned measured = 0; // Banks whose figures the load works out: it takes a while.
    // A filter louder than a state can record (max_loudness_db) is saved as not
    // measured, so every restore of it works out the bank's figures again.
    unsigned remeasured = 0;
    const auto measures_again = [](const HostState& state) {
        return state.bank && std::ranges::any_of(state.bank->slots, [](const HostSlot& slot) {
                   return slot.filter &&
                          (slot.loudness.empty() ||
                           slot.loudness.front().state == HostLoudness::State::not_measured);
               });
    };
    const auto load_bank = [&](HostRequestKind kind) {
        const auto now = accepted.snapshot();
        const auto what = b.next();
        HostBank bank;
        bank.playing = what % 8;
        bank.partner = (bank.playing + 1 + (what >> 3) % 7) % 8;
        bank.match_levels = what & 64;
        const auto more = b.next();
        bank.slots.resize(2 + more / 16 % 7);
        const bool measures = more % 16 == 0 && measured++ < 2;
        bank.match_timing = what & 128;
        bank.delays_known = !measures;
        std::uint32_t letter = 0;
        for (auto& slot : bank.slots) {
            const auto kept = b.next();
            if (&slot == &bank.slots[0]) {
                slot.letter = bank.playing;
            } else if (&slot == &bank.slots[1]) {
                slot.letter = *bank.partner;
            } else {
                while (letter == bank.playing || letter == bank.partner)
                    ++letter;
                slot.letter = letter++;
            }
            slot.offset_db = -(kept >> 4);
            if (!measures) {
                slot.loudness = {{HostLoudness::State::measured, (kept & 12) * 2.0}};
                slot.delay_ms = (kept & 48) / 32.0;
            }
            if (now.bank && kept % 4)
                slot.filter = now.bank->slots[kept % 4 % now.bank->slots.size()].filter;
            else if (now.configuration && kept % 4)
                slot.filter = now.configuration;
            else
                slot.filter = std::make_shared<const Configuration>(filter(b, inputs, outputs));
        }
        std::ranges::sort(bank.slots, {}, &HostSlot::letter);
        HostState state;
        state.bank = std::make_shared<const HostBank>(std::move(bank));
        load(std::move(state), kind);
    };

    // EDGE-4: what a window does to the filters held, which is refused, or
    // changes nothing, or is loaded as a state is.
    // `blind`: a step of a blind comparison, or a side called 1 or 2.
    const auto edit = [&](bool blind) {
        const auto what = b.next();
        ComparisonEdit e{static_cast<ComparisonEdit::Kind>(what % 10), 0, (what & 64) != 0,
                         what & 128 ? "Night" : "", accepted.filters_number()};
        // One of those held, which may not be compared, or a letter of none.
        e.letter = !(what & 32) ? accepted.slot().letter
                   : accepted.others() && !(what & 128)
                       ? accepted.other(what % accepted.others()).letter
                       : 7;
        if (const auto* other = accepted.partner(); other && what & 16)
            e.letter = other->letter;
        if (blind) {
            constexpr auto first = static_cast<unsigned>(ComparisonEdit::Kind::blind_start);
            e.kind = what % 8 < 5 ? static_cast<ComparisonEdit::Kind>(first + what % 8)
                                  : ComparisonEdit::Kind::play;
            e.letter = what >> 4 & 1;
        }
        const auto matched = [&] {
            const auto c = accepted.comparison();
            return std::pair(c.match_levels, c.match_timing);
        };
        const auto test = accepted.blind();
        auto done = edited(accepted, e, settings, inputs);
        check(done.refused.empty() || (!done.state && !done.blind && !done.revealed));
        if (done.pause)
            processor->pause(24000);
        const auto keeps_test = [&] {
            if (done.blind)
                accepted.set_blind(*done.blind);
            else if (done.revealed)
                accepted.reveal(*done.revealed);
            // A test is of two filters, and Reveal ends it.
            check(!accepted.blind() || accepted.partner());
            check(!done.revealed || !accepted.blind());
            check(!done.blind ||
                  done.blind->preferred[0] + done.blind->preferred[1] <= done.blind->rounds);
        };
        if (!done.state) {
            keeps_test();
            return;
        }
        const auto next = done.state->settings.value_or(settings);
        check(next.gain_db >= min_gain_db && next.gain_db <= max_gain_db && next.mix >= 0 &&
              next.mix <= 1);
        // The end of a comparison changes no level, but for No filter kept
        // below Gain's lowest.
        const auto ends = e.kind == ComparisonEdit::Kind::remove;
        const auto at = accepted.slot().letter == e.letter ? 1U : 0U;
        const auto level = accepted.levels(settings, inputs)[at].total_db();
        const auto number = accepted.filters_number();
        const bool loaded = load(std::move(*done.state), HostRequestKind::edited);
        check(accepted.filters_number() == number);
        if (!loaded && !done.revealed)
            return;
        keeps_test(); // A new round is about other sides, so its number is new.
        check(!loaded || !test || !done.revealed ||
              matched() == std::pair(test->match_levels, test->match_timing));
        settings = next;
        if (ends && level && !accepted.partner() && accepted.filter())
            check(std::abs(accepted.levels(settings, inputs)[0].total_db().value_or(-999) -
                           *level) < 1e-6);
        processor->set_gain_db(settings.gain_db);
        processor->set_gain_mode(settings.gain_mode);
        processor->set_mix(settings.mix);
        processor->set_match_loudness(settings.match_loudness);
        processor->set_width(settings.width);
    };

    // EDGE-4: the host's Filter Slot, and the control side after it.
    const auto host_choice = [&](std::uint32_t slot) {
        const bool chose = processor->host_select(slot);
        check(!chose || processor->chosen_slot() == slot);
        const auto playing = accepted.slot().letter;
        accepted.follow(&*processor, host, slot);
        // Chosen by nobody while unfiltered sound may never play.
        check(!chose || accepted.slot().letter == playing || !accepted.withheld(accepted.slot()));
        check(accepted.slot().letter < max_bank_slots);
        last = decode_host_state(encode_host_state(accepted.snapshot().view()));
    };

    // EDGE-4: the slot asked for, whatever has a filter. A load is for slot 0.
    const auto beside = [&](unsigned what) {
        const std::size_t slot = what >> 3 & 1;
        try {
            if (what % 8 < 3) {
                auto p = filter_playback(filter(b, inputs, outputs));
                p.level_db = (b.next() - 128) / 4.0;
                p.offset_db = -(b.next() / 8.0);
                p.delay_frames = b.next() * std::size_t{3};
                p.at_once = b.next() % 4 == 0;
                if (what % 8 == 0) {
                    auto none = unfiltered_playback(host, false, true);
                    none.plain = true;
                    none.level_db = 0;
                    check(processor->publish(processor->prepare(p, slot),
                                             processor->prepare(none, 1 - slot), what >> 4 & 1));
                } else {
                    processor->replace(p, slot);
                }
                return;
            }
        } catch (const std::exception&) {
            return; // Refused, as a load is.
        }
        if (what % 8 < 6)
            processor->select(slot);
        else if (what % 8 == 6)
            processor->remove(slot);
        else
            processor->set_match_levels(slot);
        check(processor->playing_slot() < max_bank_slots &&
              processor->waiting_frames() < 4u * 48000);
    };

    std::vector<float> in_data(inputs * block), out_data(outputs * block);
    std::vector<const float*> in(inputs);
    std::vector<float*> out(outputs);
    for (std::size_t c = 0; c < inputs; ++c)
        in[c] = in_data.data() + c * block;
    for (std::size_t c = 0; c < outputs; ++c)
        out[c] = out_data.data() + c * block;
    bool silent = true; // Nothing but zeros heard since the start or a reset.
    std::size_t frames = 0;
    constexpr std::size_t most_frames = 96000, most_operations = 96;
    for (std::size_t op = 0; op < most_operations && !b.done() && frames < most_frames; ++op) {
        const auto choice = b.next();
        switch (choice % 9) {
        case 0: // A new filter, published while audio plays.
            load(HostState{filter(b, inputs, outputs)},
                 choice >= 128 ? HostRequestKind::chosen_file : HostRequestKind::restore,
                 choice >= 192);
            break;
        case 1: { // A callback.
            // A single length byte capped even a 512-frame callback at 256.
            // Use the unused part of the opcode for the high bits so a short
            // sequence can reach the end of a blind pause and play on.
            const auto length = std::size_t{choice} / 9 * 256 + b.next();
            const auto n = std::min(1 + length % block, most_frames - frames);
            const bool quiet = b.next() % 4 == 0;
            for (std::size_t c = 0; c < inputs; ++c)
                for (std::size_t t = 0; t < n; ++t) {
                    const float x = quiet ? 0.f : value(b);
                    in_data[c * block + t] = x;
                    silent = silent && x == 0.f;
                }
            check(processor->process(in, out, n));
            for (std::size_t c = 0; c < outputs; ++c)
                for (std::size_t t = 0; t < n; ++t) {
                    check(std::isfinite(out[c][t]));
                    check(!silent || out[c][t] == 0.f);
                }
            frames += n;
            break;
        }
        case 2:
            processor->reset();
            silent = true;
            break;
        case 3:
            processor->set_bypass(b.next() & 1);
            break;
        case 4: {
            const auto v = b.next();
            settings.gain_db = min_gain_db + (max_gain_db - min_gain_db) * v / 255.0;
            settings.mix = b.next() / 255.0;
            // EDGE-14, EDGE-26: from the same byte, so that the seeds read as
            // before; below 3 both are at their defaults.
            const auto mode = b.next();
            settings.gain_mode = static_cast<GainMode>(mode % gain_mode_count);
            settings.match_loudness = mode >= 128;
            settings.width = (21 + mode / 3) % 43 / 21.0;
            processor->set_gain_db(settings.gain_db);
            processor->set_mix(settings.mix);
            processor->set_gain_mode(settings.gain_mode);
            processor->set_match_loudness(settings.match_loudness);
            processor->set_width(settings.width);
            break;
        }
        case 5:
            if (b.next() & 1)
                processor->mute();
            else
                processor->silence(processor->publications());
            break;
        case 6:
            processor->collect();
            // EDGE-20: each output's settings too, from the same byte so that
            // the seeds read as before.
            if (choice >= 128) {
                std::vector<HostOutputPlay> plays(outputs);
                for (std::size_t c = 0; c < outputs; ++c)
                    plays[c] = {(choice - 191) / 64.0, c % 2 ? choice * std::size_t{9} : 0};
                const auto after = processor->publications() + (choice >> 1 & 1);
                processor->set_outputs(plays, after);
                processor->set_never_unfiltered(choice & 1, after);
            } else {
                // EDGE-4: a second filter beside the first.
                beside(choice >> 1);
            }
            break;
        case 7: // The host restores the state that plays (PLUG-38).
            if (last && (!measures_again(*last) || remeasured++ < 2))
                load(*last);
            break;
        case 8: // Back to no filter, or to a bank or what a window or the host does to one
                // (EDGE-4).
            if (choice >= 128)
                load_bank(choice >= 224 ? HostRequestKind::session : HostRequestKind::restore);
            else if (choice >= 64)
                edit(choice >= 112);
            else if (choice >= 32)
                host_choice(choice % max_bank_slots);
            else
                load(HostState{});
            break;
        }
    }
    return 0;
}
