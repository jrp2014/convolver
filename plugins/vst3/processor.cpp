// SPDX-License-Identifier: GPL-2.0-or-later
#include "processor.hpp"
#include "advice.hpp"
#include "aligned_copy.hpp"
#include "bytes.hpp"
#include "chosen_file.hpp"
#include "convolver/io.hpp"
#include "convolver_sdk.hpp"
#include "editor.hpp"
#include "filter_set.hpp"
#include "host_log.hpp"
#include "host_report_text.hpp"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstattributes.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/vstpresetkeys.h"
#include "text.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace convolver::vst3 {
using namespace Steinberg;
using namespace Steinberg::Vst;
bool transfer(IBStream* stream, void* data, std::size_t size, bool writing) {
    if (!stream)
        return false;
    auto p = static_cast<char*>(data);
    while (size) {
        int32 count = 0;
        auto n = static_cast<int32>(size);
        auto status = writing ? stream->write(p, n, &count) : stream->read(p, n, &count);
        // A short count continues; a read that brings every byte left may
        // still report the end of the stream, but a write that reports an
        // error failed, however many bytes it counts (ROBUST-14).
        if (count <= 0 || count > n ||
            (status != kResultOk && (writing || std::cmp_not_equal(count, size))))
            return false;
        p += count;
        size -= static_cast<std::size_t>(count);
    }
    return true;
}
std::uint32_t wav_speakers(SpeakerArrangement arrangement) noexcept {
    constexpr SpeakerArrangement shared = (SpeakerArrangement(1) << 18) - 1;
    return arrangement & ~shared ? 0 : static_cast<std::uint32_t>(arrangement);
}
// DIAG-29: the size before the state is outside what Convolver writes (in
// the user's words, after "the saved project or preset could not be read: ").
constexpr auto impossible_length = "the size it records for its data is not one Convolver writes";
HostState read_state(IBStream* stream) {
    std::array<std::byte, 4> header{};
    if (!transfer(stream, header.data(), 4, false))
        throw detail::AdvisedError<std::invalid_argument>(detail::state_cut_short());
    const auto size = detail::read_le32(header);
    if (size > max_host_state_bytes || size < 12)
        throw std::invalid_argument(impossible_length);
    // PERF-53: decoded from the stream as it is read, so the filter is held
    // once, in the state returned, not also as the bytes it came from.
    return decode_host_state(size, [stream](std::span<std::byte> part) {
        if (!transfer(stream, part.data(), part.size(), false))
            throw detail::AdvisedError<std::invalid_argument>(detail::state_cut_short());
    });
}
HostStateHeader read_state_header(IBStream* stream) {
    std::array<std::byte, 4> length{};
    if (!transfer(stream, length.data(), 4, false))
        throw detail::AdvisedError<std::invalid_argument>(detail::state_cut_short());
    const std::size_t size = detail::read_le32(length);
    if (size > max_host_state_bytes || size < 12)
        throw std::invalid_argument(impossible_length);
    std::array<std::byte, host_state_header_bytes> start{};
    const auto taken = std::min(size, start.size());
    if (!transfer(stream, start.data(), taken, false))
        throw detail::AdvisedError<std::invalid_argument>(detail::state_cut_short());
    auto header = decode_host_state_header(std::span(start).first(taken), size);
    // The rest is read past, a block at a time, so that a state read ends
    // the stream where read_state() leaves it and a truncated one is
    // refused as there.
    std::array<std::byte, 16384> rest{};
    for (auto left = size - taken; left;) {
        const auto n = std::min(left, rest.size());
        if (!transfer(stream, rest.data(), n, false))
            throw detail::AdvisedError<std::invalid_argument>(detail::state_cut_short());
        left -= n;
    }
    return header;
}
bool write_state(IBStream* stream, const HostState& state) {
    return write_state(stream, view_of(state));
}
bool write_state(IBStream* stream, const HostStateView& state) {
    // PERF-53: written to the stream as it is encoded, so the filter is not
    // copied first. The length goes ahead of the first piece: the encoder
    // writes nothing until it has checked the state, so a state it refuses
    // leaves the stream untouched, as before.
    struct WriteFailed : std::exception {};
    bool started = false;
    try {
        encode_host_state(state, [&](std::span<const std::byte> part) {
            if (!started) {
                std::array<std::byte, 4> header{};
                detail::write_le32(header,
                                   static_cast<std::uint32_t>(encoded_host_state_size(state)));
                if (!transfer(stream, header.data(), 4, true))
                    throw WriteFailed{};
                started = true;
            }
            if (!transfer(stream, const_cast<std::byte*>(part.data()), part.size(), true))
                throw WriteFailed{};
        });
    } catch (const WriteFailed&) {
        return false;
    }
    return started;
}
// VST3-34: a normalized value that is not a number is the parameter's
// default, as the Audio Unit takes it (gain_mode_at(), latency_index()):
// std::clamp passes NaN through, and std::lround of NaN gives no index.
double gain_db(ParamValue v) noexcept {
    if (std::isnan(v))
        return 0;
    const double gain = min_gain_db + std::clamp(v, 0.0, 1.0) * (max_gain_db - min_gain_db);
    // Hosts that keep normalized values as float send 0.80645162f for 0 dB,
    // which is 7e-7 dB: that is 0 dB.
    return std::abs(gain) < 1e-5 ? 0.0 : gain;
}
ParamValue normalized_gain(double gain) noexcept {
    return (std::clamp(gain, min_gain_db, max_gain_db) - min_gain_db) / (max_gain_db - min_gain_db);
}
// A list parameter of n items maps item i to i / (n - 1), as the SDK's
// StringListParameter does; the nearest item is taken.
std::size_t latency_frames(ParamValue v) noexcept {
    if (std::isnan(v))
        return host_latencies[default_latency_index];
    const auto last = static_cast<double>(host_latencies.size() - 1);
    const auto i = static_cast<std::size_t>(std::lround(std::clamp(v, 0.0, 1.0) * last));
    return host_latencies[i];
}
ParamValue normalized_latency(std::size_t frames) noexcept {
    const auto at = std::ranges::find(host_latencies, frames);
    const auto i = at == host_latencies.end()
                       ? default_latency_index
                       : static_cast<std::size_t>(at - host_latencies.begin());
    return static_cast<ParamValue>(i) / static_cast<ParamValue>(host_latencies.size() - 1);
}
GainMode gain_mode(ParamValue v) noexcept {
    if (std::isnan(v))
        return GainMode::set;
    const auto last = static_cast<double>(gain_mode_count - 1);
    return static_cast<GainMode>(std::lround(std::clamp(v, 0.0, 1.0) * last));
}
ParamValue normalized_gain_mode(GainMode mode) noexcept {
    const auto i = std::min(static_cast<std::size_t>(mode), gain_mode_count - 1);
    return static_cast<ParamValue>(i) / static_cast<ParamValue>(gain_mode_count - 1);
}
std::uint32_t filter_slot(ParamValue v) noexcept {
    if (std::isnan(v))
        return 0;
    return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0, 1.0) * (max_bank_slots - 1)));
}
ParamValue normalized_slot(std::uint32_t slot) noexcept {
    return std::min<ParamValue>(slot, max_bank_slots - 1) / (max_bank_slots - 1);
}
double width(ParamValue v) noexcept {
    return std::isnan(v) ? 1 : std::clamp(v, 0.0, 1.0) * max_width;
}
ParamValue normalized_width(double width) noexcept {
    return std::isnan(width) ? 1 / max_width : std::clamp(width, 0.0, max_width) / max_width;
}
double gain_reduction_db(const HostFilter& filter, bool running,
                         const std::optional<HostLayout>& host, const HostSettings& settings,
                         bool bypassed) noexcept {
    if (!running || bypassed || !filter.plays_suiting())
        return 0;
    if (filter.blind()) // EDGE-4: the host's meter would tell the two apart.
        return 0;
    if (settings.mix <= 0 && dry_signal_rule(filter, host) == HostDrySignal::present)
        return 0;
    // Absent: the mode has no figure for this filter, which plays silence.
    // EDGE-4: with what a comparison takes off.
    const auto played = filter.levels(settings, host ? host->inputs : 1)[0].total_db();
    return played && *played < 0 ? *played : 0;
}
namespace {
std::string next_tag() {
    static std::atomic<unsigned> instances{0};
    return "VST3 #" + std::to_string(++instances);
}
} // namespace
Processor::Processor() : core_(max_bus_channels, next_tag()) {
    set_host_log_sdk(CONVOLVER_SDK_DESCRIPTION); // The Convolver log names the SDK (CI-6).
    setControllerClass(controller_id);
#ifdef __APPLE__
    files_ = &detail::audio_toolbox_files(); // As the Audio Unit reads them.
#else
    files_ = &detail::libsndfile_files(); // VST3-12: as the tools and LV2 read them.
#endif
}
Processor::~Processor() {
    detach_bridge(); // If the host did not terminate first.
}
// ROBUST-21: no exception (memory running out) leaves a call the host makes
// on the processor, as it would end the host: each such call that can throw
// returns kInternalError instead.
tresult PLUGIN_API Processor::initialize(FUnknown* context) try {
    auto result = AudioEffect::initialize(context);
    if (result == kResultOk) {
        addAudioInput(STR16("Input"), SpeakerArr::kStereo);
        addAudioOutput(STR16("Output"), SpeakerArr::kStereo);
        { // ROBUST-18: the buses' own layout, also after terminate().
            const Locked lock(*this);
            inputs_ = outputs_ = 2;
            input_arrangement_ = output_arrangement_ = SpeakerArr::kStereo;
        }
        if (!bridge_)
            try {
                bridge_ = std::make_shared<Bridge>(static_cast<ProcessorLink&>(*this));
                bridge_key_ = Bridges::add(bridge_);
            } catch (...) {
                bridge_.reset();
                return kOutOfMemory;
            }
    }
    return result;
} catch (...) {
    return kInternalError;
}
tresult PLUGIN_API Processor::terminate() try {
    // ROBUST-18: a host that terminates without deactivating first stops
    // here, so no processor outlives the buses terminate() removes.
    bool active = false;
    {
        const Locked lock(*this);
        active = core_.settling.active() || host();
    }
    if (active)
        setActive(false);
    detach_bridge();
    return AudioEffect::terminate();
} catch (...) {
    return kInternalError;
}
void Processor::detach_bridge() noexcept {
    // A controller's call in progress finishes first; later ones refuse.
    if (!bridge_)
        return;
    Bridges::remove(bridge_key_);
    bridge_->detach();
    bridge_.reset();
}
tresult PLUGIN_API Processor::setBusArrangements(SpeakerArrangement* in, int32 ni,
                                                 SpeakerArrangement* out, int32 no) try {
    const auto result = arrange(in, ni, out, no);
    if (result == kResultOk)
        signal_change(
            Bridge::Change::configuration); // Whether the filter has been checked may have changed.
    core_.write_log();
    return result;
} catch (...) {
    return kInternalError;
}
tresult Processor::arrange(SpeakerArrangement* in, int32 ni, SpeakerArrangement* out, int32 no) {
    const Locked lock(*this);
    // DIAG-1: say why. A layout Convolver cannot take is logged once per
    // instance: hosts offer layouts one after another until one is accepted,
    // and only the first declined offer is news. core_.lines.add() skips a repeated line.
    // DIAG-11: an offer Convolver declines is ordinary (REAPER offers every
    // instance 64 channels each way first), so its line says what was offered
    // and that another may follow, not that something failed.
    const auto refuse = [&](auto&& why) noexcept {
        core_.lines.add([&] { return "Refused the host's channel layout: " + why(); });
        return kResultFalse;
    };
    const auto decline = [&](auto&& offer) noexcept {
        // An offer, not a problem (false), so macOS's log keeps it out of its errors.
        if (!std::exchange(layout_refusal_logged_, true))
            core_.lines.add(
                [&] {
                    return offer() +
                           " Hosts often offer several layouts before one is taken; the next "
                           "\"Started at\" line gives the one in use. Only the first declined "
                           "layout is logged.";
                },
                false);
        return kResultFalse;
    };
    if (core_.settling.active()) {
        if (ni == 1 && no == 1 && in && out && *in == input_arrangement_ &&
            *out == output_arrangement_)
            return kResultOk; // A repeated offer changes no bus that process() can see.
        return refuse(
            [] { return std::string("the host changed it while the plug-in was active."); });
    }
    if (ni != 1 || no != 1 || !in || !out)
        return decline([&] {
            if (ni == 1 && no == 1) // Counts that fit, without their arrangements.
                return std::string("The host offered a layout without its speaker arrangements; "
                                   "Convolver needs both, so it declined.");
            return "The host offered " + std::to_string(ni) + " input and " + std::to_string(no) +
                   " output buses; Convolver takes one of each, so it declined.";
        });
    const auto inputs = SpeakerArr::getChannelCount(in[0]);
    const auto outputs = SpeakerArr::getChannelCount(out[0]);
    if (inputs < min_bus_channels || inputs > max_bus_channels || outputs < min_bus_channels ||
        outputs > max_bus_channels || (!identity::unequal_counts && inputs != outputs))
        return decline([&] {
            return "The host offered " + std::to_string(inputs) + " input and " +
                   std::to_string(outputs) + " output channels; Convolver takes " +
                   std::to_string(min_bus_channels) + " to " + std::to_string(max_bus_channels) +
                   " of each, so it declined." +
                   (inputs > max_bus_channels || outputs > max_bus_channels
                        ? " For a filter with more than " + std::to_string(max_bus_channels) +
                              " channels, use the command-line tool."
                        : "");
        });
    auto result = AudioEffect::setBusArrangements(in, ni, out, no);
    if (result == kResultOk) {
        inputs_ = inputs;
        outputs_ = outputs;
        input_arrangement_ = in[0];
        output_arrangement_ = out[0];
    }
    return result;
}
uint32 PLUGIN_API Processor::getTailSamples() {
    const auto published = tail_.load();
    std::uint64_t tail = published.frames;
    // The filter's own frames while inactive, in the host's samples (rounded
    // up) when its rate differs (jrp's review, 21 November 2026).
    const auto own = published.rate;
    const auto host_rate = host_rate_.load();
    if (own > 0 && host_rate > 0 && host_rate != own)
        tail = static_cast<std::uint64_t>(
            std::min(std::ceil(static_cast<double>(tail) * host_rate / own),
                     static_cast<double>(kInfiniteTail)));
    const auto latency = getLatencySamples();
    return tail >= kInfiniteTail - latency ? kInfiniteTail - 1
                                           : static_cast<uint32>(tail + latency);
}
void Processor::publish_timing() noexcept {
    const auto* const p = host();
    tail_.store(published_tail(p, core_.filter)); // PLUG-71: as the Audio Unit publishes it.
    idle_delay_.store(core_.filter_delay(report_filter_delay_.load()));
    active_latency_.store(p ? p->reported_latency_frames() : inactive);
}
HostSettings Processor::settings() const noexcept {
    return {.gain_db = gain_db_.load(),
            .mix = mix_.load(),
            .latency = latency_.load(),
            .gain_mode = gain_mode_.load(),
            .match_loudness = match_loudness_.load(),
            .width = width_.load(),
            .report_filter_delay = report_filter_delay_.load()};
}
tresult PLUGIN_API Processor::canProcessSampleSize(int32 size) {
    return size == kSample32 || size == kSample64 ? kResultOk : kResultFalse;
}
bool Processor::max_frames_refused(int32 frames) noexcept {
    if (const auto refuse = refusing_max_frames_for_tests; refuse && refuse())
        return true;
    return !host()->set_max_frames(static_cast<std::size_t>(frames));
}
tresult PLUGIN_API Processor::setupProcessing(ProcessSetup& setup) try {
    tresult result = kInvalidArgument;
    bool configured = false;
    {
        const Locked lock(*this);
        // DIAG-1: say why the host's settings were refused (core_.lines.add() skips a
        // repeat of the same line, as hosts retry).
        std::string why;
        // HOST-24: the SDK calls setupProcessing while disabled. Some
        // adapters supply the real rate after activation but before audio,
        // or grow the block limit between calls without stopping the stream.
        const bool active = core_.settling.active();
        const bool rate_changed = setup.sampleRate != processSetup.sampleRate;
        const bool resized = setup.maxSamplesPerBlock != processSetup.maxSamplesPerBlock;
        // VST3-9: a rate that is not a whole number of hertz (a pull-down
        // rate) is accepted; no filter suits it, so the plug-in plays
        // silence and says why, keeping its filter for a matching rate.
        if (!std::isfinite(setup.sampleRate) || setup.sampleRate < 1 ||
            setup.sampleRate > max_sample_rate)
            why = "the sample rate must be from 1 to " + std::to_string(max_sample_rate) + " Hz.";
        else if (setup.maxSamplesPerBlock < 1 ||
                 std::cmp_greater(setup.maxSamplesPerBlock, max_block_frames))
            why = "the largest block must be 1 to " + std::to_string(max_block_frames) + " frames.";
        else if (canProcessSampleSize(setup.symbolicSampleSize) != kResultOk)
            why = "samples must be 32-bit or 64-bit floating point.";
        else if (active && !rate_changed && resized && max_frames_refused(setup.maxSamplesPerBlock))
            // VST3-43: within a stream only the processor's callback limit
            // changes; one it cannot hold leaves the old limit in force.
            why = "while the plug-in is active, its largest block can change only to one the "
                  "processor playing can hold, at most " +
                  std::to_string(HostProcessor::max_block_samples) +
                  " samples a block in all, counting each channel of its wider side (inputs or "
                  "outputs). Blocks of up to " +
                  std::to_string(host()->max_frames()) + " samples stay in force.";
        if (!why.empty()) {
            core_.lines.add([&] {
                // Every digit the rate needs (VST3-9): 768000.4 Hz is not 768000 Hz.
                std::array<char, 32> rate{};
                const auto [end, error] =
                    std::to_chars(rate.data(), rate.data() + rate.size(), setup.sampleRate);
                return std::string("Refused the host's processing settings (") +
                       std::string(rate.data(), error == std::errc() ? end : rate.data()) +
                       " Hz, blocks of up to " + std::to_string(setup.maxSamplesPerBlock) +
                       " samples): " + why +
                       " The host may report the plug-in as unusable, or offer other settings.";
            });
        } else {
            result = AudioEffect::setupProcessing(setup);
            if (result == kResultOk) {
                configured = true;
                host_rate_.store(setup.sampleRate);
                if (active && rate_changed) {
                    // A new rate starts a new stream. Publish the prepared
                    // processor in one offer, as for a latency change.
                    observe_faults();
                    // End the old configuration, keeping its offer until
                    // the new processor is ready. Only a rate that played
                    // is remembered if the next start is just a probe.
                    core_.settling.stopped();
                    if (!start_configured())
                        result = kResultFalse;
                } else if (active) {
                    // A setup within a stream is a continuation whether
                    // or not the host repeats either start call.
                    auto expected = Stream::playing;
                    stream_.compare_exchange_strong(expected, Stream::continuing);
                }
            }
        }
    }
    core_.write_log();
    if (configured)
        signal_change(Bridge::Change::configuration); // Include a failed start at the new rate.
    return result;
} catch (...) {
    return kInternalError;
}
HostLayout Processor::layout() const {
    HostLayout host{0, static_cast<std::size_t>(inputs_), static_cast<std::size_t>(outputs_),
                    wav_speakers(input_arrangement_), wav_speakers(output_arrangement_)};
    set_host_rate(host, processSetup.sampleRate); // VST3-9: kept exactly, never truncated.
    return host;
}
// The host's configuration is known while the plug-in is active, and after a
// stop while the rate and buses are those of the last start that processed
// audio (HostSettling; PLUG-39 step 2, PLUG-84). setupProcessing is not
// binding on its own: JUCE-based hosts (pluginval among them) call it with
// placeholder values before restoring a project's state at another rate.
// Restored state is always kept and judged at each activation (the shared
// adapter contract's "state that arrives before the host is configured").
std::optional<HostLayout> Processor::known_layout() const {
    return core_.settling.known(layout());
}
tresult PLUGIN_API Processor::setActive(TBool state) try {
    const auto result = activate(state);
    core_.write_log();
    signal_change(Bridge::Change::configuration);
    return result;
} catch (...) {
    return kInternalError;
}
tresult Processor::activate(TBool state) {
    const Locked lock(*this);
    if (state && core_.settling.active())
        return kResultOk;  // Already prepared. Only deactivation releases it.
    observe_skipped(true); // ROBUST-16: all of them, at each start and stop.
    observe_faults();      // Before the processor that counted them goes.
    if (state) {
        if (!start_configured())
            return kResultFalse;
    } else {
        stream_.store(Stream::stopped);
        core_.stop(true); // No audio runs while inactive: every processor is freed.
        publish_timing();
    }
    return AudioEffect::setActive(state);
}
bool Processor::start_configured() {
    // Activation and a new rate have the same contract:
    // select the saved entry, keep a mismatch silent and publish timing.
    const bool started =
        core_.start(layout(), static_cast<std::size_t>(processSetup.maxSamplesPerBlock), settings(),
                    bypass_.load());
    if (!started)
        core_.stop(false);          // Never continue at a stale rate after a failed start.
    stream_.store(Stream::stopped); // The new processor has no history.
    publish_timing();
    return started;
}
bool Processor::observe_faults() noexcept {
    observe_skipped(false);
    const auto fresh = core_.observe_faults();
    // ROBUST-16: what the last refused call held, which the shared
    // explanation cannot know. DIAG-47: each record once, read whole
    // (refusal_sequence_), whether or not this observation counted its
    // refusal: every refused call is counted just before it is recorded, so
    // its record can come one observation after its fault line, which an
    // older record may then follow (its own comes next).
    constexpr auto relaxed = std::memory_order_relaxed;
    for (int attempt = 0; attempt < 8; ++attempt) {
        const auto sequence = refusal_sequence_.load(std::memory_order_acquire);
        if (sequence & 1U)
            continue; // Being written.
        const auto why = refusal_.load(relaxed);
        const auto frames = refused_frames_.load(relaxed), largest = refused_largest_.load(relaxed),
                   inputs = refused_inputs_.load(relaxed), outputs = refused_outputs_.load(relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (refusal_sequence_.load(relaxed) != sequence)
            continue; // Written meanwhile: read the newer record.
        if (sequence == refusal_explained_)
            break; // Explained already.
        refusal_explained_ = sequence;
        core_.lines.add_each([&] {
            return why == refused_channels
                       ? "The last call it refused had " + std::to_string(inputs) + " input and " +
                             std::to_string(outputs) + " output channels; the host had arranged " +
                             std::to_string(inputs_) + " and " + std::to_string(outputs_) + "."
                       : "The last call it refused had " + std::to_string(frames) +
                             " frames; the host had set up blocks of up to " +
                             std::to_string(largest) +
                             " (or the call had more than one input or output bus, or a sample "
                             "size Convolver cannot take).";
        });
        break;
    }
    return fresh.any();
}
void Processor::observe_skipped(bool now) noexcept {
    const auto due = skipped_.take(now);
    for (std::size_t kind = 0; kind < due.size(); ++kind) {
        const auto n = due[kind];
        if (!n)
            continue;
        // A note, not a problem, where the host may have meant it. A repeat
        // is logged too: the log counts them.
        core_.lines.add_each(
            [&]() -> std::string {
                if (kind == skipped_inactive)
                    return detail::not_running_line(n, false);
                if (kind == skipped_no_input)
                    return "The host gave Convolver no input audio for " + detail::blocks(n) +
                           " (its input bus was switched off or absent, or a channel had no "
                           "buffer), so the filter heard silence there. If the track should "
                           "have been heard, check its routing and Convolver's input pins in the "
                           "host.";
                return "The host gave Convolver nowhere to write its output for " +
                       detail::blocks(n) +
                       " (its output bus was switched off or absent, or a channel had no "
                       "buffer), so what Convolver played there did not reach the host.";
            },
            kind == skipped_inactive);
    }
}
bool Processor::chooses_files() const noexcept {
    return has_editor();
}
HostStatusLine Processor::status_locked() const {
    // DIAG-10: the latency that plays, as report_facts() gives it.
    return host_status(core_.filter, known_layout(), host_log_written(), shown_settings(),
                       shown_bypass_.load(), chooses_files(),
                       host() ? host()->latency_frames() : settings().latency);
}
void Processor::confirm_playing() {
    if (!core_.settling.playing()) // PLUG-27: the host plays the filter.
        return;
    // ROBUST-14 (the independent review): confirming can show a kept
    // filter's wait for settings that suit it (Mismatch), which comes before
    // Audio fault, so the processor's fault signal is held to match.
    core_.filter.confirm(host());
}
HostStatusLine Processor::status() {
    const Locked lock(*this);
    confirm_playing();
    return status_locked();
}
HostReportFacts Processor::report_facts() const {
    HostReportFacts facts;
    facts.format = core_.tag();
    facts.host = known_layout();
    facts.max_frames = host() ? static_cast<std::size_t>(processSetup.maxSamplesPerBlock) : 0;
    facts.running = host() != nullptr; // setActive(false) frees every processor.
    facts.settings = shown_settings();
    facts.latency_frames = host() ? host()->latency_frames() : facts.settings.latency;
    const auto tail = tail_.load();
    facts.tail_frames = tail.frames;
    facts.tail_rate = tail.rate;
    facts.bypassed = shown_bypass_.load();
    facts.log_written = host_log_written();
    facts.chooses_files = chooses_files();
    facts.turned_down_db = core_.turned_down_db();
#ifdef __APPLE__
    facts.file_reader = "macOS AudioToolbox";
#else
    facts.file_reader = sndfile_version(); // DIAG-30: with its version, as the Audio Unit's.
#endif
    return facts;
}
void Processor::signal_change(Bridge::Change change) noexcept {
    if (bridge_)
        bridge_->changed(change);
    if (!getPeer())
        return;
    sendMessageID(change == Bridge::Change::configuration ? lifecycle_message : changed_message);
}
void Processor::send_key(std::uint64_t connection) noexcept {
    if (!getPeer() || !bridge_ || connection == 0)
        return; // Unconnected, or no request to answer: the controller asks when it connects.
    auto message = owned(allocateMessage());
    if (!message)
        return;
    message->setMessageID(pair_message);
    if (auto* attributes = message->getAttributes()) {
        attributes->setInt("key", static_cast<int64>(bridge_key_));
        attributes->setInt("connection", static_cast<int64>(connection));
        sendMessage(message);
    }
}
tresult PLUGIN_API Processor::connect(IConnectionPoint* other) try {
    const auto result = AudioEffect::connect(other);
    if (result != kResultOk)
        return result;
    // A request that came before the connection is answered; and the
    // controller is asked to ask again, as the host may have dropped a later
    // one (an answer to an earlier connection is refused).
    if (const auto connection = pair_connection_.load())
        send_key(connection);
    sendMessageID(pair_ask_message);
    return result;
} catch (...) {
    return kInternalError;
}
tresult PLUGIN_API Processor::notify(IMessage* message) try {
    if (!message || !message->getMessageID() ||
        std::string_view(message->getMessageID()) != pair_request_message)
        return AudioEffect::notify(message);
    int64 connection = 0;
    auto* attributes = message->getAttributes();
    if (!attributes || attributes->getInt("connection", connection) != kResultOk || connection == 0)
        return kInvalidArgument;
    pair_connection_.store(static_cast<std::uint64_t>(connection));
    send_key(static_cast<std::uint64_t>(connection));
    return kResultOk;
} catch (...) {
    return kInternalError;
}
PairView Processor::view(std::uint64_t report_shown) {
    const Locked lock(*this);
    return view_locked(report_shown);
}
PairView Processor::view_locked(std::uint64_t report_shown) {
    confirm_playing();
    // PLUG-39 step 5: the report holds the Status line too. PERF-64: built
    // only when something in it may have changed since the one the
    // controller holds; an open window asks twice a second.
    auto facts = report_facts();
    const auto count = report_count_(core_.filter, facts);
    std::optional<HostReport> report;
    if (count != report_shown)
        report = host_report(core_.filter, facts);
    return {std::move(report), count,        core_.tag(), settings(),          shown_bypass_.load(),
            generation_,       shown_slot(), slot_moves_, getLatencySamples(), restored_at_.load()};
}
void Processor::chosen_latency(std::size_t frames) {
    {
        const Locked lock(*this);
        choose_timing(frames, report_filter_delay_.load());
    }
    core_.write_log();
}
void Processor::chosen_report_filter_delay(bool on) {
    {
        const Locked lock(*this);
        choose_timing(latency_.load(), on);
    }
    core_.write_log();
}
void Processor::chosen_match_loudness(bool on) {
    {
        const Locked lock(*this);
        choose_level(gain_mode_.load(), on);
    }
    core_.write_log();
}
void Processor::chosen_gain_mode(GainMode mode) {
    {
        const Locked lock(*this);
        choose_gain_mode(mode);
    }
    core_.write_log();
}
bool Processor::chosen_manual_gain(const TakenGain& taken) {
    {
        const Locked lock(*this);
        if (restored_at_.load() != taken.restored_at)
            return false;
        // Together: a block that plays Manual, and Match loudness as chosen,
        // plays this Gain, or the host's newer one.
        change_level([&]() noexcept {
            double earlier = taken.earlier_db;
            gain_db_.compare_exchange_strong(earlier,
                                             std::clamp(taken.gain_db, min_gain_db, max_gain_db));
            choose_level(GainMode::set, taken.match_loudness);
        });
    }
    core_.write_log();
    return true;
}
LoadAnswer Processor::load_chosen(const ChosenLoad& chosen) {
    LoadAnswer answer;
    answer.accepted = load_file(chosen, answer);
    core_.write_log();
    return answer;
}
OutputEdited Processor::edit_outputs(const OutputEdit& edit) {
    OutputEdited done;
    {
        const Locked lock(*this);
        const auto slot = shown_slot();
        done = core_.edit_outputs(edit);
        slot_moves_ += shown_slot() != slot ? 1U : 0U;
    }
    core_.write_log();
    return done;
}
Advice Processor::save_aligned_copy(const std::string& path) {
    const auto host = [this] {
        const Locked lock(*this);
        return known_layout();
    }();
    return convolver::save_aligned_copy(core_, host, path, *files_);
}
ComparisonAnswer Processor::edit_comparison(const ComparisonEdit& edit, double gain_db) {
    ComparisonAnswer answer;
    {
        const Locked lock(*this);
        observe_faults();
        const auto mode_before = gain_mode_.load();
        auto now = settings();
        now.gain_db = gain_db;
        auto done = core_.edit_comparison(edit, now, bypass_.load(), layout(), restart_with(),
                                          [this](std::unique_ptr<HostProcessor> built,
                                                 const HostInstance::Installed& accepted) noexcept {
                                              take(accepted);
                                              play_next(std::move(built));
                                          });
        answer.refused = std::move(done.refused);
        if (const auto& installed = done.installed) {
            settle(*installed, mode_before);
            answer.load.accepted = true;
            answer.load.settings = installed->change.settings;
            answer.load.slot = shown_slot();
        } else {
            publish_timing(); // As refused().
        }
    }
    core_.write_log();
    return answer;
}
std::optional<PairView> Processor::poll_window(std::uint64_t report_shown) {
    {
        const Locked lock(*this);
        // On an ordinary timer tick this is the single control-lock acquisition.
        // ROBUST-16: lines about skipped blocks are written too.
        if (!(core_.faults_due(true) && observe_faults()) && core_.lines.empty())
            return view_locked(report_shown);
    }
    core_.write_log(); // A processing fault or skipped blocks. The report says whether the log was
                       // written.
    return std::nullopt;
}
std::optional<HostMeters> Processor::meters() {
    const Locked lock(*this);
    return core_.meters();
}
void Processor::reset_meters() {
    const Locked lock(*this);
    core_.reset_meters();
}
std::optional<ResponseAnalysis::Answer> Processor::response() {
    const HostInstance::TryLocked lock(core_);
    if (!lock.owns())
        return std::nullopt; // A load is preparing a filter: the window keeps what it shows.
    return core_.response();
}
void Processor::stop_response() {
    core_.stop_response();
}
double Processor::gain_reduction_db() {
    // The host polls this from its own thread: a load preparing a filter
    // never holds it up, and the meter keeps the last value meanwhile.
    const HostInstance::TryLocked lock(core_);
    if (!lock.owns())
        return gain_reduction_.load();
    const auto db = vst3::gain_reduction_db(core_.filter, host() != nullptr, known_layout(),
                                            shown_settings(), shown_bypass_.load());
    gain_reduction_.store(db);
    return db;
}
AudioTrace Processor::audio_trace() const noexcept {
    // Braced initialisation reads in order: the count first (Trace).
    return {segments_.load(std::memory_order_acquire), bypass_trace_.read(), mix_trace_.read(),
            gain_trace_.read()};
}
void Processor::show_bypass(bool bypass) {
    shown_bypass_.store(bypass);
}
void Processor::show_mix(double mix) {
    shown_mix_.store(std::clamp(mix, 0.0, 1.0));
}
HostSettings Processor::shown_settings() const noexcept {
    auto shown = settings();
    shown.mix = shown_mix_.load();
    return shown;
}
void Processor::offer_name(const std::string& name, const std::string& identity) {
    // Offered to the filter, which shows it only while its filter plays
    // (HostFilter::offer_name()): a host sends a refused preset's controller
    // state too, and that names a filter that does not play. An identity this
    // version could not have written names none.
    if (name.empty() || name.size() > max_filter_name_bytes ||
        identity.size() > max_controller_identity_bytes)
        return;
    if (const auto filter_identity = parse_filter_identity_text(identity))
        try {
            const Locked lock(*this);
            core_.filter.offer_name(name, *filter_identity);
        } catch (...) { // Out of memory: the report names no file.
        }
}
void Processor::explain_faults() {
    bool queued = false;
    {
        const Locked lock(*this);
        const bool faulted = core_.faults_due(false) && observe_faults();
        queued = faulted || !core_.lines.empty(); // Skipped blocks too (ROBUST-16).
    }
    if (queued)
        core_.write_log();
}
// VST3-16: while active, the new Latency plays at once, before the
// controller asks the host to restart (kLatencyChanged): REAPER 7.85 reads
// getLatencySamples() inside that request and does not restart the
// component, so the latency must already be the one that plays. Built off
// the audio thread, as an activation builds it; process() switches to it at
// its next block, which starts empty, so the sound pauses briefly, as in the
// Audio Unit (apply_latency()).
void Processor::choose_timing(std::size_t frames, bool report) noexcept {
    // VST3-32 (pre-1.0 review of 0.19.21): the same Latency again, from a
    // restored state, retries one whose processor could not be built, as
    // the Audio Unit does; while nothing plays it, the next activation
    // builds it anyway.
    const bool same_latency = latency_.exchange(frames) == frames;
    const bool same_report = report_filter_delay_.exchange(report) == report;
    if (!host() || !core_.settling.last_start() || core_.keeps_timing(settings())) {
        if (!same_latency)
            core_.lines.add([&] { return "Latency set to " + std::to_string(frames) + " frames."; },
                            false);
        if (!same_report)
            core_.lines.add([&] { return report_filter_delay_line(core_.filter, report); }, false);
        publish_timing();
        return;
    }
    observe_faults(); // Before the processor that counted them goes.
    // PLUG-71: the same change in every format. process() plays the new
    // processor from its next block.
    core_.change_latency(
        static_cast<std::size_t>(processSetup.maxSamplesPerBlock), settings(), bypass_.load(),
        latency_preparation_for_tests,
        [this](std::unique_ptr<HostProcessor> next) noexcept { play_next(std::move(next)); });
}
void Processor::play_next(std::unique_ptr<HostProcessor> next) noexcept {
    core_.playing.offer(std::move(next));
    publish_timing(); // The new latency at once.
}
HostInstance::Restart Processor::restart_with() const noexcept {
    return {.max_frames = static_cast<std::size_t>(processSetup.maxSamplesPerBlock),
            .bypassed = bypass_.load(),
            .prepare = latency_preparation_for_tests,
            .settings = settings()};
}
void Processor::choose_gain_mode(GainMode mode) noexcept {
    choose_level(mode, match_loudness_.load());
}
void Processor::choose_level(GainMode mode, bool match) noexcept {
    const bool same_mode = gain_mode_.exchange(mode) == mode;
    const bool same_match = match_loudness_.exchange(match) == match;
    // Played from the next audio call, with the figures found when the
    // filter was accepted.
    if (!same_mode)
        core_.change_gain_mode(settings());
    else if (!same_match)
        core_.change_match_loudness(settings());
}
tresult PLUGIN_API Processor::setProcessing(TBool state) {
    // Hosts may call this on the audio thread or another one, even while
    // process() runs (ROBUST-18), so it only asks: process() resets the
    // processor it plays before its next block, as the Audio Unit does.
    if (!state)
        stream_.store(Stream::stopped);
    else if (stream_.load() != Stream::continuing)
        stream_.store(Stream::reset_pending);
    return kResultOk;
}
tresult PLUGIN_API Processor::setState(IBStream* stream) try {
    const auto result = load_state(stream);
    core_.write_log();
    signal_change();
    return result;
} catch (...) {
    return kInternalError;
}
namespace {
// Whether the host says the state is a project's (VST 3.6
// IStreamAttributes, optional): PresetAttributes::kStateType is exactly
// "Project". VST3-35: the one question asked of that text, so its UTF-16
// units are compared with the token's, not converted.
bool project_state(IBStream* stream) {
    FUnknownPtr<IStreamAttributes> attributes(stream);
    IAttributeList* list = attributes ? attributes->getAttributes() : nullptr;
    String128 text{};
    if (!list || list->getString(PresetAttributes::kStateType, text, sizeof text) != kResultTrue)
        return false;
    return is_token(text, StateType::kProject);
}
} // namespace
tresult Processor::load_state(IBStream* stream) {
    const Locked lock(*this);
    observe_faults(); // Explained under the filter that played; an accepted load clears them.
    try {
        // Only reading the state counts as unreadable: `next` is built from
        // what read_state() returns, with no move that a debug library's
        // allocation could fail in that catch (VST3-20).
        HostState next = [&] {
            try {
                return read_state(stream);
            } catch (const NewerHostState& e) {
                core_.filter.reject(HostFailureKind::state_newer, state_read_message(e));
                throw;
            } catch (const std::exception& e) {
                core_.filter.reject(HostFailureKind::state_unreadable, state_read_message(e));
                throw;
            }
        }();
        // VST3-4: restored state without settings (an older state, or a
        // preset from convolver-preset) restores the defaults.
        if (!next.settings)
            next.settings.emplace();
        HostRequest request;
        request.kind = project_state(stream) ? HostRequestKind::session : HostRequestKind::restore;
        install(std::move(next), request);
        restored_at_.store(Bridges::stamp()); // Under the control lock, as view() reads it.
        return kResultOk;
    } catch (...) {
        refused();
        return kResultFalse;
    }
}
HostInstance::Installed Processor::install(HostState next, const HostRequest& request,
                                           const HostInstance::LoudFile& loud) {
    // While active, a prepared replacement is published; inactive, the next
    // activation installs it. A file chosen in the window is refused for not
    // suiting the host only while the host plays audio through the plug-in
    // (PLUG-27); otherwise it is kept and checked at the next activation, as
    // a preset is. PLUG-84: restored state is always kept, silent while it
    // does not suit, and judged again at each activation
    // (HostSettling::check()).
    const auto now = layout();
    // PERF-72: settings that bring another Latency while a processor plays
    // are played by a processor built for it, so the filter is prepared
    // once; the settings are in place before process() can play it.
    const auto mode_before = gain_mode_.load();
    auto installed = core_.install(
        std::move(next), request, now, restart_with(),
        [this](std::unique_ptr<HostProcessor> built,
               const HostInstance::Installed& accepted) noexcept {
            take(accepted);
            play_next(std::move(built));
            if (const auto hook = offered_for_tests)
                hook();
        },
        loud);
    // Nothing from here on can throw: the request is accepted, and load()
    // has held the fault signal to match.
    settle(installed, mode_before);
    core_.log_accepted(installed, now, request.kind, settings(), bypass_.load());
    return installed;
}
void Processor::settle(const HostInstance::Installed& installed, GainMode mode_before) noexcept {
    publish_timing();
    const auto& change = installed.change;
    // VST3-26: the controller takes these settings and bypass.
    if (change.bypass || change.settings)
        ++generation_;
    ++slot_moves_;
    if (!installed.restarted) // Restarted: taken before the processor was offered.
        take(installed);
    if (const auto& saved = change.settings) {
        if (mode_before != saved->gain_mode)
            core_.lines.add(
                [&] {
                    return gain_mode_line(settings(), core_.filter.gains(),
                                          core_.filter.filter() != nullptr);
                },
                false);
        // Restarted: these play already, and nothing changes.
        choose_timing(saved->latency, saved->report_filter_delay);
    }
}
void Processor::take(const HostInstance::Installed& installed) noexcept {
    const auto& change = installed.change;
    if (change.bypass) {
        bypass_.store(*change.bypass);
        shown_bypass_.store(*change.bypass);
    }
    if (const auto& saved = change.settings) {
        change_level([&]() noexcept {
            gain_db_.store(saved->gain_db);
            gain_mode_.store(saved->gain_mode);
            match_loudness_.store(saved->match_loudness);
        });
        mix_.store(saved->mix);
        shown_mix_.store(saved->mix);
        width_.store(saved->width);
        if (installed.restarted) {
            latency_.store(saved->latency);
            report_filter_delay_.store(saved->report_filter_delay);
        }
    }
}
void Processor::refused() noexcept {
    core_.refuse(bypass_.load());
    publish_timing();
}
bool Processor::load_file(const ChosenLoad& chosen, LoadAnswer& answer) {
    const Locked lock(*this);
    observe_faults();
    // A refusal is recorded where it is found and answered below; a first
    // load that runs out of memory fails as a refusal does (ROBUST-7).
    const bool accepted = [&] {
        try {
            return install_chosen(chosen, answer);
        } catch (...) {
            return false;
        }
    }();
    if (!accepted) {
        if (!answer.nowhere)
            refused();
        return false;
    }
    return true;
}
bool Processor::install_chosen(const ChosenLoad& load, LoadAnswer& answer) {
    // PLUG-27: a file that does not suit the host is refused only while the
    // host plays audio through the plug-in. Otherwise its rate and channels
    // may be a placeholder (Audacity sets its window's copy up at 44.1 kHz
    // whatever the project's rate), so a single filter is read as it is and
    // kept, checked when the host starts the plug-in; a list is kept whole
    // and chooses its entry at each start (EDGE-1). PLUG-42: settled, with
    // nothing suiting
    // playing, a single filter that does not suit is kept as a preset would
    // be, not refused. PLUG-71: read as the Audio Unit reads it.
    const auto check = chosen_file_check(
        core_.filter, core_.settling.check(HostRequestKind::chosen_file), known_layout());
    // PLUG-26: a Convolver .vstpreset too. PLUG-53: a chosen .vstpreset's
    // filter file name, shown beside the preset's own name
    // (HostState::preset_name).
    // EDGE-19: or the filter after or before it in its folder.
    const bool step = load.how == FileLoad::next || load.how == FileLoad::previous;
    const auto from = step ? step_start(core_.filter, load.path) : StepStart{};
    if (step && !from.allowed) { // As the window's buttons say.
        answer.nowhere = true;
        return false;
    }
    auto chosen = step ? read_step(from, load.how == FileLoad::next, check, *files_)
                       : read_chosen_request(load.path, check, *files_);
    // A file refused as it is read again is recorded as that too.
    chosen.request.loaded_as(load.how);
    if (!chosen.state) {
        const auto& why = chosen.failure;
        if (step && why.message.empty()) {
            core_.filter.stepped(std::move(chosen.request));
            answer.nowhere = true;
            return false;
        }
        core_.filter.reject(why.kind, why.message, chosen.request, why.filter(), why.host);
        return false;
    }
    // PLUG-119: the Gain the window shows, with the mode that plays.
    const HostInstance::LoudFile loud{[this, &load] {
                                          auto now = settings();
                                          now.gain_db = load.gain_db;
                                          return now;
                                      },
                                      [this] { gain_mode_.store(GainMode::estimate); },
                                      bypass_.load()};
    const auto installed = install(std::move(*chosen.state), chosen.request, loud);
    answer.settings = installed.change.settings;
    answer.turned_down = installed.too_loud_db.has_value();
    answer.slot = shown_slot();
    return true;
}
Advice Processor::notice() {
    const Locked lock(*this);
    return core_.filter.notice();
}
std::optional<HostFailure> Processor::failure() {
    const Locked lock(*this);
    return core_.filter.failure();
}
// What getState() saves, taken with the lock held: the filter shared, not
// copied (PERF-26).
HostSnapshot Processor::saved_state() const {
    const auto now = settings();
    auto state = core_.filter.snapshot(now, layout().inputs);
    state.bypass = bypass_.load();
    state.settings = now; // Version 3, defaults included (PLUG-35).
    return state;
}
tresult PLUGIN_API Processor::getState(IBStream* stream) try {
    bool faulted = false, queued = false;
    tresult result = kResultFalse;
    std::optional<HostSnapshot> state;
    {
        const Locked lock(*this);
        // Hosts save often (autosave too): faults are explained here as well.
        faulted = observe_faults();
        queued = faulted || !core_.lines.empty(); // Skipped blocks too (ROBUST-16).
        try {
            state = saved_state();
            if (host())
                host()->collect();
        } catch (const std::exception& e) {
            core_.lines.add(
                [&] { return std::string("Cannot prepare the project data. ") + e.what(); });
        } catch (...) {
            core_.lines.add("Cannot prepare the project data.");
        }
    }
    // PERF-26 (jrp's review of 7bd024f): encoded and written outside the
    // lock, so a long filter's save does not hold up the controls or a
    // replacement; the snapshot keeps every part from one moment.
    if (saving_for_tests)
        saving_for_tests();
    try {
        if (state) {
            result = write_state(stream, state->view()) ? kResultOk : kResultFalse;
            if (result != kResultOk)
                core_.lines.add("The host did not accept the complete VST3 data stream.");
        }
    } catch (const std::exception& e) {
        core_.lines.add([&] { return std::string("Cannot encode the VST3 state. ") + e.what(); });
    } catch (...) {
        core_.lines.add("Cannot encode the VST3 state.");
    }
    if (result != kResultOk) // DIAG-1: the host may not say that saving failed.
        core_.lines.add(save_failure_message);
    if (queued || result != kResultOk)
        core_.write_log();
    if (faulted)
        signal_change();
    return result;
} catch (...) {
    return kInternalError;
}
template <class T>
bool Processor::segment(HostProcessor& host, ProcessData& d, int32 start, int32 count) noexcept {
    std::array<const T*, max_bus_channels> in{};
    std::array<T*, max_bus_channels> out{};
    // ROBUST-16: a bus with other channels than arranged is refused and
    // counted as a fault (refuse_block()).
    const auto wrong_channels = [&]() noexcept {
        refuse_block(&host, d, refused_channels);
        return false;
    };
    // ROBUST-18: no bus after terminate() (process() then holds no
    // processor either, so this is a second guard).
    const auto* const input_bus = getAudioInput(0);
    const auto* const output_bus = getAudioOutput(0);
    if (d.numInputs && d.inputs && input_bus && input_bus->isActive()) {
        auto& bus = d.inputs[0];
        if (bus.numChannels != inputs_)
            return wrong_channels();
        // Input silence flags are not trusted: a flagged buffer must hold
        // zeros, so reading it costs nothing, and a host that flags audio by
        // mistake (the SDK validator's tail test does) is not silenced (VST3-8).
        for (std::size_t c = 0; c < static_cast<std::size_t>(inputs_); ++c) {
            if constexpr (std::is_same_v<T, float>) {
                if (bus.channelBuffers32 && bus.channelBuffers32[c])
                    in[c] = bus.channelBuffers32[c] + start;
            } else {
                if (bus.channelBuffers64 && bus.channelBuffers64[c])
                    in[c] = bus.channelBuffers64[c] + start;
            }
        }
    }
    if (d.numOutputs && d.outputs && output_bus && output_bus->isActive()) {
        auto& bus = d.outputs[0];
        if (bus.numChannels != outputs_)
            return wrong_channels();
        for (std::size_t c = 0; c < static_cast<std::size_t>(outputs_); ++c) {
            if constexpr (std::is_same_v<T, float>) {
                if (bus.channelBuffers32 && bus.channelBuffers32[c])
                    out[c] = bus.channelBuffers32[c] + start;
            } else {
                if (bus.channelBuffers64 && bus.channelBuffers64[c])
                    out[c] = bus.channelBuffers64[c] + start;
            }
        }
    }
    const bool bypass = bypass_.load();
    host.set_bypass(bypass);
    // PLUG-119 and EDGE-14: these three as change_level() stored them; what
    // it is storing now plays from the next block.
    const auto changes = level_changes_.load();
    const auto mode = gain_mode_.load();
    const bool match = match_loudness_.load();
    const double gain = gain_db_.load();
    if (changes % 2 == 0 && level_changes_.load() == changes) {
        host.set_gain_mode(mode);
        host.set_match_loudness(match);
        host.set_gain_db(gain);
    }
    const double mix = mix_.load();
    host.set_mix(mix);
    host.set_width(width_.load());
    const bool processed = host.process(std::span(in).first(static_cast<std::size_t>(inputs_)),
                                        std::span(out).first(static_cast<std::size_t>(outputs_)),
                                        static_cast<std::size_t>(count));
    // DIAG-47: HostProcessor refused and counted the call itself, as when
    // the host shrank its largest block (setupProcessing() while active)
    // after process() checked the call; its figures are recorded here.
    if (!processed)
        record_refusal(d, d.numSamples, static_cast<int32>(host.max_frames()), refused_shape);
    if (processed) {
        constexpr auto relaxed = std::memory_order_relaxed;
        bypass_trace_.last_audio.store(bypass ? 1 : 0, relaxed);
        mix_trace_.last_audio.store(mix, relaxed);
        gain_trace_.last_audio.store(gain, relaxed);
        segments_.store(segments_.load(relaxed) + 1, std::memory_order_release);
    }
    silent_outputs_ &= host.silent_outputs(); // PERF-7: for mark_silence().
    return processed;
}
tresult PLUGIN_API Processor::process(ProcessData& d) {
    // EDGE-23: the call's time, from here to its end (HostMeters::processing);
    // only a real-time call with frames is timed, so no other reads the
    // clock (jrp's audit, 17 December 2026).
    const bool timed = d.numSamples > 0 && d.processMode == kRealtime;
    const auto began =
        timed ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    // VST3-16: the processor this call plays, which a new Latency may
    // replace on another thread meanwhile (choose_timing()). Held before
    // the call is checked, so that a refusal is counted as one while active
    // or not (ROBUST-16).
    const auto held = core_.playing.hold<0>(); // process() is its one reader.
    auto* host = held.get();
    if (d.numSamples < 0 || (host && std::cmp_greater(d.numSamples, host->max_frames())) ||
        d.numInputs < 0 || d.numInputs > 1 || d.numOutputs < 0 || d.numOutputs > 1)
        return refuse_block(host, d), signal_faults(host, d), kInvalidArgument;
    if (holding_for_tests)
        holding_for_tests();
    if (d.numSamples && (!host || canProcessSampleSize(d.symbolicSampleSize) != kResultOk))
        return refuse_block(host, d), signal_faults(host, d), kInvalidArgument;
    if (d.numSamples) {
        core_.settling.played();
        if (stream_.exchange(Stream::playing) == Stream::reset_pending)
            host->reset();
    }
    if (d.numOutputs && d.outputs)
        d.outputs[0].silenceFlags = 0; // Set again below once the output is known.
    silent_outputs_ = ~uint64(0);
    auto render = [&](int32 first, int32 count) {
        if (!count)
            return true;
        return d.symbolicSampleSize == kSample32 ? segment<float>(*host, d, first, count)
                                                 : segment<double>(*host, d, first, count);
    };
    int32 position = 0;
    // EDGE-4: a new processor starts at the slot the host last chose.
    if (host)
        core_.take_slot(*host);
    if (d.inputParameterChanges) {
        // VST3-4: Gain, Mix and Width take the last value of the block, as the
        // SDK's examples do; HostProcessor ramps each change over 1.33 ms.
        // Latency is not read here: the controller gives it to the processor.
        const auto queues = d.inputParameterChanges->getParameterCount();
        // Bypass and Filter Slot are followed point by point, so each reads its
        // queues again, in host order, within the range that holds them.
        struct Points {
            ParamID id;
            int32 queue, last = -1, point = -1, offset = 0;
            ParamValue value = 0;
        };
        std::array<Points, 2> followed{Points{bypass_id, std::max<int32>(0, queues)},
                                       Points{slot_id, std::max<int32>(0, queues)}};
        for (int32 i = 0; i < queues; ++i) {
            auto* queue = d.inputParameterChanges->getParameterData(i);
            if (!queue)
                continue;
            const auto id = queue->getParameterId();
            for (auto& p : followed)
                if (id == p.id) {
                    p.queue = std::min(p.queue, i);
                    p.last = i;
                }
            if (id != gain_id && id != mix_id && id != width_id)
                continue;
            int32 offset = 0;
            ParamValue value = 0;
            const auto points = queue->getPointCount();
            if (points <= 0 || queue->getPoint(points - 1, offset, value) != kResultOk ||
                !std::isfinite(value))
                continue;
            if (id == gain_id) {
                const double gain = gain_db(value);
                gain_trace_.receive(gain);
                gain_db_.store(gain);
            } else if (id == width_id) {
                width_.store(width(value));
            } else {
                mix_trace_.receive(std::clamp(value, 0.0, 1.0));
                mix_.store(std::clamp(value, 0.0, 1.0));
                shown_mix_.store(std::clamp(value, 0.0, 1.0));
            }
        }
        // The next point of `p`; false after its last.
        const auto next = [&](Points& p) {
            for (; p.queue <= p.last; ++p.queue, p.point = -1) {
                auto* queue = d.inputParameterChanges->getParameterData(p.queue);
                if (!queue || queue->getParameterId() != p.id)
                    continue;
                while (++p.point < queue->getPointCount())
                    if (queue->getPoint(p.point, p.offset, p.value) == kResultOk &&
                        std::isfinite(p.value))
                        return true;
            }
            return false;
        };
        // Gain and Mix apply from the first sample even if bypass came first.
        auto &bypasses = followed[0], &slots = followed[1];
        bool bypass = next(bypasses), slot = next(slots);
        while (bypass || slot) {
            const bool bypasses_now = bypass && (!slot || bypasses.offset <= slots.offset);
            auto& p = bypasses_now ? bypasses : slots;
            const auto chosen = filter_slot(p.value);
            // The slot that plays, sent again, changes nothing.
            if (bypasses_now || (host && chosen != host->chosen_slot())) {
                const auto offset = std::clamp(p.offset, position, d.numSamples);
                if (!render(position, offset - position))
                    return signal_faults(host, d), kInvalidArgument;
                position = offset;
            }
            if (bypasses_now) {
                bypass_trace_.receive(p.value);
                bypass_.store(p.value >= .5);
                shown_bypass_.store(p.value >= .5);
                bypass = next(bypasses);
            } else {
                if (host)
                    core_.host_slot(*host, chosen);
                else
                    core_.ask_slot(chosen);
                slot = next(slots);
            }
        }
    }
    const bool rendered = render(position, d.numSamples - position);
    if (rendered) {
        mark_silence(d);
        if (d.numSamples) // ROBUST-16: a refused call is counted as a fault instead.
            count_missing_buffers(d);
    }
    signal_faults(host, d);
    // EDGE-23: a call that played audio in real time; an offline render
    // (kOffline, or kPrefetch, which renders ahead of playback) runs at the
    // host's own speed, so it is noted, not timed.
    if (rendered && d.numSamples) {
        if (!timed)
            host->offline_call();
        else
            host->count_time(std::chrono::steady_clock::now() - began,
                             static_cast<std::size_t>(d.numSamples));
    }
    return rendered ? kResultOk : kInvalidArgument;
}
void Processor::refuse_block(HostProcessor* host, const ProcessData& d, Refusal why) noexcept {
    if (!host) { // Not running (inactive or failed start): not a fault, a skipped block.
        skipped_.count(skipped_inactive);
        return;
    }
    // Counted first, as HostProcessor counts the calls it refuses itself, so
    // a record is never logged before its fault line.
    host->refuse_call();
    record_refusal(d, d.numSamples, static_cast<int32>(host->max_frames()), why);
}
void Processor::record_refusal(const ProcessData& d, int32 frames, int32 largest,
                               Refusal why) noexcept {
    // A sequence lock with one writer: odd while the figures change.
    constexpr auto relaxed = std::memory_order_relaxed;
    const auto sequence = refusal_sequence_.load(relaxed);
    refusal_sequence_.store(sequence + 1, relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    refusal_.store(why, relaxed);
    refused_frames_.store(frames, relaxed);
    refused_largest_.store(largest, relaxed);
    refused_inputs_.store(d.numInputs > 0 && d.inputs ? d.inputs[0].numChannels : 0, relaxed);
    refused_outputs_.store(d.numOutputs > 0 && d.outputs ? d.outputs[0].numChannels : 0, relaxed);
    refusal_sequence_.store(sequence + 2, std::memory_order_release);
}
void Processor::count_missing_buffers(const ProcessData& d) noexcept {
    // Whether bus 0 of `buses` is active and has a buffer for each of its
    // first `channels` channels (fewer if the bus has fewer: segment()
    // refuses those calls and counts them).
    const auto present = [&](int32 count, const AudioBusBuffers* buses, const AudioBus* bus,
                             int channels) noexcept {
        if (!count || !buses || !bus || !bus->isActive())
            return false;
        const auto& b = buses[0];
        const auto n = std::min(channels, static_cast<int>(b.numChannels));
        for (int c = 0; c < n; ++c)
            if (d.symbolicSampleSize == kSample32 ? !b.channelBuffers32 || !b.channelBuffers32[c]
                                                  : !b.channelBuffers64 || !b.channelBuffers64[c])
                return false;
        return true;
    };
    if (!present(d.numInputs, d.inputs, getAudioInput(0), inputs_))
        skipped_.count(skipped_no_input);
    if (!present(d.numOutputs, d.outputs, getAudioOutput(0), outputs_))
        skipped_.count(skipped_no_output);
}
// VST3-10: flag each output channel that this call left all zero, so a host
// can skip work downstream. Input flags are never copied: a filter's tail and
// the latency outlast silent input, so an output is flagged only once it has
// drained. Bypass and a muted filter keep running the convolution, so the
// history stays current while the flags are set.
void Processor::mark_silence(ProcessData& d) noexcept {
    if (!d.numOutputs || !d.outputs)
        return;
    auto& bus = d.outputs[0];
    const auto* const output_bus = getAudioOutput(0); // None after terminate().
    if (!d.numSamples || bus.numChannels != outputs_ || !output_bus || !output_bus->isActive())
        return;
    // PERF-7: each segment's processor noted the outputs it wrote only
    // zeros to (silent_outputs_), so no sample is read again here.
    for (int c = 0; c < outputs_ && c < 64; ++c) {
        const bool present = d.symbolicSampleSize == kSample32
                                 ? bus.channelBuffers32 && bus.channelBuffers32[c]
                                 : bus.channelBuffers64 && bus.channelBuffers64[c];
        if (present && ((silent_outputs_ >> c) & 1))
            bus.silenceFlags |= uint64(1) << c;
    }
}
// DIAG-1: a new processing fault shows at once in hosts that pass output
// parameter changes on, without logging or allocating here: Status becomes
// Fault, and the controller asks the control side to explain.
void Processor::signal_faults(HostProcessor* host, ProcessData& d) noexcept {
    if (!host || !d.outputParameterChanges || !host->fault_to_signal())
        return;
    int32 index = 0, point = 0;
    if (auto* queue = d.outputParameterChanges->addParameterData(status_id, index);
        queue && queue->addPoint(0, normalized_status(HostStatus::fault), point) == kResultOk)
        host->fault_signalled();
}
} // namespace convolver::vst3
