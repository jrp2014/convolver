// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-3: preset containers built without any plug-in SDK. The VST3 writer is
// also compared byte for byte with Steinberg's (tests/vst3/preset_format_tests.cpp),
// and tests/plugins/preset_tests.py reads all three formats independently.
#include "host_report_text.hpp"
#include "presets.hpp"
#include "require.hpp"
#include "temp_path.hpp"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
using namespace convolver;
namespace {
using ::convolver::test::rejects;
using ::convolver::test::require;
std::span<const std::byte> bytes(std::string_view text) {
    return std::as_bytes(std::span(text.data(), text.size()));
}
void put(std::vector<std::byte>& data, std::size_t at, std::string_view text) {
    for (std::size_t i = 0; i < text.size(); ++i)
        data[at + i] = static_cast<std::byte>(text[i]);
}
void put64(std::vector<std::byte>& data, std::size_t at, std::uint64_t value) {
    for (unsigned i = 0; i < 8; ++i)
        data[at + i] = std::byte((value >> (8 * i)) & 255);
}
HostState routed(std::size_t inputs, std::size_t outputs, std::uint32_t mask = 0) {
    Configuration c{48000, inputs, outputs, mask, {}, {}, {}};
    c.input_delays.assign(inputs, 0);
    c.output_delays.assign(outputs, 0);
    for (std::size_t o = 0; o < outputs; ++o)
        c.paths.push_back({{1.f, -.5f, .25f},
                           {{static_cast<std::uint32_t>(o % inputs), 1.f}},
                           {{static_cast<std::uint32_t>(o), .5f}}});
    return {std::move(c), false};
}
bool same(const HostState& a, const HostState& b) {
    return encode_host_state(a) == encode_host_state(b);
}
} // namespace

int main() {
    try {
        // RFC 4648 section 10 test vectors.
        const char* vectors[][2] = {{"", ""},
                                    {"f", "Zg=="},
                                    {"fo", "Zm8="},
                                    {"foo", "Zm9v"},
                                    {"foob", "Zm9vYg=="},
                                    {"fooba", "Zm9vYmE="},
                                    {"foobar", "Zm9vYmFy"}};
        for (auto& v : vectors)
            require(presets::base64(bytes(v[0])) == v[1], std::string("base64 of ") + v[0]);

        using presets::Format;
        require(presets::format_for("a/Room.vstpreset") == Format::vst3, "vstpreset");
        require(presets::format_for("Room.AUPRESET") == Format::au, "aupreset, any case");
        require(presets::format_for("Room.preset.lv2") == Format::lv2, "LV2 bundle");
        require(!presets::format_for("Room.cfg") && !presets::format_for("Room"), "unknown");

        // The VST3 container, field by field (vstpresetfile.h).
        const auto stereo = routed(2, 2, 3);
        const auto file = presets::vst3_preset(stereo);
        const auto encoded = encode_host_state(stereo);
        require(file.size() == 48 + 4 + encoded.size() + 28, "header, one chunk and its list");
        const auto component = std::span(file).subspan(48, 4 + encoded.size());
        for (unsigned i = 0; i < 4; ++i)
            require(component[i] == std::byte((encoded.size() >> (8 * i)) & 255),
                    "little-endian component state length");
        require(std::equal(encoded.begin(), encoded.end(), component.begin() + 4),
                "component contains the encoded state");
        const auto id = presets::vst3_class_id();
        require(id.size() == 32 && std::memcmp(file.data(), "VST3\1\0\0\0", 8) == 0 &&
                    std::memcmp(file.data() + 8, id.data(), 32) == 0,
                "header and class ID");
        require(std::memcmp(file.data() + 48 + component.size(), "List\1\0\0\0Comp", 12) == 0,
                "chunk list");
        require(same(presets::read_vst3_preset(file), stereo), "VST3 round trip");

        // Hosts save other chunks too, in any order, and may pad the state;
        // a lower-case class ID is the same ID.
        auto hosted = file;
        const auto list_at = 48 + component.size();
        hosted.resize(list_at); // drop the list, append a controller chunk and a new list
        const auto cont_at = hosted.size();
        for (char c : std::string_view("controller"))
            hosted.push_back(static_cast<std::byte>(c));
        hosted.push_back(std::byte{0}); // padding after the state inside 'Comp' is ignored
        const auto new_list = hosted.size();
        hosted.resize(new_list + 8 + 2 * 20);
        put(hosted, new_list, "List");
        hosted[new_list + 4] = std::byte{2};
        put(hosted, new_list + 8, "Cont");
        put64(hosted, new_list + 12, cont_at);
        put64(hosted, new_list + 20, 10);
        put(hosted, new_list + 28, "Comp");
        put64(hosted, new_list + 32, 48);
        put64(hosted, new_list + 40, component.size() + 11);
        put64(hosted, 40, new_list);
        for (std::size_t i = 8; i < 40; ++i)
            if (auto c = static_cast<char>(hosted[i]); c >= 'A' && c <= 'F')
                hosted[i] = static_cast<std::byte>(c - 'A' + 'a');
        require(same(presets::read_vst3_preset(hosted), stereo), "host-saved VST3 preset");

        // Version-1 states are never rejected for their layout: any mask, any
        // count pairing within the limits, and the empty (identity) instance.
        for (std::uint32_t mask : {0U, 1U, 0x3FU, 0x3FFFFU, 0xFFFFFFFFU}) {
            const auto upmix = routed(2, 6, mask);
            require(same(presets::read_vst3_preset(presets::vst3_preset(upmix)), upmix),
                    "any version-1 mask");
        }
        const HostState empty{};
        require(!presets::read_vst3_preset(presets::vst3_preset(empty)).configuration,
                "empty instance");

        // Damage: every truncation, foreign plug-ins, broken lists. DIAG-29:
        // each says what is wrong in the user's words, never by the file
        // format's parts (chunks, 'Comp', the state's own terms).
        const auto plain = [](const std::string& message) {
            for (const auto* jargon : {"chunk", "Comp", "header", "host state", "length"})
                if (message.find(jargon) != std::string::npos)
                    return false;
            return message.starts_with("it");
        };
        for (std::size_t n = 0; n < file.size(); ++n) {
            const auto message =
                rejects([&] { presets::read_vst3_preset(std::span(file).first(n)); }, "truncated");
            require(plain(message), "in the user's words: " + message);
        }
        auto foreign = file;
        put(foreign, 8, "0123456789ABCDEF0123456789ABCDEF");
        require(rejects([&] { presets::read_vst3_preset(foreign); }, "foreign")
                        .find("another plug-in") != std::string::npos,
                "foreign class explained");
        auto no_comp = file;
        put(no_comp, list_at + 8, "Cont");
        require(rejects([&] { presets::read_vst3_preset(no_comp); }, "no component chunk") ==
                    "it is a VST3 preset with no saved plug-in data",
                "no component chunk: in the user's words");
        auto far = file;
        put64(far, list_at + 12, file.size());
        require(rejects([&] { presets::read_vst3_preset(far); }, "chunk past the end") ==
                    "it is a damaged VST3 preset: its saved data runs past the end of the file",
                "chunk past the end: in the user's words");
        auto huge = file;
        put64(huge, list_at + 20, ~std::uint64_t{0});
        rejects([&] { presets::read_vst3_preset(huge); }, "chunk size overflow");
        auto lost = file;
        put64(lost, 40, ~std::uint64_t{0});
        rejects([&] { presets::read_vst3_preset(lost); }, "list offset overflow");
        // ROBUST-21: a list inside the header (in place of the version) is
        // refused in the user's words; a list naming more entries than it
        // holds ends at its last whole one, as the VST3 SDK reads it.
        auto inside = file;
        put(inside, 4, "List");
        put64(inside, 40, 4);
        require(rejects([&] { presets::read_vst3_preset(inside); }, "list in the header") ==
                    "it is a damaged VST3 preset: the list of what it holds is missing",
                "list in the header: in the user's words");
        auto long_count = file;
        put(long_count, list_at + 4, std::string_view("\2\0\0\0", 4));
        require(same(presets::read_vst3_preset(long_count), stereo),
                "a list naming more entries than it holds still reads");

        // PLUG-31: the filter file's name for the VST3 window, with the
        // filter's identity, as the 'Cont' chunk after 'Comp' (the
        // controller state, PLUG-22).
        const auto named = presets::vst3_filter_name(stereo, "Living room 48k.cfg");
        require(named.name == "Living room 48k.cfg" &&
                    named.identity ==
                        filter_identity_text(configuration_identity(*stereo.configuration)) &&
                    named.identity.size() == 16,
                "filter name and identity");
        const auto with_name = presets::vst3_preset(stereo, named);
        const auto cont = vst3::encode_controller_state(named);
        const auto named_list = 48 + component.size() + cont.size();
        require(with_name.size() == named_list + 8 + 2 * 20 &&
                    std::memcmp(with_name.data() + 48, component.data(), component.size()) == 0 &&
                    std::memcmp(with_name.data() + 48 + component.size(), cont.data(),
                                cont.size()) == 0 &&
                    std::memcmp(with_name.data() + named_list, "List\2\0\0\0Comp", 12) == 0 &&
                    std::memcmp(with_name.data() + named_list + 28, "Cont", 4) == 0,
                "header, both chunks and their list");
        const auto restored = presets::read_vst3_preset(with_name);
        require(same(restored, stereo), "named VST3 round trip");
        // The identity the plug-in finds for the filter it decodes.
        require(filter_identity_text(configuration_identity(*restored.configuration)) ==
                    named.identity,
                "identity changed by the round trip");
        const auto back = presets::read_vst3_filter_name(with_name);
        require(back.name == named.name && back.identity == named.identity, "name read back");
        require(presets::read_vst3_filter_name(file).name.empty() &&
                    presets::read_vst3_filter_name(hosted).name.empty(),
                "a name read from a preset without one");
        // No name rather than one the plug-in would not read.
        for (const auto& bad :
             {std::string(), std::string(max_filter_name_bytes + 1, 'a'), std::string("\xFF.wav")})
            require(presets::vst3_filter_name(stereo, bad).name.empty(), "a bad name kept");
        require(presets::vst3_filter_name(empty, "room.wav").name.empty(),
                "a name without a filter");
        // A damaged name chunk is no name, and the filter still loads.
        auto far_name = with_name;
        put64(far_name, named_list + 8 + 20 + 4, with_name.size());
        require(presets::read_vst3_filter_name(far_name).name.empty() &&
                    same(presets::read_vst3_preset(far_name), stereo),
                "a damaged name chunk");
        for (std::size_t n = 0; n < with_name.size(); ++n)
            require(presets::read_vst3_filter_name(std::span(with_name).first(n)).name.empty(),
                    "a name from a truncated preset");

        // PLUG-26: the file reader convolver-preset and the plug-in windows
        // share: the preset's state, the name only while it names this
        // filter, and a message naming the file when it cannot be read.
        {
            const auto folder = ::convolver::test::create_temp_folder("convolver-preset-file");
            const auto write = [&](const char* name, std::span<const std::byte> data) {
                const auto path = folder / name;
                std::ofstream(path, std::ios::binary)
                    .write(reinterpret_cast<const char*>(data.data()),
                           static_cast<std::streamsize>(data.size()));
                return path;
            };
            auto read = presets::read_vst3_preset_file(write("named.vstpreset", with_name));
            require(same(read.state, stereo) && read.filter_name == named.name,
                    "preset file: state or name");
            read = presets::read_vst3_preset_file(write("plain.vstpreset", file));
            require(same(read.state, stereo) && read.filter_name.empty(),
                    "preset file without a name");
            // A name whose identity is another filter's is not kept.
            auto other = named;
            other.identity = std::string(16, '0');
            read = presets::read_vst3_preset_file(
                write("other.vstpreset", presets::vst3_preset(stereo, other)));
            require(read.filter_name.empty(), "preset file: another filter's name kept");
            const auto header = std::span(foreign).first(48);
            const auto wrong = write("foreign.vstpreset", header);
            std::filesystem::resize_file(wrong, 8 * 1024 * 1024);
            require(rejects([&] { presets::read_vst3_preset_file(wrong); }, "foreign file") ==
                        rejects([&] { presets::read_vst3_preset(header); }, "foreign header"),
                    "file and memory readers disagreed on the class");
            const auto short_file = write("short.vstpreset", header.first(47));
            require(
                rejects([&] { presets::read_vst3_preset_file(short_file); }, "short file") ==
                    rejects([&] { presets::read_vst3_preset(header.first(47)); }, "short header"),
                "file and memory readers disagreed on a short header");
            const auto missing = rejects(
                [&] { presets::read_vst3_preset_file(folder / "gone.vstpreset"); }, "no file");
            require(missing.find("cannot open") != std::string::npos &&
                        missing.find("gone.vstpreset") != std::string::npos &&
                        missing.find("Fix: ") != std::string::npos,
                    "missing preset file: " + missing);
            const auto damaged = rejects(
                [&] {
                    presets::read_vst3_preset_file(
                        write("damaged.vstpreset", std::span(with_name).first(60)));
                },
                "a damaged preset file");
            require(!damaged.empty(), "damaged preset file");
            std::filesystem::remove_all(folder);
        }

        // AU: Apple's standard keys plus ours; the name is XML-escaped.
        const auto au = presets::au_preset(stereo, "Room <A&B>");
        for (const char* part :
             {"<key>convolver-state</key>", "<key>data</key>\n\t<data>\n\t</data>",
              "<key>version</key>\n\t<integer>0</integer>",
              "<key>type</key>\n\t<integer>1635083896</integer>",
              "<string>Room &lt;A&amp;B&gt;</string>"})
            require(au.find(part) != std::string::npos, std::string("AU preset has ") + part);
        // VST3-31: a filter file name that cannot be stored (a control
        // character, DEL included, as the preset name's check refuses) is
        // left out, not written into the property list.
        const std::string filter_key =
            "<key>" + std::string(presets::au_filter_name_key) + "</key>";
        require(presets::au_preset(stereo, "Room", "impulse.wav").find(filter_key) !=
                        std::string::npos &&
                    presets::au_preset(stereo, "Room", "tab\t.wav").find(filter_key) ==
                        std::string::npos &&
                    presets::au_preset(stereo, "Room", "del\x7f.wav").find(filter_key) ==
                        std::string::npos,
                "an .aupreset keeps a filter file name with a control character in it");

        // LV2: one preset per fixed layout, chosen by the filter's counts; a
        // discrete layout before an Ambisonic one with the same counts
        // (LV2-16), which plays the filter alike.
        const auto state_uri = presets::lv2_state_uri();
        for (const auto& layout : identity::fixed_layouts) {
            const auto preset =
                presets::lv2_preset(routed(static_cast<std::size_t>(layout.inputs),
                                           static_cast<std::size_t>(layout.outputs)),
                                    "Room");
            const bool shadowed =
                layout.input == identity::Meaning::ambisonic &&
                std::any_of(identity::fixed_layouts.begin(), identity::fixed_layouts.end(),
                            [&](const identity::Layout& other) {
                                return other.input == identity::Meaning::discrete &&
                                       other.inputs == layout.inputs &&
                                       other.outputs == layout.outputs;
                            });
            const auto expected = shadowed ? "discrete-" + std::to_string(layout.inputs) + "-" +
                                                 std::to_string(layout.outputs)
                                           : std::string(layout.id);
            require(preset.plugin_uri == std::string(identity::lv2_base_uri) + expected,
                    "LV2 plug-in URI");
            require(preset.manifest.find("<" + preset.plugin_uri + ">") != std::string::npos &&
                        preset.preset.find("<" + state_uri + "> \"") != std::string::npos,
                    "LV2 manifest and state key");
        }
        const auto quoted = presets::lv2_preset(routed(2, 2), "Say \"hi\" \\ there");
        require(quoted.preset.find("rdfs:label \"Say \\\"hi\\\" \\\\ there\" ;") !=
                    std::string::npos,
                "Turtle escaping");
        const auto why =
            rejects([&] { presets::check_writable(Format::lv2, routed(3, 3), "x"); }, "3->3");
        require(why.find("2->6") != std::string::npos && why.find("3 inputs") != std::string::npos,
                "LV2 layouts explained");
        rejects([&] { presets::check_writable(Format::lv2, empty, "x"); }, "LV2 empty");
        presets::check_writable(Format::au, empty, "x");
        // EDGE-1: a list kept whole converts to formats that keep it, never
        // to LV2, whose plug-in it is for cannot be known.
        HostState kept_list;
        kept_list.list = std::make_shared<const HostList>(
            HostList{{1, false, false, "a.cfg",
                      std::make_shared<const Configuration>(*routed(2, 2).configuration)},
                     {2, false, false, "b.cfg",
                      std::make_shared<const Configuration>(*routed(2, 6).configuration)}});
        presets::check_writable(Format::vst3, kept_list, "x");
        presets::check_writable(Format::au, kept_list, "x");
        require(rejects([&] { presets::check_writable(Format::lv2, kept_list, "x"); }, "LV2 list")
                        .find("--input-channels") != std::string::npos,
                "an LV2 preset from a list kept whole is refused with a way on");
        HostState failed;
        failed.failed = true;
        for (auto format : {Format::vst3, Format::au, Format::lv2})
            require(rejects([&] { presets::check_writable(format, failed, "x"); }, "failed load")
                            .find("failed to load") != std::string::npos,
                    "a saved failed load is converted");
        // PLUG-12: one sample more than 64 MiB of saved state holds. With its
        // two delays, this mono filter takes 19 words besides its samples,
        // and PLUG-13 keeps room for the settings free.
        HostState oversized = routed(1, 1);
        oversized.configuration->paths.front().impulse.assign(
            (max_host_state_bytes - host_settings_room_bytes) / 4 - 18, 0.1F);
        require(encoded_host_state_size(oversized) ==
                    max_host_state_bytes - host_settings_room_bytes + 4,
                "oversized state is not one word into the settings' room");
        for (auto format : {Format::vst3, Format::au, Format::lv2})
            require(rejects([&] { presets::check_writable(format, oversized, "x"); }, "oversized")
                            .find("too large to save") != std::string::npos,
                    "an oversized filter is refused and explained");
        oversized.configuration->paths.front().impulse.pop_back();
        for (auto format : {Format::vst3, Format::au, Format::lv2})
            presets::check_writable(format, oversized, "x");
        for (auto format : {Format::vst3, Format::au})
            presets::check_writable(format, routed(16, 12), "x");
        const auto no_layout =
            rejects([&] { presets::check_writable(Format::lv2, routed(16, 12), "x"); }, "16x12");
        require(no_layout.find("no LV2 plug-in takes") != std::string::npos &&
                    no_layout.find("4->4 Ambisonic") != std::string::npos,
                "counts with no fixed LV2 layout are refused, naming the layouts");
        for (auto format : {Format::vst3, Format::au, Format::lv2}) {
            require(rejects([&] { presets::check_writable(format, routed(17, 17), "x"); }, "17x17")
                            .find("1 to 16") != std::string::npos,
                    "channel limit explained");
            // Empty, a tab, invalid UTF-8, an overlong '/', U+FFFE, U+FDD0 and
            // U+10FFFF: none can be stored in XML and Turtle. A .vstpreset stores
            // no name, so any file name will do for one.
            for (std::string_view name :
                 {std::string_view(""), std::string_view("a\tb"), std::string_view("\xff"),
                  std::string_view("\xc0\xaf"), std::string_view("a\xef\xbf\xbe"),
                  std::string_view("\xef\xb7\x90"), std::string_view("\xf4\x8f\xbf\xbf")}) {
                if (format == Format::vst3)
                    presets::check_writable(format, stereo, name);
                else
                    rejects([&] { presets::check_writable(format, stereo, name); }, "bad name");
            }
            presets::check_writable(format, stereo, "Raum \xc3\xbc \xf0\x9f\x8e\xa7");
        }
        // PERF-28: one PresetData writes every format from one check and one
        // encoding, and each file is the one the single-format writers give.
        {
            const auto folder = ::convolver::test::create_temp_folder("convolver-preset-data");
            const auto read = [](const std::filesystem::path& path) {
                std::ifstream in(path, std::ios::binary);
                return std::string(std::istreambuf_iterator<char>(in), {});
            };
            const Format all[] = {Format::vst3, Format::au, Format::lv2};
            // PLUG-59: it keeps what it writes, not the state, so a state gone
            // before writing gives the same files.
            auto copy = std::make_unique<HostState>(stereo);
            const presets::PresetData data(*copy, all, "Room");
            copy.reset();
            require(data.lv2_layout() && data.lv2_layout()->inputs == 2 &&
                        data.lv2_layout()->outputs == 2,
                    "PresetData does not give the 2-in, 2-out LV2 layout it writes");
            data.write(Format::vst3, folder / "Room.vstpreset", "impulse.wav");
            data.write(Format::au, folder / "Room.aupreset", "impulse.wav");
            data.write(Format::lv2, folder / "Room.preset.lv2");
            const auto vst3 =
                presets::vst3_preset(stereo, presets::vst3_filter_name(stereo, "impulse.wav"));
            const auto lv2 = presets::lv2_preset(stereo, "Room");
            require(read(folder / "Room.vstpreset") ==
                        std::string(reinterpret_cast<const char*>(vst3.data()), vst3.size()),
                    "PresetData's .vstpreset differs from vst3_preset()");
            require(read(folder / "Room.aupreset") ==
                        presets::au_preset(stereo, "Room", "impulse.wav"),
                    "PresetData's .aupreset differs from au_preset()");
            require(read(folder / "Room.preset.lv2" / "manifest.ttl") == lv2.manifest &&
                        read(folder / "Room.preset.lv2" / "preset.ttl") == lv2.preset,
                    "PresetData's LV2 folder differs from lv2_preset()");
            // Writing never replaces a file, and a format not checked is refused.
            rejects([&] { data.write(Format::au, folder / "Room.aupreset"); }, "a replaced file");
            const Format vst3_only[] = {Format::vst3};
            rejects(
                [&] {
                    presets::PresetData(stereo, vst3_only, "Room")
                        .write(Format::lv2, folder / "Other.preset.lv2");
                },
                "a format the data was not checked for");
            require(!std::filesystem::exists(folder / "Other.preset.lv2"),
                    "an unchecked format created its folder");
            // A format the state cannot be written in is refused while
            // checking, before anything could be created.
            const auto three = routed(3, 3);
            require(rejects([&] { presets::PresetData(three, all, "Room"); }, "3->3 in LV2")
                            .find("no LV2 plug-in takes") != std::string::npos,
                    "PresetData does not give the LV2 layout's refusal");
            // A comparison saved with B alone can become a slot again. Its
            // old letter and gain reduction belong to the old comparison.
            auto kept = std::make_shared<HostBank>();
            kept->playing = 1;
            auto& last = kept->slots.emplace_back();
            last.letter = 1;
            last.source = "room.wav";
            last.offset_db = -6;
            last.filter = std::make_shared<Configuration>(*stereo.configuration);
            HostState saved;
            saved.bank = kept;
            saved.preset_name = "Room";
            const auto slot = presets::comparison_slot(
                presets::read_vst3_preset(presets::vst3_preset(saved)), {});
            require(slot && slot->filter && slot->source == last.source && slot->preset_name &&
                        slot->name == saved.preset_name && slot->letter == 0 &&
                        slot->offset_db == 0,
                    "the one remaining filter did not start a fresh comparison");
            // Without a preset name, the slot's own name stays the user's.
            last.name = "Night";
            saved.preset_name.clear();
            const auto users_own = presets::comparison_slot(
                presets::read_vst3_preset(presets::vst3_preset(saved)), {});
            require(users_own && users_own->name == last.name && !users_own->preset_name,
                    "the one remaining filter lost the name the user gave it");
            // The decoder rejects a lone "No filter", but callers can build one in memory.
            auto empty_bank = std::make_shared<HostBank>();
            empty_bank->slots.emplace_back().kind = HostSlot::Kind::no_filter;
            HostState no_filter;
            no_filter.bank = empty_bank;
            require(!presets::comparison_slot(std::move(no_filter), {}),
                    "a slot without a filter or list started a comparison");
            // EDGE-4: "No filter" that plays, compared with a filter.
            const auto beside_none = [](const HostState& with) {
                auto bank = std::make_shared<HostBank>();
                bank->slots.resize(2);
                bank->slots[0].kind = HostSlot::Kind::no_filter;
                bank->slots[1].letter = 1;
                bank->slots[1].filter = std::make_shared<Configuration>(*with.configuration);
                bank->partner = 1;
                HostState state;
                state.bank = std::move(bank);
                return state;
            };
            for (const auto format : {Format::vst3, Format::au})
                rejects([&] { presets::check_writable(format, beside_none(routed(17, 17)), "R"); },
                        "17 channels beside No filter");
            require(presets::lv2_preset(beside_none(stereo), "Room").plugin_uri == lv2.plugin_uri,
                    "No filter and a stereo filter are not for the stereo LV2 plug-in");
            std::filesystem::remove_all(folder);
        }
        std::cout << "Preset containers: VST3, AU and LV2 from one host state\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
