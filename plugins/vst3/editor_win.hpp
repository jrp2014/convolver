// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-12: what a test (tests/vst3/editor_win_tests.cpp) needs to find in
// Convolver's window on Windows (editor_win.cpp): the child window's class
// and each control's identifier, for GetDlgItem, and the timers it runs.
#pragma once

namespace convolver::vst3::win {
// The window the view puts in the host's (a child of the host's HWND).
inline constexpr wchar_t window_class[] = L"ConvolverVST3Window";

// The controls. PLUG-102: in the Option E layout (step 1 of the filter
// banks plan), top to bottom and in Tab order, as the macOS window: the top
// line; the problems area; the filter described, with the watch note; the
// workspace bar and the workspace it shows (Speakers or Details); then the
// settings.
enum Control : int {
    choose = 100, // PLUG-50: Choose Filter, a split button with the file actions.
    filter_name,
    status,
    bypass,
    // The problems area: the report's one problem, or a notice in its
    // place: its headline, its text (what plays and why, Cause and Fix,
    // the note) and the button for its fix. Hidden with nothing to say.
    problem_headline = 110,
    message,
    problem_fix,
    description = 120, // The filter in one line.
    watch_note,        // PLUG-76: at the end of the description's line while Auto-Reload is on.
    show_label = 130,  // "Show:" before the bar.
    workspace_first,   // The bar's buttons, workspace_first + i in workspaces' order.
    // Speakers (PLUG-10): the summary, Reset Peaks, a row for each output,
    // and the slot that says what the levels measure or what to do.
    output_summary = 140,
    reset_peaks,
    output_rows,
    output_advice,
    // Details: which instance this is; then Host and signal (audio_heading,
    // audio_rows) and Technical details (reference_toggle on).
    title = 150,
    // The settings: Gain, Gain mode, Mix and Latency, each with
    // setting_stride identifiers from settings + setting_stride * i: its
    // label, its trackbar or list, its value (a typed box, the note under
    // the Gain row that Gain mode leads, or the time a Latency adds), its
    // unit, and Mix's Dry and Wet. Gain mode's list comes before Gain's
    // trackbar in Tab order, as it does on screen; its label is not shown.
    settings = 200,
    mix_note = 290,
    audio_heading = 300,
    audio_rows = 310, // Each fact: its label, value and note, from audio_rows + 3 * i.
    reference_toggle = 400,
    diagnostics,
    log,
    reference,
};
enum SettingPart : int { label = 0, control, value, unit, low, high };
inline constexpr int setting_stride = 10;

// PLUG-50: the Choose Filter menu's commands, which the window also takes
// as WM_COMMAND (so a test need not open the menu): Choose File…, Reload,
// Auto-Reload While Window Is Open (ticked by default), Clear Recent Filters, and the
// recent files from menu_recent_first in the menu's order. PLUG-45: the
// Try an Example submenu's examples from menu_example_first, in its order.
enum MenuCommand : int {
    menu_choose = 990,
    menu_reload,
    menu_watch,
    menu_clear_recent,
    menu_recent_first = 1000,
    menu_example_first = 1100,
};

// Timers: the report twice a second while the window is on screen, and the
// filter's files once a second while it is open (Auto-Reload While Window
// Is Open); Copy Diagnostics' "Copied" for two seconds.
enum Timer : unsigned { refresh_timer = 1, files_timer, copied_timer };
} // namespace convolver::vst3::win
