// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-20: an aligned copy of a .cfg. What is written plays as Speakers'
// trims, delays and polarities did, nothing that exists is changed, and an
// instance that takes the copy puts those settings back to neutral without
// ever playing them twice, louder than before, or beside the filter they were
// for.
#include "advice.hpp"
#include "aligned_copy.hpp"
#include "audio_thread_allocation.hpp"
#include "cases.hpp"
#include "chosen_file.hpp"
#include "config_parse.hpp"
#include "convolver/host.hpp"
#include "convolver/io.hpp"
#include "host_instance.hpp"
#include "require.hpp"
#include "temp_path.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace convolver;
namespace {
using ::convolver::test::require;
using Outputs = std::vector<HostOutputSettings>;
constexpr int rate = 48000;
const HostLayout stereo{rate, 2, 2};

bool has(const std::string& text, std::string_view part) {
    return text.find(part) != std::string::npos;
}
void require_text(const std::string& text, std::string_view part) {
    require(has(text, part), "missing \"" + std::string(part) + "\" in: " + text);
}
void require_refused(const Advice& a, std::string_view part) {
    require(!a.empty(), "not refused: " + std::string(part));
    require_text(detail::advice_line(a), part);
}
std::string contents(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}
void write(const fs::path& path, std::string_view text) {
    std::ofstream(path, std::ios::binary) << text;
}

// Only the numbers that must change do, whatever surrounds them.
void only_its_numbers_change() {
    const std::string text = "\xef\xbb\xbf// Main \xe2\x80\x9cpair\xe2\x80\x9d 0.5\r\n"
                             "48000 2 3 0\t// header\r\n"
                             "0 0\r\n"
                             "\r\n"
                             "0  1.5\t0 // ms\r\n"
                             "left ir.wav\r\n"
                             "0 // 1\r\n"
                             "0.0\r\n"
                             "  0.5 1.0   -2.25 // out 0 1 2\r\n"
                             "right.wav\n"
                             "1\n"
                             "1.0\n"
                             "-0 -1.5 2.0";
    const std::vector<HostOutputPlay> plays{{.5, 0}, {-1, 48}, {1, 0}};
    const std::string expected = "\xef\xbb\xbf// Main \xe2\x80\x9cpair\xe2\x80\x9d 0.5\r\n"
                                 "48000 2 3 0\t// header\r\n"
                                 "0 0\r\n"
                                 "\r\n"
                                 "0  2.5\t0 // ms\r\n"
                                 "left ir.wav\r\n"
                                 "0 // 1\r\n"
                                 "0.0\r\n"
                                 "  0.25 -1   -2.25 // out 0 1 2\r\n"
                                 "right.wav\n"
                                 "1\n"
                                 "1.0\n"
                                 "-0.5 1.5 2.0";
    const auto written = aligned_text(text, "main.cfg", plays);
    require(written == expected, "the copy: " + written);
    require(aligned_text(text, "main.cfg", {}) == text, "nothing set changes nothing");
    try {
        aligned_text("a.cfg\nb.cfg\n", "list.txt", plays);
        require(false, "a list was copied");
    } catch (const std::exception& e) {
        require_refused(detail::advice_of(e), "is a configuration list");
    }
}

double worst_gain = 0; // Relative to the gain wanted.
// Every rate, output and setting: the delay to the frame, the gain as close
// as the numbers allow.
void every_setting_reads_back() {
    std::mt19937 random(20);
    std::uniform_real_distribution<double> trim(-24, 0), delay(0, 50), gain(.05, 1);
    for (const int at : {44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000})
        for (int turn = 0; turn < 40; ++turn) {
            constexpr std::size_t channels = 64;
            std::string text = std::to_string(at) + " 2 64 0\n0 0\n", routes;
            HostOutputs outputs;
            outputs.settings.emplace(channels);
            for (std::size_t c = 0; c < channels; ++c) {
                text += std::to_string(turn % 2 ? delay(random) : 0) + ' ';
                if (c % 3 == 0)
                    routes += '-';
                routes += std::to_string(static_cast<double>(c) + (c % 4 ? gain(random) : 0));
                routes += ' ';
                auto& s = (*outputs.settings)[c];
                s.trim_db = turn % 5 ? trim(random) : -.05;
                s.delay_ms = delay(random);
                s.inverted = c % 2 != 0;
                s.muted = c % 7 == 0;
            }
            text += "\nx.wav\n0\n0\n" + routes + "\n";
            const auto read = [&](const std::string& t) {
                auto c = detail::configuration_graph(
                    detail::parse_configuration_text(t, "x.cfg").configuration);
                c.paths[0].impulse = {1};
                return c;
            };
            const auto original = read(text);
            const auto plays = alignment_of(outputs, channels, at);
            const auto copy = read(aligned_text(text, "x.cfg", plays));
            require(is_aligned_copy(copy, original, plays), "a copy that does not read back");
            require(!is_aligned_copy(original, original, plays), "the original is no copy");
            for (std::size_t r = 0; r < channels; ++r) {
                const auto& route = original.paths[0].outputs[r];
                const double wanted = route.gain * plays[route.channel].gain;
                worst_gain =
                    std::max(worst_gain, std::abs(copy.paths[0].outputs[r].gain / wanted - 1));
            }
        }
    require(worst_gain <= 1e-3, "a gain further off than a copy may hold");
    // A gain that would be written as the channel's number alone, full level.
    std::vector<HostOutputPlay> quiet(64, {.06, 0});
    std::string delays;
    for (std::size_t c = 0; c < quiet.size(); ++c)
        delays += "0 ";
    const auto refused = test::rejects(
        [&] {
            aligned_text("48000 1 64 0\n0\n" + delays + "\nx.wav\n0\n0\n63.001\n", "x.cfg", quiet);
        },
        "a number too rough was written");
    require(refused.find("the trim of Out 64") != std::string::npos,
            "a number too rough was refused for another reason: " + refused);
}

// A folder with a stereo .cfg whose routes cross, and what reads it.
struct Folder {
    fs::path path = test::create_temp_folder("convolver-aligned");
    Folder() {
        for (const auto& [name, tap] :
             {std::pair{"left.wav", 3}, {"right.wav", 7}, {"long.wav", 4000}}) {
            AudioWriter writer(path / name, {rate, 1}, {Container::wav, SampleType::float32});
            std::vector<float> data(static_cast<std::size_t>(tap) + 60);
            data[0] = .5f;
            data[static_cast<std::size_t>(tap)] = -.25f;
            writer.write(data);
            writer.close();
        }
        write(path / "main.cfg", "48000 2 2 0 // mine\n0 0\n0 1\nleft.wav\n0\n0.0\n0.0 1.5\n"
                                 "right.wav\n0\n1.0\n1.0\n");
    }
    ~Folder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;
    std::string at(const std::string& name) const {
        return detail::utf8_string(path / name);
    }
};
Outputs aligned() {
    return {{"Left", -6, .5, true, false}, {"", -3, 0, false, false}};
}

// An instance driven as VST3 and the Audio Unit drive one.
struct Instance {
    HostInstance core{16, "Test #1"};
    HostSettings settings{};
    bool bypassed = false;
    explicit Instance(GainMode mode = GainMode::set, double gain_db = 0) {
        settings.latency = 0;
        settings.gain_mode = mode;
        settings.gain_db = gain_db;
    }
    void start() {
        require(core.start(stereo, 1024, settings, bypassed), "the instance did not start");
        core.host()->set_bypass(bypassed);
    }
    // Why it was refused. `preset`: what a preset adds to the file's filter.
    Advice choose(const std::string& path, bool beside = false, bool knows_settings = true,
                  const std::function<void(HostState&)>& preset = {}, bool reloaded = false) {
        auto chosen = read_chosen_request(path, {}, detail::libsndfile_files());
        require(chosen.state.has_value(),
                "not read: " + detail::advice_line(chosen.failure.message));
        if (preset)
            preset(*chosen.state);
        chosen.request.beside = beside;
        chosen.request.reloaded = reloaded;
        const HostInstance::LoudFile loud{[this] { return settings; },
                                          [this] { settings.gain_mode = GainMode::estimate; },
                                          bypassed};
        HostInstance::Restart restart;
        restart.max_frames = 1024;
        try {
            const auto done = knows_settings
                                  ? core.install(
                                        std::move(*chosen.state), chosen.request, stereo, restart,
                                        [&](auto next, const auto&) noexcept {
                                            core.playing.offer(std::move(next));
                                        },
                                        loud)
                                  : core.install(std::move(*chosen.state), chosen.request, stereo);
            if (done.change.settings)
                settings = *done.change.settings;
            core.log_accepted(done, stereo, HostRequestKind::chosen_file, settings, bypassed);
            return {};
        } catch (const std::invalid_argument&) {
            const auto why = core.filter.rejection();
            require(why.has_value(), "refused without a reason");
            return why->message;
        }
    }
    void align() {
        require(core.set_outputs(aligned()).empty(), "settings refused");
    }
    Advice save(const std::string& path) {
        AlignedCopySource source;
        if (auto why = aligned_copy_source(core.filter, 2, source); !why.empty())
            return why;
        return save_aligned_copy(source, path, detail::libsndfile_files());
    }
    std::string log() {
        std::string all;
        for (const auto& [line, problem] : core.lines.take())
            all += line + "\n";
        return all;
    }
};
using Sound = std::vector<std::vector<float>>;
Sound noise(std::size_t frames, unsigned seed = 1) {
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> sample(-.5f, .5f);
    Sound v(2, std::vector<float>(frames));
    for (auto& channel : v)
        for (auto& x : channel)
            x = sample(random);
    return v;
}
// From `begin`, in callbacks of `callback` frames.
Sound play(Instance& i, const Sound& input, std::size_t callback, std::size_t begin = 0,
           std::size_t end = std::string::npos) {
    end = std::min(end, input[0].size());
    Sound output(2, std::vector<float>(end - begin));
    for (auto at = begin; at < end;) {
        const auto n = std::min(callback, end - at);
        const std::vector<const float*> in{input[0].data() + at, input[1].data() + at};
        const std::vector<float*> out{output[0].data() + (at - begin),
                                      output[1].data() + (at - begin)};
        auto* const host = i.core.host();
        host->set_gain_mode(i.settings.gain_mode);
        host->set_gain_db(i.settings.gain_db);
        host->set_mix(i.settings.mix);
        host->set_width(i.settings.width);
        audio_thread = true;
        const bool ok = host->process(in, out, n);
        audio_thread = false;
        require(ok, "a callback was refused");
        at += n;
    }
    return output;
}

void what_can_be_saved(const Folder& f) {
    const auto original = contents(f.path / "main.cfg");
    Instance i;
    i.start();
    require_refused(i.save(""), "No filter is loaded");
    require(i.choose(f.at("left.wav")).empty(), "a sound file refused");
    i.align();
    require_refused(i.save(""), "“left.wav” is not a .cfg");
    // EDGE-19: read from two files, as a .cfg and its IR are, but no .cfg.
    for (const auto* side : {"Side L.wav", "Side R.wav"})
        fs::copy_file(f.path / "left.wav", f.path / side);
    require(i.choose(f.at("Side L.wav") + " + Side R.wav").empty(), "a pair refused");
    require_refused(i.save(""), "“Side (L + R).wav” is not a .cfg");
    fs::create_directories(f.path / "folder");
    for (const auto* name : {"main.cfg", "left.wav", "right.wav"})
        fs::copy_file(f.path / name, f.path / "folder" / name);
    require(i.choose(f.at("folder")).empty(), "a folder refused");
    require_refused(i.save(""), "“folder” is not a .cfg");
    require(i.choose(f.at("main.cfg")).empty(), "the .cfg refused");
    require(i.core.set_outputs({}).empty(), "settings refused");
    require_refused(i.save(""), "no trim, delay or inverted polarity");
    // A mute alone is no alignment, and a copy never holds one.
    require(i.core.set_outputs({{"", 0, 0, false, true}}).empty(), "a mute refused");
    require_refused(i.save(""), "no trim, delay or inverted polarity");
    require(i.core.set_outputs({{}, {}, {"", -3, 0, false, false}}).empty(), "a trim refused");
    require_refused(i.save(""), "outputs that this filter does not have");
    i.align();
    require(i.save("").empty() && !fs::exists(f.path / "main aligned.cfg"),
            "a check writes nothing");
    require_refused(i.save(f.at("main.cfg")), "already exists");
    write(f.path / "taken.cfg", "mine");
    require_refused(i.save(f.at("taken.cfg")), "already exists");
    require(contents(f.path / "taken.cfg") == "mine" && contents(f.path / "main.cfg") == original,
            "a file that exists was changed");
    const Folder elsewhere;
    require_refused(i.save(elsewhere.at("copy.cfg")), "same folder as “main.cfg”");
    require(!fs::exists(elsewhere.path / "copy.cfg"), "a copy that cannot find its files");
    const auto saved = i.save(named_cfg(f.at("main aligned")));
    require(saved.empty(), "not saved: " + detail::advice_line(saved));
    require(contents(f.path / "main.cfg") == original, "the original was changed");
    require_text(contents(f.path / "main aligned.cfg"), "48000 2 2 0 // mine\n0 0\n0.5 1\n");
    require(aligned_copy_path(f.at("main.cfg")) == f.at("main aligned 2.cfg") &&
                aligned_copy_path(f.at("main aligned.cfg")) == f.at("main aligned 2.cfg") &&
                aligned_copy_path(f.at("other.cfg")) == f.at("other aligned.cfg") &&
                aligned_copy_path(f.at("two 2.cfg")) == f.at("two 2 aligned.cfg"),
            "the name offered");
    // The original changed on disk: the copy would be of another filter.
    write(f.path / "other.cfg", original);
    require(i.choose(f.at("other.cfg")).empty(), "another refused");
    write(f.path / "other.cfg", "48000 2 2 0\n0 0\n0 0\nleft.wav\n0\n0.0\n0.0 1.5\n");
    require_refused(i.save(f.at("late.cfg")), "“other.cfg” has changed since it was loaded");
    fs::remove(f.path / "other.cfg");
    require(!i.save(f.at("late.cfg")).empty() && !fs::exists(f.path / "late.cfg"),
            "a copy of a file that has gone");
}

// The copy, chosen: the settings go back to neutral, the gain that played
// stays, and what is heard is what was heard.
void takes_over(const Folder& f) {
    const auto input = noise(24000);
    for (const auto mode : {GainMode::set, GainMode::estimate, GainMode::no_clipping}) {
        Instance i(mode, -4);
        i.start();
        require(i.choose(f.at("main.cfg")).empty(), "the .cfg refused");
        auto mine = aligned();
        mine[1].muted = true;
        require(i.core.set_outputs(mine).empty() && i.core.set_never_unfiltered(true).empty(),
                "settings refused");
        const auto level =
            i.core.filter.levels(i.settings, 2)[0].total_db().value(); // Found for the original.
        // Muted for the test of what stays; heard for the test of the sound.
        i.align();
        const auto before = play(i, input, 512);
        require(i.core.set_outputs(mine).empty(), "a mute refused");
        i.log();
        require(i.choose(f.at("main aligned.cfg")).empty(), "the copy refused");
        const auto& o = i.core.filter.outputs();
        const Outputs neutral{{"Left", 0, 0, false, false}, {"", 0, 0, false, true}};
        require(o.settings == neutral && o.never_unfiltered == true,
                "names, mutes and the protection stay, and the rest is neutral");
        require(i.settings.gain_mode == GainMode::set && i.settings.gain_db == level,
                "Manual, at the gain that played");
        const auto note = i.core.filter.outputs_note(), log = i.log();
        require_text(note, "The alignment is now in “main aligned.cfg”");
        require(has(note, "Gain is Manual at") == (mode != GainMode::set), "the gain's note");
        require_text(log, "The alignment is now in “main aligned.cfg”");
        require_text(log, "Settings now: ");
        // A saved project says that the settings are neutral.
        const auto state = i.core.filter.snapshot();
        require(state.view().outputs != nullptr, "neutral settings are not recorded");
        require(i.core.set_outputs({{"Left", 0, 0, false, false}, {}}).empty(), "unmute");
        play(i, input, 512);
        const auto after = play(i, input, 512);
        const auto again = play(i, input, 512); // The same input, warmed alike.
        double worst = 0;
        i.core.stop(true);
        Instance first(mode, -4); // The same call count, never changed.
        first.start();
        require(first.choose(f.at("main.cfg")).empty(), "the .cfg refused");
        first.align();
        for (int n = 0; n < 2; ++n)
            play(first, input, 512);
        const auto unchanged = play(first, input, 512);
        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t t = 0; t < again[c].size(); ++t)
                worst = std::max(worst, std::abs(double(again[c][t]) - unchanged[c][t]));
        require(worst < 2e-6,
                "the copy does not play as the settings did: " + std::to_string(worst));
        require(before[0].size() == after[0].size(), "both played");
        // The note goes with the next filter.
        i.start();
        require(i.choose(f.at("left.wav")).empty() &&
                    !has(i.core.filter.outputs_note(), "alignment is now"),
                "a note that outlives its filter");
        // Chosen where nothing is adjusted, the copy is a filter as any other.
        Instance plain(mode, -4);
        plain.start();
        require(plain.choose(f.at("main.cfg")).empty() &&
                    plain.choose(f.at("main aligned.cfg")).empty() &&
                    !plain.core.filter.accepted().aligned && plain.settings.gain_mode == mode &&
                    !plain.core.filter.outputs().settings,
                "an instance with no settings");
    }
}

// EDGE-14: the copy is no longer matched, so the match is in Gain, which says so.
void takes_over_a_match(const Folder& f) {
    write(f.path / "flat.cfg", "48000 2 2 0\n0 0\n0 0\nleft.wav\n0\n0.0\n0.0\n"
                               "right.wav\n0\n1.0\n1.0\n");
    for (const bool matched : {true, false}) {
        Instance i;
        i.settings.match_loudness = matched;
        i.start();
        require(i.choose(f.at("flat.cfg")).empty(), "the .cfg refused");
        const auto level = i.core.filter.levels(i.settings, 2)[0].total_db().value();
        require((level > .5) == matched, "the match before");
        i.align();
        const auto copy = matched ? "flat aligned.cfg" : "flat aligned 2.cfg";
        const auto saved = i.save(f.at(copy));
        require(saved.empty(), "not saved: " + detail::advice_line(saved));
        require(i.choose(f.at(copy)).empty(), "the copy refused");
        require(i.settings.gain_db == level &&
                    i.core.filter.levels(i.settings, 2)[0].total_db().value() == level,
                "the gain that played");
        require(has(i.core.filter.outputs_note(), "Match loudness does not act on this filter") ==
                    matched,
                "the match's note: " + i.core.filter.outputs_note());
    }
}

// Each frame of the change is the old filter fading out, silence, or the new
// one fading in: never both, never either louder than alone, and never the
// copy with the settings, whatever the callback.
void check_change(const std::vector<float>& heard, const std::vector<float>& old,
                  const std::vector<float>& next, std::size_t change) {
    const auto frames = heard.size();
    const auto same = [&](const std::vector<float>& s, std::size_t t) {
        return std::abs(heard[t] - s[t]) < 2e-6f;
    };
    auto fades = change;
    while (fades < frames && same(old, fades))
        ++fades;
    auto silent = fades;
    for (; silent < frames && heard[silent] != 0; ++silent)
        require(std::abs(heard[silent]) <= std::abs(old[silent]) + 2e-6f &&
                    heard[silent] * old[silent] >= 0,
                "the filter before fades out by a share of itself alone");
    auto starts = silent;
    while (starts < frames && heard[starts] == 0)
        ++starts;
    auto full = starts;
    for (; full < frames && !same(next, full); ++full)
        require(std::abs(heard[full]) <= std::abs(next[full]) + 2e-6f &&
                    heard[full] * next[full] >= 0,
                "the copy fades in by a share of itself alone");
    // 256 frames of fading and the longest wait (24 frames), a crossfade of
    // the delays, then 64 frames up.
    require(silent - fades <= 256 + 24 && starts - silent >= 256 - 24 && starts - silent < 600 &&
                full - starts <= 64,
            "the change took " + std::to_string(silent - fades) + ", " +
                std::to_string(starts - silent) + " and " + std::to_string(full - starts));
    for (auto t = full; t < frames; ++t)
        require(same(next, t), "not the copy alone at frame " + std::to_string(t));
}
void never_twice_or_together(const Folder& f) {
    constexpr std::size_t change = 6000, frames = 16000;
    const auto input = noise(frames, 2);
    const auto run = [&](std::size_t callback, bool copy, bool from_start, bool again = false) {
        Instance i(GainMode::set, 0);
        i.start();
        require(i.choose(f.at(from_start ? "main aligned.cfg" : "main.cfg")).empty(), "refused");
        if (!from_start)
            i.align();
        auto heard = play(i, input, callback, 0, change);
        if (copy)
            require(i.choose(f.at("main aligned.cfg")).empty(), "the copy refused");
        const auto add = [&](const Sound& more) {
            for (std::size_t c = 0; c < 2; ++c)
                heard[c].insert(heard[c].end(), more[c].begin(), more[c].end());
        };
        add(play(i, input, 10, change, change + 10));
        if (again) // Before the copy is heard: it follows the same filter.
            require(i.choose(f.at("main aligned.cfg")).empty() && !i.core.filter.accepted().aligned,
                    "the copy chosen again");
        add(play(i, input, callback, change + 10));
        return heard;
    };
    const auto old = run(512, false, false), next = run(512, false, true);
    const auto whole = run(512, true, false);
    for (const auto& changed : {whole, run(512, true, false, true)})
        for (std::size_t c = 0; c < 2; ++c)
            check_change(changed[c], old[c], next[c], change);
    for (const std::size_t callback : {1u, 37u, 256u, 1000u}) {
        const auto cut = run(callback, true, false);
        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t t = 0; t < frames; ++t)
                require(std::abs(cut[c][t] - whole[c][t]) < 2e-6f,
                        "callbacks of " + std::to_string(callback) + " differ at frame " +
                            std::to_string(t));
    }
}

// Until `end`, every frame is one of `sounds` or silence, but for the fades
// from one to the next: `most` frames of them.
void only_these(const std::vector<float>& heard, const std::vector<const float*>& sounds,
                std::size_t most, const std::string& when) {
    std::size_t others = 0;
    for (std::size_t t = 0; t < heard.size(); ++t)
        others += heard[t] != 0 && std::ranges::none_of(sounds, [&](const float* sound) {
                      return std::abs(heard[t] - sound[t]) < 2e-6f;
                  });
    require(others <= most, std::to_string(others) + " frames of another sound, " + when);
}
// What follows at once, at every moment of the change: until the next one is
// heard, the filter before plays with its settings or the copy without.
void interrupted(const Folder& f) {
    const auto input = noise(16000, 3);
    constexpr std::size_t change = 4000, end = 12600, longest_delay = 2400;
    const auto start = [&](Instance& i) {
        i.start();
        require(i.choose(f.at("main.cfg")).empty(), "refused");
        i.align();
    };
    const auto whole = [&](const char* name, bool align) {
        Instance i;
        i.start();
        require(i.choose(f.at(name)).empty(), "refused");
        if (align)
            i.align();
        return play(i, input, 512);
    };
    const auto before = whole("main.cfg", true), copy = whole("main aligned.cfg", false),
               other = whole("long.wav", false);
    auto later = copy; // With the longest delay on Out 1.
    std::ranges::rotate(later[0], later[0].end() - longest_delay);
    static std::function<void()> preparing;
    for (std::size_t at = 0; at < 3000; at += 48) {
        const auto when = std::to_string(at) + " frames later";
        for (const std::size_t takes : {0u, 480u}) {
            Instance i;
            start(i);
            play(i, input, 512, 0, change);
            require(i.choose(f.at("main aligned.cfg")).empty(), "the copy refused");
            auto heard = play(i, input, 48, change, change + at);
            const auto add = [&](std::size_t to) {
                const auto more = play(i, input, 48, change + heard[0].size(), to);
                for (std::size_t c = 0; c < 2; ++c)
                    heard[c].insert(heard[c].end(), more[c].begin(), more[c].end());
            };
            // Its own settings are known before it is prepared, which takes a while.
            if (takes) {
                preparing = [&] { add(change + at + takes); };
                preparing_filter_for_tests = [] { preparing(); };
            }
            const auto refused = i.choose(f.at("long.wav"));
            preparing_filter_for_tests = nullptr;
            require(refused.empty(), "another refused");
            add(end);
            for (std::size_t c = 0; c < 2; ++c) {
                only_these(
                    heard[c],
                    {before[c].data() + change, copy[c].data() + change, other[c].data() + change},
                    700, "another filter chosen " + when);
                // It waits for all it needs to hear while the copy plays, not silence.
                std::size_t silent = 0, longest = 0;
                for (const auto v : heard[c]) {
                    silent = v == 0 ? silent + 1 : 0;
                    longest = std::max(longest, silent);
                }
                require(longest < 600,
                        "silent for " + std::to_string(longest) + " frames, " + when);
            }
            heard = play(i, input, 512, end);
            for (std::size_t c = 0; c < 2; ++c)
                for (std::size_t t = 0; t < heard[c].size(); ++t)
                    require(std::abs(heard[c][t] - other[c][end + t]) < 2e-6f,
                            "another filter chosen " + when);
        }
        {
            Instance i;
            start(i);
            play(i, input, 512, 0, change);
            require(i.choose(f.at("main aligned.cfg")).empty(), "the copy refused");
            const auto first = play(i, input, 48, change, change + at);
            auto settings = *i.core.filter.outputs().settings;
            settings[0].delay_ms = 50;
            require(i.core.set_outputs(settings).empty(), "a delay refused");
            const auto then = play(i, input, 48, change + at, end + longest_delay);
            for (std::size_t c = 0; c < 2; ++c) {
                auto heard = first[c];
                heard.insert(heard.end(), then[c].begin(), then[c].end());
                only_these(
                    heard,
                    {before[c].data() + change, copy[c].data() + change, later[c].data() + change},
                    700, "a delay set " + when);
                require(std::abs(heard.back() - later[c][end + longest_delay - 1]) < 2e-6f,
                        "the delay does not play, set " + when);
            }
        }
        // A stop in the middle leaves nothing waiting.
        Instance i;
        start(i);
        play(i, input, 512, 0, change);
        require(i.choose(f.at("main aligned.cfg")).empty(), "the copy refused");
        play(i, input, 48, change, change + at);
        i.core.host()->reset();
        const auto first = play(i, input, 48, 0, 480);
        require(std::ranges::any_of(first[1], [](float v) { return std::abs(v) > .1f; }),
                "silent after a reset " + when);
    }
}

// Compared with another filter later, the copy is switched to as any is.
void compared(const Folder& f) {
    const auto input = noise(24000, 4);
    Instance plain;
    plain.start();
    require(plain.choose(f.at("main aligned.cfg")).empty(), "refused");
    play(plain, input, 512);
    const auto copy = play(plain, input, 512);
    // Also one added before the copy is heard.
    for (const bool at_once : {true, false}) {
        Instance i;
        i.start();
        require(i.choose(f.at("main.cfg")).empty(), "refused");
        i.align();
        play(i, input, 512);
        require(i.choose(f.at("main aligned.cfg")).empty(), "the copy refused");
        if (!at_once)
            play(i, input, 512);
        require(i.choose(f.at("left.wav"), true).empty(), "one to compare refused");
        play(i, input, 512);
        const auto heard = play(i, input, 512);
        require(!i.core.host()->waiting_frames(), "the copy still waits");
        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t t = 0; t < heard[c].size(); ++t)
                require(std::abs(heard[c][t] - copy[c][t]) < 2e-6f,
                        "the copy does not play beside one to compare");
        for (const unsigned letter : {1u, 0u, 1u, 0u}) {
            const auto done = i.core.edit_comparison(
                {ComparisonEdit::Kind::play, letter, false, {}, i.core.filter.filters_number()},
                i.settings, false, stereo);
            require(done.refused.empty(), "a switch refused");
            const auto after = play(i, input, 512);
            require(std::ranges::count(after[1], 0.f) < 10,
                    "a gap as the comparison switches to " + std::to_string(letter));
        }
    }
}

// Removing one of two filters leaves the other as it was, also where that one
// holds what is set in Speakers.
void kept_of_two(const Folder& f) {
    Instance i;
    i.start();
    require(i.choose(f.at("main.cfg")).empty() && i.choose(f.at("main aligned.cfg"), true).empty(),
            "refused");
    i.align();
    const auto input = noise(24000, 5);
    play(i, input, 512);
    for (const auto kind : {ComparisonEdit::Kind::play, ComparisonEdit::Kind::remove}) {
        const unsigned letter = kind == ComparisonEdit::Kind::play ? 1 : 0;
        require(i.core
                    .edit_comparison({kind, letter, false, {}, i.core.filter.filters_number()},
                                     i.settings, false, stereo)
                    .refused.empty(),
                "an edit refused");
        play(i, input, 512);
    }
    require(!i.core.filter.partner() && i.core.filter.outputs().settings == aligned(),
            "removing the other filter reset the speakers");
}

// A preset that mutes its filter comes and goes while the host plays no audio,
// so that the audio thread never sees what it set. While the next one is
// prepared that filter may be heard, and is silent.
void a_mute_not_seen(const Folder& f, std::size_t stopped) {
    static std::function<void()> preparing;
    const auto input = noise(24000, 6);
    Instance i;
    i.start();
    require(i.choose(f.at("left.wav")).empty(), "refused");
    i.align();
    play(i, input, 512);
    const auto preset = [&](const char* name, bool muted) {
        HostState state;
        state.configuration = load_configuration(f.path / name);
        state.outputs = {{"", 0, 0, false, muted}, {"", 0, 0, false, muted}};
        i.core.install(std::move(state), HostRequest{HostFilterSource::state, "", 9}, stereo);
    };
    if (stopped) {
        preset("right.wav", false);
        play(i, noise(stopped, 7), 16);
    }
    preset("main.cfg", true);
    Sound heard;
    preparing = [&] { heard = play(i, input, 512); };
    preparing_filter_for_tests = [] { preparing(); };
    preset("long.wav", false);
    preparing_filter_for_tests = nullptr;
    for (const auto& channel : heard)
        require(std::all_of(channel.begin() + 2000, channel.end(), [](float v) { return v == 0; }),
                "a muted filter is heard after a stop at " + std::to_string(stopped));
}

// The original itself, a list or preset that holds the copy, and a preset of
// it from the host.
void other_ways(const Folder& f) {
    const auto ready = [&](Instance& i, const char* name) {
        i.start();
        require(i.choose(f.at(name)).empty(), "refused");
        i.align();
    };
    write(f.path / "one way.cfg", "48000 2 2 0\n0 0\n0 0\nleft.wav\n0\n0.0\n1.0\n");
    {
        // What is set is for an output with no route, so the filter is as it was.
        Instance i(GainMode::estimate); // As a chosen file plays, so it stays.
        i.start();
        require(i.choose(f.at("one way.cfg")).empty(), "refused");
        const Outputs unrouted{{"", -6, 0, true, false}, {}};
        require(i.core.set_outputs(unrouted).empty() && i.choose(f.at("one way.cfg")).empty() &&
                    i.core.filter.outputs().settings->front() == unrouted.front() &&
                    i.settings.gain_mode == GainMode::estimate,
                "the original was taken for its own copy");
    }
    {
        AudioWriter writer(f.path / "slow.wav", {44100, 1}, {Container::wav, SampleType::float32});
        writer.write(std::vector<float>{.5f, .25f});
        writer.close();
    }
    write(f.path / "slow.cfg", "44100 2 2 0\n0 0\n0 0\nslow.wav\n0\n0.0\n0.0\n");
    write(f.path / "list.txt", "main aligned.cfg\nslow.cfg\n");
    {
        Instance i;
        ready(i, "main.cfg");
        require_refused(i.choose(f.at("list.txt")), "Choose the copy itself");
        require(i.core.filter.outputs().settings == aligned(), "a refusal changed something");
    }
    // A preset is obeyed: neutral settings, and its own Gain.
    const Outputs neutral{{"Left", 0, 0, false, false}, {"", 0, 0, false, false}};
    for (const bool banked : {false, true}) {
        Instance i(GainMode::no_clipping);
        ready(i, "main.cfg");
        HostState state;
        const auto copy = load_configuration(f.path / "main aligned.cfg");
        if (banked) {
            HostBank bank;
            bank.slots.emplace_back();
            bank.slots.front().filter = std::make_shared<const Configuration>(copy);
            bank.slots.front().offset_db = -3;
            state.bank = std::make_shared<const HostBank>(std::move(bank));
        } else {
            state.configuration = copy;
        }
        const auto done =
            i.core.install(std::move(state), HostRequest{HostFilterSource::state, "", 9}, stereo);
        require(!done.change.settings && !i.core.filter.accepted().aligned &&
                    i.core.filter.outputs().settings == neutral,
                "a preset of the copy leaves the settings");
        require_text(i.core.filter.outputs_note(), "back to neutral here.");
        require(!has(i.core.filter.outputs_note(), "Gain is Manual"), "a gain it did not set");
    }
    // One read again plays with the offset it brings beside its Gain, as when
    // it is chosen (ROBUST-68).
    for (const bool reloaded : {false, true}) {
        const auto in_a_slot = [](double offset_db) {
            return [=](HostState& state) {
                HostBank bank;
                bank.slots.emplace_back();
                bank.slots.front().filter =
                    std::make_shared<const Configuration>(std::move(*state.configuration));
                bank.slots.front().offset_db = offset_db;
                state.configuration.reset();
                state.bank = std::make_shared<const HostBank>(std::move(bank));
                state.settings = HostSettings{};
            };
        };
        Instance i;
        i.start();
        require(i.choose(f.at("main.cfg"), false, true, in_a_slot(-6)).empty(), "refused");
        i.align();
        require(i.choose(f.at("main aligned.cfg"), false, true, in_a_slot(-12), reloaded).empty(),
                "a preset of the copy was refused");
        require(i.core.filter.accepted().aligned && i.core.filter.slot().offset_db == -12,
                "a preset of the copy without its offset");
    }
}

// Width mixes the channels before the output settings, but after any
// alignment written into a copy. In mono opposite polarities would cancel.
void width_and_alignment(const Folder& f) {
    write(f.path / "pair.cfg", "48000 2 2 0\n0 0\n0 0\nleft.wav\n0\n0\n0\nleft.wav\n0\n1\n1\n");
    const Sound input(2, std::vector<float>(4096, .25f));
    int number = 0;
    const auto check = [&](Outputs outputs, double width, bool protect, bool allowed) {
        Instance i;
        i.settings.width = width;
        i.start();
        require(i.choose(f.at("pair.cfg")).empty(), "stereo filter refused");
        require(i.core.set_never_unfiltered(protect).empty() && i.core.set_outputs(outputs).empty(),
                "alignment refused");
        const auto before = play(i, input, 128);
        const auto path = f.at("pair-" + std::to_string(++number) + ".cfg");
        require(i.save(path).empty(), "Width prevented export");
        const auto why = i.choose(path);
        if (allowed) {
            require(why.empty() && i.core.filter.accepted().aligned, "safe copy refused");
        } else {
            require_refused(why, "Width to 100%");
            require(i.core.filter.outputs().settings == outputs &&
                        i.core.filter.accepted().path == f.at("pair.cfg"),
                    "refusal changed the original");
        }
        const auto after = play(i, input, 128);
        for (std::size_t c = 0; c < 2; ++c)
            require(std::abs(before[c].back()) > .01f &&
                        std::abs(after[c].back() - before[c].back()) < 1e-6f,
                    "choosing the copy changed the sound");
    };
    Outputs pair(2);
    pair[1].inverted = true;
    for (double width : {0., 1., 2.}) {
        check(pair, width, false, width == 1);
        check(pair, width, true, true);
    }
    pair[1].inverted = false;
    pair[1].delay_ms = 1;
    check(pair, 0, false, false);
    pair[1].delay_ms = 0;
    pair[1].trim_db = -6;
    check(pair, 2, false, false);
    pair[0].trim_db = -6;
    check(pair, 2, false, true);
}

// The second inversion makes this copy look like a directly loaded IR.
// Matching it would turn both channels up, even at the default Width.
void copy_would_be_matched(const Folder& f) {
    write(f.path / "inverted.cfg",
          "48000 2 2 0\n0 0\n0 0\nleft.wav\n0\n0\n0\nleft.wav\n0\n1\n-1\n");
    Instance i;
    i.settings.match_loudness = true;
    i.start();
    require(i.choose(f.at("inverted.cfg")).empty(), "inverted filter refused");
    Outputs pair(2);
    pair[1].inverted = true;
    require(i.core.set_outputs(pair).empty(), "polarity refused");
    const Sound input(2, std::vector<float>(4096, .25f));
    const auto before = play(i, input, 128);
    const auto copy = f.at("straight.cfg");
    require(i.save(copy).empty(), "export refused");
    require_refused(i.choose(copy), "Clear Match loudness");
    require(i.settings.match_loudness && i.core.filter.outputs().settings == pair,
            "the refusal changed settings");
    const auto kept = play(i, input, 128);
    i.settings.match_loudness = false;
    i.core.host()->set_match_loudness(false);
    require(i.choose(copy).empty(), "copy refused after clearing the match");
    const auto after = play(i, input, 128);
    for (std::size_t c = 0; c < 2; ++c)
        require(std::abs(before[c].back() - .0625f) < 1e-6f &&
                    std::abs(kept[c].back() - before[c].back()) < 1e-6f &&
                    std::abs(after[c].back() - before[c].back()) < 1e-6f,
                "copy changed the level");
}

void refuses(const Folder& f) {
    const auto copy = f.at("main aligned.cfg");
    const auto ready = [&](Instance& i) {
        i.start();
        require(i.choose(f.at("main.cfg")).empty(), "the .cfg refused");
        i.align();
    };
    const auto unchanged = [&](const Instance& i) {
        require(i.core.filter.outputs().settings == aligned() &&
                    has(i.core.filter.accepted().path, "main.cfg") &&
                    i.settings.gain_mode == GainMode::set,
                "a refusal changed something");
    };
    {
        Instance i;
        ready(i);
        require_refused(i.choose(copy, true), "every filter compared");
        unchanged(i);
        // LV2, which has no way to give the host its settings back.
        require_refused(i.choose(copy, false, false), "new instance of Convolver");
        unchanged(i);
        require(i.choose(f.at("left.wav"), true).empty(), "one to compare refused");
        require_refused(i.choose(copy), "Keep one filter alone");
        unchanged(i);
    }
    {
        Instance i;
        i.bypassed = true;
        ready(i);
        require_refused(i.choose(copy), "Turn Bypass off");
        i.bypassed = false;
        i.settings.mix = .5;
        require_refused(i.choose(copy), "Set Mix to 100% wet");
        unchanged(i);
        // With no unfiltered sound to lose the alignment, it is taken.
        require(i.core.set_never_unfiltered(true).empty() && i.choose(copy).empty(),
                "refused with the protection on");
        require(i.settings.mix == .5, "Mix changed");
    }
    // A preset with a Mix of its own is judged by the protection it brings.
    for (const bool brought : {false, true}) {
        Instance i;
        ready(i);
        require(i.core.set_never_unfiltered(!brought).empty(), "the protection refused");
        const auto preset = [&](HostState& state) {
            state.settings = HostSettings{};
            state.settings->mix = .5;
            state.never_unfiltered = brought;
        };
        const auto why = i.choose(copy, false, true, preset);
        if (brought) {
            require(why.empty(), "a preset with the protection on was refused");
        } else {
            require_refused(why, "The preset sets Mix below 100%");
            unchanged(i);
        }
    }
}
} // namespace

int main() {
    const auto failed = test::run_cases({
        {"only_its_numbers_change", only_its_numbers_change},
        {"every_setting_reads_back", every_setting_reads_back},
        {"instances",
         [] {
             const Folder f;
             what_can_be_saved(f);
             takes_over(f);
             takes_over_a_match(f);
             never_twice_or_together(f);
             interrupted(f);
             compared(f);
             kept_of_two(f);
             // At rest, and in the change to another filter.
             for (std::size_t stopped = 0; stopped <= 512; stopped += 64)
                 a_mute_not_seen(f, stopped);
             other_ways(f);
             width_and_alignment(f);
             copy_would_be_matched(f);
             refuses(f);
         }},
    });
    if (failed)
        return 1;
    std::cout << "aligned copy passed; worst gain error " << worst_gain << '\n';
}
