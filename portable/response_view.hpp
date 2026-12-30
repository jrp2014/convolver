// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-2 step 7: what the window's Response workspace shows, apart from how
// a system draws it, so the macOS and Windows windows show the same plot,
// words and figures (docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md,
// "The filter display" and "What the window says"). Each window draws the
// panels, curves and marks given here in its own controls, measuring its own
// text. Control thread only (a window's main thread).
//
// The effective response is the filter with its routing, the gain it plays at
// and each speaker's trim, delay and polarity (EDGE-20); a speaker that is
// muted, or silent while another is soloed, is drawn faint and says so.
//
// While two filters are compared (EDGE-4), every view draws both: the one
// that plays solid, the other dashed, each at the level and with the delay it
// plays with. Frequency adds their difference in a strip under the plot, and
// the finding says how they differ (response_comparison.hpp).
#include "host_report.hpp"
#include "response.hpp"
#include "response_worker.hpp"
#include "window_model.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace convolver::view {

// The views, in the order the view menu lists them.
enum class ResponseView { impulse, frequency, phase, decay, routing };
inline constexpr std::array<ResponseView, 5> response_views{
    ResponseView::impulse, ResponseView::frequency, ResponseView::phase, ResponseView::decay,
    ResponseView::routing};
const char* response_view_name(ResponseView);
// What the view is for, as its tooltip.
const char* response_view_help(ResponseView);

// The Frequency view's smoothing: power averages over the cells within half
// the width of each cell's centre.
enum class Smoothing { none, twenty_fourth, sixth, third };
inline constexpr std::array<Smoothing, 4> smoothings{Smoothing::none, Smoothing::twenty_fourth,
                                                     Smoothing::sixth, Smoothing::third};
const char* smoothing_name(Smoothing); // "None", "1/24 octave", …
// The Impulse view's two scales: the waveform around the first arrival, or
// the whole response's envelope in dB.
enum class ImpulseScale { start, whole };

// What the user chose, remembered across sessions and hosts beside the
// Recent Filters list and never in a project.
struct ResponsePreferences {
    std::optional<ResponseView> view; // None until the user chooses one.
    Smoothing smoothing = Smoothing::sixth;
    ImpulseScale impulse = ImpulseScale::start;
    bool filter_only = false; // Plot shows: Filter only.
    bool cursor = false;      // Show Cursor.
    bool paths = false;       // Show Paths.
    bool difference = true;   // Show Difference, of two filters compared (Frequency).
    bool bands = false;       // Show Bands (Decay).
    bool decay_times = false; // ▸ Decay times by band, open.
    bool beside = false;      // Speakers beside Response, where both fit.
    // EDGE-2: the window's width and height when the user last resized it,
    // in points (1/96 inch on Windows); 0 for none (a drag that changed
    // only the width keeps no height). Windows open at them, the height as
    // their least.
    int window_width = 0, window_height = 0;
    bool operator==(const ResponsePreferences&) const = default;
};
// The file beside recent_files_path(): response-view.txt; empty when that is.
std::filesystem::path response_preferences_path();
// Unknown or missing lines keep their defaults, so a file from another
// version reads.
ResponsePreferences read_response_preferences(const std::filesystem::path& file);
// Returns whether they were saved; the first failure in a process goes to the
// Convolver log.
bool write_response_preferences(const std::filesystem::path& file,
                                const ResponsePreferences&) noexcept;
// `p` with the window size `file` holds now, so a window saving its other
// choices keeps the size another window saved since it opened.
ResponsePreferences with_remembered_size(const std::filesystem::path& file, ResponsePreferences p);
// The view the window opens on until the user chooses one (decision 14):
// Frequency for a filter whose decay ends within 0.5 s, Decay for a longer one.
ResponseView default_view(const FilterResponse&);

// --- The plot -------------------------------------------------------------

struct PlotTick {
    double value = 0;
    std::string label;  // "1 kHz", "−6", "0.5 s"; empty for an unlabelled line.
    bool heavy = false; // The 0 dB line.
    bool operator==(const PlotTick&) const = default;
};
struct PlotAxis {
    double from = 0, to = 1; // The values at the start (left, bottom) and the end.
    bool logarithmic = false;
    std::vector<PlotTick> ticks;
    std::string title; // "Level (dB, relative to the input)".
    // Where `value` lies, 0 at `from` and 1 at `to`.
    double fraction(double value) const;
    // The value at `fraction` (the cursor).
    double value_at(double fraction) const;
    bool operator==(const PlotAxis&) const = default;
};
// Each curve keeps its colour and line pattern, so curves are told apart by
// more than colour; each has a label at its end as well as in the legend.
enum class LineDash {
    solid,
    dashed,
    dotted,
    dash_dot,
    long_dash,
    dash_dot_dot,
    short_dash,
    sparse
};
// The pattern in points, on then off, repeating; empty for solid.
std::vector<double> dash_pattern(LineDash);
// Curve colours, each window's system colours in this order. The Decay
// view's bands are shades of one blue, lightest for the highest band; the
// difference between two filters is in the text's colour.
enum class CurveColour { accent, orange, green, purple, pink, teal, brown, grey, band, text };
inline constexpr std::size_t curve_colours = 8;
struct PlotCurve {
    std::string label;
    CurveColour colour = CurveColour::accent;
    std::size_t shade = 0; // Bands: 0 (125 Hz) to 6 (8 kHz).
    LineDash dash = LineDash::solid;
    double width = 1.5; // Points.
    bool faint = false; // Another speaker is selected, or this one is silenced: 40% opacity.
    // Its name shows at its end and in the cursor's readout: not a path's, or
    // the other filter's at a speaker that is not selected.
    bool named = true;
    std::optional<std::size_t> output; // The output it is, for a click on it.
    std::vector<double> x, y;          // A NaN y breaks the line.
    bool operator==(const PlotCurve&) const = default;
};
// A landmark: a vertical dashed line with its words at the top when `y` is
// empty (a crossover), otherwise a point with its words beside it.
struct PlotMark {
    double x = 0;
    std::optional<double> y;
    std::string text;
    bool operator==(const PlotMark&) const = default;
};
struct PlotPanel {
    PlotAxis x, y;
    std::vector<PlotCurve> curves; // Drawn in order: the selected one last, on top.
    std::vector<PlotMark> marks;
    // EDGE-2: those a plot of wide_marks_width has room for besides: points,
    // and with no `y` a line of words, which stand together in a corner.
    std::vector<PlotMark> wide_marks;
    double share = 1; // Of the plot's height, with the other panels.
    bool operator==(const PlotPanel&) const = default;
};

// --- The workspace --------------------------------------------------------

// The outputs the chosen input reaches, in the legend: each selects its
// speaker, and says when it is not drawn.
struct LegendEntry {
    std::size_t output = 0; // 0-based.
    std::string label;      // The speaker's name, or "Out 3".
    CurveColour colour = CurveColour::accent;
    LineDash dash = LineDash::solid;
    bool selected = false;
    // Why it is not drawn ("silent"), or that it is drawn as it would play
    // but is not heard ("muted", "not soloed"); empty when drawn and heard.
    std::string note;
    bool operator==(const LegendEntry&) const = default;
};
// Whether two legends list the same speakers with the same curves, though
// another is selected or drawn: a window then keeps its buttons, so the one
// with the keyboard focus keeps it (PLUG-125).
inline bool same_speakers(const std::vector<LegendEntry>& a, const std::vector<LegendEntry>& b) {
    return std::ranges::equal(a, b, [](const LegendEntry& x, const LegendEntry& y) {
        return x.output == y.output && x.label == y.label && x.colour == y.colour &&
               x.dash == y.dash;
    });
}
// One finding about the selected speaker (decision 13's three parts): the
// Measured line as a headline (for Decay, one plain sentence, PLUG-119:
// decay_finding()), the Try line, and behind ▸ More about this filter the
// Might mean line, the Decay figures and reasons behind that sentence, the
// other speakers' lines and what the view leaves out.
struct Finding {
    std::string headline, try_line, might_mean;
    std::string more_title; // words::more_about_filter, or of a comparison more_about_difference.
    std::vector<std::string> more;
    std::string advisory; // The large bass boost; empty without one.
    bool operator==(const Finding&) const = default;
};
// The Routing view: inputs by outputs, each cell the paths that make the pair.
struct RoutingTable {
    std::vector<std::string> rows, columns; // "In 1"; "Out 1" or the speaker's name.
    // rows × columns; empty when nothing routes. Of two filters compared, the
    // playing one's, each that differs from the other's marked "≠".
    std::vector<std::vector<std::string>> cells;
    bool operator==(const RoutingTable&) const = default;
};

// EDGE-4: one of two filters compared, as the plot names it and as it plays.
struct ComparedResponse {
    std::string name;    // "Now", "Before", "A".
    std::string title;   // With its file or time: "Now (19:47)", "A, room.cfg".
    double level_db = 0; // The gain it plays at, with its offset and matching.
    bool level_known = true;
    double delay_ms = 0; // What Match timing delays it by.
};
// What the window knows when it asks: the analysis and the playing state.
struct ResponseSource {
    ResponseAnalysis::State state = ResponseAnalysis::State::none;
    const FilterResponse* response = nullptr; // When ready.
    std::string failure;
    std::string filter_name;         // As the window's heading gives it.
    std::vector<HostOutput> outputs; // The report's, for speakers' names.
    HostOutputs speakers;            // What the instance does with each output (EDGE-20).
    double gain_db = 0;              // The gain the filter plays at.
    bool gain_known = true;          // False while a Gain mode's figure is pending.
    // What a comparison adds to both (EDGE-4), and Match loudness to Gain
    // (EDGE-14).
    double matched_db = 0, matched_ms = 0;
    double width = 1; // EDGE-26: said in words, as Mix is: it mixes the outputs.
    // EDGE-4: of two filters compared, the one that plays and the other, with
    // the other's analysis (null until it is ready, or when it failed for
    // `other_failure`).
    bool compared = false;
    // During a blind comparison: a listener who knows the filters could tell
    // them by their curves.
    bool hidden = false;
    ComparedResponse playing, other;
    const FilterResponse* other_response = nullptr;
    std::string other_failure;
    // Which of the two the words are about, whichever plays: the version now,
    // the filter beside No filter or the reference, or else the first.
    bool about_playing = true;
    double mix = 1;          // 0 to 1.
    bool mix_applies = true; // False without a dry signal (mix_note).
    bool bypass = false;
};
// What both windows pass: the analysis's answer, the report (null without
// one) and the settings as the window's controls hold them: the Gain
// setting in dB, the Gain mode's menu index and Mix in percent (NaN when
// unknown). The gain the filter plays at follows gain_display(): Manual's
// setting, or the mode's figure once the report has it for that mode.
ResponseSource response_source(const ResponseAnalysis::Answer& answer, const HostReport* report,
                               double gain_db, double gain_mode, double mix_percent);
// What the user has chosen in the workspace.
struct ResponseChoices {
    ResponseView view = ResponseView::frequency;
    std::size_t input = 0;  // 0-based.
    std::size_t output = 0; // The selected speaker, 0-based.
    ResponsePreferences preferences;
};
struct ResponseContent {
    // Instead of the plot, when there is nothing to draw yet: "Analysing
    // room.cfg…", why the analysis failed, what will appear once a filter
    // plays. Empty when the plot is drawn.
    std::string message;
    bool nothing = false; // PLUG-119: no filter is loaded, so there is nothing to choose.
    ResponseView view = ResponseView::frequency;
    std::vector<std::string> inputs;        // The input menu, shown with more than one.
    std::vector<std::size_t> input_numbers; // Each entry's input, 0-based.
    std::size_t input = 0;
    std::size_t output = 0; // The selected speaker, possibly corrected.
    std::vector<LegendEntry> legend;
    std::vector<PlotPanel> panels; // Empty for Routing and with a message.
    RoutingTable routing;          // For Routing.
    std::string accessible_name;   // "Frequency response, In 1 to Out 1 and Out 2".
    std::string summary;           // Every drawn pair's Measured line, one a line.
    std::string note;              // What the view leaves out ("Start window only…").
    std::string caption;           // What the plot shows, with Mix and Bypass.
    // PLUG-119: the caption's part that the first view shows, only while
    // what is heard differs from the plot (Mix or Bypass) or the plot shows
    // the filter only; the whole caption stays in Copy Data and the plot's
    // description. Its room is the longest words it can have while it
    // shows, so that moving Mix moves nothing.
    std::string heard, heard_room;
    bool paths_available = false; // Show Paths applies.
    bool bands_available = false; // Show Bands applies.
    bool compared = false;        // Two filters are drawn: Show Difference applies.
    Finding finding;
    std::vector<std::string> decay_times; // ▸ Decay times by band, for the selected speaker.
    std::string left_out;                 // Pairs beyond the analysis's limit.
    bool operator==(const ResponseContent&) const = default;
};
// What "Plot shows" offers.
inline constexpr const char* effective_response = "Effective response";
inline constexpr const char* filter_only = "Filter only";
ResponseContent response_content(const ResponseSource&, const ResponseChoices&);
// EDGE-2: the Input that shows `output` once its row is chosen in Speakers:
// `input` where it reaches that output, else the first that does, else `input`.
std::size_t input_reaching(const ResponseSource&, std::size_t input, std::size_t output);
// EDGE-2: the speaker for both views as Speakers comes beside Response, which
// has `input` chosen: `output` where that input reaches it or none does, else
// the first it reaches, the one Response shows.
std::size_t output_reached(const ResponseSource&, std::size_t input, std::size_t output);
// PLUG-119: a pair's decay in one plain sentence ("Fades by 60 dB in 1.9
// s."): the time from its first arrival to where its Decay curve crosses
// -60 dB, when a decay time is given and the filter falls that far above
// its own end or noise floor; else the decay time as an estimate; else why
// there is no reliable one. The figures and the checks behind it are
// response.hpp's, unchanged.
struct DecayFinding {
    std::string sentence;
    std::string fitted; // For an estimate, which part of the fade gave it; behind More.
};
DecayFinding decay_finding(const PairResponse&, int sample_rate);
// The plot's description: the caption, then what the view leaves out (note,
// left_out).
std::string caption_text(const ResponseContent&);

// The cursor readout at `x` in `panel` units: "Cursor at 63.0 Hz: Out 1
// −1.8 dB · Out 2 −28.4 dB", in the mode shown; and the value of x where
// the keyboard moves it, one cell (or one point) at a time: `steps`
// forward or back from `x`, held to the curves' ends.
std::string cursor_text(const ResponseContent&, double x);
double cursor_step(const ResponseContent&, double x, int steps);
// Copy Data: the shown curves as tab-separated values with units, first a
// line naming the mode; for Decay the decay times by band after them.
std::string copy_data(const ResponseContent&);

// PLUG-111, PLUG-119: Plot options, a pull-down menu at the end of the
// first row in both windows, at every width and in every view: its items, in
// their order, for the content shown. An item that does not apply to the
// view is greyed, not left out, so the menu is the same everywhere. Plot
// shows and Smoothing are submenus, named with what is chosen
// (plot_shows_title(), smoothing_title()).
enum class PlotOption { shows, smoothing, cursor, difference, paths, copy };
struct PlotMenuItem {
    PlotOption option = PlotOption::smoothing;
    std::string title;    // "Plot shows: Filter only", "Show Cursor", …
    bool ticked = false;  // Show Cursor, Show Difference and Show Paths, when on.
    bool enabled = false; // It applies to the view shown.
    bool operator==(const PlotMenuItem&) const = default;
};
std::vector<PlotMenuItem> plot_menu(const ResponseContent&, const ResponsePreferences&);
// "Smoothing: 1/6 octave": the submenu's title, and the Frequency view's
// note, so the plot says how it is smoothed.
std::string smoothing_title(Smoothing);
// "Plot shows: Filter only": the submenu's title.
std::string plot_shows_title(bool only);
// Whether Plot options shows: with a plot or the Routing table.
bool plot_options_shown(const ResponseContent&);

// --- What both windows lay out alike ---------------------------------------

// Where each curve's end label goes: its curve ends at `wanted` (in the
// window's units, growing downwards); labels keep `gap` apart and within
// `low` to `high`, in the same order, as close to their curves as that
// allows. Returned in the order given.
std::vector<double> spread_labels(const std::vector<double>& wanted, double gap, double low,
                                  double high);
// Where each label under an axis starts: centred on `centres` (in the
// window's units, left to right), `widths` wide, within `low` to `high`.
// One that would come within `gap` of the next is left out, so the last
// always shows. Returned in the order given.
std::vector<std::optional<double>> axis_label_places(const std::vector<double>& centres,
                                                     const std::vector<double>& widths, double gap,
                                                     double low, double high);
// PLUG-134: which of a panel's level labels have room beside it, `height` high
// with lines of text `line` high: all of them, or every second, third and so on,
// counted from the heavy line (0 dB) or else from the lowest. In the ticks'
// order; every line of the grid is drawn all the same.
std::vector<bool> level_labels(const PlotAxis& axis, double height, double line);
// EDGE-2: where the words of a panel's wide_marks go in a plot drawn at `plot`,
// `widths` wide and `line` high: beside a point, or together in a corner, where
// they cover the least of the curves and none of `taken` (the words and rings
// drawn already). Nothing where there is no such place; its point is left out
// too. Returned in the marks' order.
struct PlotBox {
    double left = 0, top = 0, width = 0, height = 0;
};
inline constexpr double wide_marks_width = 700; // Points.
std::vector<std::optional<PlotBox>> wide_mark_places(const PlotPanel& panel, const PlotBox& plot,
                                                     std::vector<PlotBox> taken,
                                                     const std::vector<double>& widths, double line,
                                                     double gap);
// PLUG-132: the room for the names beside the curves of a plot `width` wide
// (in points): the widest name's, up to 110 points or a quarter of the plot,
// whichever is more, so a wide window shows a long name whole and a small
// one keeps its curves. A name with less room than it needs ends in an
// ellipsis.
double end_label_room(double widest, double width);
// The speaker whose curve passes nearest a click: `x` in the panel's units,
// `y_fraction` from the panel's bottom (0) to its top (1). None when no
// speaker's curve lies within `tolerance` (a fraction of the height).
std::optional<std::size_t> curve_at(const PlotPanel&, double x, double y_fraction,
                                    double tolerance);
// What the plot's keyboard keys do (the plan's Accessibility): Left and
// Right one cell or point, Shift for ten, Home and End to the ends.
enum class CursorKey { left, right, home, end };
double cursor_key(const ResponseContent&, double x, CursorKey, bool shift);
// Plot options' tooltip.
inline constexpr const char* plot_options_help =
    "Plot shows: Effective response, what each speaker receives with the gain the filter plays "
    "at, or Filter only, as designed. Smoothing (Frequency), Show Cursor, Show Difference (two "
    "filters compared), Show Paths (several paths to a speaker), and Copy Data, which copies the "
    "curves shown as tab-separated values with units.";
// The help the plot gives a screen reader and as its tooltip.
inline constexpr const char* plot_help =
    "Click a curve to select its speaker. With the plot focused, Left and Right move the "
    "cursor (Shift for ten steps), Home and End go to the ends.";

// A boost below this frequency of more than this many dB above the filter's
// level between 200 Hz and 2 kHz (their median) is an advisory.
inline constexpr double bass_advisory_hz = 100;
inline constexpr double bass_advisory_db = 6;

namespace words {
inline constexpr const char* view = "View:";
inline constexpr const char* input = "Input:";
inline constexpr const char* plot_shows = "Plot shows:";
inline constexpr const char* plot_options = "Plot options";
inline constexpr const char* smoothing = "Smoothing:";
inline constexpr const char* show_cursor = "Show Cursor";
inline constexpr const char* show_difference = "Show Difference";
inline constexpr const char* show_paths = "Show Paths";
inline constexpr const char* show_bands = "Show Bands";
inline constexpr const char* copy_data = "Copy Data";
inline constexpr const char* more_about_filter = "More about this filter";
inline constexpr const char* more_about_difference = "More about this difference";
inline constexpr const char* decay_times_by_band = "Decay times by band";
inline constexpr const char* try_label = "Try:";
inline constexpr const char* scale = "Scale:";
// PLUG-136: where the plot would stand, while a long problem leaves no room
// for the whole of it (FrameLayout::before_plot).
inline constexpr const char* plot_below = "Scroll down for the plot, or make the window taller.";
inline constexpr const char* more_below = "Scroll down, or make the window taller.";
inline constexpr const char* start = "Start";
inline constexpr const char* whole = "Whole";
} // namespace words
// The plot's height at the window's smallest size, in points (pixels at
// 100% on Windows): its curves keep more than the plan's least of 110
// points beside the axes' labels.
inline constexpr double plot_height = 180;
// The least height it is given while the workspace has more under it: more
// with the difference under it.
double least_plot_height(const ResponseContent&);
// PLUG-134, PLUG-136: where the curves of each panel of a plot `height` high go
// with lines of text `line` high, from the plot's top: under a line for the
// panel's title, and the axis's labels under the last.
struct PanelSpan {
    double top = 0;
    double height = 0;
};
std::vector<PanelSpan> panel_spans(const ResponseContent&, double height, double line);
// The least the plot gives up height to, so as to stand whole in a workspace
// too short for more (FrameNeeds::plot_whole): two lines of text for the curves
// of each panel, one for the difference, and all the words round them; or
// the lines of a message in its place. 0 for the Routing table, which scrolls
// and may be cut.
double shortest_plot_height(const ResponseContent&, double line);
// The words where the plot would stand while it starts under the workspace's
// edge, with `room` over it; empty where they would not be clear of the cue there.
std::string plot_below(const ResponseContent&, double room, double line, double fade);
// PLUG-123: before each curve's end label, a sample of its line (12 points,
// then 4 of space), so that the label can be in the text colour: the faded
// curve colours of 1.4.71's labels fell to 2.3:1 against the plot.
inline constexpr double end_label_sample = 16;
} // namespace convolver::view
