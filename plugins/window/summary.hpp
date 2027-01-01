// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112, VST3-13: what the Linux window shows of the plug-in's
// report, worked out in the plug-in by the shared window model
// (portable/window_model.hpp), as for the macOS and Windows windows, and
// sent to the window program as a Summary (messages.hpp). The program gets
// what it shows and nothing of the report behind it, so a long filter list
// cannot keep what plays, what was refused, why and the fix from arriving.
//
// VST3-13: the playback settings too, each as the window shows it, by the
// rules the macOS and Windows windows follow for their rows. EDGE-20: what
// the project does with each speaker, in words (portable/outputs_view.hpp).
// EDGE-4: the two filters compared, and the filter menu
// (portable/comparison_view.hpp).
#pragma once
#include "comparison_view.hpp"
#include "host_report.hpp"
#include "messages.hpp"
#include "outputs_view.hpp"
#include "window_model.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace convolver::window {
// A playback setting as the adapter has it now: its value and range in the
// parameter's own units (decibels, per cent, an entry's index), and a
// list's entries.
struct SettingNow {
    double value = 0, minimum = 0, maximum = 1;
    std::vector<std::string> entries;
};
struct SettingsNow {
    SettingNow gain, gain_mode, mix, latency, width;
    // On from 0.5, as every host reads a switch.
    SettingNow match_loudness, report_filter_delay;
};
// Each of them, in Setting's order.
inline constexpr std::array<SettingNow SettingsNow::*, setting_count> each_setting{
    &SettingsNow::gain,
    &SettingsNow::gain_mode,
    &SettingsNow::mix,
    &SettingsNow::latency,
    &SettingsNow::width,
    &SettingsNow::match_loudness,
    &SettingsNow::report_filter_delay};
// The summary for `report` (none: the plug-in has no report to give),
// `settings` and Bypass; `waiting` is HostMeters::waiting, while a filter
// asked for is still to be heard. The caller sets `request`, `since` and what
// is said, asked and counted.
Summary summary_of(const HostReport* report, const SettingsNow& settings, bool bypassed,
                   const std::optional<std::size_t>& waiting = std::nullopt);
// EDGE-20: what the message above the settings asks: the question before a
// reset or before unfiltered sound is allowed, and what a load did to the
// speakers, which stays until OK. EDGE-4: and the question before Clear
// Matching where the filter gets louder. The questions' words, and what their
// answers do, are the other windows' (outputs_view.hpp, comparison_view.hpp).
class Asking {
  public:
    // What the user pressed: the edit to send, if it asks for one now.
    struct Answer {
        std::optional<OutputEdit> outputs{};
        std::optional<ComparisonEdit> filters{};
    };
    Answer pressed(const Press& press, const HostReport* report);
    // What the user did to the filters: whether a question comes first, whose
    // answer then gives the edit.
    bool asks_first(const ComparisonEdit& edit, const HostReport* report);
    // Puts the question, or the notice's button, into `summary`.
    void show(const HostReport* report, Summary& summary);
    // The question is over unanswered: the project was restored, the host
    // hid the window or another filter was loaded.
    void drop();

  private:
    struct Clear {
        ComparisonEdit edit;
        view::ClearQuestion question;
    };
    void ask(std::optional<view::OutputQuestion> question, std::optional<Clear> clear = {});
    // Clear Matching's question as it is asked now, if it still is.
    static std::optional<Clear> clear_now(const ComparisonEdit& edit, const HostReport* report);
    std::optional<view::OutputQuestion> question_; // At most one of the two.
    std::optional<Clear> clear_;
    std::string note_; // The notice the window shows.
    // Of questions and notices, and of questions that ended: an answer
    // sent twice, or after its question went, is an answer to nothing.
    std::uint32_t count_ = 0;
};
// What the window has a screen reader say, and how often it has had
// something to say (Summary's `said` and `said_count`): a problem that is
// new while the window is open, by the rule the other windows announce
// theirs by (view::message_announced), and the result of a load asked for
// in this window, which a reader otherwise learns only by going to look
// ("Loaded room.wav.", or the problem, also when it is the problem
// already shown: the user asked again). A problem is said as the window
// shows it: its kind and headline, then what plays, why, the fix and the
// cause, as far as they fit `most_name` bytes. What a load did to the
// speakers is said after it, also where another message has the headline.
// What a window opens with is not said.
class Said {
  public:
    // `report` as the window is told of it now. `load`: a load asked for
    // in this window has just finished, accepted or not; none otherwise.
    // `beside`: it was to be compared with the filter that plays (EDGE-4).
    void next(const HostReport* report, std::optional<bool> load, bool beside = false);
    // Something else that happened, said after what next() finds.
    void also(const std::string& text);
    const std::string& words() const noexcept {
        return words_;
    }
    std::uint32_t count() const noexcept {
        return count_;
    }

  private:
    std::optional<view::TopMessage> shown_;
    std::string noted_;  // HostReport::outputs_note as last read.
    bool opened_ = true; // Nothing has been shown yet.
    std::string also_;
    std::string words_;
    std::uint32_t count_ = 0;
};
// The value a slider's position (0 to `whole`) stands for: Gain along the
// window's taper, Mix and Width evenly between their ends.
double value_at(Setting setting, std::uint32_t position, const SettingNow& now);
} // namespace convolver::window
