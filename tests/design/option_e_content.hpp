// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-101, step 0 of the filter banks plan
// (docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#the-window):
// what the Option E mock-ups show, as data, so that the macOS and Windows
// probes (option_e_probe.mm, option_e_probe_win.cpp) lay out the same window
// with each system's native controls and measure it. The words follow the
// plan as jrp revised it on 13 December 2026; nothing here is the plug-in's
// own text, which comes from portable/window_model.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

namespace option_e {

// The plan's spacing ("the same 20-point margins and 10-point gaps"),
// with less above and below, as the mock-ups have.
inline constexpr double margin = 20;
inline constexpr double margin_vertical = 12;
inline constexpr double gap = 8;
// The plot never gets less than this height for its curves, at any size;
// the frequency axis's figures are drawn below it.
inline constexpr double plot_least = 110;
inline constexpr double axis_left = 40;   // The level axis's figures and its title.
inline constexpr double axis_bottom = 16; // The frequency axis's figures.
// The difference strip under a Frequency comparison (the plan's overlay,
// on by default): ±6 dB in 50 points.
inline constexpr double difference_height = 50;
// Speakers goes beside Response only when the user chooses it and both
// columns fit (decision 21): Response at least 560 points, the speakers'
// column 360 points, with a divider and 16 points either side. Response
// takes all the width left, so the plot narrows only by the user's choice.
inline constexpr double analysis_least = 560;
inline constexpr double speakers_column = 360;
inline constexpr double alongside_from = analysis_least + 2 * 16 + speakers_column;
// The problems area's bounds (decision 19): a headline of two lines at
// most and a detail of three, then an ellipsis and Review All.
inline constexpr int headline_lines = 2;
inline constexpr int detail_lines = 3;
// The Speakers table gives up rows down to three; Details' text down to
// three lines.
inline constexpr int table_least_rows = 3;
inline constexpr int details_least_lines = 3;

enum class Tone { info, warning, error };

// A problem: a headline that says what happened and what still plays, a
// line of detail, then at most one fix (with no filter, a second button),
// or a disclosure for the details. Never collapsed.
struct Problem {
    Tone tone;
    const char* headline;
    const char* detail;
    const char* fix = nullptr;
    const char* second = nullptr;  // A second button ("Try an Example").
    const char* details = nullptr; // A disclosure ("Failed load details").
};

struct Side {
    const char* name;   // "B · Revised": after "✓ Playing " or "Play ".
    const char* detail; // "Version 3 · matched −1.6 dB".
};

struct Speaker {
    const char* name;
    const char* output;
    double now_dbfs;
    double peak_below; // dB below clipping.
    const char* trim;
    const char* delay_samples;
    const char* delay_ms;
    const char* polarity;
    bool adjusted() const {
        return std::string_view(trim) != "0.0" || std::string_view(delay_samples) != "0" ||
               std::string_view(polarity) != "Normal";
    }
};

inline constexpr std::array<Speaker, 6> speakers{{
    {"Left bass", "Out 1", -31.0, 12, "0.0", "0", "0.00", "Normal"},
    {"Right bass", "Out 2", -30.5, 11, "0.0", "0", "0.00", "Normal"},
    {"Left mid", "Out 3", -27.9, 18, "−1.0", "10", "0.21", "Normal"},
    {"Right mid", "Out 4", -28.1, 18, "−1.0", "10", "0.21", "Normal"},
    {"Left treble", "Out 5", -28.7, 20, "−2.0", "22", "0.46", "Inverted"},
    {"Right treble", "Out 6", -28.9, 20, "−2.0", "22", "0.46", "Inverted"},
}};
// Speaker names as long as CNVS 7 allows (64 bytes of UTF-8).
inline constexpr std::array<Speaker, 6> long_speakers{{
    {"Grave gauche — caisson Ø 38 cm, sous l’escalier du salon", "Out 1", -31.0, 12, "0.0", "0",
     "0.00", "Normal"},
    {"Grave droit — caisson Ø 38 cm, sous l’escalier du salon", "Out 2", -30.5, 11, "0.0", "0",
     "0.00", "Normal"},
    {"Médium gauche — haut-parleur à pavillon, étagère du haut", "Out 3", -27.9, 18, "−1.0", "10",
     "0.21", "Normal"},
    {"Médium droit — haut-parleur à pavillon, étagère du haut", "Out 4", -28.1, 18, "−1.0", "10",
     "0.21", "Normal"},
    {"Aigu gauche — tweeter à ruban, rangée supérieure (salon)", "Out 5", -28.7, 20, "−2.0", "22",
     "0.46", "Inverted"},
    {"Aigu droit — tweeter à ruban, rangée supérieure (salon)", "Out 6", -28.9, 20, "−2.0", "22",
     "0.46", "Inverted"},
}};

// More outputs: a three-way pair with two subwoofers, and a 7.1.4 room.
// Pairs stay side by side, so the legend's left and right sides still hold.
inline constexpr std::array<Speaker, 8> eight_speakers{{
    {"Left bass", "Out 1", -31.0, 12, "0.0", "0", "0.00", "Normal"},
    {"Right bass", "Out 2", -30.5, 11, "0.0", "0", "0.00", "Normal"},
    {"Left mid", "Out 3", -27.9, 18, "−1.0", "10", "0.21", "Normal"},
    {"Right mid", "Out 4", -28.1, 18, "−1.0", "10", "0.21", "Normal"},
    {"Left treble", "Out 5", -28.7, 20, "−2.0", "22", "0.46", "Inverted"},
    {"Right treble", "Out 6", -28.9, 20, "−2.0", "22", "0.46", "Inverted"},
    {"Left subwoofer", "Out 7", -33.2, 9, "+2.0", "0", "0.00", "Normal"},
    {"Right subwoofer", "Out 8", -33.0, 9, "+2.0", "0", "0.00", "Normal"},
}};
inline constexpr std::array<Speaker, 12> twelve_speakers{{
    {"Left front", "Out 1", -27.0, 16, "0.0", "0", "0.00", "Normal"},
    {"Right front", "Out 2", -27.2, 16, "0.0", "0", "0.00", "Normal"},
    {"Left surround", "Out 3", -29.9, 18, "−1.5", "96", "2.00", "Normal"},
    {"Right surround", "Out 4", -30.1, 18, "−1.5", "96", "2.00", "Normal"},
    {"Left back", "Out 5", -31.4, 19, "−2.0", "144", "3.00", "Normal"},
    {"Right back", "Out 6", -31.2, 19, "−2.0", "144", "3.00", "Normal"},
    {"Left top front", "Out 7", -32.8, 21, "−3.0", "48", "1.00", "Normal"},
    {"Right top front", "Out 8", -32.6, 21, "−3.0", "48", "1.00", "Normal"},
    {"Left top back", "Out 9", -33.0, 21, "−3.0", "72", "1.50", "Normal"},
    {"Right top back", "Out 10", -33.1, 21, "−3.0", "72", "1.50", "Normal"},
    {"Centre", "Out 11", -26.5, 15, "0.0", "24", "0.50", "Normal"},
    {"LFE", "Out 12", -35.0, 8, "+4.0", "0", "0.00", "Normal"},
}};

// The legend shows three speakers: Left bass, Left mid and Left treble, or
// the right-hand three while a right-hand speaker is selected.
inline constexpr std::array<std::size_t, 3> legend_speakers{0, 2, 4};

// The finding: the Measured line as a headline, the Try line, then a
// disclosure holding Might mean and the rest.
struct Finding {
    const char* headline = nullptr; // nullptr: no finding (no filter).
    const char* try_this = nullptr;
    const char* more = "More about this difference";
    const char* might_mean = nullptr;
    const char* rest = nullptr;
};

// How the playing slot's curve differs from the compared one (playing
// minus compared), on the legend entry `speaker`: a bump of `db` at `hz`,
// and `shelf_db` above 200 Hz. The plot, the difference strip, the cursor
// and the finding all follow these figures, so the picture agrees with the
// words.
struct Change {
    std::size_t speaker = 0; // Index into legend_speakers.
    double hz = 63, db = -1.8, q = 2.2, shelf_db = 0;
    // A second bump and shelf, for the interactive mock-up's pairs of
    // slots that each differ from B.
    std::size_t speaker2 = 0;
    double hz2 = 1000, db2 = 0, q2 = 1, shelf2_db = 0;
};

enum class Plot { frequency, decay, empty };
// The workspaces under the bar (decision 19).
enum class Workspace { analysis, speakers, details };

struct Scenario {
    const char* id; // The pictures' file names.
    const char* what;
    // The size, points (macOS) or 1/96 inch (Windows): jrp's working
    // targets of 13 December 2026.
    int width, height;
    // false for a mock-up made to overflow (every disclosure open), which
    // measures how much room a window would have to find.
    bool expect_fit = true;
    const char* filter_name = "Living room 48k.cfg";
    const char* status = "Active";
    Tone status_tone = Tone::info;
    std::span<const Problem> problems = {};
    // The comparison: a question and two sides, or one filter's sentence.
    const char* question = nullptr; // nullptr: one filter.
    Side playing = {};
    Side other = {};
    // Each slot keeps its side: true once the right-hand slot plays.
    bool playing_right = false;
    bool change_menu = true;
    const Problem* candidate = nullptr; // A warning about the candidate.
    bool keep = false;                  // Before and Now: Keep under each version.
    const char* keep_note = nullptr;
    const char* description = nullptr; // One filter: what it measurably does.
    const char* quiet = nullptr;       // The quiet line.
    // Each slot's level and where it comes from, for Details' Filter and
    // signal (the walkthrough of 19 December 2026: totals on the cards,
    // the breakdown here).
    const char* levels = nullptr;
    Plot plot = Plot::frequency;
    const char* empty_text = nullptr;
    const char* input = "1 (Left)";
    std::size_t legend = 3;
    Change change = {};
    bool cursor = false; // 760 and wider: the cursor and its readout.
    const char* cursor_line = nullptr;
    double cursor_hz = 0; // Where the cursor is; 0: at the change.
    Finding finding = {};
    bool finding_open = false;
    // Index into the speakers: the one selection that the legend, the
    // plot, the finding, the speaker row, Adjust and the table all show.
    // A right-hand speaker shows the right-hand legend (input 2).
    std::size_t selected = 0;
    bool strip = true; // The selected speaker's row, in Response.
    // The compared slot's own departure from base_db, so that each slot's
    // curve is the same whether it plays, is compared or was kept.
    Change compared{0, 1000, 0, 1, 0};
    Workspace workspace = Workspace::analysis;
    bool beside = false;                           // The user chose Speakers beside Response.
    bool plot_options_open = false;                // ▸ Plot options, in Response.
    bool delay_in_ms = false;                      // Adjust's Delay unit.
    bool matched = true;                           // Match levels.
    const char* plot_shows = "Effective response"; // Or "Filter only".
    // The legend's curves, moved by the speakers' trims from the values
    // the content shows (the effective response).
    std::array<double, 3> curve_offset_db{};
    std::span<const Speaker> speaker_list = speakers;
    // Playback, with today's controls.
    const char* gain = "−3.0";
    const char* gain_mode = "Manual";
    int mix = 100;
    bool mix_fixed = false; // No dry signal: Mix does nothing.
    const char* mix_note = nullptr;
    const char* latency = "512 frames";
};

// Whether the Speakers workspace can go beside Response, and whether it does.
inline bool beside_offered(const Scenario& s) {
    return s.width >= alongside_from;
}
inline bool alongside(const Scenario& s) {
    return s.beside && beside_offered(s);
}
// The Response column's width, its margins included.
inline double analysis_column(const Scenario& s) {
    return alongside(s) ? s.width - 2 * 16 - speakers_column : s.width;
}

// The problems, most serious first: a refusal or fault, then what has
// happened, then what could (the candidate's), then notes.
inline std::vector<const Problem*> ordered_problems(const Scenario& s) {
    std::vector<const Problem*> all;
    for (const Problem& p : s.problems)
        all.push_back(&p);
    if (s.candidate)
        all.push_back(s.candidate);
    const auto rank = [](Tone t) { return t == Tone::error ? 0 : t == Tone::warning ? 1 : 2; };
    std::stable_sort(all.begin(), all.end(), [&](const Problem* a, const Problem* b) {
        return rank(a->tone) < rank(b->tone);
    });
    return all;
}

// Details: the facts today's window shows, under Filter and signal; the
// Processing time lines in today's words (EDGE-23, PR 697: the average is a
// share of the audio's time, the longest a share of the host's largest
// block); and the technical details text with Copy Diagnostics and Show Log.
using Fact = std::array<const char*, 2>;
inline constexpr std::array<Fact, 4> filter_facts{{
    {"Host", "REAPER 7.27, VST3 · 48 kHz · blocks of up to 512 frames"},
    {"Filter", "Living room 48k.cfg · 2 inputs, 6 outputs · 65,536 taps (1.37 s)"},
    {"Delay", "12.8 ms (Latency 10.7 ms + 2.1 ms in the filter)"},
    {"Peak bound", "3.5 dB below clipping at full input"},
}};
inline constexpr std::array<Fact, 4> processing_facts{{
    {"Processing time", "41250 blocks, 7 min 20 s of audio, since the host last started the "
                        "plug-in, a filter was loaded or Reset Peaks was pressed"},
    {"Average block", "0.33 ms (3.1% of the audio's time)"},
    {"Longest block", "0.79 ms (7.4% of 10.67 ms, the host's largest block)"},
    {"Blocks over 10.67 ms", "none"},
}};
inline constexpr const char* processing_about =
    "About these figures: Convolver's own processing time, measured by the clock, so it includes "
    "any time the system took the processor away; the host, other plug-ins and the audio device "
    "can still cause dropouts. The average percentage uses the duration of the audio processed. "
    "The longest block and the overrun count use the host's largest block (512 frames, "
    "10.67 ms). Many hosts send smaller blocks, which allow less time each.";
inline constexpr const char* technical_text =
    "Convolver 1.3.22 (VST3)\n"
    "FFT: PFFFT · partitions of 512, 4,096 and 32,768 frames\n"
    "Engine: 2 inputs, 6 outputs, 6 routes · prepared in 84 ms\n"
    "Configuration: ~/Audio/Filters/Living room 48k.cfg\n"
    "Files: left_bass.wav, right_bass.wav, left_mid.wav, right_mid.wav, left_treble.wav, "
    "right_treble.wav\n"
    "Saved state: CNVS 6, 1.2 KiB";

// The speaker legend entry `i` shows, on the selected speaker's side.
inline std::size_t legend_speaker(const Scenario& s, std::size_t i) {
    return legend_speakers[i] + s.selected % 2;
}
// The legend entry of the selected speaker.
inline std::size_t legend_index(const Scenario& s) {
    return (s.selected / 2) % legend_speakers.size();
}

inline constexpr const char* quiet_room =
    "Peak so far 3.5 dB below clipping · delay 12.8 ms (Latency 10.7 ms + 2.1 ms in the filter)";
inline constexpr Side b_revised{"B · Revised", "Version 3 · matched −1.6 dB"};
inline constexpr Side d_reference{"D · Reference", "Uncorrected · matched 0.0 dB"};
inline constexpr Side c_quiet{"C · Quiet", "Version 1 · matched −4.0 dB"};
inline constexpr Finding treble{
    "Left treble: B has 1.0 dB less treble than D around 9 kHz.",
    "Try switching between B and D on cymbals or a bright vocal.", "More about this difference",
    "Might mean: a slightly softer top from B; a difference this small can be hard to hear.",
    "Elsewhere they differ by under 0.3 dB. 2 more findings: Left mid and All speakers."};
// The same difference on a 7.1.4 room's Left back (the third legend entry).
inline constexpr Finding back_treble{
    "Left back: B has 1.0 dB less treble than D around 9 kHz.",
    "Try switching between B and D on cymbals or a bright vocal.", "More about this difference",
    "Might mean: a slightly softer top from B; a difference this small can be hard to hear.",
    "Elsewhere they differ by under 0.3 dB. 2 more findings: Left surround and All speakers."};
inline constexpr Finding bass{
    "Left bass: B has 1.8 dB less bass than D at 63 Hz.",
    "Try switching between B and D during a steady bass line.", "More about this difference",
    "Might mean: less boom near 63 Hz, if your room has a peak there; only a room "
    "measurement can show that.",
    "Above 200 Hz they differ by under 1 dB. 2 more findings: Left mid and All speakers."};
inline constexpr Change treble_change{2, 9000, -1.0, 1.0, 0};
inline constexpr Change bass_change{0, 63, -1.8, 2.2, 0};
inline constexpr Change c_change{0, 28, -4.9, 1.5, 4.0};
inline constexpr Finding c_bass{
    "Left bass: C has 4.9 dB more bass than B at 28 Hz, and 4.0 dB less level above 200 Hz.",
    "Use Clip-safe above first, then press Play C on a track with deep bass.",
    "More about this difference",
    "Might mean: deeper bass and a leaner midrange, if your woofers can play 28 Hz at this "
    "level.",
    "After level matching. 1 more finding: All speakers."};

// A refusal names the choice, then what still plays, then why (DIAG-44).
inline constexpr std::array<Problem, 1> refused{{
    {Tone::error, "Could not load “Living room 96k.cfg”.",
     "Still playing B · “Living room 48k.cfg”. left_bass_96k.wav is missing from its folder.",
     "Choose File…"},
}};
inline constexpr Problem c_could_clip{
    Tone::warning, "C could clip Left bass by up to 2.5 dB at full input.",
    "B keeps playing. Use Clip-safe protects both filters from clipping and keeps their levels "
    "matched.",
    "Use Clip-safe"};
// One problem too long for the problems area (the fallback).
inline constexpr std::array<Problem, 1> long_refusal{{
    {Tone::error, "Could not load “Living room 96k.cfg”: seven of the files it names are missing.",
     "Still playing B · “Living room 48k.cfg”: nothing has changed in what you hear. "
     "left_bass_96k.wav, right_bass_96k.wav, left_mid_96k.wav, right_mid_96k.wav, "
     "left_treble_96k.wav, right_treble_96k.wav and sub_96k.wav are not in “Filters/Living "
     "room”, the folder the configuration names. The folder may have moved since the "
     "configuration was written, or the measurement software renamed the files when it "
     "exported them again at 96 kHz.",
     "Choose File…"},
}};
inline constexpr std::array<Problem, 2> refused_and_clipped{{
    {Tone::error, "Could not load “Living room 96k.cfg”.",
     "Still playing B · “Living room 48k.cfg”. left_bass_96k.wav is missing from its folder.",
     "Choose File…"},
    {Tone::warning, "Left bass reached clipping at 21:04 while B played.",
     "Use Clip-safe, offered with C below, protects both filters from clipping and keeps their "
     "levels matched."},
}};
// With no filter the Status says so once; the problem area gives the two
// ways to start (the walkthrough of 19 December 2026).
inline constexpr std::array<Problem, 1> no_filter{{
    {Tone::info, "Choose a filter to start.",
     "Try an Example plays one at once, such as a concert hall reverb. Until then the input "
     "passes through at the Gain and Mix settings. You can also drop a filter's file on this "
     "window.",
     "Choose File…", "Try an Example"},
}};
inline constexpr std::array<Problem, 1> first_load_failed{{
    {Tone::error, "Could not load “Living room 48k.cfg”.",
     "Nothing plays: the outputs are silent until a filter loads. left_bass.wav is missing from "
     "its folder.",
     "Choose File…", nullptr, "Failed load details"},
}};
inline constexpr std::array<Problem, 1> mismatch{{
    {Tone::error, "Living room 48k.cfg doesn’t suit this track, so the outputs are silent.",
     "It is made for 48 kHz and the host plays 44.1 kHz. It plays as soon as the host plays at "
     "48 kHz; otherwise choose a filter made for 44.1 kHz.",
     "Choose File…"},
}};
inline constexpr std::array<Problem, 1> silent{{
    {Tone::warning, "Quiet room.wav is silent.",
     "Every value in it is zero, so the outputs are silent. Choose another filter.",
     "Choose File…"},
}};
inline constexpr const char* no_dry =
    "The filter’s inputs and outputs differ, so there is no dry signal: Mix has no effect, and "
    "bypass plays silence.";
inline constexpr Finding crossover_bass{
    "Left bass: 3 dB below the input up to 150 Hz, 9 dB below at the 300 Hz crossover, then "
    "falling 24 dB per octave.",
    "Listen to a steady bass line; to compare, Choose Filter ▸ Compare With Another Filter.",
    "More about this filter",
    "Might mean: Left bass plays only the bass, handing over to Left "
    "mid at 300 Hz.",
    "2 more findings: the crossover at 3 kHz, and All speakers."};
inline constexpr Finding long_treble{
    "Aigu gauche — tweeter à ruban, rangée supérieure (salon): B has 1.0 dB less treble than D "
    "around 9 kHz.",
    "Try switching between B and D on cymbals or a bright vocal.", "More about this difference",
    "Might mean: a slightly softer top from B; a difference this small can be hard to hear.",
    "Elsewhere they differ by under 0.3 dB."};

inline constexpr std::array<Scenario, 24> scenarios{{
    {.id = "E-560-room-correction",
     .what = "Comparing B and D; Left treble selected, with adjustments",
     .width = 560,
     .height = 640,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = d_reference,
     .quiet = quiet_room,
     .change = treble_change,
     .finding = treble,
     .selected = 4},
    {.id = "E-560-exceptions",
     .what = "A refused replacement, and a candidate that could clip",
     .width = 560,
     .height = 640,
     .problems = refused,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = c_quiet,
     .candidate = &c_could_clip,
     .change = c_change,
     .finding = c_bass},
    {.id = "E-560-single-reverb",
     .what = "One reverb: no letters, no comparison",
     .width = 560,
     .height = 640,
     .filter_name = "Concert hall, true stereo.wav",
     .description = "True stereo, 4.2 s long: each input reaches both outputs.",
     .quiet = "Peak so far 9 dB below clipping · no delay added · the whole 4.2 s tail plays",
     .plot = Plot::decay,
     .input = "Both",
     .legend = 0,
     .finding = {"Fades by 60 dB in 2.4 s across the whole range.",
                 "If the low end blurs in a dense mix, lower Mix, or compare with a shorter one: "
                 "Choose Filter ▸ Compare With Another Filter.",
                 "More about this filter",
                 "Might mean: a large, reverberant space; the bass lasts longest.",
                 "The bass (125 Hz) takes 3.1 s, the voice range 2.2 s, the treble 1.1 s."},
     .strip = false,
     .gain = "0.0",
     .gain_mode = "Auto (Estimated)",
     .mix = 30,
     .latency = "0 frames"},
    {.id = "E-560-single-crossover",
     .what = "One two-in, six-out crossover: no letters, no dry signal",
     .width = 560,
     .height = 640,
     .description = "Two inputs to six outputs, crossing over at 300 Hz and 3 kHz.",
     .quiet = quiet_room,
     .finding = crossover_bass,
     .mix_fixed = true,
     .mix_note = no_dry},
    {.id = "E-560-before-and-now",
     .what = "Auto-Reload kept the version before",
     .width = 560,
     .height = 640,
     .question = "Which do you prefer?",
     .playing = {"Now (19:47)", "Matched −0.4 dB"},
     .other = {"Before (19:42)", "Matched 0.0 dB"},
     .change_menu = false,
     .keep = true,
     .keep_note = "Living room 48k.cfg changed again at 19:51; that version is on disk, not "
                  "loaded. Reloading it from Choose Filter replaces Now (19:47); Before (19:42) "
                  "stays.",
     .quiet = quiet_room,
     .change = bass_change,
     .finding = {"Left bass: Now has 1.8 dB less bass than Before at 63 Hz.",
                 "Try switching between Now and Before during a steady bass line.",
                 "More about this difference",
                 "Might mean: less boom near 63 Hz, if your room has a peak there; only a room "
                 "measurement can show that.",
                 "Above 200 Hz they differ by under 1 dB."}},
    {.id = "E-560-no-filter",
     .what = "No filter loaded",
     .width = 560,
     .height = 640,
     .filter_name = "",
     .status = "No filter",
     .problems = no_filter,
     .plot = Plot::empty,
     .empty_text = "The filter’s response appears here once one is loaded.",
     .legend = 0,
     .strip = false,
     .gain = "0.0"},
    {.id = "E-560-failed-first-load",
     .what = "The first load failed: nothing plays",
     .width = 560,
     .height = 640,
     .filter_name = "",
     .status = "Load failed",
     .status_tone = Tone::error,
     .problems = first_load_failed,
     .plot = Plot::empty,
     .empty_text = "The filter’s response appears here once one is loaded.",
     .legend = 0,
     .strip = false,
     .gain = "0.0"},
    {.id = "E-560-mismatch",
     .what = "The host's sample rate does not suit the filter",
     .width = 560,
     .height = 640,
     .status = "Mismatch",
     .status_tone = Tone::error,
     .problems = mismatch,
     .description = "Two inputs to six outputs, crossing over at 300 Hz and 3 kHz.",
     .finding = crossover_bass,
     .mix_fixed = true,
     .mix_note = no_dry},
    {.id = "E-560-silent",
     .what = "A filter whose every value is zero",
     .width = 560,
     .height = 640,
     .filter_name = "Quiet room.wav",
     .status = "Silent",
     .status_tone = Tone::warning,
     .problems = silent,
     .plot = Plot::empty,
     .empty_text = "Nothing to plot: every value in the filter is zero.",
     .legend = 0,
     .strip = false,
     .gain = "0.0"},
    {.id = "E-560-long-names",
     .what = "A long file name, two files of the same name, 64-byte speaker names",
     .width = 560,
     .height = 640,
     .filter_name = "Living room — Audiolense 3-way crossover, 48 kHz, 65536 taps, target 2 "
                    "(after moving the sofa).cfg",
     .question = "Which correction do you prefer?",
     .playing = {"B · Living room.cfg", "In “Sofa moved” · Version 2 · matched −1.6 dB"},
     .other = {"D · Living room.cfg", "In “Reference” · uncorrected · matched 0.0 dB"},
     .quiet = quiet_room,
     .change = treble_change,
     .finding = long_treble,
     .selected = 4,
     .speaker_list = long_speakers},
    {.id = "E-560-everything-open",
     .what = "Two problems, a candidate that could clip, every disclosure open",
     .width = 560,
     .height = 640,
     .expect_fit = false,
     .problems = refused_and_clipped,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = c_quiet,
     .candidate = &c_could_clip,
     .change = c_change,
     .finding = c_bass,
     .finding_open = true,
     .plot_options_open = true},
    {.id = "E-760-precision",
     .what = "Larger plot, cursor readout and Copy Data",
     .width = 760,
     .height = 680,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = d_reference,
     .quiet = quiet_room,
     .change = bass_change,
     .cursor = true,
     .cursor_line = "63 Hz · Left bass, dB relative to the input: B −4.8, D −3.0, B − D −1.8",
     .finding = bass},
    {.id = "E-960-analysis",
     .what = "Response across the whole width, with the cursor",
     .width = 960,
     .height = 680,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = d_reference,
     .quiet = quiet_room,
     .change = treble_change,
     .cursor = true,
     .cursor_line = "9.0 kHz · Left treble, dB relative to the input: B −6.1, D −5.1, B − D −1.0",
     .finding = treble,
     .selected = 4},
    // Either side of each width where the layout changes (760 and 960):
    // the widest window of each layout, and the next point up.
    {.id = "E-759-room-correction",
     .what = "The 560 layout at its widest, a point below 760",
     .width = 759,
     .height = 640,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = d_reference,
     .quiet = quiet_room,
     .change = treble_change,
     .finding = treble,
     .selected = 4},
    {.id = "E-959-precision",
     .what = "The 760 layout at its widest, a point below 960",
     .width = 959,
     .height = 680,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = d_reference,
     .quiet = quiet_room,
     .change = bass_change,
     .cursor = true,
     .cursor_line = "63 Hz · Left bass, dB relative to the input: B −4.8, D −3.0, B − D −1.8",
     .finding = bass},
    {.id = "E-560-twelve-speakers",
     .what = "Twelve outputs (7.1.4) in the 560 layout",
     .width = 560,
     .height = 640,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = d_reference,
     .quiet = quiet_room,
     .change = treble_change,
     .finding = back_treble,
     .selected = 4,
     .speaker_list = twelve_speakers},
    {.id = "E-960-eight-speakers",
     .what = "Speakers: eight outputs in the table, the selected one's adjustments below",
     .width = 960,
     .height = 680,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = d_reference,
     .quiet = quiet_room,
     .change = treble_change,
     .cursor = true,
     .cursor_line = "9.0 kHz · Left treble, dB relative to the input: B −6.1, D −5.1, B − D −1.0",
     .finding = treble,
     .selected = 4,
     .workspace = Workspace::speakers,
     .speaker_list = eight_speakers},
    {.id = "E-960-twelve-speakers",
     .what = "Speakers: twelve outputs (7.1.4); the table scrolls",
     .width = 960,
     .height = 680,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = d_reference,
     .quiet = quiet_room,
     .change = treble_change,
     .cursor = true,
     .cursor_line = "9.0 kHz · Left back, dB relative to the input: B −6.1, D −5.1, B − D −1.0",
     .finding = back_treble,
     .selected = 4,
     .workspace = Workspace::speakers,
     .speaker_list = twelve_speakers},
    // Decision 19: the bounded problems area and the other workspaces.
    {.id = "E-560-long-problem",
     .what = "One problem too long for the problems area",
     .width = 560,
     .height = 640,
     .status = "Load failed",
     .status_tone = Tone::error,
     .problems = long_refusal,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = d_reference,
     .change = bass_change,
     .finding = bass},
    {.id = "E-560-speakers",
     .what = "Speakers at the smallest size, Left treble selected",
     .width = 560,
     .height = 640,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = d_reference,
     .quiet = quiet_room,
     .change = treble_change,
     .finding = treble,
     .selected = 4,
     .workspace = Workspace::speakers},
    {.id = "E-560-details",
     .what = "Details: every problem in full, the host and the technical details",
     .width = 560,
     .height = 640,
     .problems = refused_and_clipped,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = c_quiet,
     .candidate = &c_could_clip,
     .change = c_change,
     .finding = c_bass,
     .workspace = Workspace::details},
    {.id = "E-1152-alongside",
     .what = "Speakers beside Response, chosen by the user, at 1,152 points",
     .width = 1152,
     .height = 680,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = d_reference,
     .quiet = quiet_room,
     .change = treble_change,
     .cursor = true,
     .cursor_line = "9.0 kHz · Left treble, dB relative to the input: B −6.1, D −5.1, B − D −1.0",
     .finding = treble,
     .selected = 4,
     .workspace = Workspace::speakers,
     .beside = true},
    {.id = "E-960-beside",
     .what = "Speakers beside Response at 960 points, the narrowest Response column",
     .width = 960,
     .height = 680,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = d_reference,
     .quiet = quiet_room,
     .change = treble_change,
     .finding = treble,
     .selected = 4,
     .workspace = Workspace::speakers,
     .beside = true},
    {.id = "E-1152-analysis",
     .what = "Response at 1,152 points, Speakers not beside: the plot takes the width",
     .width = 1152,
     .height = 680,
     .question = "Which correction do you prefer?",
     .playing = b_revised,
     .other = d_reference,
     .quiet = quiet_room,
     .change = treble_change,
     .cursor = true,
     .cursor_line = "9.0 kHz · Left treble, dB relative to the input: B −6.1, D −5.1, B − D −1.0",
     .finding = treble,
     .selected = 4,
     .workspace = Workspace::analysis},
}};

// The synthetic responses, in dB relative to the input, that both probes
// draw: a three-way crossover a few dB down, the playing slot's curve
// differing from the compared one by `change` on the speaker it names.
inline double lowpass(double f, double corner) {
    const double x = f / corner;
    return 1.0 / (1.0 + x * x * x * x);
}
// The compared slot's curve (and the only one with one filter).
inline double base_db(std::size_t legend_index, double f) {
    switch (legend_index) {
    case 0:
        return 20 * std::log10(lowpass(f, 300)) - 3;
    case 1:
        return 20 * std::log10(lowpass(300, f) * lowpass(f, 3000)) - 4;
    default:
        return 20 * std::log10(lowpass(3000, f)) - 5;
    }
}
// The playing slot minus the compared one, or one curve's own departure
// from base_db.
inline double difference_db(const Change& c, std::size_t legend_index, double f) {
    double db = 0;
    if (legend_index == c.speaker) {
        const double x = std::log2(f / c.hz) * c.q;
        db += c.db * std::exp(-x * x) + c.shelf_db * lowpass(200, f);
    }
    if (legend_index == c.speaker2) {
        const double x = std::log2(f / c.hz2) * c.q2;
        db += c.db2 * std::exp(-x * x) + c.shelf2_db * lowpass(200, f);
    }
    return db;
}
// The compared slot's curve (and the only one with one filter): the same
// for a slot wherever it appears.
inline double compared_db(const Scenario& s, std::size_t legend_index, double f) {
    return base_db(legend_index, f) + difference_db(s.compared, legend_index, f);
}
// The decay plot's one broadband curve, and the bands on demand: seconds
// to fall by 60 dB.
inline constexpr double broadband_decay = 2.4;
inline constexpr std::array<double, 7> band_decays{3.1, 2.9, 2.6, 2.2, 1.9, 1.5, 1.1};

} // namespace option_e
