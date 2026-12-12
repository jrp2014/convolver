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
#include "window_model.hpp"
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace convolver;
using ::convolver::test::require;

namespace {
constexpr int rates[] = {44100, 48000, 88200, 96000};

std::string stem(const char* file) {
    return fs::path(file).stem().string();
}

// What the list keeps, loaded as the window loads it: the whole list, before
// the host has said its rate.
HostFilter load(const fs::path& list) {
    FilterFileFailure why;
    auto state = read_filter_file(list.string(), std::nullopt, detail::libsndfile_files(), why);
    require(state.has_value(),
            list.filename().string() + " not read: " + detail::advice_text(why.message));
    require(state->list != nullptr, list.filename().string() + " is not kept as a list");
    const auto size = encoded_host_state_size(*state);
    // A host keeps the whole list in each project that uses it: a quarter of
    // the state's limit at most, so the largest example leaves room.
    require(size <= max_host_state_bytes / 4,
            list.filename().string() + " saves " + std::to_string(size) + " bytes");
    std::cout << list.filename().string() << ": " << state->list->size() << " entries, "
              << size / 1024 << " KiB saved\n";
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
            for (const std::size_t channels : {std::size_t{1}, std::size_t{2}, std::size_t{6}}) {
                HostLayout host;
                host.sample_rate = rate;
                host.inputs = host.outputs = channels;
                auto start = filter.activation(host);
                const std::string where = name + " at " + std::to_string(rate) + " Hz, " +
                                          std::to_string(channels) + " channels";
                require(!start.failure && start.entry.has_value(), where + ": nothing plays");
                const auto& label = (*filter.list())[*start.entry].label;
                const auto prefix = name + "-" + std::to_string(rate) + "-";
                std::string expected;
                if (name == "echo" || name == "telephone" || name == "identity")
                    expected = prefix + "mono.wav";
                else if (channels != 2)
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
                fs::path(shown.front().path) == folder / "echo.txt",
            "the first entry: " + shown.front().title);
    require(view::is_try_example(shown.back().path, folder), "an example counts as recent");
    require(!view::is_try_example((folder / "echo" / "echo-48000-mono.wav").string(), folder),
            "a file inside an example's folder counts as the example");
    require(!view::is_try_example((folder / "echo.txt").string(), folder / "elsewhere"),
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
    const fs::path folder = argv[1];
    const auto failed = convolver::test::run_cases({
        {"entries", [&] { entries(folder); }},
        {"table", [&] { table(folder); }},
        {"menu", [&] { menu(folder); }},
    });
    if (failed)
        return 1;
    std::cout << "try example tests passed\n";
}
