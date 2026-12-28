// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2 step 7: a FilterResponse as bytes, for a window that reads it as
// data (the Audio Unit's response property, a Core Foundation value as
// QA1684 asks of private properties). Internal between a plug-in and its own
// window, which always ship together: not a stable format.
#pragma once
#include "response.hpp"
#include "response_worker.hpp"
#include <functional>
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
// An answer's state, the identity of its filter and why it failed, and the
// same of the filter compared with it (EDGE-4), without the responses, which
// a window reads apart only when an identity is new.
std::string encode_response_state(const ResponseAnalysis::Answer&);
std::optional<ResponseAnalysis::Answer> decode_response_state(std::string_view bytes);
// What a window that reads them as data shows now: `state` as
// encode_response_state() wrote it, with each response taken from `kept`, the
// last answer, when that holds it for either filter, and otherwise from
// read(), which returns encode_response()'s bytes for the playing filter or
// the other (empty: not to be had now). `kept` itself when `state` does not
// read, or the playing filter's response is not to be had. May throw
// std::bad_alloc.
ResponseAnalysis::Answer read_answer(const ResponseAnalysis::Answer& kept, std::string_view state,
                                     const std::function<std::string(bool other)>& read);
} // namespace convolver
