// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-101, step 0 of the filter banks plan
// (docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#layout-and-sizes):
// what the Option E mock-ups show, as data, so that the macOS and Windows
// probes (option_e_probe.mm, option_e_probe_win.cpp) lay out the same window
// with each system's native controls and measure it. The words are the
// mock-ups' (window_option_e_gen.py in the project's shared folder); nothing
// here is the plug-in's own text, which comes from portable/window_model.
#pragma once
#include <array>
#include <cstddef>

namespace option_e {

// The plan's spacing ("the same 20-point margins and 10-point gaps"),
// with less above and below, as the mock-ups have.
inline constexpr double margin = 20;
inline constexpr double margin_vertical = 14;
inline constexpr double gap = 10;
// The plot never gets less than this height for its curves, at any size;
// the axis labels are drawn outside it.
inline constexpr double plot_least = 110;
inline constexpr double axis_left = 34;   // The level axis's figures and title.
inline constexpr double axis_bottom = 16; // The frequency axis's figures.
// At 960 points the speaker table sits beside a left column this wide.
inline constexpr double left_column_960 = 572;

struct Side {
    const char* name;   // "B · Revised"; "Now (19:47)" for a single filter.
    const char* detail; // "Playing · rev 3, 19:47".
};

struct Speaker {
    const char* name;
    const char* output;
    double now_dbfs;
    double peak_below; // dB below clipping.
    const char* trim;
    const char* delay_ms;
    const char* delay_samples;
    const char* polarity;
};

inline constexpr std::array<Speaker, 6> speakers{{
    {"Left bass", "Out 1", -31.0, 12, "0.0", "0.00", "0", "Normal"},
    {"Right bass", "Out 2", -30.5, 11, "0.0", "0.00", "0", "Normal"},
    {"Left mid", "Out 3", -27.9, 18, "−1.0", "0.21", "10", "Normal"},
    {"Right mid", "Out 4", -28.1, 18, "−1.0", "0.21", "10", "Normal"},
    {"Left treble", "Out 5", -28.7, 20, "−2.0", "0.45", "22", "Inverted"},
    {"Right treble", "Out 6", -28.9, 20, "−2.0", "0.45", "22", "Inverted"},
}};

struct Finding {
    const char* scope; // "Left treble, the selected speaker"; nullptr: none.
    const char* measured;
    const char* might_mean;
    const char* try_this;
    const char* more; // "2 more findings"; nullptr: none.
};

struct Scenario {
    const char* id; // The pictures' file names.
    const char* what;
    int width, height; // The target size, points (macOS) or 1/96 inch (Windows).
    const char* filter_name;
    const char* status;
    const char* refusal; // A refused file, under Choose Filter; nullptr: none.
    // The comparison: a question and two sides, or a single filter's sentence.
    const char* question; // nullptr: one filter.
    Side playing, other;
    bool other_menu;         // The non-playing side's ⌄ menu.
    bool keep_buttons;       // Before and Now: Keep Before and Keep Now under the pair.
    const char* description; // One filter: what it does.
    const char* quiet;       // The quiet line; nullptr while exceptions show.
    const char* exception;   // nullptr: none.
    const char* exception_fix;
    const char* view; // The selected view.
    const char* input;
    std::size_t legend; // Speakers in the legend (0: none, as for a reverb's Both).
    bool decay;         // A decay plot, labelled in seconds.
    const char* caption;
    bool show_cursor; // 760 and wider: the cursor readout and Copy Data.
    const char* cursor_line;
    Finding finding;
    std::size_t selected; // Index into speakers.
    bool strip;           // The selected speaker's strip.
    bool table;           // The full speaker table beside the plot (960).
    bool reverb_playback; // A Mix slider (reverb) rather than the Mix menu.
    bool all_speakers;    // ▸ All speakers under playback.
    // A window too short for every exception shows the first and "▸ 1 more".
    bool collapsed = false;
};

inline constexpr const char* quiet_room =
    "Peak so far 3.5 dB below clipping · delay 12.8 ms (Latency 10.7 ms + 2.1 ms in the filter)";
inline constexpr Finding treble{
    "Left treble, the selected speaker",
    "B is 1.0 dB below D around 9 kHz; elsewhere they differ by under 0.3 dB.",
    "A slightly softer top from B; a difference this small can be hard to hear.",
    "Switch between B and D on cymbals or a bright vocal.", "2 more findings"};
inline constexpr Finding bass{
    "Left bass, the selected speaker",
    "B is 1.8 dB below D at 63 Hz; above 200 Hz they differ by under 1 dB.",
    "Less boom near 63 Hz, if your room has a peak there; only a room measurement can show "
    "that.",
    "Switch between B and D while a steady bass line plays.", "2 more findings"};
inline constexpr const char* as_heard = "As heard: gain, matching and speaker settings included.";

inline constexpr std::array<Scenario, 8> scenarios{{
    {"E-560x600-room-correction",
     "Comparing B and D, adjusting Left treble",
     560,
     600,
     "Living room 48k.cfg",
     "Active, filtering",
     nullptr,
     "Which correction do you prefer?",
     {"B · Revised", "Playing · rev 3, 19:47"},
     {"D · Reference", "Not playing · uncorrected · matched"},
     true,
     false,
     nullptr,
     quiet_room,
     nullptr,
     nullptr,
     "Frequency",
     "1 (Left)",
     3,
     false,
     as_heard,
     false,
     nullptr,
     treble,
     4,
     true,
     false,
     false,
     true},
    {"E-560x600-exceptions",
     "A refused file and a candidate that could clip",
     560,
     600,
     "Living room 48k.cfg",
     "Active, filtering",
     "Could not load “Living room 96k.cfg”: it names left_bass_96k.wav, which is not in its "
     "folder. B keeps playing.",
     "Which correction do you prefer?",
     {"B · Revised", "Playing · rev 3, 19:47"},
     {"C · Quiet", "Chosen, not playing · −4.0 dB"},
     true,
     false,
     nullptr,
     nullptr,
     "Playing C, full-scale input could exceed clipping by up to 2.5 dB at Left bass. Nothing "
     "has switched.",
     "Use Clip-safe",
     "Frequency",
     "1 (Left)",
     3,
     false,
     as_heard,
     false,
     nullptr,
     {"Left bass, the selected speaker",
      "As heard, C is 4.9 dB above B at 28 Hz and 4.0 dB below it above 200 Hz, after "
      "matching.",
      "Deeper bass and a leaner midrange, if your woofers can play 28 Hz at this level.",
      "Start quietly, then press C on a track with deep bass.", "1 advisory: a large bass boost"},
     0,
     true,
     false,
     false,
     true},
    {"E-560x600-exceptions-collapsed",
     "The same, the exception collapsed under the refusal",
     560,
     600,
     "Living room 48k.cfg",
     "Active, filtering",
     "Could not load “Living room 96k.cfg”: it names left_bass_96k.wav, which is not in its "
     "folder. B keeps playing.",
     "Which correction do you prefer?",
     {"B · Revised", "Playing · rev 3, 19:47"},
     {"C · Quiet", "Chosen, not playing · −4.0 dB"},
     true,
     false,
     nullptr,
     nullptr,
     "Playing C, full-scale input could exceed clipping by up to 2.5 dB at Left bass. Nothing "
     "has switched.",
     "Use Clip-safe",
     "Frequency",
     "1 (Left)",
     3,
     false,
     as_heard,
     false,
     nullptr,
     {"Left bass, the selected speaker",
      "As heard, C is 4.9 dB above B at 28 Hz and 4.0 dB below it above 200 Hz, after "
      "matching.",
      "Deeper bass and a leaner midrange, if your woofers can play 28 Hz at this level.",
      "Start quietly, then press C on a track with deep bass.", "1 advisory: a large bass boost"},
     0,
     true,
     false,
     false,
     true,
     true},
    {"E-560x600-single-reverb",
     "One reverb: no letters, no comparison",
     560,
     600,
     "Concert hall, true stereo.wav",
     "Active, filtering",
     nullptr,
     nullptr,
     {},
     {},
     false,
     false,
     "Adding a concert hall to the stereo signal; each side reaches both sides, as in the hall.",
     "Peak so far 9 dB below clipping · no delay added · the whole 4.2 s tail plays",
     nullptr,
     nullptr,
     "Decay",
     "Both",
     0,
     true,
     nullptr,
     false,
     nullptr,
     {nullptr,
      "The bass (125 Hz) takes 3.1 s to fade by 60 dB, the voice range 2.2 s, the treble 1.1 s.",
      "A warm, dark space; in a dense mix the low end may blur.",
      "Lower Mix, or compare with a shorter hall: Choose Filter ▸ Compare With Another Filter.",
      "Decay times by band"},
     0,
     false,
     false,
     true,
     false},
    {"E-560x600-single-filter",
     "One six-speaker filter: no letters, no comparison",
     560,
     600,
     "Living room 48k.cfg",
     "Active, filtering",
     nullptr,
     nullptr,
     {},
     {},
     false,
     false,
     "Six speakers, each fed from one input through a crossover at 300 Hz and 3 kHz.",
     "Peak so far 3.5 dB below clipping · delay 12.8 ms (Latency 10.7 ms + 2.1 ms in the filter)",
     nullptr,
     nullptr,
     "Frequency",
     "1 (Left)",
     3,
     false,
     "As heard: gain and speaker settings included.",
     false,
     nullptr,
     {"Left bass, the selected speaker", "Cuts 6.2 dB at 63 Hz and boosts 2.1 dB at 40 Hz.",
      "Less weight around 63 Hz and a little more at 40 Hz.",
      "Listen to a steady bass line; to hear the difference, Choose Filter ▸ Compare With "
      "Another Filter.",
      "2 more findings"},
     0,
     true,
     false,
     false,
     true},
    {"E-560x600-before-and-now",
     "Auto-Reload kept the version before",
     560,
     600,
     "Living room 48k.cfg",
     "Active, filtering",
     nullptr,
     "Which do you prefer?",
     {"Now (19:47)", "Playing · Auto-Reload paused"},
     {"Before (19:42)", "Not playing · −0.4 dB"},
     false,
     true,
     nullptr,
     quiet_room,
     nullptr,
     nullptr,
     "Frequency",
     "1 (Left)",
     3,
     false,
     as_heard,
     false,
     nullptr,
     {"Left bass, the selected speaker",
      "Now is 1.8 dB below Before at 63 Hz; above 200 Hz they differ by under 1 dB.",
      "Less boom near 63 Hz, if your room has a peak there; only a room measurement can show "
      "that.",
      "Switch between Now and Before while a steady bass line plays.", "2 more findings"},
     0,
     true,
     false,
     false,
     true},
    {"E-760x640-room-correction",
     "Larger plot, cursor readout and Copy Data",
     760,
     640,
     "Living room 48k.cfg",
     "Active, filtering",
     nullptr,
     "Which correction do you prefer?",
     {"B · Revised", "Playing · rev 3, 19:47"},
     {"D · Reference", "Not playing · uncorrected · matched"},
     true,
     false,
     nullptr,
     quiet_room,
     nullptr,
     nullptr,
     "Frequency",
     "1 (Left)",
     3,
     false,
     as_heard,
     true,
     "Cursor at 63 Hz, as heard: Left bass B −4.8 dB, D −3.0 dB · Left mid below −30 dB · Left "
     "treble below −30 dB",
     bass,
     0,
     true,
     false,
     false,
     true},
    {"E-960x680-room-correction",
     "The full speaker table beside the plot",
     960,
     680,
     "Living room 48k.cfg",
     "Active, filtering",
     nullptr,
     "Which correction do you prefer?",
     {"B · Revised", "Playing · rev 3, 19:47"},
     {"D · Reference", "Not playing · uncorrected · matched"},
     true,
     false,
     nullptr,
     quiet_room,
     nullptr,
     nullptr,
     "Frequency",
     "1 (Left)",
     3,
     false,
     as_heard,
     false,
     nullptr,
     treble,
     4,
     false,
     true,
     false,
     false},
}};

} // namespace option_e
