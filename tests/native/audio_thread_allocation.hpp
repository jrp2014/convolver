// SPDX-License-Identifier: GPL-2.0-or-later
// Include in one translation unit of a test executable. Allocating on the
// audio thread, or freeing a non-null pointer there, fails the test.
//
// ThreadSanitizer's runtime defines operator new itself, so a program built
// with it cannot replace it: there the audio thread's allocations go
// unchecked, and the ThreadSanitizer build checks races only (CI-108's
// overnight soak). Every other build checks both.
#pragma once
#include <cstdlib>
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
#ifndef CONVOLVER_ALLOCATION_TSAN
void* operator new(std::size_t n) {
    if (audio_thread)
        std::abort();
    if (auto p = std::malloc(n ? n : 1))
        return p;
    throw std::bad_alloc();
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
    std::free(p);
}
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic pop
#endif
#include "replaced_allocation.hpp"
#endif
