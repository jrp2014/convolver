// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/host.hpp"
#include "gain_rules.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// PLUG-9: what a plug-in window and its Copy diagnostics button show about one
// instance (docs/archive/plans/2026-10-24-plugin-editor.md#how-the-window-connects).
// It is built on the control side from the same functions as the Status
// parameter (host_status) and the Convolver log (host_log.hpp), so the
// window, a copied report and the log never disagree. Internal to the
// adapters and their views, which always ship together: the field names are
// not a stable interface.
namespace convolver {
// The Status parameter's value names, in HostStatus order.
inline constexpr std::array<const char*, 8> host_status_names{
    "Active",      "No filter", "Load failed", "Waiting for host",
    "Audio fault", "Bypassed",  "Mismatch",    "Silent"};
static_assert(static_cast<std::size_t>(HostStatus::silent) == host_status_names.size() - 1);

// What the adapter knows besides its HostFilter, under its control lock.
// PLUG-46: a tail and the rate it counts at (0 for the host's), which the
// adapters publish as one value in a lock-free std::atomic, so a host
// reading it on another thread never pairs one tail with another's rate.
struct HostTail {
    std::uint32_t frames = 0;
    std::int32_t rate = 0;
};
// PLUG-71: the tail VST3 and the Audio Unit publish for the host: the
// processor's that plays (`playing`), at the host's rate, or with none the
// accepted filter's, in its own frames and at its own rate (jrp's review,
// 21 November 2026: the two rates can differ after a start at another
// rate). At most the largest count HostTail holds.
HostTail published_tail(const HostProcessor* playing, const HostFilter&) noexcept;

struct HostReportFacts {
    std::string format;             // The log tag, such as "Audio Unit #2".
    std::optional<HostLayout> host; // As for host_status(): nullopt while not known.
    std::size_t max_frames = 0;     // The host's largest block; 0 if not known.
    HostSettings settings;
    // The latency the processor runs at (settings.latency is the one chosen,
    // not yet in use when they differ), and the tail.
    std::size_t latency_frames = 0, tail_frames = 0;
    // The rate tail_frames counts at when it is not the host's: the accepted
    // filter's while no processor plays (its own tail); 0 for the host's.
    int tail_rate = 0;
    bool log_written = true; // host_log_written()
    // PLUG-22: the instance is bypassed (the host's switch or the window's).
    bool bypassed = false;
    // A processor plays now: the host has started the plug-in and not
    // stopped it. `host` can stay known after a stop (HostSettling), so it
    // does not say this (jrp's review of PR #236, 21 November 2026).
    bool running = false;
    // The format's window can load a filter file (the Audio Unit's Choose
    // Filter), so an empty instance is told about it as well as presets.
    bool chooses_files = false;
    // How that window reads sound files, for the Software detail, such as
    // "macOS AudioToolbox"; empty when the format reads none.
    std::string file_reader;
    // PLUG-119: HostInstance::turned_down_db(), for the note under Gain.
    std::optional<double> turned_down_db{};
    bool operator==(const HostReportFacts&) const = default;
};

// One line of the window's Audio section: a fact about what plays, in plain
// words, with the technical term in `note` where it helps ("1.37 s" and
// "(65536 taps)"), and `help` for a tooltip. `problem` marks a note that says
// what does not match (a refused filter's rate), which the window shows as a
// problem, not by colour alone.
struct HostFact {
    std::string label, value, note;
    bool problem = false;
    std::string help;
    bool operator==(const HostFact&) const = default;
};

// Facts carried from the report into the window, in the same representation.
using HostReference = std::pair<std::string, std::string>;
// PLUG-102: one of the filter's outputs, for the window's Speakers: its
// name ("Out 3"), the speaker it is labelled for ("Front left"; empty when
// unnamed), and what feeds it, as its Technical details line says (PLUG-51).
// Only use host labels for unnamed filters with equal input and output counts.
struct HostOutput {
    std::string name, speaker, feed;
    bool operator==(const HostOutput&) const = default;
};

// EDGE-19: one entry of the configuration list, or of the folder of rates,
// that plays, for the window's table: its file, "48000 Hz", "2 in, 2 out" and
// "682.7 ms".
struct HostListRow {
    std::string file, rate, channels, length;
    bool plays = false; // The host's settings chose it.
    bool operator==(const HostListRow&) const = default;
};

// EDGE-4: one of the two filters compared.
struct HostCompared {
    std::uint64_t letter = 0; // HostSlotHead::letter, for ComparisonEdit.
    std::uint64_t slot = 0;   // As it is shown: one for both versions of a file.
    std::string title{};      // compared_title()
    std::string name{};       // slot_title(), which Rename offers.
    bool none = false;        // No filter.
    bool plays = false, reference = false;
    bool silent = false; // It has no level to match.
    // What its own offset and Match levels take off, and with its gain what it
    // plays at; none for a gain it does not have.
    std::optional<double> reduction_db{}, total_db{};
    // What Match loudness adds to Gain for it in Manual (EDGE-14).
    std::optional<double> loudness_match_db{};
    // How much later its sound arrives than the other's, on that side alone,
    // and what Match timing delays it by.
    std::optional<double> later_ms{}, delay_ms{};
    std::string unavailable{}; // Why it cannot be played, or empty.
    // What the last blind comparison called it at its end, 1 or 2, while
    // HostComparison::revealed is there; else 0.
    std::uint64_t was = 0;
    bool operator==(const HostCompared&) const = default;
};
// EDGE-4: another filter of a bank, which Compare with… puts beside the one
// that plays.
struct HostOther {
    std::uint64_t letter = 0, slot = 0; // As HostCompared's.
    std::string title{};
    bool none = false, reference = false, silent = false;
    std::string unavailable{}; // As HostCompared's.
    bool operator==(const HostOther&) const = default;
};
// EDGE-4: the comparison, as the window shows it (comparison_view.hpp).
struct HostComparison {
    std::uint64_t filters = 0;           // HostFilter::filters_number(), for ComparisonEdit.
    std::array<HostCompared, 2> sides{}; // While active: HostFilter::plays_second().
    std::vector<HostOther> others;       // The rest of a bank, in letter order.
    std::string changed_at;              // The version now ("19:47", or empty).
    // While newer: the kept version's title and the newer one's time ("19:47",
    // or empty).
    std::string kept_title, newer_at;
    std::string no_filter_refused; // Why No filter cannot be compared with.
    std::string reference_refused; // Of the one that plays.
    std::string put_back;          // What Put Back restores; empty for nothing.
    // Of one filter alone with an offset of its own.
    std::optional<double> own_offset_db;
    bool active = false; // Two filters or more are held.
    // Filter Slot, the host's own control, may switch them.
    bool host_switches = false;
    bool match_levels = false, match_timing = false;
    // The sides are the version before of a file and the one now, in that order.
    bool versions = false;
    // Two versions of a file are held, compared or not.
    bool holds_versions = false;
    // The filter that plays was kept from such a comparison while its file holds
    // a newer version.
    bool newer = false;
    bool can_compare = false; // A filter is held that another can be compared with.
    // The offset cannot go into Gain, so that clearing it makes the filter that
    // much louder.
    bool clearing_is_louder = false;
    // Why no blind comparison of the two can start, or empty; and what the
    // last one hid, until the user does something else.
    std::string blind_refused;
    std::string revealed, revealed_whole; // HostRevealed
    // During a blind comparison `sides` are the ones called 1 and 2, with the
    // letters 0 and 1, and nothing else here or in the report says which
    // filter either is.
    bool blind = false;
    bool answered = false;    // This round has ended.
    std::uint64_t rounds = 0; // How many have.
    bool operator==(const HostComparison&) const = default;
};

// EDGE-14, EDGE-26 and EDGE-13: what the window says beside Match loudness,
// Width and Report filter's delay (reverb_notes()).
struct HostReverb {
    // What the box does to Gain, ticked or cleared (match_gain()).
    MatchGain match_gain;
    // What it adds now, and Width as it plays (1 is 100%); none while they
    // change nothing. For Response.
    std::optional<double> adds_db, width;
    // What it does to that filter, or would do; what follows for Gain, less
    // prominent; and the first again for a window with one short line, empty
    // while the setting is off.
    std::string match, match_advice, match_brief;
    // Why Width does nothing to what plays; empty where it applies.
    std::string width_note;
    // The filter's own delay, while the host is told it; otherwise, while
    // Report filter delay is on, why not.
    std::optional<double> delay_ms;
    std::string delay_note;
    bool operator==(const HostReverb&) const = default;
};

struct HostWindowFacts {
    // "Convolver 0.6.0, Audio Unit #2 in REAPER": which instance this is, in the
    // program that runs it (a host's separate plug-in process where it has one).
    std::string title;
    // The window's heading: a named preset's own name (PLUG-53), otherwise
    // the accepted filter's file name, with its extension (for saved state,
    // the name saved beside it, PLUG-22;
    // "Saved filter (no name)" when none was, PLUG-31, DIAG-28; "No filter loaded").
    std::string filter_name;
    // PLUG-102: when the newest request was refused, what was ("Could not
    // load “a.wav”.") and, when a filter still plays, what does ("Still
    // playing “b.wav”.", with the list it came from on a line of its own,
    // DIAG-44); the window shows them apart. Both empty without a refusal.
    std::string filter_refused, filter_playing;
    // Under the name, the accepted filter's own values (jrp, 7 November
    // 2026), which the Audio section's host values need not match: its rate
    // ("48000 Hz"), channels ("2 in → 2 out"), length ("1.37 s") and the
    // speakers its outputs are labelled for ("Front left, front right";
    // empty when it names none).
    // All empty without a filter.
    std::string filter_rate, filter_channels, filter_length, filter_speakers;
    std::string filter_taps; // "65536 taps": the longest path, for the length's tooltip.
    // VST3-11: the accepted filter's file as chosen (UTF-8; empty when it came
    // from saved state), which the window's Reload reads again, and every
    // file it was read from (HostRequest::files), which the window watches
    // to reload when one changes.
    std::string filter_path;
    std::vector<std::string> filter_files;
    // The accepted request's number, whatever it came from: a reload can have
    // exactly the same paths, and two projects' filters none at all.
    std::uint64_t filter_request = 0;
    // EDGE-4: the request filter_files were read for, which the window
    // watches: of two versions of a file the one read last, whichever plays.
    std::uint64_t filter_watched = 0;
    std::vector<HostFileStamp> filter_stamps;
    // EDGE-19: how stepping through its folder reached the filter that plays
    // (its position is 0 otherwise), and why the window cannot step from it
    // now (step_refusal()), or empty.
    HostStep step;
    std::string step_refused;
    // EDGE-19: a list's entries, of which `list_rates` is the number of
    // different sample rates; none for a single filter.
    std::vector<HostListRow> list;
    std::uint64_t list_rates = 0;
    // EDGE-19: the folder that was refused as it holds several filters, which
    // can be stepped through; otherwise empty.
    std::string several_filters;
    // The Audio section, in the order the window lists it: host sample
    // rate, host channels, routing, ring-out, loudest peak, host block size
    // (each only when known).
    std::vector<HostFact> audio;
    // For the window's Latency row: the host's rate (0 before it starts;
    // the whole part of a rate that is not whole hertz, VST3-9),
    // and whether the chosen Latency is not in use yet (latency_waits()) or,
    // with no processor (the host has the plug-in stopped), selected for the
    // next start (AU-19, jrp's review of 22 November 2026).
    int sample_rate = 0;
    // EDGE-19: and its channels, 0 before it starts, for the questions about
    // a file chosen in the window (choose_filter_files()).
    std::uint64_t host_inputs = 0, host_outputs = 0;
    bool latency_waits = false;
    bool latency_next_start = false;
    // PLUG-23: for the window's Mix row, empty when Mix applies: why there
    // is no dry signal (the filter's inputs and outputs differ, or with no
    // filter the host's), so Mix has no effect and bypass plays silence.
    std::string mix_note;
    // PLUG-50: for the window's Gain row in Estimated and Clip-safe: the
    // gain the mode plays, as its box writes it (gain_played()), and what
    // that box cannot say, under the row (gain_note()). In Manual the first is
    // empty, and the note says what Match loudness does first (EDGE-14).
    GainMode reported_gain_mode = GainMode::set; // Identifies the figure during a mode change.
    std::string gain_note, gain_played;
    // PLUG-55: the same gain as a number, for the dimmed Gain slider, so no
    // window parses gain_played back (jrp's review of 7bd024f).
    std::optional<double> gain_played_db;
    // EDGE-4: the Gain that choosing Manual takes over: gain_played_db, or the
    // one at which every filter compared stays as loud as it is.
    std::optional<double> manual_gain_db;
    // Reference material for problem reports, smaller and folded away in
    // the window: the filter file and request, each output's routes
    // ("Out 1", PLUG-51), software, log.
    std::vector<HostReference> reference;
    // PLUG-102: each output, in order, as the reference lines list them.
    std::vector<HostOutput> outputs;
    // EDGE-20: what the instance does with its outputs, and what the last
    // load did to that which the user should know (HostFilter::outputs_note()).
    HostOutputs speaker_settings;
    std::string outputs_note;
    HostComparison comparison;
    HostReverb reverb;
    std::string log_path; // UTF-8; empty when there is none.
    // The two as one note, as the text report gives it ("Filter note").
    std::string filter_note() const {
        return filter_playing.empty() ? filter_refused : filter_refused + "\n" + filter_playing;
    }
    bool operator==(const HostWindowFacts&) const = default;
};

struct HostReport : HostWindowFacts {
    HostStatusLine status;   // What the Status parameter shows.
    std::string status_name; // Its value's name, such as "Load failed".
    // DIAG-2: what the window shows under the status word, each part on its
    // own: the problem as a sentence (empty when nothing is wrong), what
    // plays (unless already in filter_playing), then the cause, the fix and a note (each may be
    // empty), and the window's action for the fix: "choose filter" (Choose Filter), "copy
    // diagnostics" (Copy Diagnostics), "step through" (Step Through Them) or empty.
    std::string problem, plays, cause, fix, note, action;
    // All of it as text: the problem and what plays, then "Cause: ", "Fix: "
    // and "Note: " lines (advice.hpp), for the text report. DIAG-39: for a
    // refusal whose fix no longer answers it, `cause` is empty and only
    // this keeps it.
    std::string explanation;
    // For a refused choice, show the accepted filter's state beside its name
    // and the first remedy beside Choose Filter. Status still reports the refusal.
    HostStatus playback_status = HostStatus::no_filter;
    std::string refusal_advice;
    // PLUG-22: which filter this is, as 16 hex digits, so a name saved
    // beside it (VST3's controller state) is shown only while that filter
    // plays: HostFilter::filter_identity(), a hash of every stored value of
    // the filter, found once when it was accepted. Empty without a filter.
    std::string filter_identity;
    // PLUG-22, PLUG-39 step 4: the name to save beside the playing filter's
    // state: the file's name, or the name its state brought or was offered
    // (HostFilter::accepted()), and for a chosen named preset the filter
    // file's name it kept (PLUG-53, filter_file_name()); empty when it has
    // none or nothing plays.
    // VST3's controller state saves it.
    std::string filter_saved_name;
    // The settings in words (settings_words()), for the text report; the
    // window shows them as its controls.
    std::string settings;
    // EDGE-4: slot_label() of every slot, for the host's Filter Slot.
    std::array<std::string, max_bank_slots> slot_labels;
    // DIAG-17: empty when bypass (and with no filter, the plug-in) passes
    // the input; otherwise why it plays silence, completing "silent, as ..."
    // ("the filter's inputs and outputs differ"), by the rule Status follows:
    // no dry signal (dry_signal_rule(), before the host starts the plug-in
    // too), or a filter the plug-in could not start.
    // The window's Bypass and status tooltips say it, so they never say the
    // audio passes while Status says the outputs are silent.
    std::string bypass_silence;
    bool log_written = true;
    bool operator==(const HostReport&) const = default;
};

// EDGE-19: why no other filter of the folder can be stepped to from the one
// that plays, or empty. The one rule: the window dims its buttons by it, and
// the adapters refuse a step by it.
std::string step_refusal(const HostFilter&);
// PLUG-23: the Mix row's note for `dry` (HostReport::mix_note).
std::string mix_note(HostDrySignal dry);
// EDGE-4: that note while No filter is the one of the two that plays.
std::string no_filter_note();
HostReport host_report(const HostFilter&, const HostReportFacts&);
// PERF-64: how many reports host_report() has built in this process, so
// tests can tell that an unchanged report was not built again.
std::uint64_t host_reports_built() noexcept;

// PERF-64: a count an adapter raises when anything in its report may have
// changed, so an open window, which asks twice a second, can skip building,
// sending and reading an unchanged one. Not thread-safe: an adapter calls
// it under the lock that guards its HostFilter or snapshot.
class HostReportCount {
  public:
    // The count for host_report(filter, facts): the last call's while
    // neither the filter's revision() nor the facts changed, otherwise a new
    // one. Never 0, and never one this or any other instance gave before,
    // so a window that paired with another processor reads again.
    std::uint64_t operator()(const HostFilter& filter, const HostReportFacts& facts);

  private:
    std::uint64_t revision_ = 0, count_ = 0;
    HostReportFacts facts_;
};
} // namespace convolver
