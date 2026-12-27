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
// for it: Gain mode is Manual, Gain is 0 dB and `estimate_db`, the filter's
// FilterGains::estimate_db, is below -loud_file_db. Otherwise nothing.
std::optional<double> too_loud_db(const HostSettings& s,
                                  const std::optional<double>& estimate_db) noexcept;
// The note under Gain once it has: "Set to Auto: this filter would play about
// 36 dB too loud at 0 dB."
std::string too_loud_note(double db);
// The Convolver log's line for the same.
std::string too_loud_line(double db);

// What choosing Manual in the window does while `from` plays `played_db`
// (HostWindowFacts::gain_played_db) and Gain is stored as `stored_db`.
struct ManualGain {
    // Gain mode stays: Manual cannot go as low, so it would be louder.
    bool refused = false;
    // The Gain to set, before or together with the mode; none to leave it.
    std::optional<double> gain_db;
    std::string note; // For under Gain; empty if Gain is left.
};
ManualGain manual_gain(GainMode from, const std::optional<double>& played_db, double stored_db);

// The longest notes above, for the window's slot (gain_note_texts()).
std::vector<std::string> gain_rule_texts();

// The note a window shows under Gain after Manual was chosen in it. It goes
// when Gain, Gain mode or the filter changes, and with the window; it is
// never saved.
class ManualGainNote {
  public:
    // What the window has just read: the filter's request
    // (HostWindowFacts::filter_request), the mode that gained
    // `played_db`, and the host's Gain mode and Gain parameters (NaN when
    // they cannot be read).
    void read(std::uint64_t filter, GainMode reported, const std::optional<double>& played_db,
              double mode, double gain_db);
    // The user chose Manual: what to do, from the values read last. The
    // note shows from now on, for the mode and Gain that result.
    ManualGain choose();
    const std::string& text() const noexcept {
        return note_;
    }

  private:
    struct Shown {
        std::uint64_t filter = 0;
        double mode = 0, gain_db = 0;
    };
    Shown now_{};
    Shown for_{}; // What the note is about.
    GainMode reported_ = GainMode::set;
    std::optional<double> played_db_;
    std::string note_;
};

} // namespace convolver
