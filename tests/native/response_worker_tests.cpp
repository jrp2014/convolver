// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2 step 7: the plug-in windows' analysis thread (response_worker.hpp)
// and the bytes a window reads a response from (response_codec.hpp).
#include "cases.hpp"
#include "require.hpp"
#include "response_codec.hpp"
#include "response_fixtures.hpp"
#include "response_worker.hpp"
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using convolver::Configuration;
using convolver::ResponseAnalysis;
using convolver::test::Case;
using convolver::test::decaying_noise;
using convolver::test::mono;
using convolver::test::require;

namespace {
using State = ResponseAnalysis::State;
using namespace std::chrono_literals;

std::shared_ptr<const Configuration> shared(Configuration c) {
    return std::make_shared<const Configuration>(std::move(c));
}

// Asks until the answer is no longer "analysing", as a window does on its
// refresh, for at most a minute (sanitizer builds are slow).
ResponseAnalysis::Answer wait_for(ResponseAnalysis& a,
                                  const std::shared_ptr<const Configuration>& c,
                                  std::uint64_t identity) {
    const auto until = std::chrono::steady_clock::now() + 60s;
    for (;;) {
        auto answer = a.request(c, identity);
        if (answer.state != State::analysing || std::chrono::steady_clock::now() > until)
            return answer;
        std::this_thread::sleep_for(5ms);
    }
}

void wait_idle(const ResponseAnalysis& a) {
    const auto until = std::chrono::steady_clock::now() + 60s;
    while (a.running() && std::chrono::steady_clock::now() < until)
        std::this_thread::sleep_for(2ms);
    require(!a.running(), "the thread returns once it has nothing to do");
}

// A long stereo reverb: an analysis of it is still running when the test
// asks for another at once (a fast machine analyses 8 s in well under a
// second, so the tests never wait before they ask).
Configuration long_reverb() {
    Configuration c;
    c.sample_rate = 16000;
    c.input_channels = c.output_channels = 2;
    for (std::size_t ch = 0; ch < 2; ++ch)
        c.paths.push_back({decaying_noise(16000, 30.0, 3.0, -400, 5 + static_cast<unsigned>(ch)),
                           {{ch, 1}},
                           {{ch, 1}}});
    return c;
}

void no_filter() {
    ResponseAnalysis a;
    const auto answer = a.request(nullptr, 0);
    require(answer.state == State::none && !answer.response, "no filter, no analysis");
    require(!a.running(), "nothing starts without a filter");
}

void analyses_and_keeps() {
    ResponseAnalysis a;
    const auto c = shared(mono(48000, {0, 0, 1}));
    const auto first = a.request(c, 7);
    require(first.state == State::analysing, "the first request starts the analysis");
    const auto answer = wait_for(a, c, 7);
    require(answer.state == State::ready && answer.response, "the analysis arrives");
    require(answer.response->pairs.size() == 1 &&
                answer.response->pairs[0].first_arrival_frame == 2,
            "it is the filter's own analysis");
    wait_idle(a);
    const auto finished = a.finished();
    // Asked again, the kept result comes at once and the thread stays idle.
    const auto again = a.request(c, 7);
    require(again.state == State::ready && again.response == answer.response,
            "a kept result is returned without analysing again");
    require(!a.running() && a.finished() == finished, "nothing ran again");
}

void keeps_two() {
    ResponseAnalysis a;
    const auto one = shared(mono(48000, {1}));
    const auto two = shared(mono(48000, {0, 1}));
    const auto three = shared(mono(48000, {0, 0, 1}));
    const auto r1 = wait_for(a, one, 1).response;
    const auto r2 = wait_for(a, two, 2).response;
    require(r1 && r2, "both analysed");
    require(a.request(one, 1).response == r1, "the one before is kept");
    require(wait_for(a, three, 3).response != nullptr, "a third analysed");
    require(a.request(one, 1).response == r1, "the two asked for last are kept");
    require(a.request(two, 2).state == State::analysing, "the other is dropped");
    wait_for(a, two, 2);
}

// EDGE-4: the filter compared with the one that plays is analysed after it,
// a switch between them analyses nothing, and a newer version of one leaves
// the other's kept.
void compares_two() {
    ResponseAnalysis a;
    const auto one = shared(mono(48000, {1}));
    const auto two = shared(mono(48000, {0, 1}));
    const auto three = shared(mono(48000, {0, 0, 1}));
    const auto both = [&](const auto& c, std::uint64_t id, const auto& d, std::uint64_t other) {
        const auto until = std::chrono::steady_clock::now() + 60s;
        for (;;) {
            auto answer = a.request(c, id, d, other);
            require(answer.identity == id && answer.other.identity == other, "each its own");
            require(answer.state == State::ready || answer.other.state != State::none,
                    "the other is not forgotten while the first is analysed");
            if ((answer.state != State::analysing && answer.other.state != State::analysing) ||
                std::chrono::steady_clock::now() > until)
                return answer;
            std::this_thread::sleep_for(2ms);
        }
    };
    require(a.request(one, 1).other.state == State::none, "none without a comparison");
    const auto first = both(one, 1, two, 2);
    require(first.response && first.other.response &&
                first.other.response->pairs[0].first_arrival_frame == 1,
            "both analysed");
    wait_idle(a);
    require(a.finished() == 2, "each once");
    const auto switched = a.request(two, 2, one, 1);
    require(switched.response == first.other.response && switched.other.response == first.response,
            "a switch swaps them at once");
    // The second one's file changes: the first is kept beside it.
    const auto newer = a.request(three, 3, one, 1);
    require(newer.state == State::analysing && newer.other.response == first.response,
            "the other shows while the newer version is analysed");
    const auto after = both(three, 3, one, 1);
    require(after.response && after.other.response == first.response, "and is still kept after");
    wait_idle(a);
    require(a.finished() == 3, "nothing was analysed twice");
    require(a.request(nullptr, 0, one, 1).other.state == State::none, "none without a filter");

    // A long analysis of the playing filter is never cancelled for the other's.
    ResponseAnalysis b;
    const auto slow = shared(long_reverb());
    require(b.request(slow, 9, one, 1).state == State::analysing, "the slow one starts");
    const auto until = std::chrono::steady_clock::now() + 60s;
    auto answer = b.request(slow, 9, one, 1);
    while ((answer.state == State::analysing || answer.other.state == State::analysing) &&
           std::chrono::steady_clock::now() < until) {
        std::this_thread::sleep_for(2ms);
        answer = b.request(slow, 9, one, 1);
        require(answer.state != State::analysing || answer.other.state == State::analysing,
                "the playing filter's is done first");
    }
    require(answer.state == State::ready && answer.other.state == State::ready,
            "both are answered");
    // The request that finds the slow one ready starts the other's at once, so
    // count when both are done: a cancelled analysis would count as well.
    wait_idle(b);
    require(b.finished() == 2, "each in one go: " + std::to_string(b.finished()));
}

void newest_request_first() {
    ResponseAnalysis a;
    const auto slow = shared(long_reverb());
    const auto quick = shared(mono(48000, {1, 0.5f}));
    require(a.request(slow, 1).state == State::analysing, "the slow one starts");
    // Another filter now plays: its request cancels the slow one's analysis.
    const auto answer = wait_for(a, quick, 2);
    require(answer.state == State::ready, "the newest request is answered");
    wait_idle(a);
    // The cancelled analysis was not kept: asking for it starts it again.
    require(a.request(slow, 1).state == State::analysing, "a cancelled analysis is not kept");
    // The window closes: the analysis in progress stops and keeps nothing.
    const auto started = std::chrono::steady_clock::now();
    a.cancel();
    wait_idle(a);
    require(std::chrono::steady_clock::now() - started < 20s, "cancel() stops it promptly");
    require(a.request(slow, 1).state == State::analysing, "and keeps nothing for it");
}

void destroyed_mid_analysis() {
    // The plug-in closes while its filter is being analysed: the destructor
    // cancels and waits, promptly.
    const auto slow = shared(long_reverb());
    const auto started = std::chrono::steady_clock::now();
    {
        ResponseAnalysis a;
        require(a.request(slow, 1).state == State::analysing, "started");
        std::this_thread::sleep_for(20ms);
    }
    const auto took = std::chrono::steady_clock::now() - started;
    require(took < 20s, "closing waits only for the transform in progress");
}

// Built before the first instance registers the library's closer, so it
// releases the instance after the closer runs, as a host may do at exit.
std::unique_ptr<ResponseAnalysis> late_instance;

void destroyed_after_exit() {
    late_instance = std::make_unique<ResponseAnalysis>();
    require(late_instance->request(shared(long_reverb()), 3).state == State::analysing,
            "analysing at exit");
}

void closed_while_leaked() {
    // The library closes while an instance it never destroyed (a host that
    // leaks it) analyses: close_all() stops the analysis and waits for its
    // thread, so nothing runs code about to be unloaded. vst3.unload cannot
    // start an analysis (no VST3 interface reaches it), so this stands in.
    const auto slow = shared(long_reverb());
    auto leaked = std::make_unique<ResponseAnalysis>();
    require(leaked->request(slow, 1).state == State::analysing, "started");
    const auto started = std::chrono::steady_clock::now();
    ResponseAnalysis::close_all(); // Waits, except with Microsoft's C runtime.
    wait_idle(*leaked);
    require(std::chrono::steady_clock::now() - started < 20s,
            "closing stops the analysis promptly");
    require(leaked->request(slow, 1).state == State::analysing && !leaked->running(),
            "nothing starts once closed");
    leaked.reset();         // Destroyed afterwards too, as at process exit.
    ResponseAnalysis fresh; // A later instance analyses as before.
    require(wait_for(fresh, shared(mono(16000, {1})), 2).state == State::ready, "a new instance");
}

void failure_is_said() {
    // A configuration whose route names a channel it does not have.
    Configuration c = mono(48000, {1});
    c.paths[0].outputs[0].channel = 3;
    ResponseAnalysis a;
    const auto answer = wait_for(a, shared(c), 9);
    require(answer.state == State::failed && !answer.response, "a refused analysis fails");
    require(answer.failure ==
                "Convolver could not analyse this filter: a route names a missing output. "
                "It still plays.",
            "and says why in words: " + answer.failure);
}

// --- The codec -----------------------------------------------------------------

bool same_bits(const convolver::FilterResponse& a, const convolver::FilterResponse& b) {
    return convolver::encode_response(a) == convolver::encode_response(b);
}

void codec_round_trip() {
    Configuration c;
    c.sample_rate = 16000;
    c.input_channels = 2;
    c.output_channels = 2;
    c.output_delays = {0, 24};
    // Two paths make In 1 to Out 1, so it lists its paths' magnitudes.
    c.paths.push_back({decaying_noise(16000, 1.5, 0.8, -60, 3), {{0, 1}}, {{0, 1}, {1, -0.5f}}});
    c.paths.push_back({{0, 0.25f}, {{0, 1}}, {{0, 1}}});
    c.paths.push_back({{1}, {{1, 1}}, {{1, 1}}});
    const auto r = convolver::analyse_response(c);
    const auto bytes = convolver::encode_response(r, 0x1234567890abcdefULL);
    std::uint64_t identity = 0;
    const auto back = convolver::decode_response(bytes, &identity);
    require(back.has_value(), "the encoded response decodes");
    require(identity == 0x1234567890abcdefULL, "with its filter's identity");
    require(same_bits(r, *back), "every field survives, bit for bit");
    require(back->pairs.at(0).paths.size() == 2 && !back->pairs.at(0).paths[0].magnitude_db.empty(),
            "the paths come with their magnitudes");
    const auto summaries = convolver::response_summaries(r);
    const auto decoded = convolver::response_summaries(*back);
    for (std::size_t i = 0; i < summaries.size(); ++i)
        require(summaries[i].frequency == decoded[i].frequency &&
                    summaries[i].decay == decoded[i].decay &&
                    summaries[i].impulse == decoded[i].impulse,
                "the window's words match the command line's");
    // Silence: no cells to speak of, still a whole response.
    const auto quiet = convolver::analyse_response(mono(48000, {0, 0}));
    const auto quiet_back = convolver::decode_response(convolver::encode_response(quiet));
    require(quiet_back && same_bits(quiet, *quiet_back), "a silent response round-trips");
}

void codec_refuses() {
    const auto r = convolver::analyse_response(mono(48000, {0, 1, 0.5f}));
    const auto bytes = convolver::encode_response(r);
    require(!convolver::decode_response(""), "empty bytes");
    require(!convolver::decode_response(bytes.substr(0, bytes.size() - 1)), "one byte short");
    require(!convolver::decode_response(bytes + "x"), "one byte more");
    auto other = bytes;
    other[8] = 7; // The encoding.
    require(!convolver::decode_response(other), "another encoding");
    auto rate = bytes;
    std::memset(rate.data() + 16, 0, 8); // A sample rate of 0.
    require(!convolver::decode_response(rate), "no sample rate");
    auto huge = bytes;
    std::memset(huge.data() + 24, 0xff, 8); // The cell count.
    require(!convolver::decode_response(huge), "a count past its bound allocates nothing");
    // The state a window reads first.
    ResponseAnalysis::Answer a;
    a.state = State::failed;
    a.identity = 0x0123456789abcdefULL;
    a.failure = "Convolver ran out of memory analysing this filter. It still plays.";
    const auto state = convolver::decode_response_state(convolver::encode_response_state(a));
    require(state && state->state == a.state && state->identity == a.identity &&
                state->failure == a.failure && !state->response,
            "the state round-trips");
    require(!convolver::decode_response_state(bytes), "a response is not a state");
    require(!convolver::decode_response_state(convolver::encode_response_state(a) + "x"),
            "a state with more bytes");
    a.other.state = State::ready;
    a.other.identity = 5;
    a.other.failure = "x";
    const auto compared = convolver::encode_response_state(a);
    const auto both = convolver::decode_response_state(compared);
    require(both && both->failure == a.failure && both->other.state == State::ready &&
                both->other.identity == 5 && both->other.failure == "x",
            "the state of the filter compared with it");
    for (std::size_t n = 0; n < compared.size(); ++n)
        require(!convolver::decode_response_state(compared.substr(0, n)), "a truncated state");
    // A series a view would read past its end (PLUG-126): a silent pair's, and
    // a path's own.
    const auto unlike = [&](auto change, const char* what) {
        Configuration two = mono(48000, {0, 1, 0.5f});
        two.paths.push_back(two.paths[0]);
        auto changed = convolver::analyse_response(two);
        require(changed.pairs[0].paths.size() == 2 &&
                    convolver::decode_response(convolver::encode_response(changed)).has_value(),
                "two paths round-trip");
        change(changed.pairs[0]);
        std::uint64_t id = 0xfeedfaceULL;
        require(!convolver::decode_response(convolver::encode_response(changed), &id) &&
                    id == 0xfeedfaceULL,
                what);
    };
    unlike(
        [](auto& p) {
            p.magnitude_db.clear();
            p.phase_deg.clear();
            p.group_delay_ms.clear();
        },
        "a pair with no values for its cells");
    unlike([](auto& p) { p.paths[1].magnitude_db.resize(1); }, "a path with too few values");
    // Every truncation is refused, none crashes.
    for (std::size_t n = 0; n < bytes.size(); n += 7)
        require(!convolver::decode_response(bytes.substr(0, n)), "a truncation");
}

// EDGE-4: what a window that reads the answer as data reads of it, and when.
void reads_what_it_lacks() {
    using Answer = ResponseAnalysis::Answer;
    const auto analysed = [](std::vector<float> taps) {
        return std::make_shared<const convolver::FilterResponse>(
            convolver::analyse_response(mono(48000, std::move(taps))));
    };
    Answer plug_in;
    plug_in.state = plug_in.other.state = State::ready;
    plug_in.identity = 1;
    plug_in.other.identity = 2;
    plug_in.response = analysed({1});
    plug_in.other.response = analysed({0, 1});
    std::string reads;
    const auto read = [&](bool other) {
        reads += other ? 'o' : 'p';
        const auto& r = other ? plug_in.other : static_cast<ResponseAnalysis::Result&>(plug_in);
        return convolver::encode_response(*r.response, r.identity);
    };
    const auto look = [&](const Answer& kept) {
        reads.clear();
        return convolver::read_answer(kept, convolver::encode_response_state(plug_in), read);
    };
    const auto first = look({});
    require(reads == "po" && same_bits(*first.response, *plug_in.response) &&
                same_bits(*first.other.response, *plug_in.other.response),
            "both are read once: " + reads);
    require(look(first).other.response == first.other.response && reads.empty(), "and kept");
    std::swap(static_cast<ResponseAnalysis::Result&>(plug_in), plug_in.other);
    const auto switched = look(first);
    require(reads.empty() && switched.response == first.other.response &&
                switched.other.response == first.response && switched.identity == 2,
            "a switch reads nothing: " + reads);
    plug_in.other = {};
    require(!look(switched).other.response && reads.empty(), "the comparison ended");
    // The other changes between the reads: it is looked for again.
    plug_in.other.state = State::ready;
    plug_in.other.identity = 3;
    const auto stale =
        convolver::read_answer(switched, convolver::encode_response_state(plug_in), [&](bool) {
            return convolver::encode_response(*first.response, 4);
        });
    require(stale.response == switched.response && stale.other.state == State::analysing &&
                !stale.other.response,
            "another filter's response is not taken for it");
    const auto damaged = convolver::read_answer(switched, convolver::encode_response_state(plug_in),
                                                [](bool) { return "damaged"; });
    require(damaged.other.state == State::failed && !damaged.other.failure.empty() &&
                damaged.state == State::ready,
            "one that does not read says so, and the first still shows");
    // Nothing to be had of the playing one: what was shown stays.
    plug_in.identity = 8;
    const auto none = convolver::read_answer(switched, convolver::encode_response_state(plug_in),
                                             [](bool) { return std::string(); });
    require(none.identity == 2 && none.response == switched.response, "the last answer stays");
    require(convolver::read_answer(switched, "", read).identity == 2, "as without a state");
}

void zero_identity_kept() {
    ResponseAnalysis a;
    const auto c = shared(mono(48000, {1, 0.5f}));
    const auto done = wait_for(a, c, 0);
    require(done.state == State::ready && done.identity == 0 && done.response,
            "identity 0 completes");
    wait_idle(a);
    // A second request for identity 0 hits the cache immediately.
    const auto cached = a.request(c, 0);
    require(cached.state == State::ready && cached.identity == 0 &&
                cached.response == done.response,
            "identity 0 stays cached");
}
} // namespace

int main(int argc, char** argv) {
    try {
        const std::vector<Case> cases{
            {"no_filter", no_filter},
            {"analyses_and_keeps", analyses_and_keeps},
            {"keeps_two", keeps_two},
            {"compares_two", compares_two},
            {"newest_request_first", newest_request_first},
            {"destroyed_mid_analysis", destroyed_mid_analysis},
            {"closed_while_leaked", closed_while_leaked},
            {"destroyed_after_exit", destroyed_after_exit},
            {"failure_is_said", failure_is_said},
            {"codec_round_trip", codec_round_trip},
            {"codec_refuses", codec_refuses},
            {"reads_what_it_lacks", reads_what_it_lacks},
            {"zero_identity_kept", zero_identity_kept},
        };
        const auto failed =
            convolver::test::run_cases(convolver::test::select_cases(cases, argc, argv));
        if (failed == 0)
            std::puts("response worker tests passed");
        return failed == 0 ? 0 : 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "response worker tests: %s\n", e.what());
        return 2;
    }
}
