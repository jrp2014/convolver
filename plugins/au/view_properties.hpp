// SPDX-License-Identifier: GPL-2.0-or-later
// AU-6: the custom properties between the Audio Unit and its own window,
// in a header of their own so the window's Objective-C++ code does not need
// the AudioUnitSDK. Apple's range for private properties starts at 64000.
// Internal between the window and the unit, which always ship together: not
// a stable interface, so not in plugins/identities.json.
#pragma once
#include "convolver/host.hpp"
#include <AudioToolbox/AudioToolbox.h>
#include <optional>

namespace convolver::au {
// Read-only, global. A CFDataRef holding encode_report() (portable/
// host_report_codec.hpp; PLUG-39 step 5), which the caller releases (QA1684) and
// reads with decode_report(). The unit signals a property change whenever
// the status may have changed.
inline constexpr AudioUnitPropertyID report_property = 64000;
// Read-only, global. A CFStringRef the caller releases: diagnostics_text(),
// the report and this instance's recent Convolver log lines, for Copy
// diagnostics. Reads the log file.
inline constexpr AudioUnitPropertyID diagnostics_property = 64001;
// Read and write, global. A CFStringRef: setting it loads that filter file (a
// .cfg, a configuration list or a sound file) for the unit's rate and
// channels, as convolver-preset reads it, and the saved state then holds the
// filter, not the path. The result shows in the report; setting it returns
// an error if the file was not loaded. Reading it gives the path of the
// file loaded in this session, empty if the filter came from saved state.
// The caller releases what it reads.
inline constexpr AudioUnitPropertyID load_property = 64002;
// Read-only, global. A CFNumberRef (a 64-bit integer) the caller releases,
// as the other properties are Core Foundation values for a host that runs
// the unit in another process (QA1684). It changes whenever
// report_property's report may have changed (PERF-64, HostReportCount), so
// the window, which
// reads twice a second, gets, sends and decodes the report only then.
// Reading it does what reading the report does first: explains new faults,
// reads a waiting list again and confirms a filter the host renders.
inline constexpr AudioUnitPropertyID report_count_property = 64003;
// PLUG-10: read-only, global. A CFDataRef the caller releases, holding
// encode_meters() (portable/host_report_codec.hpp): the playing processor's output
// meters, read with decode_meters(); empty while no processor plays (the
// host has not started the unit). Reading it returns an error while a load
// or a Latency change holds the unit, which the window waits out.
inline constexpr AudioUnitPropertyID meters_property = 64004;
// PLUG-10: write-only, global. A UInt32 of any value: Clear Peaks, which
// starts the meters' peaks and counts afresh. Returns an error while a load
// or a Latency change holds the unit (an accepted load resets them anyway).
inline constexpr AudioUnitPropertyID reset_meters_property = 64005;
// EDGE-2 step 7: read-only, global. A CFDataRef the caller releases, holding
// encode_response_state() (portable/response_codec.hpp): whether the
// playing filter's response is ready, being analysed or failed, and the
// filter's identity, and the same of the filter compared with it. Reading it asks for the analysis:
// the window reads it only while it shows Response. Returns an error while a load or a Latency
// change holds the unit, which the window waits out.
inline constexpr AudioUnitPropertyID response_state_property = 64006;
// EDGE-2 step 7: read-only, global. A CFDataRef the caller releases, holding
// encode_response() of the playing filter's response once it is ready; an
// error before. The window reads it only when the state names a new identity.
inline constexpr AudioUnitPropertyID response_property = 64007;
// EDGE-2 step 7: write-only, global. A UInt32 of any value: the window
// stopped showing Response or closed, so the analysis in progress stops.
inline constexpr AudioUnitPropertyID stop_response_property = 64008;
// PLUG-119: write-only, global. load_property for the window's Reload: the
// same file read again, which never changes Gain mode, as a
// file chosen anew can when it is far too loud (HostInstance::LoudFile).
// Listeners are told of load_property.
inline constexpr AudioUnitPropertyID reload_property = 64009;
// EDGE-20: write-only, global. A CFDataRef holding encode_output_edit()
// (portable/output_settings.hpp): what the user did to the outputs in the
// window. The result shows in the report. An error when it was refused, as
// output_edit_error() says before it is sent, or because the project could no
// longer be saved. Waits while a load prepares a filter, so a mute is never lost.
inline constexpr AudioUnitPropertyID edit_outputs_property = 64010;
// EDGE-4: write-only, global. A CFDataRef holding encode_comparison_edit()
// (portable/comparison_edit.hpp): what the user did to the filters compared.
// The result shows in the report, which says beforehand what would be refused.
inline constexpr AudioUnitPropertyID edit_comparison_property = 64011;
// EDGE-4: write-only, global. load_property for a file to compare with the
// filter that plays, which plays on (HostRequest::beside).
inline constexpr AudioUnitPropertyID compare_property = 64012;
// EDGE-20: global. Writing a CFStringRef, the path (UTF-8) of a new .cfg,
// saves an aligned copy of the one that plays there (save_aligned_copy()); an
// empty one only asks whether it could be. An error when it was refused, and
// reading it then gives why, as a CFStringRef with a line for each part of the
// Advice: problem, cause, fix.
inline constexpr AudioUnitPropertyID save_aligned_copy_property = 64013;
// EDGE-4: write-only, global. reload_property for Auto-Reload, which keeps the
// version that plays to compare with (HostRequest::followed).
inline constexpr AudioUnitPropertyID follow_property = 64014;
// EDGE-4: response_property of the filter compared with the playing one.
inline constexpr AudioUnitPropertyID other_response_property = 64015;
// EDGE-19: write-only, global. load_property for the filter after, and before,
// the one that plays in its folder (FileLoad::next and previous), with an
// empty path, or for the first or last of the folder given.
inline constexpr AudioUnitPropertyID next_property = 64016;
inline constexpr AudioUnitPropertyID previous_property = 64017;
// Which of these loads a file for `how`, and the other way round.
inline constexpr AudioUnitPropertyID loading_property(FileLoad how) noexcept {
    return how == FileLoad::beside     ? compare_property
           : how == FileLoad::reload   ? reload_property
           : how == FileLoad::follow   ? follow_property
           : how == FileLoad::next     ? next_property
           : how == FileLoad::previous ? previous_property
                                       : load_property;
}
inline constexpr std::optional<FileLoad> loads_file(AudioUnitPropertyID id) noexcept {
    for (const auto how : {FileLoad::chosen, FileLoad::beside, FileLoad::reload, FileLoad::follow,
                           FileLoad::next, FileLoad::previous})
        if (loading_property(how) == id)
            return how;
    return std::nullopt;
}
// EDGE-14: write-only, global. A ManualLevel: Gain mode Manual with this Gain
// and Match loudness, which the next render plays together, so no render plays
// one without the other. Listeners hear of the three parameters.
inline constexpr AudioUnitPropertyID manual_level_property = 64018;
struct ManualLevel {
    Float64 gain_db = 0;
    UInt32 match_loudness = 0;
};
} // namespace convolver::au
