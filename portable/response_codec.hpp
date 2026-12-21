// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2 step 7: a FilterResponse as bytes, for a window that reads it as
// data (the Audio Unit's response property, a Core Foundation value as
// QA1684 asks of private properties). Internal between a plug-in and its own
// window, which always ship together: not a stable format.
#pragma once
#include "response.hpp"
#include "response_worker.hpp"
#include <optional>
#include <string>
#include <string_view>

namespace convolver {
// Every field of the response, the decay times' evidence included, so the
// window's text matches the command line's.
// With it, the identity of the filter it is for, so a window that reads
// the state and then the response can tell when the filter changed between.
std::string encode_response(const FilterResponse&, std::uint64_t identity = 0);
// The response encode_response() wrote, and its filter's identity in
// `identity` when given; nothing for any other bytes: a truncated or longer
// text, another encoding, or counts or values a response cannot hold.
std::optional<FilterResponse> decode_response(std::string_view bytes,
                                              std::uint64_t* identity = nullptr);
// An answer's state, the identity of its filter and why it failed, without
// the response, which a window reads apart only when the identity is new.
std::string encode_response_state(const ResponseAnalysis::Answer&);
std::optional<ResponseAnalysis::Answer> decode_response_state(std::string_view bytes);
} // namespace convolver
