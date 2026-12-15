// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-45: the Try an Example filters the build generates
// (examples/try/generate.py), read as a plug-in window
// reads a chosen list. Each example's list must play an entry at every rate
// it covers, for one, two and six channels, and stay well inside the saved
// state's limit, since a project keeps the whole list; the window's menu
// table must name the files the generator writes, in its order.
// Usage: convolver_try_examples_tests FOLDER (the generated folder).
#include "advice.hpp"
#include "cases.hpp"
#include "convolver/host.hpp"
#include "filter_file.hpp"
#include "require.hpp"
#include "sound_files.hpp"
#include "utf8.hpp"
#include "window_model.hpp"
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace convolver;
using ::convolver::test::require;

namespace {
constexpr int rates[] = {44100, 48000, 88200, 96000};

std::string stem(const char* file) {
    return detail::utf8_string(detail::utf8_path(file).stem());
}

// What the list keeps, loaded as the window loads it: the whole list, before
// the host has said its rate.
HostFilter load(const fs::path& list) {
    const auto name = detail::utf8_string(list.filename());
    FilterFileFailure why;
    auto state =
        read_filter_file(detail::utf8_string(list), std::nullopt, detail::libsndfile_files(), why);
    require(state.has_value(), name + " not read: " + detail::advice_text(why.message));
    require(state->list != nullptr, name + " is not kept as a list");
    const auto size = encoded_host_state_size(*state);
    // A host keeps the whole list in each project that uses it, inside the
    // state's limit. Reservoir, 30 s at four rates, is stereo only so that
    // it fits; the others stay within half.
    const auto most = name == "reservoir.txt" ? max_host_state_bytes : max_host_state_bytes / 2;
    require(size <= most, name + " saves " + std::to_string(size) + " bytes");
    // As a plug-in checks it, with room for its settings (PLUG-12, PLUG-13).
    require(host_state_size_error(*state).empty(), name + " is too large for a plug-in to save");
    std::cout << name << ": " << state->list->size() << " entries, " << size / 1024
              << " KiB saved\n";
    HostFilter filter;
    filter.load(std::move(*state), std::nullopt);
    return filter;
}

// The entry each host layout plays.
void entries(const fs::path& folder) {
    for (const auto& example : view::try_examples) {
        auto filter = load(folder / example.file);
        const auto name = stem(example.file);
        for (const int rate : rates) {
            // Equal counts, and Logic's Mono -> Stereo (1 in, 2 out).
            for (const auto& [inputs, outputs] :
                 {std::pair<std::size_t, std::size_t>{1, 1}, {2, 2}, {6, 6}, {1, 2}}) {
                HostLayout host;
                host.sample_rate = rate;
                host.inputs = inputs;
                host.outputs = outputs;
                auto start = filter.activation(host);
                const std::string where = name + " at " + std::to_string(rate) + " Hz, " +
                                          std::to_string(inputs) + " in, " +
                                          std::to_string(outputs) + " out";
                if (name == "reservoir" && (inputs != 2 || outputs != 2)) {
                    require(start.failure.has_value() && !start.entry.has_value(),
                            where + ": plays, though Reservoir is stereo only");
                    continue;
                }
                require(!start.failure && start.entry.has_value(), where + ": nothing plays");
                const auto& label = (*filter.list())[*start.entry].label;
                const auto prefix = name + "-" + std::to_string(rate) + "-";
                std::string expected;
                if (inputs != outputs)
                    expected = prefix + "mono-to-stereo.cfg";
                else if (name == "echo" || name == "telephone" || name == "identity")
                    // Stereo has its own entry, before the mono-to-stereo
                    // one that would read only the left input.
                    expected = prefix + (inputs == 2 ? "stereo.cfg" : "mono.wav");
                else if (inputs != 2)
                    expected = prefix + "one-channel.cfg";
                else
                    expected = prefix + (name == "ping-pong" ? "stereo.cfg" : "stereo.wav");
                require(label == expected, where + ": plays " + label + ", not " + expected);
                require(!start.true_stereo, where + ": plays as true stereo");
                filter.activate(std::move(start));
            }
        }
        // A rate the examples leave out says so rather than playing.
        HostLayout high;
        high.sample_rate = 192000;
        high.inputs = high.outputs = 2;
        require(filter.activation(high).failure.has_value(), name + " plays at 192000 Hz");
    }
}

// Identity and Echo are exact at every rate: Identity's single sample is
// 1 (a float file), Echo's taps are 0.5, 0.25, 0.125 and 0.0625, each exact
// in 16 bits, 0.3 s apart.
void exact(const fs::path& folder) {
    for (const auto* file : {"identity.txt", "echo.txt"}) {
        auto filter = load(folder / file);
        for (const int rate : rates) {
            HostLayout host;
            host.sample_rate = rate;
            host.inputs = host.outputs = 1;
            const auto start = filter.activation(host);
            require(start.entry.has_value(), std::string(file) + ": nothing plays");
            const auto& taps = (*filter.list())[*start.entry].filter->paths.at(0).impulse;
            std::vector<float> expected{1.0F};
            if (std::string_view(file) == "echo.txt") {
                const auto step = static_cast<std::size_t>(rate) * 3 / 10;
                expected.assign(3 * step + 1, 0.0F);
                for (std::size_t i = 0; i < 4; ++i)
                    expected[i * step] = 0.5F / static_cast<float>(1U << i);
            }
            require(taps == expected,
                    std::string(file) + " at " + std::to_string(rate) + " Hz: not the exact taps");
        }
    }
}

// The menu's table and the generator's examples.json agree.
void table(const fs::path& folder) {
    std::ifstream in(folder / "examples.json");
    require(in.good(), "examples.json missing");
    const std::string json{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    std::size_t from = 0;
    for (const auto& example : view::try_examples) {
        for (const auto& [key, value] : {std::pair<const char*, const char*>{"file", example.file},
                                         {"name", example.name},
                                         {"description", example.description}}) {
            const auto text = std::string("\"") + key + "\": \"" + value + "\"";
            const auto at = json.find(text, from);
            require(at != std::string::npos,
                    std::string("examples.json lacks ") + text + " in the menu's order");
            from = at;
        }
    }
    require(json.find("\"file\"", from + 1) == std::string::npos,
            "examples.json has an example the menu lacks");
}

// The submenu's entries, and which loads stay out of Recent Filters.
void menu(const fs::path& folder) {
    const auto shown = view::try_entries(folder);
    require(shown.size() == std::size(view::try_examples), "the submenu misses an example");
    require(shown.front().title == "Echo — three fading repeats" &&
                detail::utf8_path(shown.front().path) == folder / "echo.txt",
            "the first entry: " + shown.front().title);
    require(view::is_try_example(shown.back().path, folder), "an example counts as recent");
    require(
        !view::is_try_example(detail::utf8_string(folder / "echo" / "echo-48000-mono.wav"), folder),
        "a file inside an example's folder counts as the example");
    require(!view::is_try_example(detail::utf8_string(folder / "echo.txt"), folder / "elsewhere"),
            "an example elsewhere counts as this one");
    require(view::try_entries(folder / "missing").empty() && view::try_entries({}).empty(),
            "a submenu without its folder");
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: convolver_try_examples_tests FOLDER\n";
        return 2;
    }
    const auto folder = detail::utf8_path(argv[1]);
    const auto failed = convolver::test::run_cases({
        {"entries", [&] { entries(folder); }},
        {"exact", [&] { exact(folder); }},
        {"table", [&] { table(folder); }},
        {"menu", [&] { menu(folder); }},
    });
    if (failed)
        return 1;
    std::cout << "try example tests passed\n";
}
