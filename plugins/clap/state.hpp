// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "bytes.hpp"
#include "vst3_controller_state.hpp"
#include <clap/stream.h>
#include <stdexcept>

namespace convolver::clap_adapter {
// CLAP streams may perform short transfers. CNVS is required, CVCS is advisory.
inline void write_all(const clap_ostream_t* stream, std::span<const std::byte> bytes) {
    while (!bytes.empty()) {
        auto n = stream->write(stream, bytes.data(), bytes.size());
        if (n <= 0 || std::cmp_greater(n, bytes.size()))
            throw std::runtime_error("CLAP state write");
        bytes = bytes.subspan(static_cast<size_t>(n));
    }
}
inline void save_state(const clap_ostream_t* stream, const HostSnapshot& snapshot,
                       const vst3::ControllerState& name) {
    const auto view = snapshot.view();
    std::array<std::byte, 4> prefix{};
    const auto size = encoded_host_state_size(view);
    if (size > max_host_state_bytes)
        throw std::length_error("CLAP state size");
    detail::write_le32(prefix, static_cast<uint32_t>(size));
    write_all(stream, prefix);
    encode_host_state(view, [&](auto part) { write_all(stream, part); });
    auto suffix = vst3::encode_controller_state(name);
    write_all(stream, std::as_bytes(std::span(suffix)));
}
inline size_t read_some(const clap_istream_t* stream, std::span<std::byte> bytes) {
    auto n = stream->read(stream, bytes.data(), bytes.size());
    if (n < 0 || std::cmp_greater(n, bytes.size()))
        throw std::runtime_error("CLAP state read");
    return static_cast<size_t>(n);
}
// Only the optional suffix may fail without invalidating the saved filter.
inline vst3::ControllerState read_name(const clap_istream_t* stream) noexcept try {
    std::array<char, 4097> suffix{};
    auto rest = std::as_writable_bytes(std::span<char>(suffix));
    while (!rest.empty()) {
        auto n = read_some(stream, rest);
        if (!n)
            return vst3::decode_controller_state({suffix.data(), suffix.size() - rest.size()});
        rest = rest.subspan(n);
    }
    return {}; // Oversized name data.
} catch (...) {
    return {};
}
inline HostState read_state(const clap_istream_t* stream, vst3::ControllerState& name) {
    auto read = [&](std::span<std::byte> bytes) {
        while (!bytes.empty()) {
            auto n = read_some(stream, bytes);
            if (!n)
                throw std::runtime_error("Truncated CLAP state");
            bytes = bytes.subspan(n);
        }
    };
    std::array<std::byte, 4> prefix{};
    read(prefix);
    auto size = detail::read_le32(prefix);
    if (size > max_host_state_bytes)
        throw std::length_error("CLAP state size");
    auto result = decode_host_state(size, read);
    name = read_name(stream);
    return result;
}
} // namespace convolver::clap_adapter
