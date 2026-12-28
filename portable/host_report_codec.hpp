// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "host_report.hpp"
#include <optional>
#include <string>
#include <string_view>

// The Audio Unit's transport: a window's report and output meters
// (host_report.hpp) as bytes, and back. Internal to the unit and its window,
// which always ship together: not a stable format.
namespace convolver {
// PLUG-39 step 5: the report as bytes, for the Audio Unit's report
// property, which the unit's window reads as data (VST3's controller and
// window share the processor's HostReport in the process, link.hpp), and
// the report back from those bytes: every field of HostReport, typed, encoded
// once, so a window never parses text lines back (a negative
// sample rate, which host_report() never gives, is sent as 0). decode_report()
// gives nothing for bytes it cannot read whole (another encoding version,
// cut short, an out-of-range status or anything left over); it may throw
// std::bad_alloc.
std::string encode_report(const HostReport&);
std::optional<HostReport> decode_report(std::string_view bytes);

// PLUG-10: the output meters as bytes, for the Audio Unit's meters property,
// which its window reads as data, and back: decode_meters() gives nothing for
// bytes it cannot read whole (another encoding version, cut short, more
// outputs than max_channel_count, a magnitude that is negative or not
// finite, or anything left over); it may throw std::bad_alloc.
std::string encode_meters(const HostMeters&);
std::optional<HostMeters> decode_meters(std::string_view bytes);
} // namespace convolver
