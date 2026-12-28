// SPDX-License-Identifier: GPL-2.0-or-later
// Port numbers and status values of the LV2 plug-ins, shared by the adapter
// and its tests. generate_ttl.py writes the same numbers into convolver.ttl;
// lv2.adapter checks that the two agree.
#pragma once
#include "convolver/host.hpp"
#include <cstddef>
#include <cstdint>

namespace convolver::lv2 {
// Every layout has the three control ports first, then its audio inputs
// (symbols in_1 ... in_N), then its audio outputs (out_1 ... out_M), then the
// two atom ports for patch messages (symbols control and notify), then the
// settings ports (LV2-7: gain, mix and latency_frames; PLUG-10: gain_mode),
// then PLUG-10's meter outputs (output_peak and overs), then EDGE-4's
// filter_slot, then match_loudness (EDGE-14), width (EDGE-26) and
// report_filter_delay (EDGE-13), each added last so that the earlier ports keep
// their numbers.
inline constexpr std::uint32_t enabled_port = 0; // lv2:enabled: 1 processes, 0 bypasses.
inline constexpr std::uint32_t latency_port = 1; // Output: the reported latency in frames.
inline constexpr std::uint32_t status_port = 2;  // Output: one of the Status values.
inline constexpr std::uint32_t first_audio_port = 3;
// Input atom sequence: patch:Set and patch:Get for the filter parameter.
constexpr std::uint32_t control_port(std::size_t inputs, std::size_t outputs) {
    return first_audio_port + static_cast<std::uint32_t>(inputs + outputs);
}
// Output atom sequence: patch:Set naming the filter file that plays.
constexpr std::uint32_t notify_port(std::size_t inputs, std::size_t outputs) {
    return control_port(inputs, outputs) + 1;
}
// LV2-7, PLUG-10's settings (docs/develop/plugin-contract.md#settings), as
// control inputs. Gain in decibels (min_gain_db to max_gain_db, default 0).
constexpr std::uint32_t gain_port(std::size_t inputs, std::size_t outputs) {
    return notify_port(inputs, outputs) + 1;
}
// Mix in percent (0 to 100, default 100).
constexpr std::uint32_t mix_port(std::size_t inputs, std::size_t outputs) {
    return notify_port(inputs, outputs) + 2;
}
// Latency in frames, one of host_latencies (default 0); other values count as
// the nearest of them. A change while active builds a new processor on the
// worker thread, and the latency port reports it once it plays.
constexpr std::uint32_t latency_frames_port(std::size_t inputs, std::size_t outputs) {
    return notify_port(inputs, outputs) + 3;
}
// PLUG-10: the Gain mode, a GainMode (0 Manual, 1 Estimated, 2 Clip-safe;
// default 0); other values count as the nearest. Every figure comes with the
// filter when it loads (PLUG-87), so a change plays at once, ramping like a
// Gain change.
constexpr std::uint32_t gain_mode_port(std::size_t inputs, std::size_t outputs) {
    return notify_port(inputs, outputs) + 4;
}
// PLUG-10 (jrp, 11 December 2026): the meters, as control outputs written at
// every run(). The loudest output's level now in dBFS, a peak meter that
// falls by output_meter_fall_db a second (HostProcessor::output_level()),
// within meter_floor_db to meter_ceiling_db; meter_floor_db for silence.
constexpr std::uint32_t output_peak_port(std::size_t inputs, std::size_t outputs) {
    return notify_port(inputs, outputs) + 5;
}
inline constexpr float meter_floor_db = -100, meter_ceiling_db = 24;
// The samples over full scale on every output since the filter or the
// Latency changed or the host started the plug-in (HostProcessor::
// output_overs()), at most most_overs.
constexpr std::uint32_t overs_port(std::size_t inputs, std::size_t outputs) {
    return notify_port(inputs, outputs) + 6;
}
inline constexpr float most_overs = 1e9f;
// EDGE-4 (jrp, 13 and 26 December 2026): which filter of a saved bank plays: 1 to 8
// for slots A to H, or 0, the default, "As saved", for the one the state says.
// The port holds a value and not a change, so while it names a slot that slot
// plays, whatever was saved; read at the start of each run(). An unconnected
// port is as 0.
constexpr std::uint32_t filter_slot_port(std::size_t inputs, std::size_t outputs) {
    return overs_port(inputs, outputs) + 1;
}
// jrp, 28 December 2026: HostSettings::match_loudness, on above 0; its width in
// percent (0 to 200, default 100); and its report_filter_delay, on above 0, which
// the latency port then includes, by a new processor as for a new Latency. An
// unconnected port is as its default.
constexpr std::uint32_t match_loudness_port(std::size_t inputs, std::size_t outputs) {
    return filter_slot_port(inputs, outputs) + 1;
}
constexpr std::uint32_t width_port(std::size_t inputs, std::size_t outputs) {
    return filter_slot_port(inputs, outputs) + 2;
}
constexpr std::uint32_t report_filter_delay_port(std::size_t inputs, std::size_t outputs) {
    return filter_slot_port(inputs, outputs) + 3;
}
constexpr std::uint32_t port_count(std::size_t inputs, std::size_t outputs) {
    return report_filter_delay_port(inputs, outputs) + 1;
}
// Size the atom ports ask for (rsz:minimumSize): a patch message with the
// longest path the plug-in accepts.
inline constexpr std::uint32_t atom_buffer_bytes = 8192;

// What the status port shows. Loading: a filter file is being loaded.
// Audio fault (DIAG-1, named so by DIAG-28): the audio met a problem while playing (HostFaults),
// until a filter is loaded again or the host activates the plug-in again; the log explains.
// Mismatch (LV2-12): a kept filter waits, silent, for a session with its rate and channels.
// Hosts and sessions may know the numbers, so a new value goes at the end.
enum class Status : int {
    running = 0,
    no_filter = 1,
    load_failed = 2,
    loading = 3,
    fault = 4,
    mismatch = 5
};

// The port's value for a shared status (host_status_value()): Active,
// Waiting for host, Silent and Bypassed are all "running", as the port has no
// others.
// Loading is the port's own, set while a chosen file is outstanding.
constexpr Status port_status(convolver::HostStatus s) noexcept {
    switch (s) {
    case convolver::HostStatus::no_filter:
        return Status::no_filter;
    case convolver::HostStatus::load_failed:
        return Status::load_failed;
    case convolver::HostStatus::mismatch:
        return Status::mismatch;
    case convolver::HostStatus::fault:
        return Status::fault;
    case convolver::HostStatus::active:
    // DIAG-40: the port has no value for it; the log and the
    // status text say why the outputs are silent.
    case convolver::HostStatus::silent:
    case convolver::HostStatus::unchecked:
    case convolver::HostStatus::bypassed:
        return Status::running;
    }
    return Status::running;
}
// The filter parameter (<base>filter, an atom:Path, patch:writable) and the
// longest path it takes, in bytes without the terminating NUL. Longer paths
// are refused with "load failed".
inline constexpr const char* filter_suffix = "filter";
inline constexpr std::size_t max_path_bytes = 4096;

// Callback capacity when the host gives no bufsz:maxBlockLength; longer
// run() calls are processed in pieces of at most this many frames.
inline constexpr std::uint32_t default_max_block = 4096;
inline constexpr std::uint32_t largest_max_block = 65536;

// For the tests only, never advertised in convolver.ttl: extension_data() with
// this URI gives the PLUG-8 failure record, which hosts see only as the status
// port and the log message. Not a stable interface; it may change any time.
inline constexpr const char* test_failure_uri = "urn:convolver:lv2-test:failure";
struct TestFailureAccess {
    // Calls `receive` with the instance's failure record (null if none) under
    // the control lock. Passes a C++ object, so the caller must be built with
    // the same compiler and standard library (the tests are).
    void (*read)(void* instance, void* context, void (*receive)(void*, const HostFailure*));
};
// Also for the tests only: pauses inside the worker, at the points where a
// newer request can overtake a load (docs/archive/plans/2026-10-21-plugin-formats.md
// #lv2-adapter-design). work() calls `pause(context, point)` under the control
// lock, so the caller must not make control calls until it returns (except
// at the two points below that say otherwise).
inline constexpr const char* test_worker_uri = "urn:convolver:lv2-test:worker";
enum class WorkerPoint : int {
    prepared = 1, // The new filter is prepared; the final generation check is next.
    checked = 2,  // The final check passed; publication is next.
    read = 3,     // The file was read (or failed to read); nothing is recorded yet.
    // Not a pause (PLUG-21): deactivate() found the control lock held (work()
    // in progress) and is about to wait for it. Called without the lock; the
    // hook must return at once.
    deactivate_waits = 4,
    // LV2-7: a processor with a new Latency is built; offering it to run()
    // is next.
    latency_built = 5,
    // Not a pause (PERF-26): save() has taken what it saves and released the
    // control lock; encoding it is next. Called without the lock, so the
    // hook may restore state, as another host thread could.
    saving = 7,
};
struct TestWorkerAccess {
    // Sets or (with null) clears the pause hook, under the control lock.
    // deactivate() reads it without the lock (deactivate_waits), so set it
    // before the instance is used and leave it.
    void (*set_pause)(void* instance, void* context, void (*pause)(void*, WorkerPoint));
};
} // namespace convolver::lv2
