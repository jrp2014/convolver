// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-19: a left and a right file as one filter, a folder of sample rates as
// one list, and the previous and next filter of a folder, as the plug-in
// windows load them (read_chosen_request()). A pair or a folder must give the
// state that the same channels in one file, or a list of the same files,
// gives, so a project saved with one needs nothing new to open.
#include "advice.hpp"
#include "cases.hpp"
#include "chosen_file.hpp"
#include "convolver/host.hpp"
#include "convolver/io.hpp"
#include "file_pair.hpp"
#include "file_stamp.hpp"
#include "filter_set.hpp"
#include "host_report.hpp"
#include "host_report_codec.hpp"
#include "require.hpp"
#include "sound_files.hpp"
#include "temp_path.hpp"
#include "utf8.hpp"
#include "window_model.hpp"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace convolver;
namespace {
using ::convolver::test::require;
using detail::FilePair;
using detail::Side;
const HostLayout stereo{48000, 2, 2};
const ChosenFileCheck playing{stereo, true, false};

std::string text_of(const fs::path& path) {
    return detail::utf8_string(path);
}
bool has(std::string_view text, std::string_view part) {
    return text.find(part) != std::string_view::npos;
}
void same(const std::string& got, const std::string& wanted, const std::string& what) {
    require(got == wanted, what + ": got \"" + got + "\", wanted \"" + wanted + "\"");
}
// Channel c of `values` is one sample at frame c, so no two channels are alike.
void sound(const fs::path& path, int rate, const std::vector<float>& values,
           std::size_t frames = 8) {
    fs::create_directories(path.parent_path());
    const auto channels = values.size();
    AudioWriter writer(path, {rate, channels}, {Container::wav, SampleType::float32});
    std::vector<float> data(channels * frames, 0.f);
    for (std::size_t c = 0; c < channels; ++c)
        data[c * channels + c] = values[c];
    writer.write(data);
    writer.close();
}
void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}
void save(const fs::path& path, int rate, std::size_t channels, const std::vector<float>& data) {
    AudioWriter writer(path, {rate, channels}, {Container::wav, SampleType::float32});
    writer.write(data);
    writer.close();
}
// At most `most` frames a read, as a reader may.
class ShortReads final : public detail::SoundFile {
  public:
    ShortReads(std::unique_ptr<SoundFile> file, std::size_t most)
        : file_(std::move(file)), most_(most) {}
    AudioInfo info() const noexcept override {
        return file_->info();
    }
    std::optional<std::size_t> declared_frames() const noexcept override {
        return file_->declared_frames();
    }
    bool ambisonic() const noexcept override {
        return file_->ambisonic();
    }
    std::size_t read(std::span<float> interleaved) override {
        return file_->read(
            interleaved.first(std::min(interleaved.size(), most_ * info().channels)));
    }
    void close() override {
        file_->close();
    }

  private:
    std::unique_ptr<SoundFile> file_;
    std::size_t most_;
};
ChosenFile read(const std::string& path, const ChosenFileCheck& check = playing) {
    return read_chosen_request(path, check, detail::libsndfile_files());
}
std::vector<std::byte> state_of(const std::string& path, const ChosenFileCheck& check = playing) {
    const auto chosen = read(path, check);
    require(chosen.state.has_value(),
            path + " was refused: " + detail::advice_text(chosen.failure.message));
    return encode_host_state(*chosen.state);
}
// The refusal's whole text, which must name the path chosen.
std::string refused(const std::string& path, const ChosenFileCheck& check = playing) {
    const auto chosen = read(path, check);
    require(!chosen.state, path + " was accepted");
    auto text = detail::advice_text(chosen.failure.message);
    require(has(text, path), path + ": not named in " + text);
    require(!has(text, ":0"), "a line number no file has: " + text);
    require(!chosen.failure.message.cause.empty() && !chosen.failure.message.fix.empty(),
            "no cause or fix: " + text);
    return text;
}
void refused_with(const std::string& path, const std::vector<std::string>& parts) {
    const auto text = refused(path);
    for (const auto& part : parts)
        require(has(text, part), "\"" + part + "\" is not in: " + text);
}

void names() {
    struct Name {
        const char *name, *other, *filter;
        Side side;
    };
    for (const auto& n : {
             Name{"Hall L.wav", "Hall R.wav", "Hall", Side::left},
             Name{"Hall_R.wav", "Hall_L.wav", "Hall", Side::right},
             Name{"hall-l.WAV", "hall-r.WAV", "hall", Side::left},
             Name{"HallL.wav", "HallR.wav", "Hall", Side::left},
             Name{"Hall2R.flac", "Hall2L.flac", "Hall2", Side::right},
             Name{"Hall Left.wav", "Hall Right.wav", "Hall", Side::left},
             Name{"HALL_RIGHT.wav", "HALL_LEFT.wav", "HALL", Side::right},
             Name{"HallLeft.wav", "HallRight.wav", "Hall", Side::left},
             Name{"hall right.wav", "hall left.wav", "hall", Side::right},
             Name{"Hall (L).wav", "Hall (R).wav", "Hall", Side::left},
             Name{"Hall L 48k.wav", "Hall R 48k.wav", "Hall", Side::left},
             Name{"Hall L 48k 24bit.wav", "Hall R 48k 24bit.wav", "Hall 24bit", Side::left},
             Name{"Hall_L_32f_48000.wav", "Hall_R_32f_48000.wav", "Hall_32f", Side::left},
             Name{"Hall_L_48000_float32.wav", "Hall_R_48000_float32.wav", "Hall_float32",
                  Side::left},
             Name{"Hall_L_48000_24.wav", "Hall_R_48000_24.wav", "Hall_24", Side::left},
             Name{"Studio R2 L.wav", "Studio R2 R.wav", "Studio R2", Side::left},
             Name{"Hall 44.1kHz R.wav", "Hall 44.1kHz L.wav", "Hall", Side::right},
             Name{"Hall 2.0 L.wav", "Hall 2.0 R.wav", "Hall 2.0", Side::left},
             Name{"Cor1L44.wav", "Cor1R44.wav", "Cor1", Side::left},
             Name{"Cor1L48.wav", "Cor1R48.wav", "Cor1", Side::left},
             Name{"left.wav", "right.wav", "", Side::left},
             Name{"L.wav", "R.wav", "", Side::left},
             Name{"L 96k.wav", "R 96k.wav", "", Side::left},
             // No side, though each ends in a side's letters.
             Name{"Bright.wav", "", "Bright", Side::none},
             Name{"Hall.wav", "", "Hall", Side::none},
             Name{"HALL.wav", "", "HALL", Side::none},
             Name{"Chamber.wav", "", "Chamber", Side::none},
             Name{"halll.wav", "", "halll", Side::none},
             Name{"Hall L 2.wav", "", "Hall L 2", Side::none},
             Name{"Hall LR.wav", "", "Hall LR", Side::none},
             Name{"Left hall.wav", "", "Left hall", Side::none},
             Name{"", "", "", Side::none},
             // The four mono files of a true-stereo response are no pair.
             Name{"Hall L-R.wav", "", "Hall L-R", Side::none},
             Name{"Hall_LtoL.wav", "", "Hall_LtoL", Side::none},
             Name{"Hall R2L.wav", "", "Hall R2L", Side::none},
             Name{"Hall R 2 L.wav", "", "Hall R 2 L", Side::none},
         }) {
        const std::string name = n.name;
        require(detail::side_of(name) == n.side, name + ": the wrong side");
        same(detail::other_side(name), n.other, name + ": the other side");
        same(detail::filter_name(name, true), n.filter, name + ": the filter's name");
        if (n.side != Side::none)
            same(detail::other_side(detail::other_side(name)), name, name + ": there and back");
    }
    struct Rate {
        const char *name, *filter;
    };
    for (const auto& r : {
             Rate{"Hall 48000", "Hall"},
             Rate{"Hall_48k", "Hall"},
             Rate{"Hall 44.1 kHz", "Hall"},
             Rate{"Hall 44k1", "Hall"},
             Rate{"Hall-44", "Hall"},
             Rate{"Hall (176.4kHz)", "Hall"},
             Rate{"48000", ""},
             Rate{"96k Hall", "Hall"},
             Rate{"Hall_48000_2.0", "Hall_2.0"},
             Rate{"Cor1S88", "Cor1S"},
             Rate{"Hall 2", "Hall 2"},
             Rate{"Hall 45", "Hall 45"},
             Rate{"Hall 1960", "Hall 1960"},
             Rate{"Hall", "Hall"},
             // A sample's size is not a rate, 32 included.
             Rate{"Hall_48000_32bit", "Hall_32bit"},
             Rate{"Hall 44100 32 bit float", "Hall 32 bit float"},
             Rate{"Hall 32f", "Hall 32f"},
             Rate{"Hall 32", "Hall"},
             Rate{"Hall S 32k", "Hall S"}, // But 32 kHz is.
             Rate{"Hall_44100_32", "Hall_32"},
             Rate{"Hall_32_44100", "Hall_32"},
             Rate{"Hall_44100_float32", "Hall_float32"},
             Rate{"Hall_44100_f32", "Hall_f32"},
             Rate{"Hall_44100_32b", "Hall_32b"},
             Rate{"Hall_44100_32fp", "Hall_32fp"},
             Rate{"Hall_44100_32int", "Hall_32int"},
             Rate{"Hall_44100_s32", "Hall_s32"},
             Rate{"Hall_44100_PCM32", "Hall_PCM32"},
             Rate{"Hall_PCM_24_44100", "Hall_PCM_24"},
         })
        same(detail::filter_name(std::string(r.name) + ".wav", false), r.filter, r.name);

    const auto there_and_back = [](const FilePair& pair, const char* path, const char* shown) {
        same(detail::pair_path(pair), path, "a pair's path");
        require(detail::split_pair(path) == pair, std::string("split: ") + path);
        same(detail::chosen_name(path), shown, "a pair's name");
    };
    there_and_back({"/a/Hall L.wav", "/a/Hall R.wav"}, "/a/Hall L.wav + Hall R.wav",
                   "Hall (L + R).wav");
#ifdef _WIN32
    there_and_back({"C:\\a\\Hall L.wav", "C:\\a\\Hall R.wav"}, "C:\\a\\Hall L.wav + Hall R.wav",
                   "Hall (L + R).wav");
    there_and_back({"C:\\a\\Hall L.wav", "D:\\Hall R.wav"}, "C:\\a\\Hall L.wav + D:\\Hall R.wav",
                   "Hall (L + R).wav");
#else
    same(detail::chosen_name("/a/b\\c.wav"), "b\\c.wav", "a name with a backslash");
#endif
    there_and_back({"/a/Hall L.wav", "/b/Hall R.wav"}, "/a/Hall L.wav + /b/Hall R.wav",
                   "Hall (L + R).wav");
    there_and_back({"/a/Hall L 48k.wav", "/a/Hall R 48k.wav"}, "/a/Hall L 48k.wav + Hall R 48k.wav",
                   "Hall 48k (L + R).wav");
    there_and_back({"/a/Hall + Plate L.wav", "/a/Hall + Plate R.wav"},
                   "/a/Hall + Plate L.wav + Hall + Plate R.wav", "Hall + Plate (L + R).wav");
    there_and_back({"/a/Old.wav + Hall L.wav", "/a/Old.wav + Hall R.wav"},
                   "/a/Old.wav + Hall L.wav + Old.wav + Hall R.wav", "Old.wav + Hall (L + R).wav");
    there_and_back({"/a/Church A.wav", "/a/Church B.wav"}, "/a/Church A.wav + Church B.wav",
                   "Church A.wav + Church B.wav");
    there_and_back({"/a/L.wav", "/a/R.wav"}, "/a/L.wav + R.wav", "L.wav + R.wav");
    for (const auto* path :
         {"/a/Hall.wav", "/a/Hall + Plate.wav", "/a/b.cfg + c.cfg", "", "/a/ + "})
        require(!detail::split_pair(path), std::string("not a pair: ") + path);
    same(detail::chosen_name("/a/Living room/"), "Living room", "a folder's name");
}

void pairs(const fs::path& root) {
    const auto dir = root / "pairs";
    const auto pair = [&](const char* left, const char* right) {
        return detail::pair_path({text_of(dir / left), text_of(dir / right)});
    };
    // Two stereo files: true stereo, the left file first; the shorter one is
    // followed by silence.
    sound(dir / "Hall L.wav", 48000, {.5f, .25f}, 8);
    sound(dir / "Hall R.wav", 48000, {.125f, .75f}, 6);
    {
        AudioWriter writer(dir / "whole.wav", {48000, 4}, {Container::wav, SampleType::float32});
        std::vector<float> data(4 * 8, 0.f);
        data[0] = .5f;
        data[4 + 1] = .25f;
        data[2] = .125f;
        data[4 + 3] = .75f;
        writer.write(data);
        writer.close();
    }
    const auto hall = pair("Hall L.wav", "Hall R.wav");
    for (const auto& check : {playing, ChosenFileCheck{stereo, false, false}, ChosenFileCheck{},
                              ChosenFileCheck{HostLayout{44100, 2, 2}, true, true},
                              ChosenFileCheck{HostLayout{48000, 4, 4}, true, false}})
        require(state_of(hall, check) == state_of(text_of(dir / "whole.wav"), check),
                "a pair of stereo files is not the same filter as its four channels in one file");
    require(state_of(pair("Hall R.wav", "Hall L.wav")) != state_of(hall), "the sides do not count");

    // Two mono files: a stereo filter.
    sound(dir / "Room left.wav", 48000, {.5f});
    sound(dir / "Room right.wav", 48000, {.25f});
    {
        AudioWriter writer(dir / "room.wav", {48000, 2}, {Container::wav, SampleType::float32});
        std::vector<float> data(2 * 8, 0.f);
        data[0] = .5f;
        data[1] = .25f;
        writer.write(data);
        writer.close();
    }
    require(state_of(pair("Room left.wav", "Room right.wav")) ==
                state_of(text_of(dir / "room.wav")),
            "a pair of mono files is not the same filter as its two channels in one file");

    // Every sample, over several reads, with either side the longer, and from a
    // reader that gives fewer frames than it is asked for.
    auto short_reads = detail::libsndfile_files();
    short_reads.open = [](const fs::path& path) -> std::unique_ptr<detail::SoundFile> {
        // The two sides never in step with each other.
        return std::make_unique<ShortReads>(detail::libsndfile_files().open(path),
                                            path.filename() == "Long L.wav" ? 999 : 700);
    };
    for (const std::size_t each : {1u, 2u})
        for (const auto& [left, right] :
             {std::pair{200001, 70000}, {70001, 200000}, {3, 4097}, {5000, 5000}}) {
            const auto of = [&](std::size_t channel, int frame) {
                return static_cast<float>((frame * 7 + static_cast<int>(channel) * 3) % 251 + 1) /
                       256;
            };
            const int longest = std::max(left, right);
            std::vector<float> whole;
            for (int f = 0; f < longest; ++f)
                for (std::size_t c = 0; c < 2 * each; ++c)
                    whole.push_back(f < (c < each ? left : right) ? of(c, f) : 0.f);
            save(dir / "long.wav", 48000, 2 * each, whole);
            for (std::size_t side = 0; side < 2; ++side) {
                std::vector<float> data;
                for (int f = 0; f < (side ? right : left); ++f)
                    for (std::size_t c = 0; c < each; ++c)
                        data.push_back(of(side * each + c, f));
                save(dir / (side ? "Long R.wav" : "Long L.wav"), 48000, each, data);
            }
            const auto wanted = state_of(text_of(dir / "long.wav"));
            const auto what = std::to_string(left) + " and " + std::to_string(right) +
                              " frames of " + std::to_string(each) + " channels";
            const auto path = pair("Long L.wav", "Long R.wav");
            require(state_of(path) == wanted, what + " are not the same samples as in one file");
            const auto slowly = read_chosen_request(path, playing, short_reads);
            require(slowly.state && encode_host_state(*slowly.state) == wanted,
                    what + ", read a few at a time, are not the same samples");
        }

    // Both files are watched, and the pair is what Reload reads again.
    const auto chosen = read(hall);
    require(chosen.request.files ==
                std::vector{text_of(dir / "Hall L.wav"), text_of(dir / "Hall R.wav")},
            "a pair's two files are not what it was read from");
    require(chosen.request.stamps == std::vector{detail::file_stamp(dir / "Hall L.wav"),
                                                 detail::file_stamp(dir / "Hall R.wav")},
            "a pair's files have no stamps");
    // Its two files do not make it a .cfg with an IR (Save Aligned Copy).
    require(view::pair_or_folder(hall) && view::pair_or_folder(text_of(dir)) &&
                !view::pair_or_folder(text_of(dir / "Hall L.wav")),
            "a pair or a folder is taken for one file");
    same(chosen.request.path, hall, "the request's path");
    HostFilter filter;
    auto again = read(hall);
    filter.load(std::move(*again.state), stereo, {}, again.request);
    same(host_report(filter, HostReportFacts{}).filter_name, "Hall (L + R).wav", "the window");

    // Refused, the window names it as a pair, beside the one that plays on.
    const auto gone = read(pair("Hall L.wav", "Gone R.wav"));
    filter.reject(gone.failure.kind, gone.failure.message, gone.request, gone.failure.filter());
    const auto report = host_report(filter, HostReportFacts{});
    require(has(report.problem, "Hall L.wav + Gone R.wav: cannot open"), report.problem);
    sound(dir / "Odd L.wav", 44100, {.5f, .5f});
    sound(dir / "Odd R.wav", 48000, {.5f, .5f});
    const auto odd = read(pair("Odd L.wav", "Odd R.wav"));
    filter.reject(odd.failure.kind, odd.failure.message, odd.request, odd.failure.filter());
    const auto told = host_report(filter, HostReportFacts{});
    require(has(told.problem, "Odd (L + R).wav: the two files have"), told.problem);
    require(has(told.filter_refused, "“Odd (L + R).wav”"), told.filter_refused);

    // Refused, with the reason and both names.
    sound(dir / "Slow L.wav", 44100, {.5f});
    sound(dir / "Slow R.wav", 48000, {.5f});
    refused_with(
        pair("Slow L.wav", "Slow R.wav"),
        {"different sample rates", "Slow L.wav is at 44100 Hz and Slow R.wav at 48000 Hz"});
    refused_with(
        pair("Room left.wav", "Hall R.wav"),
        {"different channel counts", "Room left.wav has 1 channel", "Hall R.wav 2 channels"});
    sound(dir / "Four L.wav", 48000, {.5f, .5f, .5f, .5f});
    sound(dir / "Four R.wav", 48000, {.5f, .5f, .5f, .5f});
    refused_with(pair("Four L.wav", "Four R.wav"), {"4 channels each"});
    refused_with(pair("Hall L.wav", "Gone R.wav"), {text_of(dir / "Gone R.wav")});
    // An empty side would play as silence.
    save(dir / "Empty L.wav", 48000, 1, {});
    save(dir / "Empty R.wav", 48000, 1, {.5f, .5f});
    refused_with(pair("Empty L.wav", "Empty R.wav"), {"Empty L.wav holds no samples"});
    refused_with(pair("Empty R.wav", "Empty L.wav"), {"Empty L.wav holds no samples"});
    write(dir / "Text R.wav", "not a sound file");
    refused_with(pair("Hall L.wav", "Text R.wav"), {text_of(dir / "Text R.wav")});

    // Only a window reads a pair: the loader the command line and LV2 share
    // looks for a file of that name, and so does a .cfg that names one.
    FilterFileFailure why;
    require(!read_filter_file(hall, stereo, detail::libsndfile_files(), why), "LV2 read a pair");
    write(dir / "names a pair.cfg",
          "48000 2 2 0\n0 0\n0 0\nRoom left.wav + Room right.wav\n0\n0\n0\n");
    refused_with(text_of(dir / "names a pair.cfg"), {"not found"});
    // And a file that really has such a name is that file.
    sound(dir / "Real L.wav", 48000, {.5f});
    sound(dir / "Real R.wav", 48000, {.5f});
    sound(dir / "Real L.wav + Real R.wav", 48000, {.125f, .25f});
    const auto real = read(pair("Real L.wav", "Real R.wav"));
    require(real.state && real.state->configuration->paths.at(1).impulse.at(1) == .25f &&
                real.request.files.size() == 1,
            "a file with a pair's name was not read as itself");
}

void folders(const fs::path& root) {
    const auto dir = root / "Living room";
    // Found by the rates inside the files, whatever the names' order says.
    sound(dir / "Room 96k.wav", 96000, {.5f, .125f});
    sound(dir / "Room 44.wav", 44100, {.25f, .125f});
    sound(dir / "Room 48000.wav", 48000, {.75f, .125f});
    sound(dir / "inside" / "Other 48000.wav", 48000, {.5f, .5f});
    write(dir / "read me.txt", "These were measured in May.\nHave fun.\n");
    write(dir / "._Room 48000.wav", "left by another system");
    write(root / "by hand.txt",
          "Living room/Room 44.wav\nLiving room/Room 48000.wav\nLiving room/Room 96k.wav\n");
    const auto folder = text_of(dir);
    require(state_of(folder) == state_of(text_of(root / "by hand.txt")),
            "a folder of rates is not the same filter as a list of its files");
    const auto chosen = read(folder);
    require(chosen.request.files == std::vector{text_of(fs::canonical(dir) / "Room 44.wav"),
                                                text_of(fs::canonical(dir) / "Room 48000.wav"),
                                                text_of(fs::canonical(dir) / "Room 96k.wav")},
            "a folder's own files are not what it was read from");
    require(std::ranges::none_of(chosen.request.stamps,
                                 [](const auto& stamp) { return stamp == HostFileStamp{}; }),
            "a file of a folder has no stamp");
    for (const auto& [rate, label] :
         {std::pair{44100, "Room 44.wav"}, {48000, "Room 48000.wav"}, {96000, "Room 96k.wav"}}) {
        HostFilter filter;
        auto next = read(folder, {HostLayout{rate, 2, 2}, true, false});
        require(next.state.has_value(), "refused at " + std::to_string(rate));
        filter.load(std::move(*next.state), HostLayout{rate, 2, 2}, {}, next.request);
        require(filter.list_entry() != nullptr, "no entry plays");
        same(filter.list_entry()->label, label, std::to_string(rate) + " Hz plays");
        same(host_report(filter, HostReportFacts{}).filter_name, "Living room", "the window");
    }
    // Read again, it finds a file added since.
    sound(dir / "Room 192k.wav", 192000, {.5f, .125f});
    require(read(folder).state->list->size() == 4, "a new file was not found");

    // Pairs in a folder, one for each rate.
    const auto paired = root / "Paired";
    for (const int rate : {44100, 48000})
        for (const auto* side : {"L", "R"})
            sound(paired / ("Hall " + std::string(side) + " " + std::to_string(rate) + ".wav"),
                  rate, {.5f, *side == 'L' ? .25f : .125f});
    const auto both = read(text_of(paired));
    require(both.state && both.state->list && both.state->list->size() == 2 &&
                both.request.files.size() == 4,
            "a folder of pairs is not a list of true-stereo filters");
    const auto& entry = both.state->list->front();
    same(entry.label, "Hall 44100 (L + R).wav", "a pair's label");
    require(entry.sound_file && entry.filter->input_channels == 4, "a pair is not true stereo");

    // Names as programs write them: sample sizes, no separators, and none at all.
    for (const auto& names : {std::vector{"Hall_44100_32bit.wav", "Hall_48000_32bit.wav"},
                              {"Hall_44100_32.wav", "Hall_48000_32.wav"},
                              {"Cor1L44.wav", "Cor1R44.wav", "Cor1L48.wav", "Cor1R48.wav"},
                              {"L 44.wav", "R 44.wav", "L.wav", "R.wav"}}) {
        const auto named = root / ("Named " + std::string(names.front()));
        for (const std::string name : names)
            sound(named / name, name.find("44") != std::string::npos ? 44100 : 48000, {.5f, .5f});
        const auto rates = read(text_of(named));
        require(rates.state && rates.state->list && rates.state->list->size() == 2,
                "not taken for one filter at two rates: " + text_of(named) + ": " +
                    detail::advice_text(rates.failure.message));
    }

    // One file is that filter, by the folder's name.
    sound(root / "One" / "Room.wav", 48000, {.5f, .25f});
    require(state_of(text_of(root / "One")) == state_of(text_of(root / "One" / "Room.wav")),
            "a folder of one file");

    // .cfg files come before IR files, and a list before both.
    const auto mixed = root / "Mixed";
    sound(mixed / "ir44.wav", 44100, {.5f});
    sound(mixed / "ir48.wav", 48000, {.5f});
    for (const int k : {44, 48})
        write(mixed / ("Desk " + std::to_string(k) + ".cfg"),
              (k == 44 ? "44100" : "48000") + std::string(" 1 1 0\n0\n0\nir") + std::to_string(k) +
                  ".wav\n0\n0\n0\n");
    const auto cfgs = read(text_of(mixed));
    require(cfgs.state && cfgs.state->list && !cfgs.state->list->front().sound_file &&
                cfgs.request.files.size() == 4,
            "the .cfg files of a folder were not taken");
    write(mixed / "only.txt", "Desk 48.cfg\n");
    require(state_of(text_of(mixed)) == state_of(text_of(mixed / "only.txt")),
            "the list of a folder was not taken");
    fs::remove(mixed / "only.txt");
    for (const auto* text : {"ir48.wav\nmissing.cfg\n", "missing.cfg\nir48.wav\n"}) {
        write(mixed / "broken.txt", text);
        refused_with(text_of(mixed), {"missing.cfg", "included from " + text_of(mixed) + "\n"});
    }
#ifndef _WIN32
    // Another system's path does not hide the list.
    write(mixed / "broken.txt", "C:\\irs\\a.wav\nir48.wav\n");
    refused_with(text_of(mixed), {"C:\\irs\\a.wav"});
#endif
    // A list is known by its text, whatever its ending, as when it is chosen.
    const auto endings = root / "Endings";
    sound(endings / "a.wav", 48000, {.5f, .25f});
    sound(endings / "b.wav", 44100, {.5f, .25f});
    write(endings / "room.cfg", "a.wav\nb.wav\n");
    fs::create_directories(endings / "Notes");
    write(endings / "read me.txt", "Notes\nabout this room\n"); // A folder's name, not a file's.
    require(state_of(text_of(endings)) == state_of(text_of(endings / "room.cfg")),
            "a list with a .cfg's ending was not taken");

    write(mixed / "other.txt", "ir48.wav\n");
    refused_with(text_of(mixed), {"2 configuration lists: broken.txt and other.txt"});

    // It does not guess.
    const auto several = root / "Filters";
    for (const auto* name : {"Hall 44.wav", "Church.wav", "Plate.wav"})
        sound(several / name, 44100, {.5f, .5f});
    refused_with(text_of(several), {"3 different filters: Church, Hall and Plate"});
    const auto twice = root / "Twice";
    sound(twice / "Hall 48.wav", 48000, {.5f, .5f});
    sound(twice / "Hall 48000.wav", 48000, {.5f, .5f});
    refused_with(text_of(twice), {"Hall 48.wav and Hall 48000.wav are both for 48000 Hz with 2"});
    // The rates are the files' own, whatever their names say.
    const auto wrong = root / "Wrong";
    sound(wrong / "Hall 44.wav", 48000, {.5f, .5f});
    sound(wrong / "Hall 48.wav", 48000, {.5f, .5f});
    refused_with(text_of(wrong), {"Hall 44.wav and Hall 48.wav are both for 48000 Hz"});
    const auto damaged = root / "Damaged";
    sound(damaged / "Hall 44.wav", 44100, {.5f, .5f});
    write(damaged / "Hall 48.wav", "RIFF????");
    refused_with(text_of(damaged), {"cannot open sound file " + text_of(damaged / "Hall 48.wav"),
                                    "damaged or incomplete"});
    const auto lone = root / "Lone";
    sound(lone / "Hall L 44.wav", 44100, {.5f});
    refused_with(text_of(lone), {"Hall L 44.wav has no right side", "Add Hall R 44.wav"});
    write(root / "Empty" / "read me.txt", "nothing here");
    refused_with(text_of(root / "Empty"), {"holds no filter files"});
}

void steps(const fs::path& root) {
    const auto dir = root / "Reverbs";
    sound(dir / "church.wav", 48000, {.5f, .5f});
    sound(dir / "Hall 2.wav", 48000, {.5f, .5f});
    sound(dir / "Hall 10.wav", 44100, {.5f, .5f});
    sound(dir / "Plate L.wav", 48000, {.5f, .5f});
    sound(dir / "Plate R.wav", 48000, {.5f, .5f});
    sound(dir / "Six.wav", 48000, {.5f, .5f, .5f, .5f, .5f, .5f});
    sound(dir / "Tail L.wav", 48000, {.5f});
    write(dir / "Vault.wav", "damaged");
    write(dir / "Desk.cfg", "48000 1 1 0\n0\n0\nTail L.wav\n0\n0\n0\n");
    write(dir / "notes.txt", "some words\n");
    write(dir / ".hidden.wav", "");
    const auto step = [&](const fs::path& from, bool forward,
                          const ChosenFileCheck& check = playing) {
        return step_in_folder(text_of(from), forward, check, detail::libsndfile_files());
    };
    const auto goes = [&](const FolderStep& s, const std::string& name, std::size_t position,
                          const std::vector<FolderStep::Skipped>& skipped, std::size_t count = 7) {
        same(detail::chosen_name(s.path), name, "the next filter");
        require(s.position == position && s.count == count,
                name + ": " + std::to_string(s.position) + " of " + std::to_string(s.count));
        std::string passed;
        for (const auto& x : s.skipped)
            passed += x.name + " (" + x.reason + ") ";
        require(s.skipped == skipped, name + ": passed over " + passed);
    };
    const FolderStep::Skipped ten{"Hall 10.wav", "made for 44100 Hz"},
        six{"Six.wav", "has 6 inputs and 6 outputs"},
        tail{"Tail L.wav", "only the left side; Tail R.wav is not beside it"};
    goes(step(dir / "church.wav", true), "Hall 2.wav", 2, {});
    goes(step(dir / "Hall 2.wav", true), "Plate (L + R).wav", 4, {ten});
    const auto plate = step(dir / "Hall 2.wav", true).path;
    require(read(plate).state.has_value(), "the pair stepped to does not load");
    // A damaged file is not passed over, and the next press goes past it.
    goes(step(plate, true), "Vault.wav", 7, {six, tail});
    goes(step(dir / "Vault.wav", true), "church.wav", 1, {});
    goes(step(dir / "church.wav", false), "Vault.wav", 7, {});
    goes(step(dir / "Vault.wav", false), "Plate (L + R).wav", 4, {tail, six});
    goes(step(dir / "Plate R.wav", true), "Vault.wav", 7, {six, tail});
    // Nothing is passed over before the host's settings are known.
    goes(step(dir / "Hall 2.wav", true, {}), "Hall 10.wav", 3, {});
    goes(step(dir / "Hall 2.wav", true, {stereo, false, false}), "Hall 10.wav", 3, {});
    // From a file that has gone, from where it was.
    goes(step(dir / "Hall 3.wav", true, {}), "Hall 10.wav", 3, {});
    goes(step(dir / "Hall 3.wav", false, {}), "Hall 2.wav", 2, {});
    // From a name spelled another way than on the disk, where the disk allows it.
    if (std::error_code ec; fs::equivalent(dir / "HALL 2.WAV", dir / "Hall 2.wav", ec)) {
        goes(step(dir / "HALL 2.WAV", true, {}), "Hall 10.wav", 3, {});
        goes(step(dir / "HALL 2.WAV", false, {}), "church.wav", 1, {});
    }
    // From a sound file with an ending of its own, to the sound files.
    fs::copy_file(dir / "Hall 2.wav", dir / "Hall 2.dat");
    goes(step(dir / "Hall 2.dat", true, {}), "Hall 2.wav", 2, {});
    fs::remove(dir / "Hall 2.dat");
    // From a list with an ending of its own, or one that has gone, to the lists.
    write(dir / "all.txt", "church.wav\n");
    write(dir / "own.lst", "church.wav\n");
    goes(step(dir / "own.lst", true, {}), "all.txt", 1, {}, 1);
    goes(step(dir / "gone.txt", true, {}), "all.txt", 1, {}, 1);
    fs::remove(dir / "all.txt");
    fs::remove(dir / "own.lst");
    // One of its kind: nowhere to go.
    goes(step(dir / "Desk.cfg", true), "", 1, {}, 1);
    // Into a folder: its first and its last, of the kind a folder is taken for.
    goes(step(dir, true), "Desk.cfg", 1, {}, 1);
    fs::remove(dir / "Desk.cfg");
    goes(step(dir, true), "church.wav", 1, {});
    goes(step(dir, false), "Vault.wav", 7, {});
    // None suits.
    const HostLayout slow{32000, 2, 2};
    fs::remove(dir / "Vault.wav");
    const auto none = step(dir / "church.wav", true, {slow, true, false});
    require(none.path.empty() && none.skipped.size() == 5, "none suits, yet one was chosen");
    for (const auto& nowhere : {root / "gone" / "a.wav", root / "Empty"}) {
        try {
            static_cast<void>(step(nowhere, true));
            require(false, "stepped in " + text_of(nowhere));
        } catch (const std::runtime_error& e) {
            require(!detail::advice_of(e).fix.empty(), "no fix: " + std::string(e.what()));
        }
    }
}

void choices(const fs::path& root) {
    const auto dir = root / "Choices";
    sound(dir / "Hall L.wav", 48000, {.5f, .5f});
    sound(dir / "Hall R.wav", 48000, {.5f, .5f});
    sound(dir / "Tail L.wav", 48000, {.5f});
    sound(dir / "Odd L.wav", 48000, {.5f});
    sound(dir / "Odd R.wav", 44100, {.5f});
    sound(dir / "Church A.wav", 48000, {.5f});
    sound(dir / "Church B.wav", 48000, {.5f});
    sound(dir / "Mono.wav", 48000, {.5f});
    fs::create_directories(dir / "Folder");
    const auto path = [&](const char* name) { return text_of(dir / name); };
    const auto choose = [&](std::initializer_list<const char*> names,
                            const std::optional<HostLayout>& host = stereo) {
        std::vector<std::string> paths;
        for (const auto* name : names)
            paths.push_back(path(name));
        return choose_filter_files(paths, host, detail::libsndfile_files());
    };
    const auto loads = [&](const FilterChoice& c, const std::string& wanted) {
        same(c.path, wanted, "loaded without asking");
        require(c.answers.empty() && c.title.empty() && c.refusal.problem.empty(),
                wanted + ": asked or refused");
    };
    const auto asks = [&](const FilterChoice& c, const char* title, const char* part,
                          const std::vector<std::pair<std::string, std::string>>& answers) {
        same(c.title, title, "the question");
        require(has(c.text, part), "\"" + std::string(part) + "\" is not in: " + c.text);
        require(c.path.empty() && c.answers.size() == answers.size(), "answers to " + c.title);
        // Neither file is the likely left side, so Return takes neither.
        require(c.preset == (c.title != "Which file is the left side?"), "Return's answer");
        for (std::size_t i = 0; i < answers.size(); ++i) {
            same(c.answers[i].label, answers[i].first, "an answer");
            same(c.answers[i].path, answers[i].second, "what it loads");
        }
    };
    const auto hall = path("Hall L.wav") + " + Hall R.wav";
    loads(choose({"Hall L.wav", "Hall R.wav"}), hall);
    loads(choose({"Hall R.wav", "Hall L.wav"}), hall);
    asks(choose({"Church A.wav", "Church B.wav"}), "Which file is the left side?", "don’t say",
         {{"Church A.wav", path("Church A.wav") + " + Church B.wav"},
          {"Church B.wav", path("Church B.wav") + " + Church A.wav"}});
    for (const auto* one : {"Hall L.wav", "Hall R.wav"})
        asks(choose({one}), "Use both files of this pair?", "one true-stereo filter",
             {{"Use Both", hall}, {"Only This File", path(one)}});
    loads(choose({"Hall L.wav"}, HostLayout{48000, 1, 1}), path("Hall L.wav"));
    // jrp, 28 December 2026: asked only where the name says it is one side.
    asks(choose({"Tail L.wav"}), "Play one side on both channels?", "no right side is beside it",
         {{"Play on Both Channels", path("Tail L.wav")}});
    asks(choose({"Odd L.wav"}), "Play one side on both channels?", "Odd R.wav, beside it, does not",
         {{"Play on Both Channels", path("Odd L.wav")}});
    loads(choose({"Tail L.wav"}, HostLayout{48000, 1, 1}), path("Tail L.wav"));
    loads(choose({"Tail L.wav"}, std::nullopt), path("Tail L.wav"));
    loads(choose({"Mono.wav"}), path("Mono.wav"));
    loads(choose({"."}), path("."));
    loads(choose({"Folder/"}), path("Folder"));
    sound(dir / "Plate L.wav", 48000, {.5f, .5f});
    asks(choose({"Hall L.wav", "Plate L.wav"}), "Which file is the left side?", "don’t settle it",
         {{"Hall L.wav", path("Hall L.wav") + " + Plate L.wav"},
          {"Plate L.wav", path("Plate L.wav") + " + Hall L.wav"}});
    // Two that cannot be one are refused by the load, without a question.
    loads(choose({"Hall L.wav", "Church A.wav"}), path("Hall L.wav") + " + Church A.wav");
    for (const auto& c :
         {choose({"Hall L.wav", "Hall R.wav", "Mono.wav"}), choose({"Hall L.wav", "."})})
        require(c.path.empty() && c.answers.empty() && !c.refusal.fix.empty(), "not refused");
    require(choose({}).path.empty(), "nothing chosen");
}

// What a window shows of a filter that a step or a folder brought, from the
// adapters' steps with a filter of their own.
struct Instance {
    HostFilter filter{16};
    std::optional<HostLayout> host = stereo;
    HostReport report() const {
        HostReportFacts facts;
        facts.format = "Test";
        facts.host = host;
        facts.max_frames = 512;
        facts.running = host.has_value();
        facts.chooses_files = true;
        return host_report(filter, facts);
    }
    view::WindowContent window() const {
        const auto r = report();
        require(decode_report(encode_report(r)) == r, "the encoded report differs");
        return view::window_content(&r, true, view::Examples::listed);
    }
    bool take(ChosenFile chosen, FileLoad how) {
        chosen.request.loaded_as(how);
        if (!chosen.state) {
            filter.reject(chosen.failure.kind, chosen.failure.message, chosen.request,
                          chosen.failure.filter(), chosen.failure.host);
            return false;
        }
        filter.load(
            std::move(*chosen.state), host, [](const HostPlayback&) {}, chosen.request, nullptr);
        return true;
    }
    bool load(const fs::path& path, FileLoad how = FileLoad::chosen) {
        return take(read(text_of(path), {host, host.has_value(), false}), how);
    }
    // Whether it loaded another filter.
    bool step(bool forward = true, const std::string& asked = {}) {
        const auto from = step_start(filter, asked);
        if (!from.allowed)
            return false;
        auto next =
            read_step(from, forward, {host, host.has_value(), false}, detail::libsndfile_files());
        if (!next.state && next.failure.message.empty()) {
            filter.stepped(std::move(next.request));
            return false;
        }
        return take(std::move(next), forward ? FileLoad::next : FileLoad::previous);
    }
};

void window(const fs::path& root) {
    const auto dir = root / "Window";
    sound(dir / "A.wav", 48000, {.5f, .5f});
    sound(dir / "B.wav", 44100, {.5f, .5f});
    sound(dir / "C.wav", 48000, {.5f, .5f});
    write(dir / "D.wav", "damaged");
    const auto shows = [](const Instance& i, const std::string& name, const std::string& note) {
        const auto c = i.window();
        same(c.filter_name, name, "the name");
        same(view::step_note(c).text, note, "the note after " + name);
    };
    Instance i;
    require(!view::step_controls(i.window()).enabled && !i.step(), "stepped from nothing");
    require(has(view::step_controls(i.window()).next_help, "Choose a filter first"), "why not");
    same(view::step_controls(i.window()).reason, "choose a filter first", "why not, in a menu");
    require(!view::host_layout({}) && view::host_layout(i.window()) == stereo,
            "the host's settings, for a file chosen in the window");
    require(i.load(dir / "A.wav"), "the first file");
    shows(i, "A.wav", "");
    require(view::step_controls(i.window()).enabled && view::last_step(i.window()).empty(),
            "cannot step from a chosen file");
    require(i.step(), "the first step");
    shows(i, "C.wav", "3 of 4 in Window · 1 skipped");
    same(view::step_note(i.window()).help,
         "3 of 4 in Window · 1 skipped\nSkipped, as they do not suit the track:\nB.wav: made for "
         "44100 Hz",
         "the tooltip");
    same(view::last_step(i.window()), text_of(dir / "C.wav"), "the last step");
    // The damaged one says what is wrong, what played plays on, and the next
    // press goes past it, either way round.
    require(!i.step(), "a damaged file loaded");
    shows(i, "C.wav", "3 of 4 in Window · 1 skipped");
    same(i.window().filter_refused, "Could not load “D.wav”.", "the refusal");
    require(view::step_controls(i.window()).enabled && i.step(), "stuck at the damaged file");
    shows(i, "A.wav", "1 of 4 in Window");
    require(i.window().filter_refused.empty() && !i.step(false) && i.step(false), "backwards");
    shows(i, "C.wav", "3 of 4 in Window");
    // Read again, it is the same place; chosen, it is not a step.
    require(i.load(dir / "C.wav", FileLoad::reload), "Reload");
    shows(i, "C.wav", "3 of 4 in Window");
    require(i.load(dir / "C.wav"), "chosen again");
    shows(i, "C.wav", "");
    // No other one suits: it says so, and plays on.
    const auto number = i.filter.accepted().number;
    fs::remove(dir / "A.wav");
    fs::remove(dir / "D.wav");
    require(!i.step() && i.filter.accepted().number == number && i.window().filter_refused.empty(),
            "stepped with nowhere to go");
    shows(i, "C.wav", "2 of 2 in Window · 1 skipped");
    require(view::last_step(i.window()).empty(), "a file chosen by hand is taken for a step's");
    // A folder that has gone is refused by its own name.
    fs::rename(dir, root / "Moved");
    require(!i.step(), "stepped in a folder that has gone");
    same(i.window().filter_refused, "Could not load “Window”.", "a folder that has gone");
    fs::rename(root / "Moved", dir);
    require(!i.step() && i.window().step.position == 2, "not from the file again");
    // As a project keeps the filter alone, there is no folder to step through.
    Instance opened;
    opened.filter.load(*read(text_of(dir / "C.wav")).state, stereo);
    require(!opened.step() &&
                has(view::step_controls(opened.window()).previous_help, "not the folder it came"),
            "stepped from a project's filter: " + opened.window().step_refused);

    // A folder of rates: the entry that plays among them, and its table.
    const auto room = root / "Listening room";
    sound(room / "Room 44k.wav", 44100, {.5f, .5f});
    sound(room / "Room 48k.wav", 48000, {.5f, .5f}, 480);
    sound(room / "Room 96k.wav", 96000, {.5f, .5f});
    require(i.load(room), "the folder: " + i.report().explanation);
    auto c = i.window();
    same(c.filter_name, "Listening room", "the folder's name");
    same(view::filter_description(c), "2 in → 2 out · 48000 Hz, 1 of 3 rates · 10.0 ms long",
         "the line under the name");
    require(
        c.list ==
            std::vector<HostListRow>{{"Room 44k.wav", "44100 Hz", "2 in, 2 out", "0.2 ms", false},
                                     {"Room 48k.wav", "48000 Hz", "2 in, 2 out", "10.0 ms", true},
                                     {"Room 96k.wav", "96000 Hz", "2 in, 2 out", "0.1 ms", false}},
        "the table of rates");
    require(!i.step() && has(c.step_refused, "This folder plays as one filter"),
            "stepped from a folder of rates: " + c.step_refused);
    same(view::step_controls(c).reason,
         "this folder plays as one filter, with a file for each sample rate", "why not, in a menu");
    same(view::list_note(c),
         "✓ plays now. If the host changes to another of these rates, its file plays instead.",
         "under the table");
    same(view::watch_note(c.filter_path, c.filter_files, true), "Reloads when its files change.",
         "the note while watched");
    // Before the host's settings are known, none of them plays yet.
    Instance waiting;
    waiting.host.reset();
    require(waiting.load(room), "the folder before the host starts");
    c = waiting.window();
    require(c.list.size() == 3 && std::ranges::none_of(c.list, &HostListRow::plays) &&
                !has(view::filter_description(c), "1 of") && view::list_note(c).empty(),
            "an entry plays before the host starts: " + view::filter_description(c));

    // A folder of several filters offers to step through them, and what plays
    // plays on until then.
    const auto several = root / "Several";
    for (const char* name : {"Church.wav", "Hall.wav", "Plate.wav"})
        sound(several / name, 48000, {.5f, .5f});
    require(!i.load(several), "several filters as one");
    c = i.window();
    const auto message = view::top_message(c);
    require(message && message->action == view::WindowAction::step_through &&
                c.several_filters == text_of(several),
            "no offer to step through them");
    same(message->headline, "Could not load the folder “Several” as one filter.", "the headline");
    same(message->reason, "It holds 3 different filters: Church, Hall and Plate.", "the reason");
    same(message->fix,
         "Choose a folder with one filter at several rates, or step through these one at a time.",
         "the fix");
    require(message->cause.empty() && has(message->plays, "Still playing “"), "what plays");
    require(i.step(true, c.several_filters), "Step Through Them");
    shows(i, "Church.wav", "1 of 3 in Several");
    // With nothing loaded before, too; and where none of them suits.
    Instance empty;
    require(!empty.load(several), "several filters as one, first");
    c = empty.window();
    require(c.action == view::WindowAction::step_through && !c.start &&
                !view::step_controls(c).enabled && empty.step(true, c.several_filters),
            "Step Through Them with nothing loaded");
    shows(empty, "Church.wav", "1 of 3 in Several");
    Instance slow;
    slow.host = HostLayout{32000, 2, 2};
    require(!slow.step(true, text_of(several)), "stepped to a filter for another rate");
    require(has(slow.window().problem, "none of its 3 filters suits the host") &&
                has(slow.window().cause, "For example, Church.wav: made for 48000 Hz."),
            "none suits: " + slow.window().problem + " " + slow.window().cause);
    // Nowhere to go from a refused file in another folder says nothing of the
    // place of the filter that plays.
    const auto other = root / "Other";
    write(other / "1.wav", "damaged");
    sound(other / "2.wav", 44100, {.5f, .5f});
    require(!i.step(true, text_of(other)), "the damaged file loaded");
    shows(i, "Church.wav", "1 of 3 in Several");
    require(!i.step() && !i.window().filter_refused.empty(), "stepped to 2.wav");
    shows(i, "Church.wav", "1 of 3 in Several");
}

// Recent Filters keeps one path a line, and a pair or a folder is one path.
void recent(const fs::path& root) {
    const auto dir = root / "Recent";
    sound(dir / "Hall L.wav", 48000, {.5f});
    sound(dir / "Hall R.wav", 48000, {.5f});
    const auto pair = text_of(dir / "Hall L.wav") + " + Hall R.wav";
    auto entries = view::recent_entries({pair, text_of(dir)});
    require(entries.size() == 2 && entries[0].path == pair, "a pair is not among the recent files");
    same(entries[0].title, "Hall (L + R).wav — Recent", "a recent pair");
    fs::remove(dir / "Hall R.wav");
    entries = view::recent_entries({pair, text_of(dir)});
    require(entries.size() == 1 && entries[0].path == text_of(dir), "a broken pair is still shown");
    same(view::reload_title(pair), "Reload Hall (L + R).wav", "Reload");
}
} // namespace

int main() {
    fs::path dir;
    try {
        dir = fs::canonical(::convolver::test::create_temp_folder("convolver-filter-set"));
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    const auto failed = convolver::test::run_cases({
        {"names", [&] { names(); }},
        {"pairs", [&] { pairs(dir); }},
        {"folders", [&] { folders(dir); }},
        {"steps", [&] { steps(dir); }},
        {"choices", [&] { choices(dir); }},
        {"window", [&] { window(dir); }},
        {"recent", [&] { recent(dir); }},
    });
    std::error_code ec;
    fs::remove_all(dir, ec);
    if (failed)
        return 1;
    std::cout << "filter set tests passed\n";
}
