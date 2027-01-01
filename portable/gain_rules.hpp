// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/host.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// PLUG-119: what Convolver's own window does about Gain, the same in every
// window and format: a file far too loud for the default Gain plays in
// Auto (Estimated), and choosing Manual takes over the gain that was
// playing. Neither applies to a host's own controls, a project or a preset
// (docs/develop/plugin-contract.md#gain-from-the-window). Private to the
// plug-ins.
namespace convolver {

// The reduction beyond which a chosen file is too loud to play at 0 dB
// (jrp, 26 December 2026): between the 9.9 dB the loudest example needs and
// the 30 dB or more of reverbs exported at full scale.
inline constexpr double loud_file_db = 12;
// How far above the level Auto (Estimated) plays it at a chosen file would
// play under `s`, in decibels, when Convolver turns Gain mode to Estimated
// for it: Gain mode is Manual, Gain is 0 dB and the filter's
// FilterGains::estimate_db is below -loud_file_db. Otherwise nothing, as for a
// file that Match loudness turns down already (EDGE-14).
std::optional<double> too_loud_db(const HostSettings& s, const FilterGains&) noexcept;
// EDGE-14: what ticking or clearing Match loudness in the window does to Gain,
// for what plays and what is compared with it (match_gain()).
struct MatchGain {
    // Ticked, the filter that plays is as loud as its input: Gain mode is
    // Manual and Gain 0 dB. False for a filter it does not match, such as a
    // crossover that Auto turns down, which keeps its gain.
    bool sets = false;
    // Ticked, a Manual Gain above 0 dB becomes 0 dB: another filter held, or one
    // of a blind comparison, is matched, and must not play that much louder.
    bool lowers = false;
    // Cleared in Manual, this goes into Gain, within its range.
    double keeps_db = 0;
    // The level heard then stays. False for two filters of a blind comparison
    // whose levels are not matched: neither gets louder.
    bool same_level = true;
    bool operator==(const MatchGain&) const = default;
};
// `s` as ticking or clearing the box leaves it.
HostSettings with_match_loudness(HostSettings s, const MatchGain& match, bool on) noexcept;
// The note under Gain once PLUG-119 has: "Set to Auto: this filter would play about
// 36 dB too loud at 0 dB."
std::string too_loud_note(double db);
// The Convolver log's line for the same.
std::string too_loud_line(double db);

// What choosing Manual in the window does while `from` plays `played_db`
// (HostWindowFacts::gain_played_db) and Gain is stored as `stored_db`.
struct ManualGain {
    // Keep the current mode or match when Manual cannot go low enough.
    bool refused = false;
    // The Gain to set, before or together with the mode; none to leave it.
    std::optional<double> gain_db;
    std::string note; // Under Gain, including the reason for a refusal.
};
ManualGain manual_gain(GainMode from, const std::optional<double>& played_db, double stored_db);

// EDGE-4: the note under Gain once a filter was kept at the level it was
// compared at, from the Gain mode and Gain before that:
// "Gain is −1.1 dB, the level you compared at. It was 0.0 dB."
std::string kept_gain_note(double gain_db, GainMode mode_before, double gain_before_db);

// The longest notes above, for the window's slot (gain_note_texts()).
std::vector<std::string> gain_rule_texts();

// The note a window shows under Gain after Manual was chosen in it, or after
// a comparison that ended there set Gain. It goes
// when Gain, Gain mode, Match loudness or the filter changes, and with the window; it is
// never saved.
class ManualGainNote {
  public:
    // What the window has just read: the filter's request
    // (HostWindowFacts::filter_request), the mode that gained
    // `played_db` (HostWindowFacts::manual_gain_db), and the host's Gain mode, Gain
    // (NaN when they cannot be read) and Match loudness parameters.
    void read(std::uint64_t filter, GainMode reported, const std::optional<double>& played_db,
              double mode, double gain_db, bool match_loudness);
    // The user chose Manual: what to do, from the values read last. The
    // note shows from now on, for the mode and Gain that result.
    ManualGain choose();
    // EDGE-14: the user ticked or cleared Match loudness: with_match_loudness()
    // of what was read last. The note, where Gain or its mode changes, says
    // what they were. A Gain to set goes with the mode and the box at once, as
    // Manual chosen does. A refusal leaves the box alone too. Otherwise
    // with no Gain to set, only the box changes.
    ManualGain match_loudness(const MatchGain& match, bool on);
    // EDGE-4: the user is about to end a comparison, or its matching, after
    // which the window reads again at once: kept_gain_note() if that shows
    // another Gain or Gain mode.
    void ending() noexcept {
        before_ = now_;
    }
    const std::string& text() const noexcept {
        return note_;
    }

  private:
    struct Shown {
        std::uint64_t filter = 0;
        double mode = 0, gain_db = 0;
        bool match_loudness = false;
    };
    Shown now_{};
    Shown for_{};                 // What the note is about.
    std::optional<Shown> before_; // ending()
    GainMode reported_ = GainMode::set;
    std::optional<double> played_db_;
    std::string note_;
};

} // namespace convolver
