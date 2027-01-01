// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "advice.hpp"
#include "convolver/host.hpp"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// DIAG-1: the Convolver log, where plug-ins without a host log interface (VST3,
// Audio Unit) write what they load and start with, and why a filter was refused
// or why they play silence, in full, so that a user can send the file with a
// report (docs/use/plugin-status.md#the-convolver-log). Control thread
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
// What ran, for support: Convolver's version and the processor it was built
// for (DIAG-50: "64-bit x86"), the FFT backend and its version, the CPU
// kernels, the plug-in SDK it was built with (when the adapter has said), the
// process ID, the host program and the file this code was loaded from (in a
// plug-in, its own library).
std::string execution_line();
#ifdef __linux__
namespace detail {
// DIAG-50: the file a module was loaded from, given the name dladdr gives
// it and an address inside it. glibc's name may not be absolute: the
// program's own, or a library's opened by a relative path, which the
// working folder may since have left. Then the file the kernel maps at
// that address is used. Empty when neither is known.
std::string module_file(const char* name, std::uintptr_t address);
} // namespace detail
#endif
// The format SDK the adapter was built with, such as "VST3 SDK
// 3.8.1_build_84 (SDK commit 3cdf9ca5d1f5)" (CONVOLVER_SDK_DESCRIPTION from the
// build, CI-6), for execution_line(). Call it before the first host_log();
// `description` must live as long as the process (a string literal).
void set_host_log_sdk(const char* description) noexcept;
// The lines every adapter logs, so that the log reads the same for each
// format. After an accepted load: what was loaded and, for a saved failed
// load, why it plays silence, numbered with the request ("Request 3: "), so
// that a sequence of loads can be followed. `host`: the configuration it was
// checked against, if one is known yet, whose inputs the filter ignores are
// then named (PLUG-23).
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
// EDGE-4: which slot plays, the one compared with it and why that would be
// silent, what is matched, and each slot's own offset and delay; empty for a
// filter alone that its slot says nothing of. For the log and the report.
std::string comparison_words(const HostFilter&);
// EDGE-4: whether the host may switch the filters compared, or why not; and what
// its Filter Slot last did, or why it could not (HostFilter::refused_slot()).
std::string host_switching_words(const HostFilter&, const HostLayout&);
std::string slot_line(const HostFilter&);
// PERF-16: " Preparing it took 41.3 ms (checks 0.3 ms, gain figures 15.0 ms,
// building the playback 26.0 ms)." from HostFilter::load_times(), for the
// line after an accepted load (accepted_line() ends with it); empty before
// any load. Reading the file or state before the load is not in it.
std::string load_time_sentence(const HostFilter&);
// How load_time_sentence() starts, so that a line can be compared without it
// (HostLines leaves out a problem repeated but for its request number and
// this time).
inline constexpr std::string_view load_time_start = " Preparing it took ";
// EDGE-4: "plays in 1.4 s", beside the name of a filter loaded during playback
// that is not heard yet (HostMeters::waiting); empty once it is, and for a wait
// of a tenth of a second or less.
std::string plays_in_words(const std::optional<std::size_t>& waiting, int sample_rate);
// EDGE-4: after an accepted load during playback, when the filter is heard
// (HostProcessor::waiting_frames()), as plays_in_words() counts it; empty when
// it is at once.
std::string waits_line(const std::optional<std::size_t>& waiting, int sample_rate);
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
// PLUG-10: what Gain and Mix make of the input that passes while no filter is
// loaded, with equal input and output counts (otherwise there is silence).
// `level` is the output's level against the input, such as "-20.0 dB", empty
// when the sound is `unchanged`.
struct UnfilteredSound {
    bool unchanged = false;
    std::string level;
};
UnfilteredSound unfiltered_sound(const HostSettings&);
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
// DIAG-34: for a kept configuration list that no entry of suits the host,
// what its entries are for, so a message names every choice and not only
// the entry it suggests: for a rate failure each rate, in ascending order;
// for a channel failure each count of inputs and outputs, in list order,
// of the entries at the host's rate (all of them before the host is known).
// Empty unless `failure` is the kept list's own (HostFilter::failure()).
struct ListChoices {
    std::vector<int> rates;
    std::vector<std::pair<std::size_t, std::size_t>> counts;
};
ListChoices list_choices(const HostFilter&, const HostFailure&,
                         const std::optional<HostLayout>& host);
// "a", "a or b", "a, b or c".
std::string either(const std::vector<std::string>&);
// PLUG-10: the settings in words, such as "gain 0 dB, mix 100% wet, latency
// 256 frames". Without a dry signal (`dry`, dry_signal_rule()) it says the
// mix does not apply, and why. The gain is gain_words() for `gains`.
std::string settings_words(const HostSettings&, HostDrySignal dry,
                           const FilterGains* gains = nullptr);
// The same for what `filter` plays under `host`, with a Width other than 100%
// and Report filter delay when they are chosen, and what keeps either from
// doing anything (EDGE-26, EDGE-13).
std::string settings_words(const HostSettings&, const HostFilter&,
                           const std::optional<HostLayout>& host);
// EDGE-26: why Width does nothing to what plays, as "the filter needs two
// inputs and two outputs"; empty where it acts, or once a filter is loaded may.
std::string no_width_reason(const HostFilter&, const std::optional<HostLayout>& host);
// PLUG-10: the gain that plays: "gain -6 dB" in Manual mode, "gain -12.3 dB
// (Estimated)" in the others, "gain -27.9 dB (0 dB, and -27.9 dB from Match
// loudness)" where that adds to it (EDGE-14), with the filter's figure from `gains`, and what
// plays when that figure is unavailable. Without `gains`, the mode alone
// ("gain by Estimated").
std::string gain_words(const HostSettings&, const FilterGains* gains);
// PLUG-10: logged when the Gain mode changes: the new mode and the gain it
// plays for the filter (`has_filter`).
std::string gain_mode_line(const HostSettings&, const FilterGains&, bool has_filter);
// EDGE-14: the same for Match loudness turned on or off.
std::string match_loudness_line(const HostSettings&, const FilterGains&, bool has_filter);
// PLUG-64: a new Gain mode, the same in every format: the line
// gain_mode_line() gives for `chosen`, and whether it reports a problem (the
// mode has no figure for the filter, so it plays silence). Every figure was
// found when the filter was accepted (PLUG-87), so nothing is computed here.
// Never throws: out of memory for the line leaves it empty. Each adapter
// keeps its own status and host notifications around it.
struct GainModeChange {
    std::string line;
    bool problem = false;
};
GainModeChange change_gain_mode(const HostFilter&, const HostSettings& chosen) noexcept;
// PLUG-71: a new Latency while a processor plays, the same in every format.
// After `prepare` (the adapter's test hook, which may throw; null for none),
// builds the processor for `host` with `chosen`, whose latency is the new
// one, as an activation builds it (HostFilter::start()), and hands it to
// `offer`, which must not fail, so that what plays, the latency the host
// reads and the status change together (ROBUST-8). If it cannot be built,
// `playing`, the processor playing, goes on as it was. Then the line to
// log, and whether it reports a problem (the Latency could not be applied).
// Never throws: out of memory for the line leaves it empty. Each adapter
// keeps its own scheduling, fault reports, status and host notifications
// around it. `offer` is any callable taking the processor, declared
// noexcept; it is passed by address, so passing it cannot throw (a
// std::function might allocate).
// EDGE-13: Report filter delay chosen while it plays is the same change, as
// the delay the host is told and the dry signal's go with the Latency.
struct LatencyChange {
    bool changed = false;
    std::string line;
    bool problem = false;
};
using ProcessorOffer = void (*)(const void* offer, std::unique_ptr<HostProcessor>) noexcept;
// What a processor keeps from its start to its end: its Latency and the
// filter's own delay it reports.
struct HostTiming {
    std::size_t latency = 0, filter_delay = 0;
    bool operator==(const HostTiming&) const = default;
};
HostTiming timing_of(const HostProcessor&) noexcept;
// The line for a timing that changed while a processor played: by
// change_latency(), or by a filter or settings that brought it (PERF-72,
// HostInstance::install()).
std::string latency_changed_line(const HostTiming& before, const HostTiming& after);
// EDGE-13: why a filter's delay is not reported, as "it is not the same at
// every frequency"; empty for one that is.
std::string no_filter_delay_reason(const FilterDelay&);
// The line for Report filter delay chosen where nothing had to start again.
std::string report_filter_delay_line(const HostFilter&, bool on);
LatencyChange change_latency(HostFilter&, const HostLayout& host, std::size_t max_frames,
                             const HostSettings& chosen, bool bypassed,
                             const HostProcessor& playing, void (*prepare)(), ProcessorOffer,
                             const void* offer) noexcept;
template <class Offer>
LatencyChange change_latency(HostFilter& filter, const HostLayout& host, std::size_t max_frames,
                             const HostSettings& chosen, bool bypassed,
                             const HostProcessor& playing, void (*prepare)(),
                             const Offer& offer) noexcept {
    static_assert(std::is_nothrow_invocable_v<const Offer&, std::unique_ptr<HostProcessor>>,
                  "handing the processor over must not fail (ROBUST-8)");
    return change_latency(
        filter, host, max_frames, chosen, bypassed, playing, prepare,
        [](const void* o, std::unique_ptr<HostProcessor> next) noexcept {
            (*static_cast<const Offer*>(o))(std::move(next));
        },
        &offer);
}
// PLUG-50: under the window's Gain row in Estimated and Clip-safe, what the
// gain box (gain_played()) cannot say: that each filter plays at its own
// figure while none is loaded, or that this one has no figure (silence).
// Empty otherwise.
std::string gain_note(const HostSettings&, const FilterGains&, bool has_filter);
// DIAG-39: the window's message for a Gain mode with no gain for the
// filter (applied_gain_db() absent), which plays the filtered sound as
// silence: why, and what to do. Empty when the mode has a gain.
detail::Advice gain_silence(const HostSettings&, const FilterGains&);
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
// filter keeps playing." or "Convolver plays silence.". `host` null: not
// started yet. `bypassed`: what bypass plays instead, the input where there
// is a dry signal (`dry`, dry_signal(); PLUG-36, PLUG-39 step 4).
std::string failure_consequence(const HostFailure&, const HostLayout* host, bool dry,
                                bool bypassed);
// PLUG-39 step 4: what bypass plays, as HostProcessor bypasses a filter, as
// one sentence: "Bypass is on: the input plays unfiltered." with a dry
// signal (`dry`, dry_signal()), otherwise "Bypass is on: the outputs are
// silent."; before the host's layout is known (`host_known` false), "Bypass
// is on: no filter is applied." The log lines and the report share it.
std::string bypass_sentence(bool host_known, bool dry);
// DIAG-2: why saved plug-in state could not be read, for HostFilter::reject(),
// from decode_host_state()'s exception (NewerHostState gives its own fix).
Advice state_read_message(const std::exception&);
// Keep the exception's cause, fix and note separate from the short headline.
Advice preparation_message(Advice why);
// A failure's message, or, for a failure recorded without one because memory
// ran out (ROBUST-7), a message that says so.
const Advice& failure_message(const HostFailure&);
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
// PLUG-102: the same names, one for each output in order; empty when the
// mask does not name every output.
std::vector<std::string> speaker_name_list(std::uint32_t mask, std::size_t channels);
// PLUG-9: the host's program name where the platform gives it (empty
// otherwise), as the log's lines name it.
std::string host_program_name();
// PLUG-9, for Copy diagnostics: the last lines (at most `max_lines`) that
// this process wrote to the Convolver log for `format` (an adapter's tag,
// such as "Audio Unit #2"), with this process's session line and (DIAG-34)
// the lines its windows share, tagged "Editor" (Recent Filters), read from at
// most the last 64 KiB of the file. An unreadable file returns an explanation.
// Control or UI thread; never from audio processing.
std::string host_log_recent(const std::string& format, std::size_t max_lines = 40);
} // namespace convolver
