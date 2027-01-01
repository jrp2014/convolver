// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-12: what a test (tests/vst3/editor_win_tests.cpp) needs to find in
// Convolver's window on Windows (editor_win.cpp): the child window's class
// and each control's identifier, for GetDlgItem, and the timers it runs.
#pragma once

namespace convolver::vst3::win {
#ifdef CONVOLVER_TEST_DPI
inline constexpr unsigned test_dpi = 0x8000 + 28; // WM_APP + 28, in the test adapter only.
// As if the window had been drawn with high contrast on (1) or off, there too.
inline constexpr unsigned test_contrast = test_dpi + 1;
// PLUG-118: shows (1) or clears (0) a problem whose fix is Copy Diagnostics, there too.
inline constexpr unsigned test_copy_fix = test_contrast + 1;
// PLUG-124: test seam for the host monitor's work area and effective DPI
// before the view attaches (when open_at_size() runs). Zero leaves Windows'
// own monitor in use.
struct TestMonitor {
    long work_width = 0;
    long work_height = 0;
    unsigned dpi = 0;
};
void set_test_monitor(TestMonitor monitor) noexcept;
#endif
// The window the view puts in the host's (a child of the host's HWND).
inline constexpr wchar_t window_class[] = L"ConvolverVST3Window";
// EDGE-2 step 7: the Response workspace's plot (editor_win_plot.hpp).
inline constexpr wchar_t plot_class[] = L"ConvolverVST3ResponsePlot";
// EDGE-20: Speakers' list of outputs (editor_win_outputs.hpp).
inline constexpr wchar_t outputs_class[] = L"ConvolverVST3Outputs";
// PLUG-110: the panes in it, which scroll: the body under the top line
// (only while the host keeps the window shorter than its least height) and,
// in the body, the workspace shown (whenever it is taller than its room).
inline constexpr wchar_t pane_class[] = L"ConvolverVST3Pane";

// Control identifiers. Creation order determines Tab order. The layout
// puts the description and workspace bar above the problems area.
enum Control : int {
    choose = 100, // PLUG-50: Choose Filter, a split button with the file actions.
    filter_name,
    status,
    bypass,
    previous_step, // EDGE-19: Previous and Next, joined, after Choose Filter.
    next_step,
    // The problems area: the report's one problem, or a notice in its
    // place: its headline, its text (what plays and why, Cause and Fix,
    // the note) and the button for its fix. Hidden with nothing to say.
    problem_headline = 110,
    message,
    problem_fix,
    problem_fix_copied,
    problem_example,       // PLUG-119: Try an Example, beside Choose File… with nothing loaded.
    problem_choose,        // EDGE-19: Choose File…, beside Step Through Them.
    description = 120,     // The filter in one line.
    watch_note,            // PLUG-76: at the end of the description's line while Auto-Reload is on.
    show_label = 130,      // "Show:" before the bar.
    workspace_first,       // The bar's buttons, workspace_first + i in workspaces' order.
    speakers_beside = 135, // EDGE-2: at the bar's end where both fit.
    // Reverb (EDGE-14, EDGE-26): Match loudness and the two notes under it, and
    // the note under Width, which is one of the settings below.
    match_loudness = 136,
    match_note,
    match_advice,
    width_note,
    // Speakers (PLUG-10, EDGE-20): the summary and Clear Peaks; the box for
    // unfiltered sound, Clear Solo and Reset All Alignment…; the list of
    // outputs (its buttons are outputs_first + output_stride * i + an
    // OutputPart); the Adjust box; and the line under it that says what
    // the levels measure or what to do.
    output_summary = 140,
    clear_peaks,
    never_unfiltered,
    clear_solo,
    reset_all,
    outputs_list,
    output_line,
    output_input, // The input's peak, under the summary.
    // Details: which instance this is; then Host and signal (audio_heading,
    // audio_rows) and Technical details (reference_toggle on).
    title = 150,
    // EDGE-2 step 7, PLUG-119: Response (portable/response_view.hpp): View
    // and Input, Scale (Impulse) and Show Bands (Decay), and the Plot
    // options menu's button (PLUG-111: its items are PlotCommand); the plot,
    // or the Routing table in its place, and the cursor's line; the caption,
    // while what is heard differs from the plot; the finding (its headline,
    // Try, the advisory); More about this filter and Decay times by band.
    // The legend's radio buttons, which select the speaker, are
    // response_legend_first + i, in the legend's order.
    response_view_label = 160,
    response_view,
    response_input_label,
    response_input,
    response_start,
    response_whole,
    response_bands,
    response_plot,
    response_routing,
    response_cursor,
    response_options,
    response_copied,
    response_caption,
    response_plot_below, // PLUG-136: where to find a plot under the workspace's edge.
    response_headline,
    response_try,
    response_advisory,
    response_more_toggle,
    response_more,
    response_decay_toggle,
    response_decay,
    // PLUG-110: the panes (pane_class): the body, holding everything under
    // the top line, and the workspace in it, holding Response, Speakers,
    // Reverb and Details; each holds a sheet with its controls, which scrolling
    // moves.
    body_pane = 193,
    workspace_pane,
    body_sheet,
    workspace_sheet,
    // PLUG-119: the cues over the workspace's top and bottom edges, each
    // shown while it has more beyond that edge.
    more_above,
    more_below,
    // The settings: Gain, Gain mode, Mix, Latency and Width, each with
    // setting_stride identifiers from settings + setting_stride * i: its
    // label, its trackbar or list, its value (a typed box, the note under
    // the Gain row that Gain mode leads, or the time a Latency adds), its
    // unit, and the words under Mix's ends and Width's ends and middle. Gain mode's list comes
    // before Gain's trackbar in Tab order, as it does on screen; its label is not shown.
    settings = 200,
    mix_note = 290,
    report_filter_delay, // EDGE-13: at the end of Latency's row,
    filter_delay_note,   // and the line over it.
    audio_heading = 300,
    list_heading, // EDGE-19: over them, a list's entries: heading, table, line under it.
    list_table,
    list_line,
    audio_rows = 310, // Each fact: its label, value and note, from audio_rows + 3 * i.
    reference_toggle = 400,
    diagnostics,
    diagnostics_copied,
    log,
    reference,
    response_legend_first = 500,
    // The Adjust box, for the output selected.
    adjust_heading = 800,
    reset_one,
    adjust_name_label,
    adjust_name,
    adjust_polarity_label,
    adjust_polarity,
    adjust_trim_label,
    adjust_trim,
    adjust_trim_unit,
    adjust_delay_label,
    adjust_delay,
    adjust_delay_unit,
    adjust_delay_other,
    // EDGE-4: the two filters compared, over the description: the question with
    // its boxes, then for each side its button, the status shown in its place
    // while its filter plays, the line under both and, of two versions of a
    // file, the button that keeps it (+ 0 and + 1); Start Blind Test, and the
    // row of buttons during one (+ 0 to + 3); with three filters or more, the
    // menu button under the side that does not play.
    compare_question = 900,
    match_levels,
    match_timing,
    compare_play_first,
    compare_playing_first = 905,
    compare_detail_first = 907,
    compare_keep_first = 909,
    compare_blind_start = 911,
    compare_blind_first = 912,
    compare_with = 916,
    outputs_first = 2000,
};
enum OutputPart : int { output_select = 0, output_mute, output_solo };
inline constexpr int output_stride = 3;
enum SettingPart : int { label = 0, control, value, unit, low, high, middle };
inline constexpr int setting_stride = 10;

// PLUG-50: the Choose Filter menu's commands, which the window also takes
// as WM_COMMAND (so a test need not open the menu): Choose File…, Reload,
// Auto-Reload While Window Is Open (ticked by default), Clear Recent Filters, and the
// recent files from menu_recent_first in the menu's order. PLUG-45: the
// Try an Example submenu's examples from menu_example_first, in its order.
// EDGE-4: what comparison_items() lists, from menu_compare_first in its order,
// and what Compare with… does, from menu_with_first.
enum MenuCommand : int {
    menu_choose = 990,
    menu_reload,
    menu_watch,
    menu_save_aligned, // Under Auto-Reload.
    menu_clear_recent,
    menu_folder, // EDGE-19: Choose Folder of Rates…, Previous and Next Filter File.
    menu_previous,
    menu_next,
    menu_recent_first = 1000,
    menu_example_first = 1100,
    menu_compare_first = 1300, // Under Save Aligned Copy….
    menu_with_first = 1400,
};

// PLUG-111: Plot options' menu's commands, which the window also takes as
// WM_COMMAND (so a test need not open the menu): the smoothings from
// plot_smoothing_first in smoothings order, Show Cursor, Show Paths, Copy
// Data, Plot shows' two (PLUG-119) and Show Difference (EDGE-4). A greyed item's command does
// nothing.
enum PlotCommand : int {
    plot_smoothing_first = 1200,
    plot_cursor = 1210,
    plot_paths,
    plot_copy,
    plot_effective,
    plot_filter_only,
    plot_difference,
};

// Timers: the report twice a second while the window is on screen, and the
// filter's files once a second while it is open (Auto-Reload While Window
// Is Open); Copy Diagnostics' "Copied" for two seconds.
enum Timer : unsigned { refresh_timer = 1, files_timer, copied_timer, data_copied_timer };
} // namespace convolver::vst3::win
