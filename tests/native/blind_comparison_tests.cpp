// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4: rounds of listening that hide which filter plays: that nothing the
// plug-in says tells the two apart, how the rounds are drawn and counted, the
// silence that hides a change of side, and what ends a test and puts back.
#include "cases.hpp"
#include "comparison_edit.hpp"
#include "comparison_view.hpp"
#include "comparison_window.hpp"
#include "host_report_codec.hpp"
#include "require.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace convolver;
using namespace convolver::test::pairs;
namespace {
using ::convolver::test::require;
using Do = ComparisonEdit::Kind;

std::unique_ptr<Window> two(HostState a, HostState b, HostSettings s = {},
                            const HostLayout& layout = stereo) {
    auto w = std::make_unique<Window>(s, layout);
    w->choose(std::move(a), "/music/revised.wav");
    w->settled();
    w->beside(std::move(b), "/music/reference.wav");
    w->settled();
    return w;
}
std::unique_ptr<Window> two(HostSettings s = {}) {
    return two(state(level(.5f)), state(level(.25f)), s);
}
const HostBlind& test_of(Window& w) {
    require(w.filter().blind().has_value(), "no blind comparison");
    return *w.filter().blind();
}
// The next edit, whether or not it loads anything.
void does(Window& w, Do kind, std::uint32_t letter = 0, bool on = false) {
    const auto done = w.edit(kind, letter, on);
    require(done.refused.empty(), "refused: " + detail::advice_line(done.refused));
    if (done.installed && done.installed->change.settings)
        w.give(*done.installed->change.settings);
}
// The labels the other way round, as another draw would have given them.
void redrawn(Window& w) {
    auto other = test_of(w);
    std::swap(other.letters[0], other.letters[1]);
    auto bank = *w.filter().bank();
    bank.blind = other.letters;
    w.load(*holding(std::move(bank), w.filter().accepted().preset).state, Kind::edited);
    w.filter().set_blind(other);
}
// All a window, a host or a copied report is told, but for what a saved state
// needs and no window shows.
std::string told(Window& w, bool bypassed) {
    HostReportFacts f;
    f.format = "Test #1";
    f.host = w.host;
    f.settings = w.settings;
    f.bypassed = bypassed;
    f.running = true;
    f.max_frames = 512;
    f.tail_frames = w.playing().tail_frames();
    auto r = host_report(w.filter(), f);
    require(r.comparison.blind && r.filter_files.empty() && r.filter_path.empty(),
            "a file to watch or reload");
    require(!r.step.position && r.list.empty() && r.step_refused == step_refusal(w.filter()) &&
                r.step_refused.starts_with("A blind comparison is going on. "),
            "a step through the folder: " + r.step_refused);
    require(view::comparison_items(r).empty(), "a menu item");
    r.filter_identity.clear();
    r.filter_saved_name.clear();
    r.comparison.filters = 0;
    require(decode_report(encode_report(r)) == r, "as bytes");
    auto m = *w.core.meters();
    m.processing = {}; // By the clock: never the same twice.
    require(m.hidden && m.inputs.empty() && decode_meters(encode_meters(m)) == m,
            "the levels as bytes");
    return encode_report(r) + encode_meters(m);
}
void require_hidden(Window& w, const std::string& what) {
    does(w, Do::blind_start, 0, true);
    for (const bool bypassed : {false, true}) {
        if (w.filter().slot().letter != test_of(w).letters[0])
            does(w, Do::play, 0);
        const auto letter = w.filter().slot().letter;
        const auto one = told(w, bypassed);
        does(w, Do::play, 1);
        redrawn(w); // The other filter is now the one called 1.
        require(w.filter().slot().letter != letter, what + ": the same one plays");
        const auto other = told(w, bypassed);
        const auto at = std::ranges::mismatch(one, other).in1 - one.begin();
        require(one == other,
                what + ": told apart at \"" +
                    one.substr(static_cast<std::size_t>(std::max<std::ptrdiff_t>(at - 40, 0)), 80) +
                    '"');
        for (const char* name : {"revised", "reference", "Reference", "No filter", "Before", "Now"})
            if (const auto word = one.find(name); word != std::string::npos)
                require(false, what + ": it says \"" +
                                   one.substr(std::max<std::size_t>(word, 60) - 60, 120) + '"');
    }
}

// The file at one path, as it was at a time.
HostRequest saved_at(std::int64_t changed) {
    HostFileStamp stamp;
    stamp.modified = static_cast<std::uint64_t>(changed);
    stamp.available = true;
    HostRequest r;
    r.kind = Kind::chosen_file;
    r.source = HostFilterSource::file;
    r.path = "/music/revised.wav";
    r.files = {r.path};
    r.stamps = {stamp};
    r.changed = changed;
    return r;
}

void hidden() {
    auto crossover = level(.5f);
    crossover.paths[0].inputs = {{1, 1}};
    crossover.paths[1].inputs = {{0, 1}};
    crossover.channel_mask = 3;
    const auto longer = [] {
        auto c = level(.3f, 48000, 4000);
        c.paths[0].impulse[0] = -.9f;
        return c;
    }();
    const std::vector<std::pair<std::string, std::function<std::unique_ptr<Window>(HostSettings)>>>
        pairs{{"levels", [](HostSettings s) { return two(s); }},
              {"a long one",
               [&](HostSettings s) { return two(state(level(.5f)), state(longer), s); }},
              {"another routing",
               [&](HostSettings s) { return two(state(level(.5f)), state(crossover), s); }},
              {"a silent one",
               [](HostSettings s) { return two(state(level(.5f)), state(level(0)), s); }},
              {"a list",
               [](HostSettings s) {
                   return two(state(alone(list_slot(A, .5f))), state(level(.4f)), s);
               }},
              {"named",
               [](HostSettings s) {
                   auto w = two(s);
                   w->does(Do::rename, B, false, "Reference");
                   w->does(Do::reference, B, true);
                   return w;
               }},
              {"two versions of a file",
               [](HostSettings s) {
                   auto w = std::make_unique<Window>(s);
                   w->load(state(level(.5f)), saved_at(1'766'750'400));
                   w->settled();
                   auto again = saved_at(1'766'750'460);
                   again.reloaded = again.followed = true;
                   w->load(state(level(.25f)), again);
                   w->settled();
                   require(w->filter().versions(), "Before and Now");
                   return w;
               }},
              {"No filter",
               [](HostSettings s) {
                   auto w = two(s);
                   w->does(Do::remove, B);
                   w->does(Do::no_filter);
                   return w;
               }},
              // EDGE-13: neither has one delay, each for a reason of its own.
              {"delays not to report", [&](HostSettings s) {
                   auto uneven = level(.5f, 48000, 300);
                   for (std::size_t t = 0; t < 300; ++t)
                       uneven.paths[0].impulse[t] = uneven.paths[1].impulse[t] =
                           t % 7 ? .001f * static_cast<float>(300 - t) : -.2f;
                   auto apart = level(.5f, 48000, 300);
                   apart.paths[0].impulse[200] = 1;
                   return two(state(uneven), state(apart), s);
               }}};
    for (const auto& [name, make] : pairs)
        for (const auto mode : {GainMode::set, GainMode::estimate, GainMode::no_clipping})
            for (const double mix : {1., .5, 0.}) {
                auto s = with_gain(-3, mode);
                s.mix = mix;
                // EDGE-14, EDGE-26, EDGE-13: what they say of a filter too.
                for (const bool reverb : {false, true}) {
                    s.match_loudness = s.report_filter_delay = reverb;
                    s.width = reverb ? 1.4 : 1;
                    require_hidden(*make(s), name + ", mode " +
                                                 std::to_string(static_cast<int>(mode)) + ", mix " +
                                                 std::to_string(mix) +
                                                 (reverb ? ", the settings of Reverb" : ""));
                }
            }
}

// What the window shows, and what Reveal says.
void rounds() {
    const auto w = two();
    require(!w->core.meters()->hidden && w->core.meters()->outputs.size() == 2 &&
                w->core.meters()->inputs.size() == 2,
            "the levels");
    require(w->compared().blind_refused.empty(), "it can start");
    does(*w, Do::blind_start, 0, true);
    require(w->heard() == 0 && w->compared().sides[0].plays && !w->compared().sides[1].plays,
            "a round starts on 1");
    require(w->report().status.text == "Blind comparison: 1 plays.", w->report().status.text);
    does(*w, Do::play, 1);
    require(w->report().status.text == "Blind comparison: 2 plays.", w->report().status.text);
    const auto prefer = [&](std::uint32_t letter) {
        const auto& t = test_of(*w);
        const std::uint32_t label = t.letters[0] == letter ? 0 : 1;
        if (w->filter().slot().letter != letter)
            does(*w, Do::play, label);
        does(*w, Do::blind_prefer);
        const auto c = w->compared();
        require(c.answered, "an answer");
        does(*w, Do::blind_prefer); // A second click counts nothing.
        does(*w, Do::blind_no_preference);
        require(w->compared().rounds == c.rounds, "counted twice");
    };
    prefer(A);
    const auto asked = test_of(*w);
    for (const auto letter : {A, B, A}) {
        does(*w, Do::blind_again);
        require(!test_of(*w).answered && w->compared().sides[0].plays, "another round");
        prefer(letter);
    }
    does(*w, Do::blind_again);
    does(*w, Do::blind_again); // Nothing before an answer.
    does(*w, Do::blind_no_preference);
    require(asked.rounds == 1 && test_of(*w).rounds == 5, "five rounds");
    const auto last = test_of(*w);
    does(*w, Do::blind_reveal);
    const auto c = w->compared();
    require(!c.blind && c.active, "it is over");
    require(!w->core.meters()->hidden && w->core.meters()->outputs.size() == 2,
            "the levels are back");
    require(c.revealed == "You preferred A in 3 of 5 rounds and B in 1, with no preference in 1.",
            c.revealed);
    require(c.sides[0].was == (last.letters[0] == A ? 1 : 2) &&
                c.sides[0].was + c.sides[1].was == 3,
            "which was which");
    require(c.revealed_whole ==
                std::string("In the last round, 1 was ") +
                    (last.letters[0] == A ? "revised.wav and 2 was reference.wav."
                                          : "reference.wav and 2 was revised.wav.") +
                    " You preferred revised.wav in 3 of 5 rounds and reference.wav in 1, with no "
                    "preference in 1.",
            c.revealed_whole);
    // It goes with the next thing the user does, not when a file is read again.
    w->choose(state(level(.4f)), "/music/revised.wav", true);
    require(w->compared().revealed == c.revealed, "a file read again");
    does(*w, Do::play, w->filter().slot().letter == A ? B : A);
    require(w->compared().revealed.empty(), "and then?");
}
void one_round() {
    const auto says = [](const std::function<void(Window&)>& answers) {
        const auto w = two();
        does(*w, Do::blind_start, 0, true);
        answers(*w);
        does(*w, Do::blind_reveal);
        const auto c = w->compared();
        const auto all = c.revealed_whole;
        require(all.ends_with(c.revealed), c.revealed);
        require_text(all, "1 was re");
        return all.substr(all.find(".wav.") + 5);
    };
    require(says([](Window&) {}).empty(), "nothing answered");
    require(says([](Window& w) { does(w, Do::blind_no_preference); }) == " You had no preference.",
            "none in one");
    require(says([](Window& w) { does(w, Do::blind_prefer); }).starts_with(" You preferred re"),
            "one");
    require(says([](Window& w) {
                does(w, Do::blind_no_preference);
                does(w, Do::blind_again);
                does(w, Do::blind_no_preference);
            }) == " You had no preference in any of 2 rounds.",
            "none in two");
}

// Each round is drawn evenly, whatever the one before was.
void draws() {
    const auto w = two();
    constexpr int count = 4000;
    int first = 0, changed = 0;
    does(*w, Do::blind_start, 0, true);
    auto before = test_of(*w).letters[0];
    for (int i = 0; i < count; ++i) {
        does(*w, Do::blind_no_preference);
        does(*w, Do::blind_again);
        const auto now = test_of(*w).letters[0];
        first += now == A;
        changed += now != before;
        before = now;
    }
    // Six standard deviations: once in 500 million runs.
    const double within = 6 * std::sqrt(count) / 2;
    require(std::abs(first - count / 2) < within && std::abs(changed - count / 2) < within,
            "of " + std::to_string(count) + " draws " + std::to_string(first) +
                " had A first and " + std::to_string(changed) + " changed it");
}

// Nothing that begins with a round tells whether the side changed behind it:
// the levels and the processing time are measured from there, a fault is
// forgotten, and the host is told, each time.
void begins_alike() {
    const auto w = two();
    does(*w, Do::blind_start, 0, true);
    std::array<bool, 2> seen{};
    for (int i = 0; i < 200 && !(seen[0] && seen[1]); ++i) {
        w->settled();
        const auto playing = w->filter().slot().letter;
        does(*w, Do::blind_no_preference);
        w->core.host()->refuse_call();
        w->core.observe_faults();
        require(w->report().status.status == HostStatus::fault, "no fault");
        const auto done = w->edit(Do::blind_again);
        require(done.installed.has_value(), "the host is not told");
        const auto m = *w->core.meters();
        require(m.frames == 0 && m.processing.calls == 0, "measured since the round before");
        require(w->report().status.text == "Blind comparison: 1 plays.", w->report().status.text);
        seen[w->filter().slot().letter == playing ? 0 : 1] = true;
    }
    require(seen[0] && seen[1], "200 rounds were drawn alike");
}

// The silence lasts as long whether or not the side changes behind it.
void silence() {
    std::array<bool, 2> seen{};
    for (int i = 0; i < 200 && !(seen[0] && seen[1]); ++i) {
        const auto w = two();
        does(*w, Do::blind_start, 0, true);
        w->settled();
        for (int calls = 0; calls < 60; ++calls)
            w->heard();
        const auto before = w->filter().slot().letter;
        does(*w, Do::blind_no_preference);
        const float was = w->heard();
        require(was != 0, "nothing plays");
        does(*w, Do::blind_again);
        std::vector<float> played;
        while (played.size() < 30000) {
            w->heard();
            played.insert(played.end(), w->last.begin(), w->last.end());
        }
        const auto sound = [](float v) { return v != 0; };
        const auto quiet = std::ranges::find(played, 0.f);
        const auto back = std::find_if(quiet, played.end(), sound);
        require(quiet - played.begin() == 63 && back - quiet >= 24000 && back - quiet < 24600,
                "quiet from " + std::to_string(quiet - played.begin()) + " for " +
                    std::to_string(back - quiet));
        // On the way down it is the filter that played, alone.
        for (auto at = played.begin(); at + 1 < quiet; ++at)
            require(at[1] < at[0] && *at < was, "not faded straight to silence");
        seen[w->filter().slot().letter == before ? 0 : 1] = true;
    }
    require(seen[0] && seen[1], "200 rounds were drawn alike");
}

// PERF-87: a round begun while the two it compares still catch up, by the
// window's own controls: in the first's turn, the draw may keep what that one
// heard or begin with the other. Either way the same silence (found by jrp).
void begun_in_a_turn() {
    HostBank bank = pair(slot(A, level(.1f, 8000, 300, 1)), slot(B, level(.2f, 8000, 400, 1)));
    bank.match_timing = true;
    bank.delays_known = true;
    for (const auto& [letter, tail] : {std::pair{F, 48000u}, std::pair{F + 1, 96000u}}) {
        auto c = level(.01f, 8000, tail, 1);
        c.paths.front().impulse.front() = .3f;
        bank.slots.push_back(slot(letter, std::move(c)));
    }
    for (const int calls : {2, 8}) { // The first waits 3,000 frames.
        std::array<std::size_t, 2> quiet{};
        for (int i = 0; i < 200 && !(quiet[0] && quiet[1]); ++i) {
            Window w({}, HostLayout{8000, 1, 1});
            w.load(state(bank), Kind::session);
            for (int call = 0; call < 200; ++call)
                w.heard();
            does(w, Do::compare, F);
            does(w, Do::play, F);
            does(w, Do::compare, F + 1);
            for (int call = 0; call < calls; ++call)
                w.heard();
            does(w, Do::blind_start, 0, true);
            const auto drawn = test_of(w).letters[0] == F ? 0u : 1u;
            if (quiet[drawn])
                continue;
            std::vector<float> played;
            while (played.size() < 20000) {
                w.heard();
                played.insert(played.end(), w.last.begin(), w.last.end());
            }
            const auto from = std::ranges::find(played, 0.f);
            const auto back = std::find_if(from, played.end(), [](float v) { return v != 0; });
            require(back != played.end(), "nothing plays again");
            quiet[drawn] = static_cast<std::size_t>(back - from);
        }
        require(quiet[0] && quiet[0] == quiet[1],
                "after " + std::to_string(calls) + " calls the draws are silent for " +
                    std::to_string(quiet[0]) + " and " + std::to_string(quiet[1]));
    }
}

// Start before the partner has caught up. A and B have opposite signs,
// so even one delayed sample of the outgoing side gives the draw away.
Configuration long_filter() {
    auto other = level(-.75f);
    for (auto& path : other.paths) {
        path.impulse.resize(36001);
        path.impulse.back() = -.01f;
    }
    return other;
}
void cold_start() {
    Window w;
    w.choose(state(level(.25f)), "/music/short.wav");
    require(w.core.set_outputs({{.delay_ms = 50}, {.delay_ms = 50}}).empty(), "speaker delay");
    w.settled();
    w.beside(state(long_filter()), "/music/long.wav");
    w.heard(256);
    does(w, Do::blind_start);
    const float sign = w.filter().slot().letter == A ? 1.f : -1.f;
    // At 48 kHz: 256 frames heard already, a 256-frame fade and 50 ms of delay.
    constexpr std::size_t back = 36000 - 256 + 256 + 2400;
    for (std::size_t t = 0; t < back + 512;) {
        w.heard();
        for (const float sample : w.last) {
            if (t >= 64 && (t < back ? sample != 0 : sign * sample <= 0))
                throw std::runtime_error("wrong side or pause length at frame " +
                                         std::to_string(t));
            ++t;
        }
    }
}

// Choosing Match on entry changes levels only. Both histories are full,
// so even a long filter can resume after the ordinary half-second pause.
void match_on_entry() {
    const auto w = two(state(level(.25f)), state(long_filter()));
    does(*w, Do::match_levels, 0, false);
    std::array<bool, 2> seen{};
    for (int i = 0; i < 200 && !(seen[0] && seen[1]); ++i) {
        w->settled();
        for (int calls = 0; calls < 80; ++calls)
            w->heard();
        const auto before = w->filter().slot().letter;
        does(*w, Do::blind_start, 0, true);
        const bool switched = w->filter().slot().letter != before;
        for (int calls = 0; calls < 47; ++calls)
            w->heard();
        require(w->last.back() == 0, "blind pause ended too soon");
        w->heard();
        require(w->last[0] != 0 && w->filter().comparison().match_levels,
                "Match restarted a settled filter");
        seen[switched ? 1 : 0] = true;
        does(*w, Do::blind_reveal);
    }
    require(seen[0] && seen[1], "200 rounds were drawn alike");
}

void put_back() {
    for (const bool levels : {false, true})
        for (const bool timing : {false, true})
            for (const bool matched : {false, true}) {
                const auto w = two(state(level(.5f)), state(level(.25f, 48000, 480)));
                if (!levels)
                    w->does(Do::match_levels, 0, false);
                if (timing)
                    w->does(Do::match_timing, 0, true);
                does(*w, Do::blind_start, 0, matched);
                const auto during = w->filter().comparison();
                require(during.match_timing && during.match_levels == (levels || matched),
                        "during the test");
                does(*w, Do::blind_reveal);
                const auto after = w->filter().comparison();
                require(after.match_levels == levels && after.match_timing == timing,
                        "as they were");
                for (int i = 0; i < 5; ++i) // The silence at its start among them.
                    w->settled();
                is(w->settled(), w->filter().slot().letter == A && !levels ? .5 : .25,
                   "the level after it");
            }
}

// What ends a test, and what does not.
void ended() {
    const auto blind = [](bool levels = false) {
        auto w = two();
        w->does(Do::match_levels, 0, levels);
        does(*w, Do::blind_start, 0, true);
        return w;
    };
    { // A filter in place of one of them.
        const auto w = blind();
        const auto playing = w->filter().slot().letter;
        w->beside(state(level(.125f)), "/music/three.wav");
        require(!w->filter().blind() && !w->filter().comparison().match_levels &&
                    !w->filter().comparison().match_timing &&
                    w->filter().slot().letter == playing && w->compared().revealed.empty(),
                "another filter");
    }
    { // A project, which says nothing of a test it was saved in.
        const auto w = blind();
        const auto bytes = w->saved();
        w->load(decode_host_state(bytes), Kind::session);
        require(!w->filter().blind() && w->filter().partner(), "a project");
    }
    { // Every other edit is refused, and says what to do.
        const auto w = blind();
        for (const auto kind :
             {Do::match_levels, Do::match_timing, Do::rename, Do::reference, Do::remove,
              Do::no_filter, Do::clear_matching, Do::put_back, Do::blind_start})
            require_text(detail::advice_line(w->edit(kind, B, false).refused),
                         "Click Reveal first");
        require(w->filter().blind().has_value(), "a refused edit ended it");
    }
    { // A click made for the round before.
        const auto w = blind();
        const auto seen = w->filter().filters_number();
        does(*w, Do::blind_prefer);
        does(*w, Do::blind_again);
        const auto late = w->core.edit_comparison({Do::blind_prefer, 0, false, {}, seen},
                                                  w->settings, false, w->host);
        require(!late.refused.empty() && !test_of(*w).answered, "an answer to the last round");
    }
}
// A file saved again during a test is not read until Reveal, and then is.
void saved_again() {
    const auto w = std::make_unique<Window>();
    w->load(state(level(.5f)), saved_at(1'766'750'400));
    w->settled();
    w->beside(state(level(.25f)), "/music/reference.wav");
    w->settled();
    const auto watched = [&] { return w->report().filter_files; };
    std::array<std::vector<std::string>, 2> files; // By the letter that plays.
    for (const auto letter : {B, A}) {
        if (w->filter().slot().letter != letter)
            does(*w, Do::play, letter);
        files.at(letter) = watched();
    }
    require(files[A] == std::vector<std::string>{"/music/revised.wav"}, "nothing is watched");
    does(*w, Do::blind_start, 0, true);
    require(watched().empty(), "a file is watched");
    does(*w, Do::blind_prefer);
    does(*w, Do::blind_reveal);
    require(watched() == files.at(w->filter().slot().letter), "not watched again");
}
// What a project saves during a test is what it held before.
void saved_meanwhile() {
    for (const bool versions : {false, true}) {
        const auto w = std::make_unique<Window>();
        w->load(state(level(.5f)), saved_at(1'766'750'400));
        w->settled();
        if (versions) {
            auto again = saved_at(1'766'750'460);
            again.reloaded = again.followed = true;
            w->load(state(level(.25f, 48000, 480)), again);
        } else {
            w->beside(state(level(.25f, 48000, 480)), "/music/reference.wav");
        }
        w->settled();
        w->does(Do::match_levels, 0, false);
        const auto before = [&] {
            if (w->filter().slot().letter != A)
                does(*w, Do::play, A);
            auto a = w->saved();
            does(*w, Do::play, B);
            return std::array{a, w->saved()};
        }();
        does(*w, Do::blind_start, 0, true);
        require(w->filter().comparison().match_levels && w->filter().comparison().match_timing,
                "during the test");
        require(w->saved() == before.at(w->filter().slot().letter), "saved with the test's own");
        // Undone to there, the comparison goes on as it was before the test.
        w->load(decode_host_state(w->saved()), Kind::restore);
        require(!w->filter().blind() && w->filter().partner() &&
                    !w->filter().comparison().match_levels &&
                    !w->filter().comparison().match_timing && w->filter().versions() == versions,
                versions ? "undone, two versions" : "undone");
    }
}
// A file refused, before the test or during it, stops neither filter.
void refused_file() {
    const auto w = std::make_unique<Window>();
    w->load(state(level(.5f)), saved_at(1'766'750'400));
    w->settled();
    auto again = saved_at(1'766'750'460);
    again.reloaded = again.followed = true;
    w->load(state(level(.25f)), again);
    w->settled();
    auto broken = saved_at(1'766'750'520);
    broken.reloaded = broken.followed = true;
    try {
        w->load(state(level(.5f, 44100)), broken);
        require(false, "a version for another rate was taken");
    } catch (const std::invalid_argument&) {
        w->core.refuse(false);
    }
    require(w->filter().rejection() && w->compared().blind_refused.empty(), "it can start");
    does(*w, Do::blind_start, 0, true);
    const auto says = [&](const char* plays) {
        const auto r = w->report();
        require(r.status.text == std::string("Blind comparison: ") + plays +
                                     " A file could not be loaded: click Reveal to see why." &&
                    r.problem == "A file could not be loaded.",
                r.status.text + " | " + r.problem);
    };
    says("1 plays.");
    does(*w, Do::play, 1);
    says("2 plays.");
    does(*w, Do::blind_prefer);
    does(*w, Do::blind_again);
    says("1 plays.");
    does(*w, Do::blind_reveal);
    require(w->filter().rejection() && w->compared().revealed.starts_with("You preferred "),
            "what was refused is told again");
}
// A version read after Reveal was neither 1 nor 2.
void replaced_after() {
    const auto w = std::make_unique<Window>();
    w->load(state(level(.5f)), saved_at(1'766'750'400));
    w->settled();
    for (const std::int64_t minute : {1, 2}) {
        auto again = saved_at(1'766'750'400 + 60 * minute);
        again.reloaded = again.followed = true;
        w->load(state(level(minute == 1 ? .25f : .125f)), again);
        w->settled();
        if (minute == 1) {
            does(*w, Do::blind_start, 0, true);
            does(*w, Do::blind_prefer);
            does(*w, Do::blind_reveal);
            require(w->compared().sides[0].was + w->compared().sides[1].was == 3, "after Reveal");
        }
    }
    const auto c = w->compared();
    require(c.versions && c.sides[0].was != 0 && c.sides[1].was == 0 && !c.revealed.empty(),
            "the version read since was " + std::to_string(c.sides[1].was));
}
// Trouble during a test names neither filter, and Reveal still ends it.
void trouble() {
    const auto w = two();
    does(*w, Do::blind_start, 0, true);
    try {
        w->choose(state(level(.5f, 44100)), "/music/broken.wav");
        require(false, "a filter for another rate was taken");
    } catch (const std::invalid_argument&) {
        w->core.refuse(false);
    }
    auto report = w->report();
    require(w->filter().blind() && report.status.status == HostStatus::load_failed &&
                report.problem == "A file could not be loaded." &&
                report.fix == "Click Reveal to see why.",
            report.status.text + " | " + report.problem);
    does(*w, Do::play, 1); // Both play on.
    require(w->compared().sides[1].plays, "2 does not play");
    does(*w, Do::blind_prefer);
    does(*w, Do::blind_again);
    require(w->report().problem == "A file could not be loaded.", "forgotten in a round");
    does(*w, Do::blind_reveal);
    require(!w->filter().blind(), "Reveal ended it");
    report = w->report(); // And says why, though it loaded the settings from before.
    require(!w->filter().comparison().match_timing && !report.filter_refused.empty() &&
                report.filter_refused.find("broken.wav") != std::string::npos,
            "what was refused is not told: " + report.filter_refused + " | " + report.problem);
    w->does(Do::play, w->filter().slot().letter == A ? B : A);
    require(w->report().filter_refused.empty(), "it stayed");

    // The host's rate changes to one neither filter is for.
    const auto other = two();
    does(*other, Do::blind_start, 0, true);
    other->start({44100, 2, 2});
    report = other->report();
    require_text(report.problem, "does not suit the host's settings");
    require_text(detail::advice_line(other->edit(Do::play, 1).refused), "Click Reveal to see why");
    static_cast<void>(other->edit(Do::blind_reveal));
    require(!other->filter().blind(), "Reveal ends that too");
}
// Of a bank of three, the two compared; and what the host's Filter Slot says
// and may choose meanwhile.
void in_a_bank() {
    auto w = two();
    auto bank = *w->filter().bank();
    bank.slots.push_back(slot(F, level(.4f), "third.wav"));
    w->load(state(std::move(bank)));
    w->settled();
    const auto host_asks = [&](std::uint32_t number) {
        w->core.host_slot(w->playing(), number);
        w->settled();
        const HostInstance::Locked lock(w->core);
    };
    const auto labels = [&] { return w->report().slot_labels; };
    require(labels()[B] == "B · reference.wav" && labels()[F] == "F · third.wav", labels()[F]);
    does(*w, Do::blind_start, 0, true);
    for (int round = 0; round < 8; ++round) {
        const auto letters = test_of(*w).letters;
        require(std::max(letters[0], letters[1]) == B, "the third is drawn");
        for (const std::uint32_t number : {0U, 1U}) {
            does(*w, Do::play, number);
            require(w->core.shown_slot() == number, "Filter Slot tells them apart");
            require(labels()[A] == "A · Blind 1" && labels()[B] == "B · Blind 2" &&
                        labels()[F] == "F · third.wav",
                    labels()[A] + ", " + labels()[B]);
        }
        host_asks(A);
        require(w->filter().slot().letter == letters[0] && w->compared().sides[0].plays,
                "the host chooses 1");
        host_asks(F);
        require(w->filter().slot().letter == letters[0] && w->filter().refused_slot() == F,
                "the host ends it");
        require_text(slot_refusal(w->filter()), "a blind comparison is going on; A plays");
        does(*w, Do::play, 1);
        w->settled();
        does(*w, Do::blind_no_preference);
        const auto requests = w->playing().requests();
        does(*w, Do::blind_again);
        // Also where the same filter plays on, now called 1: one that the host
        // chooses in the same moment must be ordered against the change.
        require(w->playing().requests() > requests || test_of(*w).letters == letters,
                "the slots change places unasked");
        w->settled();
    }
    does(*w, Do::blind_reveal);
    require(w->core.shown_slot() == w->filter().slot().letter && labels()[A] == "A · revised.wav",
            "the letters after Reveal: " + labels()[A]);
    host_asks(F);
    require(w->filter().slot().letter == F, "the host chooses again");

    // One too late for Match timing, which would delay all of them.
    w = two();
    bank = *w->filter().bank();
    bank.slots.push_back(slot(F, level(.4f, 48000, 100000), "late.wav"));
    w->load(state(std::move(bank)));
    require_text(detail::advice_line(w->edit(Do::blind_start, 0, true).refused),
                 "more than 2 seconds apart");
}
// Never play unfiltered sound, ticked during a blind comparison with No filter:
// that side is silent, and the host may choose it as the window may, so that
// neither tells which it is.
void protected_meanwhile() {
    auto w = two();
    auto bank = *w->filter().bank();
    bank.slots.back() = {};
    bank.slots.back().letter = B;
    bank.slots.back().kind = HostSlotHead::Kind::no_filter;
    w->load(state(std::move(bank)));
    w->settled();
    does(*w, Do::blind_start, 0, true);
    require(w->core.set_never_unfiltered(true).empty(), "the box was refused");
    const auto letters = test_of(*w).letters;
    for (const bool window : {true, false})
        for (const std::uint32_t number : {0U, 1U, 0U}) {
            if (window)
                does(*w, Do::play, number);
            else
                w->core.host_slot(w->playing(), number);
            for (int i = 0; i < 100; ++i) // Past the pause before a round.
                w->heard();
            const auto heard = w->heard();
            const HostInstance::Locked lock(w->core);
            require(w->filter().slot().letter == letters[number] && !w->filter().refused_slot() &&
                        (heard == 0) == (letters[number] == B),
                    "one of the two is refused, or unfiltered");
        }
    does(*w, Do::blind_reveal);
    does(*w, Do::play, A);
    w->settled();
    w->core.host_slot(w->playing(), B);
    require(w->settled() != 0, "chosen after Reveal");
}
// The host asks for a third filter over and over while tests start and end:
// once one has started, what plays is one of its two.
void a_third_meanwhile() {
    auto w = two();
    auto bank = *w->filter().bank();
    bank.slots.push_back(slot(F, level(.4f), "third.wav"));
    w->load(state(std::move(bank)));
    w->settled();
    for (int i = 0; i < 200; ++i) {
        std::atomic<bool> asking{true};
        std::thread host([&] {
            while (asking.load(std::memory_order_relaxed))
                w->playing().host_select(F);
        });
        const auto started = w->edit(Do::blind_start, 0, true);
        asking = false;
        host.join();
        require(started.refused.empty(), "refused: " + detail::advice_line(started.refused));
        const auto& head = w->filter().comparison();
        const auto chosen = static_cast<std::uint32_t>(w->playing().chosen_slot());
        require(host_may_choose(head, slot_number(head, chosen)),
                "the third plays in a blind comparison, after " + std::to_string(i));
        does(*w, Do::blind_reveal);
    }
}
// Reveal's own load failed, for want of memory: the next edit gives Filter Slot
// the letters back.
void reveal_not_loaded() {
    for (int round = 0; round < 8; ++round) {
        auto w = two();
        does(*w, Do::blind_start, 0, true);
        w->filter().reveal({});
        w->does(Do::rename, B, false, "Night");
        const auto labels = w->report().slot_labels;
        require(!w->filter().comparison().blind && labels[A] == "A · revised.wav" &&
                    labels[B] == "B · Night",
                labels[A] + ", " + labels[B]);
        // Or the next file chosen.
        w = two();
        does(*w, Do::blind_start, 0, true);
        w->filter().reveal({});
        w->choose(state(level(.3f)), "/music/next.wav");
        const auto plays = w->filter().slot().letter;
        require(!w->filter().comparison().blind &&
                    w->report().slot_labels[plays] == slot_letter(plays) + " · next.wav",
                "a file chosen after it");
    }
}
void refused() {
    const auto why = [](Window& w, const std::string& part) {
        const auto done = w.edit(Do::blind_start, 0, true);
        require(!done.installed && !w.filter().blind(), "it started");
        require_text(detail::advice_line(done.refused), part);
    };
    Window one;
    one.choose(state(level(.5f)), "/music/one.wav");
    why(one, "only one filter");
    const auto far = two(state(level(.5f)), state(level(.5f, 48000, 100000)));
    why(*far, "more than 2 seconds apart");
    require_text(far->compared().blind_refused, "more than 2 seconds apart");
}
} // namespace

int main(int argc, char** argv) {
    const auto failed = convolver::test::run_selected({{"hidden", hidden},
                                                       {"rounds", rounds},
                                                       {"one_round", one_round},
                                                       {"draws", draws},
                                                       {"begins_alike", begins_alike},
                                                       {"silence", silence},
                                                       {"begun_in_a_turn", begun_in_a_turn},
                                                       {"cold_start", cold_start},
                                                       {"match_on_entry", match_on_entry},
                                                       {"put_back", put_back},
                                                       {"ended", ended},
                                                       {"saved_again", saved_again},
                                                       {"saved_meanwhile", saved_meanwhile},
                                                       {"refused_file", refused_file},
                                                       {"replaced_after", replaced_after},
                                                       {"trouble", trouble},
                                                       {"in_a_bank", in_a_bank},
                                                       {"protected_meanwhile", protected_meanwhile},
                                                       {"a_third_meanwhile", a_third_meanwhile},
                                                       {"reveal_not_loaded", reveal_not_loaded},
                                                       {"refused", refused}},
                                                      argc, argv);
    if (failed)
        return 1;
    std::cout << "blind comparison passed\n";
}
