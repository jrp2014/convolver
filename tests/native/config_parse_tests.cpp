// SPDX-License-Identifier: GPL-2.0-or-later
// Parser-only tests: physical locations, original tokens and effective values.
#include "advice.hpp"
#include "config_parse.hpp"
#include "require.hpp"
#include <iostream>
#include <stdexcept>
#include <string>

using namespace convolver::detail;
namespace {
using ::convolver::test::require;
// Returns the error, or fails if parsing succeeds.
ConfigurationError rejected(std::string_view text, const char* name = "t.cfg") {
    try {
        parse_configuration_text(text, name);
    } catch (const ConfigurationError& e) {
        return e;
    }
    throw std::runtime_error(std::string("expected parse failure for ") + name + ": " +
                             std::string(text));
}
void located(std::string_view text, std::size_t line, std::size_t column, const char* message) {
    const auto e = rejected(text);
    if (e.location().line != line || e.location().column != column)
        throw std::runtime_error(std::string(message) + ": got " + e.what());
}
} // namespace

int main() {
    try {
        {
            // DIAG-2: the shared message shape: problem, then labelled lines; continuation
            // lines stay with their part.
            const Advice advice{.problem = "route channel out of range: 2",
                                .cause = "The header declares 1 channel.",
                                .fix = "Use channel 0.\n    0\n    0",
                                .note = "Letter case counts."};
            const auto text = advice_text(advice);
            require(text == "route channel out of range: 2\nCause: The header declares 1 "
                            "channel.\nFix: Use channel 0.\n    0\n    0\nNote: Letter case "
                            "counts.",
                    "advice text");
            // PLUG-39 step 5b: an exception keeps the parts as they were,
            // under its standard type and with the same text.
            try {
                throw AdvisedError<std::invalid_argument>(advice);
            } catch (const std::invalid_argument& e) {
                require(e.what() == text && advice_of(e) == advice, "advised exception");
            }
            require(advice_of(std::runtime_error("plain\nCause: not a label")) ==
                        Advice{.problem = "plain\nCause: not a label"},
                    "an exception that is not advised is all problem");
            require(advice_line(advice) == "route channel out of range: 2. Cause: The header "
                                           "declares 1 channel. Fix: Use channel 0. / 0 / 0 "
                                           "Note: Letter case counts.",
                    "advice on one log line");
            require(cli_error("convolver", "a\nFix: b") == "convolver: error: a\n  Fix: b\n",
                    "command-line error shape");
            require(advice_text({.problem = "only a problem"}) == "only a problem",
                    "empty parts are left out");
            require(as_sentence("the filter is for 44100 Hz") == "The filter is for 44100 Hz." &&
                        as_sentence("room.cfg:4:1: bad") == "room.cfg:4:1: bad." &&
                        as_sentence("done.") == "done.",
                    "a problem as a sentence");
        }
        const std::string text = "\xef\xbb\xbf// generated\r\n\r\n48000 2 3 3f // header\r\n"
                                 "0.04 1\r\n0 .02 0\r\n\r\n// path\r\n  ir ü.wav  \r\n1\r\n"
                                 "-0 1.25 1\r\n0 -2.5\r\n";
        const auto doc = parse_configuration_text(text, "room.cfg");
        require(doc.kind == ParsedDocument::Kind::configuration, "configuration kind");
        const auto& c = doc.configuration;
        require(c.header_line == 3, "header line after BOM, comment and blank line");
        require(c.sample_rate == 48000 && c.input_channels == 2 && c.output_channels == 3 &&
                    c.channel_mask == 0x3f,
                "header values");
        require(c.input_delays[0].token == "0.04" && c.input_delays[0].frames == 1 &&
                    c.input_delays[1].frames == 48,
                "declared delay tokens and truncated frames");
        require(c.output_delays[1].milliseconds == .02f && c.output_delays[1].frames == 0,
                "fractional delay truncation");
        require(c.paths.size() == 1, "one path");
        const auto& p = c.paths[0];
        require(p.ir.spelling == "ir ü.wav" && p.ir.location.line == 8 && p.ir.location.column == 3,
                "trimmed reference spelling and its column");
        require(p.ir_channel == 1 && p.channel_location.line == 9, "IR channel");
        require(p.inputs.size() == 3 && p.inputs[0].token == "-0" && p.inputs[0].channel == 0 &&
                    p.inputs[0].gain == -1,
                "signed zero keeps its token and becomes gain -1");
        require(p.inputs[1].channel == 1 && p.inputs[1].gain == .25f, "fractional weight");
        require(p.inputs[2].channel == 1 && p.inputs[2].gain == 1, "repeated channel");
        require(p.outputs[1].channel == 2 && p.outputs[1].gain == -.5f, "negative fraction");

        const auto list =
            parse_configuration_text("// lists\n\na b.cfg\n  sub\\c.txt // x\n", "filters.txt");
        require(list.kind == ParsedDocument::Kind::list && list.entries.size() == 2 &&
                    list.entries[0].spelling == "a b.cfg" && list.entries[0].location.line == 3 &&
                    list.entries[1].spelling == "sub\\c.txt" &&
                    list.entries[1].location.column == 3,
                "list entries keep spaces, separators and locations");
        require(parse_configuration_text("48000.cfg\n", "l").kind == ParsedDocument::Kind::list,
                "non-numeric first token is a list");

        located("// c\n\n48000 1 1 0\n0\n0\nir.wav\n0\n 1\n0\n", 8, 2,
                "route channel after comment and blank lines");
        {
            // PLUG-39 step 5b: the error's parts carry its location and the
            // lists that include it in the problem, as its text does.
            auto e = rejected("// c\n\n48000 1 1 0\n0\n0\nir.wav\n0\n 1\n0\n");
            e.included_from({"lists.txt", 3, 0});
            const auto& a = e.advice();
            require(a.problem.starts_with("t.cfg:8:2: ") &&
                        a.problem.find("; included from lists.txt:3") != std::string::npos &&
                        !a.cause.empty() && advice_text(a) == e.what() && advice_of(e) == a,
                    "a configuration error's parts");
        }
        located("\xef\xbb\xbf"
                "48000 1 1 0\n0\n0\nir.wav\n0\n0\nnan\n",
                7, 1, "malformed output route after BOM");
        located("48000 1 1 0\r\n0 0\r\n0\r\nir.wav\r\n0\r\n0\r\n0\r\n", 2, 1,
                "delay count with CRLF");
        located("48000 1 1 0\n-1\n0\nir.wav\n0\n0\n0\n", 2, 1, "negative delay");
        located("48000 999 1 0\n0\n0\nir.wav\n0\n0\n0\n", 1, 7, "channel count limit");
        {
            // DIAG-35: a sample rate with a fraction is named, not read as a
            // configuration list, where the header cannot be anything else.
            located("// c\n48000.5 2 2 0x3\n0 0\n0 0\nir.wav\n0\n0\n0\n", 2, 1,
                    "decimal sample rate");
            const auto a = rejected("44100. 1 1 0\n0\n0\nir.wav\n0\n0\n0\n").advice();
            require(a.problem.find("'44100.'") != std::string::npos &&
                        a.fix.find("44100") != std::string::npos &&
                        a.fix.find("line 1") != std::string::npos,
                    "decimal sample rate advice");
            const auto fix = rejected("0.5 1 1 0\n0\n0\nir.wav\n0\n0\n0\n").advice().fix;
            require(fix.find("whole number") != std::string::npos &&
                        fix.find("line 1") != std::string::npos &&
                        fix.find('0') == std::string::npos,
                    "no whole rate to suggest");
            // Anything else stays a list entry, as before.
            for (const auto* entry : {"48000.5 2 2 3\nroom.cfg\n", "48000.5 2 2\n0 0\n",
                                      "48000.5 2 2 G\n0 0\n", "48000.5\n0\n", ".5 1 1 0\n0\n"})
                require(parse_configuration_text(entry, "l").kind == ParsedDocument::Kind::list,
                        "a list whose first entry only looks like a header");
        }
        located("48000 1 1 0\n0\n0\nir.wav\n0\n0\n0\nb.wav\n0\n", 8, 1,
                "incomplete second path points at its first line");
        located("48000 1 1 0\n0\n0\nir.wav\n256\n0\n0\n", 5, 1, "IR channel limit");
        located("48000 1 1 0 x\n0\n0\nir.wav\n0\n0\n0\n", 1, 1, "header field count");
        located("44100 2 2 0\nD:\\media\\center.pcm\n0\n0.0\n0.0\n", 2, 1,
                "pre-3.0 configuration without delay lines");
        {
            const auto old = rejected("44100 2 2 0\nir.wav\n0\n0\n0\n").advice();
            require(old.cause.find("3.0") != std::string::npos &&
                        old.fix.find("2 zeros") != std::string::npos,
                    "pre-3.0 diagnostic says what to add");
        }
        for (const auto* delay : {"0,5", "nan", "x"}) {
            const auto e =
                rejected("48000 1 1 0\n" + std::string(delay) + "\n0\nir.wav\n0\n0\n0\n");
            require(
                e.location().line == 2 && e.location().column == 1 &&
                    e.advice().problem.find("'" + std::string(delay) + "'") != std::string::npos &&
                    !e.advice().fix.empty() && e.advice().cause.find("3.0") == std::string::npos,
                "malformed delays are not called pre-3.0");
        }
        for (const auto bad : {std::string_view(""), std::string_view("// only\n\n"),
                               std::string_view("48\0", 3), std::string_view("a\x01")})
            rejected(bad);
        rejected(std::string(max_text_bytes + 1, 'x'));
        auto chained = rejected("48000 1 1 0\n0\n0\nir.wav\n0\n2\n0\n");
        const auto route = chained.advice();
        require(chained.code() == "syntax" && chained.location().line == 6 &&
                    chained.location().column == 1 && route.problem.starts_with("t.cfg:6:1:") &&
                    route.problem.ends_with("2") &&
                    route.cause.find("1 channel") != std::string::npos &&
                    route.cause.find("gain") != std::string::npos &&
                    route.fix.find("channel 0") != std::string::npos &&
                    route.fix.find("header") != std::string::npos &&
                    advice_text(route) == chained.what(),
                "out-of-range route must identify the channel, range and remedies");
        chained.included_from({"inner.txt", 2, 1});
        chained.included_from({"outer.txt", 4, 1});
        const auto& chain = chained.include_chain();
        const auto& advice = chained.advice();
        require(chain.size() == 2 && chain[0].file == "outer.txt" && chain[0].line == 4 &&
                    chain[1].file == "inner.txt" && chain[1].line == 2 &&
                    advice.problem ==
                        route.problem + "; included from inner.txt:2; included from outer.txt:4" &&
                    advice.cause == route.cause && advice.fix == route.fix &&
                    advice_text(advice) == chained.what(),
                "include chain is reported innermost first, on the problem line");
        // DIAG-22: a plug-in preset given as a filter is named as one, not
        // read as a list whose first entry is its XML declaration.
        const auto preset = [](std::string_view content, const char* name) {
            return advice_of(rejected(content, name));
        };
        const std::string plist = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist "
                                  "PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"\">\n<plist "
                                  "version=\"1.0\">\n<dict/>\n</plist>\n";
        const auto au = preset(plist, "Room.AUPRESET");
        require(au.problem ==
                        "Room.AUPRESET: an Audio Unit preset (.aupreset), not a filter Convolver "
                        "reads" &&
                    au.fix.find("convolver-preset converts only a .vstpreset") != std::string::npos,
                "an .aupreset is named as a preset");
        require(preset(plist, "room.txt").problem.starts_with("room.txt: an Apple property list"),
                "a renamed property list");
        require(preset(std::string_view("bplist00\x01\0", 10), "room.aupreset")
                    .problem.starts_with("room.aupreset: an Audio Unit preset"),
                "a binary property list");
        const auto renamed = preset(std::string_view("VST3\x01\0\0\0", 8), "room.bin");
        require(renamed.problem.starts_with("room.bin: a VST3 preset") &&
                    renamed.fix.find("give it a name ending in .vstpreset") != std::string::npos,
                "a renamed .vstpreset");
        // Already named .vstpreset: not told to rename it.
        const auto named = preset(std::string_view("VST3\x01\0\0\0", 8), "room.vstpreset");
        require(named.problem.starts_with("room.vstpreset: a VST3 preset") &&
                    named.fix.find("name ending") == std::string::npos &&
                    named.fix.find("plug-in window") != std::string::npos,
                "a .vstpreset is not told to take its own name");
        // A cut-short .aupreset, without </plist>, is still named as one.
        require(preset(plist.substr(0, plist.find("<dict/>")), "room.aupreset")
                    .problem.starts_with("room.aupreset: an Audio Unit preset"),
                "a cut-short .aupreset");
        // Known by content alone (Codex's review of #538): a list or
        // configuration keeps reading whatever its name, and so does a list
        // whose first entry starts like a preset.
        for (const auto* content : {"<?xml.wav\n", "bplist00.wav\n", "<plist.wav\n", "VST3.wav\n",
                                    "<?xml.wav\n<plist.wav\n"})
            for (const auto* name : {"list.txt", "list.aupreset", "list.vstpreset"})
                require(parse_configuration_text(content, name).kind == ParsedDocument::Kind::list,
                        "a list that starts like a preset is still a list");
        require(parse_configuration_text("48000 1 1 0\n0\n0\nir.wav\n0\n0\n0\n", "room.aupreset")
                        .kind == ParsedDocument::Kind::configuration,
                "a configuration named .aupreset is still a configuration");
        // A delay written for a .cfg reads back as the same frames, also past 3 s
        // at 44.1 kHz, where the plain milliseconds of some come out one short.
        for (const int hz : {44100, 48000, 88200, 96000, 192000})
            for (std::size_t frames = 0; frames < 500000; frames += frames < 3000 ? 1 : 61) {
                const auto token = delay_token(frames, hz);
                const auto delayed =
                    std::to_string(hz) + " 1 1 0\n0\n" + token + "\nir.wav\n0\n0\n0\n";
                require(!token.empty() && parse_configuration_text(delayed, "d.cfg")
                                                  .configuration.output_delays.at(0)
                                                  .frames == frames,
                        std::to_string(frames) + " frames at " + std::to_string(hz) +
                            " Hz: " + token);
            }
        require(delay_token(134505, 44100) == "3050.01", "a delay of 3050 ms at 44.1 kHz");
        std::cout << "configuration parser tests passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
