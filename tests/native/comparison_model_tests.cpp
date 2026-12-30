// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4: what a user, the host and Auto-Reload may do to the filters held, in
// a random order that is the same every time. After each step the filters it
// did not name are as they were, and what is heard, saved and shown agrees with
// what is held. A failure prints its steps.
#include "cases.hpp"
#include "comparison_edit.hpp"
#include "comparison_view.hpp"
#include "comparison_window.hpp"
#include "host_report.hpp"
#include "host_report_codec.hpp"
#include "pair_instance.hpp"
#include "require.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace convolver;
using namespace convolver::test::pairs;
namespace {
using ::convolver::test::require;
using Do = ComparisonEdit::Kind;
using Letters = std::set<std::uint32_t>;

constexpr std::int64_t noon = 1'766'750'400; // 26 December 2025, 12:00 UTC.

std::string letter(std::uint32_t number) {
    return std::string(1, static_cast<char>('A' + number));
}
// On both channels, or a crossover: each output from the first input, so that no
// unfiltered sound may play beside it.
Configuration made(float gain, int rate, bool crossover) {
    auto c = level(gain, rate);
    if (crossover)
        c.paths[1].inputs = c.paths[0].inputs;
    return c;
}
bool says_blind(const std::string& label) {
    return label.find("Blind") != std::string::npos;
}

// One filter held, and all of them, as a step finds or leaves them.
struct One {
    float gain = 1; // Which filter it is: no two that a run makes are equal.
    bool none = false, reference = false;
    std::string name;
    double offset_db = 0;
};
struct Held {
    std::map<std::uint32_t, One> filters;
    std::uint32_t playing = 0, now = 0;
    std::optional<std::uint32_t> partner, before;
    bool second = false, blind = false, levels = false, timing = false;

    explicit Held(const HostFilter& f) {
        if (!f.filter())
            return;
        const auto bank = f.bank();
        for (const auto& s : bank->slots) {
            const auto* c = s.list ? s.list->front().filter.get() : s.filter.get();
            filters[s.letter] = {c ? c->paths[0].impulse.back() : 1.f, c == nullptr, s.reference,
                                 s.name, s.offset_db};
        }
        const auto& head = f.comparison();
        playing = f.slot().letter;
        if (f.partner())
            partner = f.partner()->letter;
        before = head.before;
        now = head.now;
        second = f.plays_second();
        blind = f.blind().has_value();
        // A blind comparison matches both, and Reveal gives them back.
        levels = blind ? f.blind()->match_levels : head.match_levels;
        timing = blind ? f.blind()->match_timing : head.match_timing;
    }
    bool version(std::uint32_t which) const {
        return before && (which == *before || which == now);
    }
    bool compares_versions() const {
        return version(playing) && partner && version(*partner);
    }
    // The letter shown, and which the host's Filter Slot has.
    std::uint32_t shown(std::uint32_t which) const {
        return version(which) ? *before : which;
    }
    bool holds_none() const {
        return std::ranges::any_of(filters, [](const auto& f) { return f.second.none; });
    }
    std::string text() const {
        std::string s = "   ";
        for (const auto& [which, one] : filters)
            s += " " + letter(which) +
                 (which == playing   ? "*"
                  : partner == which ? "+"
                                     : "") +
                 "[" + (one.none ? "none" : std::to_string(one.gain)) +
                 (one.reference ? " marked" : "") + "]";
        if (before)
            s += " before " + letter(*before) + ", now " + letter(now);
        return s + (second ? ", second side" : "") + (blind ? ", blind" : "") + "\n";
    }
};

// Every filter but `except` is still held, as it was, and there is no other.
void kept(const Held& a, const Held& b, const Letters& except = {}, bool offsets = true) {
    for (const auto& [which, one] : a.filters) {
        if (except.contains(which))
            continue;
        require(b.filters.contains(which), letter(which) + " is gone");
        const auto& other = b.filters.at(which);
        require(one.gain == other.gain && one.none == other.none, letter(which) + " is another");
        require(one.reference == other.reference, letter(which) + "'s mark");
        require(!offsets || std::abs(one.offset_db - other.offset_db) < 1e-6,
                letter(which) + "'s level");
    }
    for (const auto& [which, one] : b.filters)
        require(except.contains(which) || a.filters.contains(which), letter(which) + " came");
}
void same_view(const Held& a, const Held& b) {
    require(a.playing == b.playing && a.partner == b.partner, "others are compared");
    require(a.second == b.second, "the sides changed");
    require(a.before == b.before && (!a.before || a.now == b.now), "the versions changed");
    require(a.levels == b.levels && a.timing == b.timing, "what is matched changed");
}

struct Model {
    Window w;
    std::mt19937 random;
    std::string steps;
    unsigned made_so_far = 0;
    bool changes_loudness; // Not where a seed was chosen for the steps it makes.

    Model(std::uint32_t seed, int rate, bool loudness)
        : w({}, {rate, 2, 2}), random(seed), changes_loudness(loudness) {}
    // Not a distribution, whose choices the standard leaves to the library.
    std::uint32_t one_of(std::size_t count) {
        return static_cast<std::uint32_t>(random() % count);
    }
    bool sometimes() {
        return one_of(4) == 0;
    }
    bool protected_now() {
        return w.filter().outputs().never_unfiltered.value_or(false);
    }
    void settle() {
        w.settled();
        const int pause = w.host.sample_rate / 9600; // Past the half second before a round.
        for (int i = 0; w.filter().blind() && i < pause; ++i)
            w.settled();
        const HostInstance::Locked lock(w.core);
    }

    // What is held, heard, saved and shown agrees.
    void agree() {
        settle();
        const auto& f = w.filter();
        const Held h(f);
        steps += h.text();
        const auto report = w.report();
        require(decode_report(encode_report(report)) == report, "the report as bytes");
        if (h.filters.empty())
            return;
        require(h.filters.contains(h.playing) && h.partner.has_value() == (h.filters.size() > 1),
                "who plays, and beside what");
        require(std::ranges::count_if(h.filters, [](const auto& x) { return x.second.reference; }) <
                    2,
                "two marks");
        require(w.playing().playing_slot() == f.playing_number(), "the processor plays another");
        heard(h);
        saved();
        if (h.partner)
            window(h, report);
    }
    void heard(const Held& h) {
        const auto& f = w.filter();
        const auto levels = f.levels(w.settings, w.host.inputs);
        std::optional<double> first;
        for (const auto& one : levels)
            if (f.comparison().match_levels && one.level_db && one.total_db()) {
                const double as_loud = *one.level_db + *one.total_db();
                require(std::abs(as_loud - first.value_or(as_loud)) < 1e-6, "not matched");
                first = as_loud;
            }
        const auto& plays = h.filters.at(h.playing);
        if (plays.none && protected_now())
            require(w.heard() == 0, "unfiltered sound plays");
        else
            is(w.heard(), gain_heard() * std::pow(10, *levels[0].total_db() / 20), "heard");
    }
    double gain_heard() {
        return w.filter().filter()->paths[0].impulse.back();
    }
    void saved() {
        const auto bytes = encode_host_state(w.filter().snapshot(w.settings, 2).view());
        Window again(w.settings, w.host);
        again.load(decode_host_state(bytes), Kind::session);
        // A blind comparison matches levels that the project does not.
        if (w.heard() != 0 && !w.filter().blind())
            is(again.settled(), w.heard(), "a project opened again");
        const auto opened = again.filter().snapshot(again.settings, 2);
        // Delays among versions are worked out again without the other one.
        require(w.filter().comparison().before || encode_host_state(opened.view()) == bytes,
                "a project opened and saved again");
    }
    void window(const Held& h, const HostReport& report) {
        const auto& c = report.comparison;
        for (const auto& [which, one] : h.filters) {
            const auto& label = report.slot_labels[h.shown(which)];
            const bool hidden = h.blind && (which == h.playing || which == h.partner ||
                                            (h.version(which) && h.version(h.playing)));
            require(says_blind(label) == hidden, "in a blind comparison or not: " + label);
        }
        if (h.blind)
            return;
        const auto& plays = c.sides[h.second ? 1 : 0];
        require(plays.plays && plays.letter == h.playing, "the side that plays");
        require(c.others.size() + 2 == h.filters.size(), "the others shown");
        require(!plays.reference || c.reference_refused.empty(), "a mark that cannot be cleared");
        const auto items = view::comparison_items(report, true);
        require(items.size() <= 16, "more than the Linux window sends");
        for (const auto& item : items)
            if (item.does != view::ComparisonItem::Does::choose_file) {
                const auto done = edited(w.filter(), item.edit, w.settings, w.host.inputs);
                require(item.enabled ? done.refused.empty() : !done.refused.empty() || !done.state,
                        item.title + (item.enabled ? " is refused" : " is dimmed, and works"));
            }
    }

    // A filter file: plain, a crossover, a list, or a preset with a name.
    HostState file(float& gain, bool& crossover, bool settings) {
        // Never as loud as another, and none near the limit of what is measured.
        gain = .9f * std::pow(10.f, -static_cast<float>(made_so_far++ % 60) / 40);
        const auto kind = one_of(8);
        crossover = kind == 0;
        HostState s;
        if (kind == 1 || kind == 4)
            s.list = list_slot(A, gain).list;
        else if (kind == 2)
            s = state(alone(slot(one_of(max_bank_slots), made(gain, w.host.sample_rate, false))));
        else
            s = state(made(gain, w.host.sample_rate, crossover), kind == 3 ? "Night" : "");
        if (settings)
            s.settings = with_gain(-static_cast<double>(one_of(6)));
        return s;
    }
    HostRequest request(const std::string& path) {
        HostRequest r;
        r.kind = Kind::chosen_file;
        r.source = HostFilterSource::file;
        r.path = path;
        r.changed = noon + 60 * made_so_far;
        return r;
    }
    // Whether it was accepted. A file is refused only for a reason a user can
    // see, and then nothing changes.
    bool load(HostState s, const HostRequest& r, bool may_be_refused) {
        const Held was(w.filter());
        try {
            const auto change = w.load(std::move(s), r);
            if (change.settings)
                w.give(*change.settings);
            return true;
        } catch (const std::exception& e) {
            w.core.refuse(false);
            require(may_be_refused, std::string("a file is refused: ") + e.what());
        }
        agree();
        const Held is_now(w.filter());
        kept(was, is_now);
        same_view(was, is_now);
        return false;
    }
    void choose() {
        const Held a(w.filter());
        float gain = 0;
        bool crossover = false;
        auto s = file(gain, crossover, sometimes());
        const auto r = request("/music/" + std::to_string(made_so_far) + ".cfg");
        steps += "choose " + std::to_string(gain) + (crossover ? ", a crossover\n" : "\n");
        if (!load(std::move(s), r, crossover && a.holds_none()))
            return;
        agree();
        replaced(a, gain);
    }
    // The file takes the place of the one that plays, or of both versions.
    void replaced(const Held& a, float gain) {
        const Held b(w.filter());
        require(b.filters.at(b.playing).gain == gain, "the file does not play");
        if (a.filters.size() < 2 || (a.compares_versions() && a.filters.size() == 2)) {
            require(b.filters.size() == 1, "one is left over");
            return;
        }
        Letters place{a.playing};
        if (a.version(a.playing))
            place = {*a.before, a.now};
        kept(a, b, place);
        require(b.playing == a.shown(a.playing), "it is in another slot");
        require(b.levels == a.levels && b.timing == a.timing, "what is matched changed");
        require(b.second == a.second, "the sides changed");
        require(a.compares_versions() || b.partner == a.partner, "it is beside another");
    }
    void add() {
        const Held a(w.filter());
        float gain = 0;
        bool crossover = false;
        auto s = file(gain, crossover, sometimes());
        auto r = request("/music/" + std::to_string(made_so_far) + ".cfg");
        r.beside = true;
        steps += "add " + std::to_string(gain) + (crossover ? ", a crossover\n" : "\n");
        const bool no_room = a.before || a.filters.size() == max_bank_slots;
        if (!load(std::move(s), r, no_room || (crossover && a.holds_none())))
            return;
        require(!no_room, "one too many");
        agree();
        const Held b(w.filter());
        if (a.filters.empty())
            return;
        std::uint32_t free = 0;
        while (a.filters.contains(free))
            ++free;
        kept(a, b, {free});
        require(b.playing == a.playing && b.partner == free && b.filters.at(free).gain == gain,
                "it is not compared");
        require(a.partner ? b.second == a.second : b.levels, "the sides, or not matched");
    }
    // Saved again in its editor, for Auto-Reload.
    void save_again() {
        const Held a(w.filter());
        const auto from = w.filter().version_now();
        if (a.filters.empty() || from.source != HostFilterSource::file)
            return;
        float gain = 0;
        bool crossover = false;
        const bool settings = sometimes();
        auto s = file(gain, crossover, settings);
        auto r = request(from.path);
        r.reloaded = r.followed = true;
        steps += "saved again: " + std::to_string(gain) + (settings ? ", with its Gain\n" : "\n");
        if (!load(std::move(s), r, crossover && a.holds_none()))
            return;
        agree();
        const Held b(w.filter());
        if (settings || !b.version(b.playing)) {
            replaced(a, gain);
            return;
        }
        kept(a, b, {b.now});
        require(b.filters.at(b.now).gain == gain, "the version now");
        require(b.partner && b.version(*b.partner), "the two are not compared");
        require(b.playing == (a.version(a.playing) ? a.playing : b.now), "another version plays");
    }
    void host_chooses() {
        const Held a(w.filter());
        const auto number = one_of(max_bank_slots);
        const bool running = !sometimes();
        steps += "the host" + std::string(running ? "" : ", stopped,") + " chooses " +
                 letter(number) + "\n";
        if (running) {
            w.core.host_slot(w.playing(), number);
        } else {
            w.core.stop(true);
            w.core.ask_slot(number);
            {
                const HostInstance::Locked lock(w.core);
            }
            w.start(w.host);
        }
        agree();
        const Held b(w.filter());
        kept(a, b);
        if (a.blind || !a.partner)
            return;
        const auto found = std::ranges::find_if(
            a.filters, [&](const auto& x) { return a.shown(x.first) == number; });
        const bool may = found != a.filters.end() && w.filter().unsuited(found->first).empty() &&
                         !(found->second.none && protected_now());
        const bool moves = may && a.shown(a.playing) != number;
        require(b.shown(b.playing) == (may ? number : a.shown(a.playing)), "it plays another");
        require(b.partner == (moves ? a.playing : a.partner), "it is beside another");
        require((b.second != a.second) == moves, "the sides");
    }
    // One of what the window offers now.
    void edit() {
        const auto report = w.report();
        const auto& c = report.comparison;
        std::vector<ComparisonEdit> offered;
        for (const auto& item : view::comparison_items(report, true))
            if (item.enabled && item.does != view::ComparisonItem::Does::choose_file)
                offered.push_back(item.edit);
        const auto offer = [&](Do kind, std::uint64_t which = 0, bool on = false) {
            offered.push_back({kind, static_cast<std::uint32_t>(which), on, {}, c.filters});
        };
        const auto shown = view::comparison_content(report, std::nullopt, w.host.sample_rate);
        const std::size_t idle = c.sides[0].plays ? 1 : 0;
        if (c.active && shown.sides[idle].enabled)
            offer(Do::play, c.blind ? idle : c.sides[idle].letter);
        if (c.blind) {
            offer(Do::blind_no_preference);
            offer(Do::blind_reveal);
        } else if (c.active) {
            offer(Do::match_levels, 0, !c.match_levels);
            offer(Do::match_timing, 0, !c.match_timing);
            if (shown.start.enabled)
                offer(Do::blind_start, 0, true);
            for (std::size_t i = 0; c.versions && i < 2; ++i)
                if (shown.keep[i].enabled)
                    offered.push_back(shown.keeping(i));
        }
        if (!offered.empty())
            does(offered[one_of(offered.size())]);
    }
    void does(const ComparisonEdit& e) {
        const Held a(w.filter());
        steps += "edit " + std::to_string(static_cast<int>(e.kind)) + " of " + letter(e.letter) +
                 (e.on ? ", on\n" : "\n");
        const auto done = w.core.edit_comparison(e, w.settings, false, w.host);
        require(done.refused.empty(), "refused: " + detail::advice_line(done.refused));
        if (done.installed && done.installed->change.settings)
            w.give(*done.installed->change.settings);
        agree();
        const Held b(w.filter());
        const auto left = [&] { // The filters that an edit of one leaves alone.
            return a.version(e.letter) ? Letters{*a.before, a.now} : Letters{e.letter};
        };
        switch (e.kind) {
        case Do::play:
        case Do::compare:
            kept(a, b);
            if (!a.blind)
                require(e.kind == Do::play ? b.playing == e.letter && b.partner == a.playing
                                           : b.playing == a.playing && b.partner == e.letter,
                        "it is not compared");
            break;
        case Do::remove:
            // Those left may take over what they were matched by.
            if (b.filters.size() + 1 < a.filters.size()) { // No filter alone is none.
                require(b.filters.empty() && a.filters.size() == 2 && a.holds_none(),
                        "one was to go");
            } else if (b.filters.size() == 1) { // One alone is not marked.
                const auto& [which, one] = *b.filters.begin();
                const auto stays = a.playing == e.letter ? *a.partner : a.playing;
                require(one.gain == a.filters.at(stays).gain, "the other was to stay");
            } else {
                kept(a, b, left(), false);
                require(b.filters.size() + 1 == a.filters.size(), "one was to go");
            }
            if (one_of(2)) {
                const auto was = w.report().comparison;
                steps += "Put Back " + was.put_back + "\n";
                w.does(Do::put_back);
                w.give(settings_before);
                agree();
                kept(a, Held(w.filter()));
            }
            break;
        case Do::rename:
        case Do::reference:
            for (const auto& [which, one] : b.filters)
                require(a.filters.at(which).gain == one.gain, "a filter changed");
            same_view(a, b);
            break;
        case Do::match_levels:
        case Do::match_timing:
        case Do::blind_start:
        case Do::blind_reveal:
        case Do::blind_no_preference:
            kept(a, b);
            require(a.before == b.before &&
                        (b.blind || !a.blind || a.second == b.second || a.playing == b.playing),
                    "the filters compared");
            break;
        default: // No filter, Put Back and Clear Matching: agree() has it all.
            break;
        }
    }
    HostSettings settings_before;

    // What the host does to a project: it gives back what it saved now, or before.
    std::vector<std::pair<std::vector<std::byte>, HostSettings>> projects;
    void restore() {
        if (!w.filter().filter())
            return;
        const Held a(w.filter());
        projects.emplace_back(encode_host_state(w.filter().snapshot(w.settings, 2).view()),
                              w.settings);
        const bool older = one_of(2) != 0;
        const auto& [bytes, settings] = older ? projects[one_of(projects.size())] : projects.back();
        steps += older ? "an undo\n" : "restored as it is\n";
        auto s = decode_host_state(bytes);
        s.settings = settings; // As VST3 and the Audio Unit save them.
        w.load(std::move(s), Kind::restore);
        w.give(settings);
        agree();
        if (older)
            return;
        const Held b(w.filter());
        kept(a, b);
        same_view(a, b);
    }
    void protect() {
        const Held a(w.filter());
        const bool on = !protected_now();
        steps += on ? "never play unfiltered sound\n" : "unfiltered sound may play\n";
        require(w.core.set_never_unfiltered(on).empty(), "the box is refused");
        agree();
        const Held b(w.filter());
        kept(a, b);
        same_view(a, b);
    }
    // EDGE-14: as the window does it, Gain with it. No filter that is held changes.
    void match_loudness() {
        if (!w.filter().filter())
            return;
        const Held a(w.filter());
        const bool on = !w.settings.match_loudness;
        steps += on ? "match loudness\n" : "loudness as the filters have it\n";
        const double was = w.heard();
        w.give(with_match_loudness(w.settings, w.report().reverb.match_gain, on));
        agree();
        const Held b(w.filter());
        kept(a, b);
        same_view(a, b);
        // Cleared, what it did moves into Gain; Manual then turns down where
        // that is past Gain's range, and in a blind comparison.
        if (was == 0)
            require(w.heard() == 0, "silence is louder");
        else if (!on && !a.blind)
            is(w.heard(), was, "Match loudness cleared");
        else if (!on)
            require(w.heard() <= was * 1.001, "louder in a blind comparison");
    }
    void step() {
        settings_before = w.settings;
        switch (one_of(changes_loudness ? 13 : 12)) {
        case 0:
            return choose();
        case 1:
        case 2:
            return add();
        case 3:
        case 4:
            return save_again();
        case 5:
        case 6:
            return host_chooses();
        case 7:
            return restore();
        case 8:
            return protect();
        case 12:
            return match_loudness();
        default:
            return edit();
        }
    }
};

void run(std::uint32_t seed, int rate, bool loudness = false) {
    Model m(seed, rate, loudness);
    try {
        for (int i = 0; i < 45; ++i)
            m.step();
    } catch (const std::exception& e) {
        throw std::runtime_error("seed " + std::to_string(seed) + " at " + std::to_string(rate) +
                                 " Hz: " + e.what() + ", after\n" + m.steps);
    }
}
void at_48_khz() {
    for (const std::uint32_t seed : {1U, 3U, 121U})
        run(seed, 48000);
}
// Where a list plays its second entry.
void at_96_khz() {
    for (const std::uint32_t seed : {4U, 38U, 304U})
        run(seed, 96000);
}
void match_loudness_changes() {
    // Each clears it among several filters, or saves versions matched with it.
    for (const std::uint32_t seed : {1U, 4U, 26U})
        run(seed, 48000, true);
}
} // namespace
int main(int argc, char** argv) {
    const auto failed =
        convolver::test::run_selected({{"at_48_khz", at_48_khz},
                                       {"at_96_khz", at_96_khz},
                                       {"match_loudness_changes", match_loudness_changes}},
                                      argc, argv);
    if (failed)
        return 1;
    std::cout << "comparison model passed\n";
}
