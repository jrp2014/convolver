// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2 step 7: see response_codec.hpp. One description of the fields,
// fields(), serves both directions, so the two cannot drift apart.
#include "response_codec.hpp"
#include <algorithm>
#include <bit>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

namespace convolver {
namespace {
constexpr std::uint64_t magic = 0x5352564e43ULL; // "CNVRS", then the encoding.
constexpr std::uint64_t encoding = 3;            // 3: EDGE-4, the compared filter's state.
// Generous bounds that no analysis reaches, so a corrupt count never
// allocates much: cells to 768 kHz, the Start window at 768 kHz, pairs of
// 256 channels each way, paths of a full matrix.
constexpr std::uint64_t most_values = std::uint64_t{1} << 20;
constexpr std::uint64_t most_pairs = std::uint64_t{max_channel_count} * max_channel_count;

class Writer {
  public:
    std::string bytes;
    bool u64(std::uint64_t v) {
        for (int i = 0; i < 8; ++i)
            bytes.push_back(static_cast<char>((v >> (8 * i)) & 255));
        return true;
    }
    bool size(const std::size_t& v, std::uint64_t) {
        return u64(v);
    }
    bool f64(const double& v) {
        return u64(std::bit_cast<std::uint64_t>(v));
    }
    bool f32(const float& v) {
        const auto bits = std::bit_cast<std::uint32_t>(v);
        for (int i = 0; i < 4; ++i)
            bytes.push_back(static_cast<char>((bits >> (8 * i)) & 255));
        return true;
    }
    bool flag(const bool& v) {
        return u64(v ? 1 : 0);
    }
    template <class E> bool enumeration(const E& e, E) {
        return u64(static_cast<std::uint64_t>(e));
    }
    bool optional(const std::optional<double>& v) {
        return flag(v.has_value()) && (!v || f64(*v));
    }
    bool optional(const std::optional<std::size_t>& v) {
        return flag(v.has_value()) && (!v || u64(*v));
    }
    template <class T> bool values(const std::vector<T>& v) {
        u64(v.size());
        for (const auto& x : v)
            if constexpr (std::is_same_v<T, float>)
                f32(x);
            else
                f64(x);
        return true;
    }
    template <class T, class F> bool items(const std::vector<T>& v, std::uint64_t, F&& each) {
        u64(v.size());
        for (const auto& x : v)
            each(x);
        return true;
    }
};

class Reader {
  public:
    explicit Reader(std::string_view b) : bytes_(b) {}
    bool done() const {
        return at_ == bytes_.size();
    }
    bool u64(std::uint64_t& v) {
        if (bytes_.size() - at_ < 8)
            return false;
        v = 0;
        for (std::size_t i = 0; i < 8; ++i)
            v |= std::uint64_t{static_cast<unsigned char>(bytes_[at_ + i])} << (8 * i);
        at_ += 8;
        return true;
    }
    bool size(std::size_t& v, std::uint64_t most) {
        std::uint64_t n = 0;
        if (!u64(n) || n > most || !std::in_range<std::size_t>(n))
            return false;
        v = static_cast<std::size_t>(n);
        return true;
    }
    bool f64(double& v) {
        std::uint64_t bits = 0;
        if (!u64(bits))
            return false;
        v = std::bit_cast<double>(bits);
        return true;
    }
    bool f32(float& v) {
        if (bytes_.size() - at_ < 4)
            return false;
        std::uint32_t bits = 0;
        for (std::size_t i = 0; i < 4; ++i)
            bits |= std::uint32_t{static_cast<unsigned char>(bytes_[at_ + i])} << (8 * i);
        at_ += 4;
        v = std::bit_cast<float>(bits);
        return true;
    }
    bool flag(bool& v) {
        std::uint64_t n = 0;
        if (!u64(n) || n > 1)
            return false;
        v = n != 0;
        return true;
    }
    template <class E> bool enumeration(E& e, E last) {
        std::uint64_t n = 0;
        if (!u64(n) || n > static_cast<std::uint64_t>(last))
            return false;
        e = static_cast<E>(n);
        return true;
    }
    bool optional(std::optional<double>& v) {
        bool has = false;
        double x = 0;
        if (!flag(has) || (has && !f64(x)))
            return false;
        v = has ? std::optional<double>(x) : std::nullopt;
        return true;
    }
    bool optional(std::optional<std::size_t>& v) {
        bool has = false;
        std::size_t x = 0;
        if (!flag(has) || (has && !size(x, std::numeric_limits<std::uint64_t>::max())))
            return false;
        v = has ? std::optional<std::size_t>(x) : std::nullopt;
        return true;
    }
    bool text(std::string& v) {
        std::size_t n = 0;
        if (!size(n, most_values) || bytes_.size() - at_ < n)
            return false;
        v = std::string(bytes_.substr(at_, n));
        at_ += n;
        return true;
    }
    template <class T> bool values(std::vector<T>& v) {
        std::size_t n = 0;
        if (!size(n, most_values) || (bytes_.size() - at_) / sizeof(T) < n)
            return false;
        v.resize(n);
        for (auto& x : v)
            if constexpr (std::is_same_v<T, float>)
                f32(x);
            else
                f64(x);
        return true;
    }
    template <class T, class F> bool items(std::vector<T>& v, std::uint64_t most, F&& each) {
        std::size_t n = 0;
        // Each item takes at least one 8-byte field: no more than are left.
        if (!size(n, most) || (bytes_.size() - at_) / 8 < n)
            return false;
        v.resize(n);
        for (auto& x : v)
            if (!each(x))
                return false;
        return true;
    }

  private:
    std::string_view bytes_;
    std::size_t at_ = 0;
};

template <class A, class Fit> bool fit_fields(A& a, Fit& f) {
    return a.f64(f.seconds) && a.size(f.samples, most_values * 1024) && a.f64(f.first_db) &&
           a.f64(f.last_db) && a.f64(f.step_db) && a.f64(f.nonlinearity) && a.f64(f.end_margin_db);
}

template <class A, class Time> bool time_fields(A& a, Time& t) {
    bool has_fit = t.fit.has_value();
    if (!a.optional(t.seconds) || !a.enumeration(t.issue, DecayIssue::band) || !a.flag(has_fit))
        return false;
    if constexpr (!std::is_const_v<Time>)
        if (has_fit && !t.fit)
            t.fit.emplace();
    return !has_fit || fit_fields(a, *t.fit);
}

template <class A, class Curve> bool curve_fields(A& a, Curve& c) {
    if (!a.optional(c.range_db) || !a.enumeration(c.noise_floor, NoiseFloor::indeterminate) ||
        !a.flag(c.analysed) || !a.size(c.limit_frames, most_values * 1024) ||
        !a.optional(c.floor_frames))
        return false;
    for (auto& t : c.times)
        if (!time_fields(a, t))
            return false;
    return true;
}

template <class A, class Path> bool path_fields(A& a, Path& p) {
    return a.size(p.index, most_pairs) && a.f64(p.gain) && a.values(p.magnitude_db);
}

template <class A, class Pair> bool pair_fields(A& a, Pair& p) {
    const auto frames = most_values * 1024;
    if (!a.size(p.input, max_channel_count - 1) || !a.size(p.output, max_channel_count - 1) ||
        !a.size(p.delay_frames, frames) || !a.size(p.frames, frames) ||
        !a.size(p.transform_frames, frames) || !a.flag(p.silent) || !a.values(p.magnitude_db) ||
        !a.values(p.phase_deg) || !a.values(p.group_delay_ms) || !a.flag(p.phase_from_start) ||
        !a.size(p.start_frame, frames) || !a.values(p.start) ||
        !a.f64(p.envelope_frames_per_column) || !a.values(p.envelope_db) ||
        !a.size(p.first_arrival_frame, frames) || !a.size(p.peak_frame, frames) ||
        !a.size(p.end_60_db_frame, frames) || !a.f64(p.peak) || !a.f64(p.first_arrival))
        return false;
    for (auto& d : p.decay_db)
        if (!a.values(d))
            return false;
    for (auto& c : p.decay)
        if (!curve_fields(a, c))
            return false;
    return a.items(p.paths, most_pairs, [&](auto& path) { return path_fields(a, path); });
}

template <class A, class Response> bool fields(A& a, Response& r) {
    std::uint64_t rate = static_cast<std::uint64_t>(r.sample_rate);
    if (!a.u64(rate))
        return false;
    if constexpr (!std::is_const_v<Response>) {
        if (rate == 0 || rate > max_sample_rate)
            return false;
        r.sample_rate = static_cast<int>(rate);
    }
    return a.values(r.cell_edges_hz) &&
           a.items(r.pairs, most_pairs, [&](auto& p) { return pair_fields(a, p); }) &&
           a.size(r.pairs_left_out, most_pairs);
}
} // namespace

std::string encode_response_state(const ResponseAnalysis::Answer& a) {
    Writer w;
    w.u64(magic);
    w.u64(encoding + 100); // The state's own encoding.
    for (const ResponseAnalysis::Result* r :
         {static_cast<const ResponseAnalysis::Result*>(&a), &a.other}) {
        w.u64(static_cast<std::uint64_t>(r->state));
        w.u64(r->identity);
        w.u64(r->failure.size());
        w.bytes += r->failure;
    }
    return std::move(w.bytes);
}

std::optional<ResponseAnalysis::Answer> decode_response_state(std::string_view bytes) {
    Reader reader(bytes);
    std::uint64_t m = 0, e = 0;
    ResponseAnalysis::Answer a;
    if (!reader.u64(m) || m != magic || !reader.u64(e) || e != encoding + 100)
        return std::nullopt;
    for (ResponseAnalysis::Result* r : {static_cast<ResponseAnalysis::Result*>(&a), &a.other})
        if (!reader.enumeration(r->state, ResponseAnalysis::State::failed) ||
            !reader.u64(r->identity) || !reader.text(r->failure))
            return std::nullopt;
    if (!reader.done())
        return std::nullopt;
    return a;
}

ResponseAnalysis::Answer read_answer(const ResponseAnalysis::Answer& kept, std::string_view state,
                                     const std::function<std::string(bool other)>& read) {
    using State = ResponseAnalysis::State;
    auto now = decode_response_state(state);
    if (!now)
        return kept;
    for (const bool other : {false, true}) {
        auto& r = other ? now->other : static_cast<ResponseAnalysis::Result&>(*now);
        if (r.state != State::ready)
            continue;
        // A switch between the two swaps what is held.
        if (kept.response && kept.identity == r.identity)
            r.response = kept.response;
        else if (kept.other.response && kept.other.identity == r.identity)
            r.response = kept.other.response;
        if (r.response)
            continue;
        const auto bytes = read(other);
        std::uint64_t identity = 0;
        auto response = bytes.empty() ? std::nullopt : decode_response(bytes, &identity);
        if (bytes.empty() || (response && identity != r.identity)) {
            // Not to be had now, or another filter's: it changed between the
            // reads. The next look reads it again.
            if (!other)
                return kept;
            r.state = State::analysing;
        } else if (response) {
            r.response = std::make_shared<const FilterResponse>(std::move(*response));
        } else {
            r.state = State::failed;
            r.failure = "Convolver could not read this filter's analysis from the plug-in. It "
                        "still plays.";
        }
    }
    return std::move(*now);
}

std::string encode_response(const FilterResponse& r, std::uint64_t identity) {
    Writer w;
    w.u64(magic);
    w.u64(encoding);
    fields(w, r);
    w.u64(identity);
    return std::move(w.bytes);
}

std::optional<FilterResponse> decode_response(std::string_view bytes, std::uint64_t* identity) {
    Reader reader(bytes);
    std::uint64_t m = 0, e = 0, id = 0;
    FilterResponse r;
    if (!reader.u64(m) || m != magic || !reader.u64(e) || e != encoding || !fields(reader, r) ||
        !reader.u64(id) || !reader.done())
        return std::nullopt;
    // Every per-cell series has a value for each cell, a silent pair's too;
    // a path's own only where the pair has more than one.
    const auto cells = r.cell_edges_hz.empty() ? 0 : r.cell_edges_hz.size() - 1;
    for (const auto& p : r.pairs)
        if (p.magnitude_db.size() != cells || p.phase_deg.size() != cells ||
            p.group_delay_ms.size() != cells ||
            std::ranges::any_of(p.paths, [&](const PathResponse& path) {
                return path.magnitude_db.size() != (p.paths.size() < 2 ? 0 : cells);
            }))
            return std::nullopt;
    if (identity)
        *identity = id;
    return r;
}
} // namespace convolver
