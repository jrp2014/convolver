// SPDX-License-Identifier: GPL-2.0-or-later
// Embedded host state decoding, version 7 included. Accepted state must re-encode
// to the same bytes, or in version 7, whose writer packs samples and leaves out
// what earlier versions say, to bytes that do and are no longer; and decoding through a reader
// callback (PERF-53) must reach the same verdict and state without reading past the declared size.
#include "convolver/host.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <stdexcept>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const std::span<const std::byte> bytes(reinterpret_cast<const std::byte*>(data), size);
    std::vector<std::byte> again;
    bool accepted = false;
    try {
        const auto state = convolver::decode_host_state(bytes, convolver::newest_state_version);
        again = convolver::encode_host_state(state);
        if (again.size() != convolver::encoded_host_state_size(state) || again.size() > size)
            std::abort();
        if (state.bank || state.outputs || state.never_unfiltered) {
            const auto read = convolver::decode_host_state(again, convolver::newest_state_version);
            if (convolver::encode_host_state(read) != again)
                std::abort();
            // The names, read from the start alone, are the whole state's.
            const auto start = bytes.first(std::min(size, convolver::host_state_header_bytes));
            const auto header =
                convolver::decode_host_state_header(start, size, convolver::newest_state_version);
            if (state.bank && header.slots.size() != state.bank->slots.size())
                std::abort();
        } else if (again.size() != size || std::memcmp(again.data(), data, size) != 0)
            std::abort();
        accepted = true;
    } catch (const std::invalid_argument&) {
    } catch (const std::length_error&) {
    }
    std::size_t at = 0;
    const convolver::HostStateRead read = [&](std::span<std::byte> into) {
        if (into.size() > size - at)
            std::abort(); // Read past the size it was given.
        if (!into.empty())
            std::memcpy(into.data(), data + at, into.size());
        at += into.size();
    };
    bool streamed = false;
    try {
        const auto state =
            convolver::decode_host_state(size, read, convolver::newest_state_version);
        if (convolver::encode_host_state(state) != again)
            std::abort();
        streamed = true;
    } catch (const std::invalid_argument&) {
    } catch (const std::length_error&) {
    }
    if (streamed != accepted)
        std::abort();
    return 0;
}
