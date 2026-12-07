// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "advice.hpp"
#include "convolver/host.hpp"
#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <type_traits>

// DIAG-1: the Convolver log, where plug-ins without a host log interface (VST3,
// Audio Unit) write what they load and start with, and why a filter was refused
// or why they play silence, in full, so that a user can send the file with a
// report (docs/use/plugins.md#status-and-the-convolver-log). Control thread
// only: never from audio processing.
namespace convolver {
// Where the log goes: CONVOLVER_LOG when set (empty turns the file off, except
// on Windows, where setting a variable empty removes it);
// otherwise ~/Library/Logs/Convolver/Convolver.log on macOS,
// %LOCALAPPDATA%\Convolver\Convolver.log on Windows, and
// $XDG_STATE_HOME/convolver/convolver.log (default ~/.local/state) elsewhere.
// Empty when there is nowhere to write.
std::filesystem::path host_log_path();
// Appends one dated line (an adapter passes a message's parts already on one
// line, advice_line(); any further lines are joined with " / "), "<time> Convolver <version>
// <format> in <program>: <message>" (the host's program name, where the platform gives it),
// creating the folder if needed. When the file has grown past 1 MB it is first renamed
// with ".old" added (replacing an older one). On macOS the message also goes
// to the unified log (Console, search for "Convolver"), as an error when
// `problem`, otherwise as information. The first line a process writes is
// preceded by its execution_line(), and every line names the process ID, so
// lines from several hosts or sessions can be told apart. Never throws. A
// line that cannot be written to the file goes to standard error instead
// (and on Windows to the debugger output, OutputDebugString), preceded once
// by why the file could not be written.
void host_log(const char* format, const std::string& message, bool problem = true) noexcept;
// DIAG-1: false once a line could not be written to the file (no folder,
// no permission, no home folder), until a later line is. Status lines then
// say so instead of pointing to the log. CONVOLVER_LOG set empty turns the
// file off on purpose: lines then go only to the macOS system log, and this
// stays true.
bool host_log_written() noexcept;
// What ran, for support: Convolver's version, the FFT backend and its
// version, the CPU kernels, the plug-in SDK it was built with (when the
// adapter has said), the process ID and the host program.
std::string execution_line();
// The format SDK the adapter was built with, such as "VST3 SDK
// 3.8.1_build_84, commit 3cdf9ca5d1f5" (CONVOLVER_SDK_DESCRIPTION from the
// build, CI-6), for execution_line(). Call it before the first host_log();
// `description` must live as long as the process (a string literal).
void set_host_log_sdk(const char* description) noexcept;
// The lines every adapter logs, so that the log reads the same for each
// format. After an accepted load: what was loaded and, for a saved failed
// load, why it plays silence; `host_known` says whether it was checked
// against the host yet. Both are numbered with the request ("Request 3: "),
// so a sequence of loads can be followed.
std::string loaded_line(const HostFilter&, bool host_known);
// The same with the host's configuration where known, which also names the
// host's inputs the filter ignores (PLUG-23).
std::string loaded_line(const HostFilter&, const std::optional<HostLayout>& host);
// PLUG-42: added to loaded_line() when HostFilter::load() kept a filter that
// does not suit a settled host because no other filter was playing
// (HostLoadCheck::keep_unless_one_plays, then HostFilter::kept_unsuited()).
inline constexpr const char* kept_rather_than_refused_sentence =
    " No other filter was playing, so it was not refused: it waits for audio settings that suit "
    "it, and plays when the host next starts the plug-in at the rate and with the channels it "
    "was made for.";
// PLUG-84 (jrp, 6 December 2026): added instead when restored state that does
// not suit the host, or arrives before the host is known, was kept
// (HostLoadCheck::keep_until_suited), as hosts restore before they settle
// their audio settings. A session (the host said it is restoring a project)
// gets its own sentence.
inline constexpr const char* kept_restored_sentence =
    " Convolver keeps a restored project or preset whatever the host's audio settings, and "
    "checks it each time the host starts the plug-in.";
// PLUG-62: the line every adapter logs after HostFilter::load() accepted a
// request: loaded_line() for `known`; the settings the request brought when
// `settings_applied` ("Settings from the preset: " for a chosen file,
// "Restored settings: " otherwise, as `settings` now holds them, with the
// dry rule for `known`, or `current` before the host is known); for a filter
// kept that does not suit the host, what plays meanwhile and why, and
// kept_rather_than_refused_sentence when `check` kept it for that reason;
// and for HostLoadCheck::keep_until_suited, why the filter is checked again
// later (kept_restored_sentence for restored state).
// `bypassed`: what bypass plays instead.
std::string accepted_line(const HostFilter&, const std::optional<HostLayout>& known,
                          const HostLayout& current, HostRequestKind, HostLoadCheck,
                          bool settings_applied, const HostSettings& settings, bool bypassed);
// After a rejected load: what plays instead and HostFilter::rejection()'s
// message, numbered as loaded_line() numbers accepted ones ("Request 3: ");
// empty if there is none. `started` says whether the host has started the
// plug-in, so that a kept filter is said to play only once it can, and
// `bypassed` that bypass plays instead (PLUG-39 step 4).
std::string rejected_line(const HostFilter&, bool started, bool bypassed);
// DIAG-1: logged when the host's save call fails, which hosts may not report.
inline constexpr const char* save_failure_message =
    "Saving failed: Convolver could not give its data to the host (out of memory, or the "
    "host did not take it), so the project or preset being saved does not hold "
    "the filter. Save again, and report it if it keeps failing.";
// PLUG-10: what Gain and Mix let through while no filter is heard, with
// equal input and output counts (otherwise Mix does not apply and there is
// silence). `identity` true: no filter is loaded, so the filtered path is the
// input itself; false: a load failed, so it is silence and only Mix's dry
// share plays. `level` is the output's level against the input, such as
// "-20.0 dB", empty when the sound is `silent` or `unchanged`.
struct UnfilteredSound {
    bool silent = false, unchanged = false;
    std::string level;
};
UnfilteredSound unfiltered_sound(const HostSettings&, bool identity);
// A setting's value as people read it, without its unit: one decimal at
// most ("-76", "56.1", not a host slider's "-75.967" and "56.1413"), two
// significant digits for a value too small for that ("-0.01"), and as many
// decimals as it takes (up to six) not to read as `low` or `high` when it is
// neither ("99.96", not "100"). The window's sliders show the same text.
std::string setting_text(double value, double low, double high);
// Channel counts as the log, the status line and the window give them: "2
// in, 6 out".
inline std::string ports(std::size_t inputs, std::size_t outputs) {
    return std::to_string(inputs) + " in, " + std::to_string(outputs) + " out";
}
// PLUG-10: the settings in words, such as "gain 0 dB, mix 100% wet, latency
// 256 frames". Without a dry signal (`dry`, dry_signal_rule()) it says the
// mix does not apply, and why. The gain is gain_words() for `gains`.
std::string settings_words(const HostSettings&, HostDrySignal dry,
                           const FilterGains* gains = nullptr);
// PLUG-10: the gain that plays: "gain -6 dB" in Manual mode, "gain -12.3 dB
// (Estimated)" in the others, with the filter's figure from `gains`, and what
// plays when that figure is unavailable. Without `gains`, the mode alone
// ("gain by Estimated").
std::string gain_words(const HostSettings&, const FilterGains* gains);
// PLUG-10: logged when the Gain mode changes: the new mode and the gain it
// plays for the filter (`has_filter`), and `why` the estimate could not be
// found, as a phrase (an exception's problem), when it could not.
std::string gain_mode_line(const HostSettings&, const FilterGains&, bool has_filter,
                           const std::string& why = {});
// DIAG-24: logged when the filter's estimate could not be found (`why`, as a
// phrase) while Estimated is chosen: Clip-safe's figure plays, and how to try
// again. Choosing Estimated while it is chosen changes nothing in any format,
// so the retry goes through another mode.
std::string estimate_not_found_line(const std::string& why);
// PLUG-64: a new Gain mode, off the audio thread, the same in every format.
// HostFilter::estimate() finds the filter's estimate when Estimated
// (`chosen`) needs it and gives it in place to the processor `playing`
// returns (the newest, or null), which keeps its history and ramps to it.
// Then the line gain_mode_line() gives for `chosen`, and whether it reports
// a problem: the estimate could not be found, or the mode has no figure for
// the filter. Never throws: a failed estimate leaves Estimated at the
// Clip-safe figure and is explained in the line; out of memory for the
// line leaves it empty. Each adapter keeps its own scheduling, status and
// host notifications around it. `playing` is any callable, called once the
// figures are found; it is passed by address, so passing it cannot throw
// (a std::function might allocate).
struct GainModeChange {
    std::string line;
    bool problem = false;
};
using PlayingLookup = HostProcessor* (*)(const void* playing);
GainModeChange change_gain_mode(HostFilter&, const HostSettings& chosen, PlayingLookup,
                                const void* playing) noexcept;
template <class Playing>
GainModeChange change_gain_mode(HostFilter& filter, const HostSettings& chosen,
                                const Playing& playing) noexcept {
    return change_gain_mode(
        filter, chosen, [](const void* p) { return (*static_cast<const Playing*>(p))(); },
        &playing);
}
// PLUG-71: a new Latency while a processor plays, the same in every format.
// After `prepare` (the adapter's test hook, which may throw; null for none),
// builds the processor for `host` with `chosen`, whose latency is the new
// one, as an activation builds it (HostFilter::start()), and hands it to
// `offer`, which must not fail, so that what plays, the latency the host
// reads and the status change together (ROBUST-8). If it cannot be built,
// the processor playing keeps playing at `before` frames. Then the line to
// log, and whether it reports a problem (the Latency could not be applied).
// Never throws: out of memory for the line leaves it empty. Each adapter
// keeps its own scheduling, fault reports, status and host notifications
// around it. `offer` is any callable taking the processor, declared
// noexcept; it is passed by address, as change_gain_mode()'s lookup is.
struct LatencyChange {
    bool changed = false;
    std::string line;
    bool problem = false;
};
using ProcessorOffer = void (*)(const void* offer, std::unique_ptr<HostProcessor>) noexcept;
LatencyChange change_latency(HostFilter&, const HostLayout& host, std::size_t max_frames,
                             const HostSettings& chosen, bool bypassed, std::size_t before,
                             void (*prepare)(), ProcessorOffer, const void* offer) noexcept;
template <class Offer>
LatencyChange change_latency(HostFilter& filter, const HostLayout& host, std::size_t max_frames,
                             const HostSettings& chosen, bool bypassed, std::size_t before,
                             void (*prepare)(), const Offer& offer) noexcept {
    static_assert(std::is_nothrow_invocable_v<const Offer&, std::unique_ptr<HostProcessor>>,
                  "handing the processor over must not fail (ROBUST-8)");
    return change_latency(
        filter, host, max_frames, chosen, bypassed, before, prepare,
        [](const void* o, std::unique_ptr<HostProcessor> next) noexcept {
            (*static_cast<const Offer*>(o))(std::move(next));
        },
        &offer);
}
// PLUG-50: under the window's Gain row in Estimated and Clip-safe, what the
// gain box (gain_played()) cannot say: that each filter plays at its own
// figure while none is loaded, that this one has no figure (silence), or
// that Clip-safe plays until the filter is estimated. Empty otherwise.
std::string gain_note(const HostSettings&, const FilterGains&, bool has_filter);
// PLUG-50: the gain Estimated or Clip-safe plays for the filter, as the
// Gain row's box writes it ("-12.3"); empty in Manual mode, without a filter,
// or when the filter has no figure.
std::string gain_played(const HostSettings&, const FilterGains&, bool has_filter);
// What plays under `host` and why, in full: the silent failure (with what
// Mix's dry share still lets through), the filter with its notice
// (filter_notice(): a filter that plays as silence, or speaker labels),
// or what passes with no filter. The part of started_line() after the
// host's rate, channels and block size; the editor report (PLUG-9) uses it
// too, so the window and the log say the same. `bypassed`: what bypass
// plays instead (PLUG-36, PLUG-39 step 4).
std::string playing_words(const HostFilter&, const HostLayout& host, const HostSettings&,
                          bool bypassed);
// What plays with no filter loaded and no failed load, the consequence
// alone: "Audio passes unchanged.", "Audio passes at -20.0 dB, set by Gain
// and Mix.", "Bypass is on: audio passes unchanged." or "Inputs and outputs
// differ, so Convolver plays silence." The window's message says it under
// its "No filter loaded" heading; playing_words() puts "No filter." before it (DIAG-12).
std::string no_filter_words(const HostFilter&, const HostLayout& host, const HostSettings&,
                            bool bypassed);
// DIAG-2: what plays because of a failure, as a sentence: "The previous
// filter keeps playing.", "Convolver plays silence.", or with a dry signal
// (`dry`, dry_signal()) and Mix below 100%, what of it still plays. `host`
// null: not started yet, so Mix's share is not known. `bypassed`: what
// bypass plays instead, the input where there is a dry signal (PLUG-36,
// PLUG-39 step 4).
std::string failure_consequence(const HostFailure&, const HostLayout* host, const HostSettings&,
                                bool dry, bool bypassed);
// PLUG-39 step 4: what bypass plays, as HostProcessor bypasses a filter, as
// one sentence: "Bypass is on: the input plays unfiltered." with a dry
// signal (`dry`, dry_signal()), otherwise "Bypass is on: the outputs are
// silent."; before the host's layout is known (`host_known` false), "Bypass
// is on: no filter is applied." The log lines and the report share it.
std::string bypass_sentence(bool host_known, bool dry);
// DIAG-2: why saved plug-in state could not be read, for HostFilter::reject(),
// from decode_host_state()'s exception (NewerHostState gives its own fix).
Advice state_read_message(const std::exception&);
// DIAG-2: why a filter could not be prepared (memory, usually); `what` is an
// exception's problem (detail::advice_of()), or empty.
Advice preparation_message(const std::string& what);
// A failure's message, or, for a failure recorded without one because memory
// ran out (ROBUST-7), a message that says so.
const Advice& failure_message(const HostFailure&);
// PLUG-40 (jrp, 21 November 2026): a list refused because the host's
// settings were not known, once they are: "The host's settings are now known
// (48000 Hz, 2 in, 2 out): choose the configuration list again." The
// window's Fix says it; Status says it shorter ("settings now known (48000 Hz,
// 2 in, 2 out); choose the list again."), from the same known layout.
std::string settings_now_known(const HostLayout&);
// The failure's message as the window shows it with this known layout:
// failure_message(), with settings_now_known() in place of the advice to play
// once when the failure is HostFailureKind::settings_unknown and the layout
// is known now.
Advice shown_failure_message(const HostFailure&, const std::optional<HostLayout>&);
// DIAG-2: the most serious fault in `faults` as problem, cause and fix, with
// any others and when the status clears in its note; `held` as for
// HostFaultReport. Empty when there are none. For the window (host_report).
Advice fault_advice(const HostFaults&, bool held);
// After the host starts (activates or initializes) the instance: the rate,
// channels and block size, then what plays and why (the failure or the
// filter's notice in full), and the settings in use when the adapter has them
// (settings_words(); PLUG-10); with `bypassed`, what bypass plays.
std::string started_line(const HostFilter&, const HostLayout&, std::size_t max_frames,
                         const HostSettings* settings, bool bypassed);
// PLUG-9: the speakers a channel mask names, in plain words and channel
// order ("front left, front right"); empty when the mask does not give one
// known speaker per channel (as speaker_notice() compares them).
std::string speaker_names(std::uint32_t mask, std::size_t channels);
// PLUG-9: the host's program name where the platform gives it (empty
// otherwise), as the log's lines name it.
std::string host_program_name();
// PLUG-9, for Copy diagnostics: the last lines (at most `max_lines`) that
// this process wrote to the Convolver log for `format` (an adapter's tag,
// such as "Audio Unit #2"), with this process's session line, read from at
// most the last 64 KiB of the file. Empty when the file cannot be read.
// Control or UI thread; never from audio processing.
std::string host_log_recent(const std::string& format, std::size_t max_lines = 40);
} // namespace convolver
