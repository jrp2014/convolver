// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_report_codec.hpp"
#include "bytes.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace convolver {
namespace {
// PLUG-39 step 5: one list of HostReport's fields, read and written in the
// same order by the two classes below, so the encoding cannot drift from
// the decoding. Numbers are 8 bytes, least significant first; a text is its
// length then its bytes; a list is its count then its items.
constexpr std::uint64_t report_encoding = 18; // The first number; bump on any change.

class ReportWriter {
  public:
    bool number(std::uint64_t n) {
        detail::append_le64(bytes, n);
        return true;
    }
    bool text(const std::string& t) {
        number(t.size());
        bytes += t;
        return true;
    }
    bool flag(bool b) {
        return number(b ? 1 : 0);
    }
    bool decibel(double db) {
        return number(std::bit_cast<std::uint64_t>(db));
    }
    bool decibels(const std::optional<double>& db) {
        flag(db.has_value());
        return number(std::bit_cast<std::uint64_t>(db.value_or(0)));
    }
    bool mode(GainMode m) {
        return number(static_cast<std::uint64_t>(m));
    }
    bool status(HostStatus s) {
        return number(static_cast<std::uint64_t>(s));
    }
    bool rate(int r) {
        return number(static_cast<std::uint64_t>(std::max(r, 0)));
    }
    bool texts(const std::vector<std::string>& list) {
        number(list.size());
        for (const auto& t : list)
            text(t);
        return true;
    }
    bool stamps(const std::vector<HostFileStamp>& list) {
        number(list.size());
        for (const auto& stamp : list) {
            number(stamp.modified);
            number(stamp.size);
            flag(stamp.available);
            number(stamp.volume);
            number(stamp.file);
            text(stamp.target);
        }
        return true;
    }
    bool facts(const std::vector<HostFact>& list) {
        number(list.size());
        for (const auto& f : list) {
            text(f.label);
            text(f.value);
            text(f.note);
            flag(f.problem);
            text(f.help);
        }
        return true;
    }
    bool outputs(const std::vector<HostOutput>& list) {
        number(list.size());
        for (const auto& o : list) {
            text(o.name);
            text(o.speaker);
            text(o.feed);
        }
        return true;
    }
    bool speakers(const HostOutputs& o) {
        flag(o.settings.has_value());
        number(o.settings ? o.settings->size() : 0);
        for (std::size_t c = 0; o.settings && c < o.settings->size(); ++c) {
            const auto& s = (*o.settings)[c];
            text(s.name);
            number(std::bit_cast<std::uint64_t>(s.trim_db));
            number(std::bit_cast<std::uint64_t>(s.delay_ms));
            flag(s.inverted);
            flag(s.muted);
        }
        number(o.soloed.size());
        for (const auto c : o.soloed)
            number(c);
        flag(o.never_unfiltered.has_value());
        return flag(o.never_unfiltered.value_or(false));
    }
    bool step(const HostStep& s) {
        number(s.position);
        number(s.count);
        text(s.folder);
        number(s.skipped.size());
        for (const auto& k : s.skipped) {
            text(k.name);
            text(k.reason);
        }
        return flag(s.chosen);
    }
    bool rows(const std::vector<HostListRow>& list) {
        number(list.size());
        for (const auto& r : list) {
            text(r.file);
            text(r.rate);
            text(r.channels);
            text(r.length);
            flag(r.plays);
        }
        return true;
    }
    bool others(const std::vector<HostOther>& list) {
        number(list.size());
        for (const auto& o : list) {
            number(o.letter);
            number(o.slot);
            text(o.title);
            flag(o.none);
            flag(o.reference);
            flag(o.silent);
            text(o.unavailable);
        }
        return true;
    }
    bool pairs(const std::vector<std::pair<std::string, std::string>>& list) {
        number(list.size());
        for (const auto& [label, value] : list) {
            text(label);
            text(value);
        }
        return true;
    }
    std::string bytes;
};

class ReportReader {
  public:
    explicit ReportReader(std::string_view bytes) : rest_(bytes) {}
    bool number(std::uint64_t& n) {
        if (rest_.size() < 8)
            return false;
        n = detail::read_le64(rest_);
        rest_.remove_prefix(8);
        return true;
    }
    bool text(std::string& t) {
        std::uint64_t n = 0;
        if (!number(n) || n > rest_.size())
            return false;
        t.assign(rest_.substr(0, static_cast<std::size_t>(n)));
        rest_.remove_prefix(static_cast<std::size_t>(n));
        return true;
    }
    bool flag(bool& b) {
        std::uint64_t n = 0;
        if (!number(n) || n > 1)
            return false;
        b = n == 1;
        return true;
    }
    bool decibel(double& db) {
        std::uint64_t bits = 0;
        if (!number(bits))
            return false;
        db = std::bit_cast<double>(bits);
        return std::isfinite(db);
    }
    bool decibels(std::optional<double>& db) {
        bool present = false;
        std::uint64_t bits = 0;
        if (!flag(present) || !number(bits))
            return false;
        const auto value = std::bit_cast<double>(bits);
        if (present && !std::isfinite(value))
            return false;
        db = present ? std::optional(value) : std::nullopt;
        return true;
    }
    bool mode(GainMode& m) {
        std::uint64_t n = 0;
        if (!number(n) || n >= gain_mode_count)
            return false;
        m = static_cast<GainMode>(n);
        return true;
    }
    bool status(HostStatus& s) {
        std::uint64_t n = 0;
        if (!number(n) || n >= host_status_names.size())
            return false;
        s = static_cast<HostStatus>(n);
        return true;
    }
    bool rate(int& r) {
        std::uint64_t n = 0;
        if (!number(n) || !std::in_range<int>(n))
            return false;
        r = static_cast<int>(n);
        return true;
    }
    bool texts(std::vector<std::string>& list) {
        std::uint64_t n = 0;
        if (!count(n, 8)) // Its length.
            return false;
        list.assign(static_cast<std::size_t>(n), {});
        return std::ranges::all_of(list, [&](std::string& t) { return text(t); });
    }
    bool stamps(std::vector<HostFileStamp>& list) {
        std::uint64_t n = 0;
        if (!count(n, 6 * 8))
            return false;
        list.resize(static_cast<std::size_t>(n));
        for (auto& stamp : list)
            if (!number(stamp.modified) || !number(stamp.size) || !flag(stamp.available) ||
                !number(stamp.volume) || !number(stamp.file) || !text(stamp.target))
                return false;
        return true;
    }
    bool facts(std::vector<HostFact>& list) {
        std::uint64_t n = 0;
        if (!count(n, 5 * 8)) // Four lengths and a flag.
            return false;
        list.assign(static_cast<std::size_t>(n), {});
        return std::ranges::all_of(list, [&](HostFact& f) {
            return text(f.label) && text(f.value) && text(f.note) && flag(f.problem) &&
                   text(f.help);
        });
    }
    bool outputs(std::vector<HostOutput>& list) {
        std::uint64_t n = 0;
        if (!count(n, 3 * 8)) // Three lengths.
            return false;
        list.assign(static_cast<std::size_t>(n), {});
        return std::ranges::all_of(
            list, [&](HostOutput& o) { return text(o.name) && text(o.speaker) && text(o.feed); });
    }
    // Nothing HostFilter could not hold: a window acts on these.
    bool speakers(HostOutputs& o) {
        bool present = false, on = false;
        std::uint64_t n = 0;
        if (!flag(present) || !count(n, 5 * 8)) // A length, two values and two flags.
            return false;
        std::vector<HostOutputSettings> settings(static_cast<std::size_t>(n));
        for (auto& s : settings) {
            std::uint64_t trim = 0, delay = 0;
            if (!text(s.name) || !number(trim) || !number(delay) || !flag(s.inverted) ||
                !flag(s.muted))
                return false;
            s.trim_db = std::bit_cast<double>(trim);
            s.delay_ms = std::bit_cast<double>(delay);
        }
        if (present ? !output_settings_error(settings).empty() : n != 0)
            return false;
        if (present)
            o.settings = std::move(settings);
        if (!count(n, 8))
            return false;
        for (; n; --n) {
            std::uint64_t c = 0;
            if (!number(c) || (!o.soloed.empty() && c <= o.soloed.back()) ||
                !std::in_range<std::size_t>(c))
                return false;
            o.soloed.push_back(static_cast<std::size_t>(c));
        }
        if (!flag(present) || !flag(on) || (on && !present))
            return false;
        if (present)
            o.never_unfiltered = on;
        return true;
    }
    bool step(HostStep& s) {
        std::uint64_t position = 0, total = 0, n = 0;
        if (!number(position) || !number(total) || position > total ||
            !std::in_range<std::size_t>(total) || !text(s.folder) || !count(n, 2 * 8))
            return false;
        s.position = static_cast<std::size_t>(position);
        s.count = static_cast<std::size_t>(total);
        s.skipped.assign(static_cast<std::size_t>(n), {});
        return std::ranges::all_of(s.skipped,
                                   [&](auto& k) { return text(k.name) && text(k.reason); }) &&
               flag(s.chosen);
    }
    bool rows(std::vector<HostListRow>& list) {
        std::uint64_t n = 0;
        if (!count(n, 5 * 8)) // Four lengths and a flag.
            return false;
        list.assign(static_cast<std::size_t>(n), {});
        return std::ranges::all_of(list, [&](HostListRow& r) {
            return text(r.file) && text(r.rate) && text(r.channels) && text(r.length) &&
                   flag(r.plays);
        });
    }
    bool others(std::vector<HostOther>& list) {
        std::uint64_t n = 0;
        if (!number(n) || n > max_bank_slots - 2)
            return false;
        list.assign(static_cast<std::size_t>(n), {});
        return std::ranges::all_of(list, [&](HostOther& o) {
            return number(o.letter) && o.letter < max_bank_slots && number(o.slot) &&
                   o.slot < max_bank_slots && text(o.title) && flag(o.none) && flag(o.reference) &&
                   flag(o.silent) && text(o.unavailable);
        });
    }
    bool pairs(std::vector<std::pair<std::string, std::string>>& list) {
        std::uint64_t n = 0;
        if (!count(n, 2 * 8)) // Two lengths.
            return false;
        list.assign(static_cast<std::size_t>(n), {});
        return std::ranges::all_of(list, [&](auto& p) { return text(p.first) && text(p.second); });
    }
    bool done() const noexcept {
        return rest_.empty();
    }

  private:
    // A count no larger than the bytes left could hold, each item taking at
    // least `least` bytes (ROBUST-18: a fact takes 40), so a damaged count
    // cannot ask for more items than its bytes could describe.
    bool count(std::uint64_t& n, std::size_t least) {
        return number(n) && n <= rest_.size() / least;
    }
    std::string_view rest_;
};

template <class Io, class Comparison> bool comparison_io(Io& io, Comparison& c) {
    return io.number(c.filters) && io.flag(c.active) &&
           std::ranges::all_of(c.sides,
                               [&](auto& s) {
                                   return io.number(s.letter) && s.letter < max_bank_slots &&
                                          io.number(s.slot) && s.slot < max_bank_slots &&
                                          io.text(s.title) && io.text(s.name) && io.flag(s.none) &&
                                          io.flag(s.plays) && io.flag(s.reference) &&
                                          io.flag(s.silent) && io.decibels(s.reduction_db) &&
                                          io.decibels(s.total_db) &&
                                          io.decibels(s.loudness_match_db) &&
                                          io.decibels(s.later_ms) && io.decibels(s.delay_ms) &&
                                          io.text(s.unavailable) && io.number(s.was) && s.was <= 2;
                               }) &&
           io.others(c.others) && io.flag(c.host_switches) && io.flag(c.match_levels) &&
           io.flag(c.match_timing) && io.flag(c.versions) && io.flag(c.holds_versions) &&
           io.text(c.changed_at) && io.flag(c.newer) && io.text(c.kept_title) &&
           io.text(c.newer_at) && io.flag(c.can_compare) && io.text(c.no_filter_refused) &&
           io.text(c.reference_refused) && io.text(c.put_back) && io.decibels(c.own_offset_db) &&
           io.flag(c.clearing_is_louder) && io.text(c.blind_refused) && io.text(c.revealed) &&
           io.text(c.revealed_whole) && io.flag(c.blind) && io.flag(c.answered) &&
           io.number(c.rounds);
}
template <class Io, class Reverb> bool reverb_io(Io& io, Reverb& r) {
    return io.flag(r.match_gain.sets) && io.flag(r.match_gain.lowers) &&
           io.decibel(r.match_gain.keeps_db) && io.flag(r.match_gain.same_level) &&
           io.decibels(r.adds_db) && io.decibels(r.width) && io.text(r.match) &&
           io.text(r.match_advice) && io.text(r.match_brief) && io.text(r.width_note) &&
           io.decibels(r.delay_ms) && io.text(r.delay_note);
}
// Every field, in one order, for either class. Report is HostReport or
// const HostReport.
template <class Io, class Report> bool report_io(Io& io, Report& r) {
    return io.status(r.status.status) && io.text(r.status.text) && io.text(r.status_name) &&
           io.text(r.title) && io.text(r.problem) && io.text(r.plays) && io.text(r.cause) &&
           io.text(r.fix) && io.text(r.note) && io.text(r.action) && io.text(r.explanation) &&
           io.text(r.filter_name) && io.text(r.filter_refused) && io.text(r.filter_playing) &&
           io.text(r.filter_rate) && io.text(r.filter_channels) && io.text(r.filter_length) &&
           io.text(r.filter_speakers) && io.text(r.filter_taps) && io.text(r.filter_identity) &&
           io.text(r.filter_saved_name) && io.text(r.filter_path) && io.texts(r.filter_files) &&
           io.number(r.filter_request) && io.number(r.filter_watched) &&
           io.stamps(r.filter_stamps) &&
           (r.filter_stamps.empty() || r.filter_stamps.size() == r.filter_files.size()) &&
           io.step(r.step) && io.text(r.step_refused) && io.rows(r.list) &&
           io.number(r.list_rates) && io.text(r.several_filters) && io.number(r.host_inputs) &&
           io.number(r.host_outputs) && io.facts(r.audio) && io.text(r.settings) &&
           io.rate(r.sample_rate) && io.flag(r.latency_waits) && io.flag(r.latency_next_start) &&
           io.text(r.mix_note) && io.text(r.bypass_silence) && io.mode(r.reported_gain_mode) &&
           io.text(r.gain_note) && io.text(r.gain_played) && io.decibels(r.gain_played_db) &&
           io.pairs(r.reference) && io.outputs(r.outputs) && io.speakers(r.speaker_settings) &&
           io.text(r.outputs_note) && comparison_io(io, r.comparison) &&
           std::ranges::all_of(r.slot_labels, [&](auto& label) { return io.text(label); }) &&
           reverb_io(io, r.reverb) && io.decibels(r.manual_gain_db) && io.text(r.log_path) &&
           io.flag(r.log_written) && io.status(r.playback_status) && io.text(r.refusal_advice);
}
} // namespace

std::string encode_report(const HostReport& r) {
    ReportWriter w;
    w.number(report_encoding);
    report_io(w, r);
    return std::move(w.bytes);
}

std::optional<HostReport> decode_report(std::string_view bytes) {
    ReportReader reader(bytes);
    std::uint64_t encoding = 0;
    HostReport r;
    if (!reader.number(encoding) || encoding != report_encoding || !report_io(reader, r) ||
        !reader.done())
        return std::nullopt;
    return r;
}

namespace {
constexpr std::uint64_t meters_encoding = 5; // The first number; bump on any change.
} // namespace

std::string encode_meters(const HostMeters& m) {
    ReportWriter w;
    w.number(meters_encoding);
    w.number(m.frames);
    w.rate(m.sample_rate);
    w.number(m.outputs.size());
    for (const auto& o : m.outputs) {
        w.number(std::bit_cast<std::uint32_t>(o.peak));
        w.number(std::bit_cast<std::uint32_t>(o.level));
        w.number(o.overs);
    }
    const auto& p = m.processing; // EDGE-23, encoding 2.
    for (const auto n : {p.calls, p.nanoseconds, p.longest, p.overruns, p.frames,
                         static_cast<std::uint64_t>(p.block)})
        w.number(n);
    w.number(p.offline ? 1 : 0);
    w.number(m.waiting ? *m.waiting + 1 : 0); // EDGE-4, encoding 3.
    w.number(m.hidden ? 1 : 0);               // EDGE-4, encoding 4.
    w.number(m.inputs.size());                // EDGE-20, encoding 5.
    for (const auto& i : m.inputs) {
        w.number(std::bit_cast<std::uint32_t>(i.peak));
        w.number(i.full);
    }
    return std::move(w.bytes);
}

std::optional<HostMeters> decode_meters(std::string_view bytes) {
    ReportReader reader(bytes);
    std::uint64_t encoding = 0, count = 0;
    HostMeters m;
    if (!reader.number(encoding) || encoding != meters_encoding || !reader.number(m.frames) ||
        !reader.rate(m.sample_rate) || !reader.number(count) || count > max_channel_count)
        return std::nullopt;
    m.outputs.resize(static_cast<std::size_t>(count));
    const auto magnitude = [&](float& to) {
        std::uint64_t bits = 0;
        if (!reader.number(bits) || !std::in_range<std::uint32_t>(bits))
            return false;
        to = std::bit_cast<float>(static_cast<std::uint32_t>(bits));
        return std::isfinite(to) && to >= 0;
    };
    for (auto& o : m.outputs)
        if (!magnitude(o.peak) || !magnitude(o.level) || !reader.number(o.overs))
            return std::nullopt;
    auto& p = m.processing;
    std::uint64_t block = 0, offline = 0, waiting = 0, hidden = 0;
    if (!reader.number(p.calls) || !reader.number(p.nanoseconds) || !reader.number(p.longest) ||
        !reader.number(p.overruns) || !reader.number(p.frames) || !reader.number(block) ||
        block > max_block_frames || !reader.number(offline) || offline > 1 ||
        !reader.number(waiting) || !std::in_range<std::size_t>(waiting) || !reader.number(hidden) ||
        hidden > 1 || !reader.number(count) || count > max_channel_count)
        return std::nullopt;
    m.inputs.resize(static_cast<std::size_t>(count));
    for (auto& i : m.inputs)
        if (!magnitude(i.peak) || !reader.number(i.full))
            return std::nullopt;
    p.block = static_cast<std::size_t>(block);
    p.offline = offline != 0;
    m.hidden = hidden != 0;
    if (waiting)
        m.waiting = static_cast<std::size_t>(waiting - 1);
    if (!reader.done())
        return std::nullopt;
    return m;
}
} // namespace convolver
