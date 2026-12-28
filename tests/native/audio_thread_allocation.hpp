// SPDX-License-Identifier: GPL-2.0-or-later
// Include in one translation unit of a test executable. Allocating on the
// audio thread, or freeing a non-null pointer there, fails the test.
//
// ThreadSanitizer's runtime defines operator new itself, so a program built
// with it cannot replace it: there the audio thread's allocations go
// unchecked, and the ThreadSanitizer build checks races only (CI-108's
// overnight soak). Every other build checks both.
#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <new>
#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define CONVOLVER_ALLOCATION_TSAN 1
#endif
#endif
#if defined(__SANITIZE_THREAD__)
#define CONVOLVER_ALLOCATION_TSAN 1
#endif
thread_local bool audio_thread = false;
// Allocations of `watched_bytes` or more made since that was set, not freed yet.
inline std::atomic<std::size_t> watched_bytes{0};
inline std::array<std::atomic<void*>, 64> watched{};
inline std::size_t watched_now() {
    std::size_t n = 0;
    for (const auto& p : watched)
        n += p.load() ? 1U : 0U;
    return n;
}
#ifndef CONVOLVER_ALLOCATION_TSAN
void* operator new(std::size_t n) {
    if (audio_thread)
        std::abort();
    auto* const p = std::malloc(n ? n : 1);
    if (!p)
        throw std::bad_alloc();
    if (const auto least = watched_bytes.load(); least && n >= least)
        for (auto& place : watched)
            if (void* none = nullptr; place.compare_exchange_strong(none, p))
                break;
    return p;
}
// GCC warns that free() here mismatches the operator new above once this
// delete is inlined; both use malloc's heap, so the pair matches.
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
void operator delete(void* p) noexcept {
    if (audio_thread && p)
        std::abort();
    if (p && watched_bytes.load())
        for (auto& place : watched)
            if (void* same = p; place.compare_exchange_strong(same, nullptr))
                break;
    std::free(p);
}
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic pop
#endif
#include "replaced_allocation.hpp"
#endif
