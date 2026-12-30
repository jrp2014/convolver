// SPDX-License-Identifier: GPL-2.0-or-later
// For a test that replaces `operator new(std::size_t)` and
// `operator delete(void*)` to watch or fail allocations: the array, sized and
// nothrow forms, each forwarding to those two. Include it in one file of the test,
// after defining them. With only some forms replaced, the runtime's own
// delete can free what the test's new allocated, which AddressSanitizer
// reports as alloc-dealloc-mismatch (CI-30: GCC's library calls the sized
// forms, and its std::stable_partition the nothrow new, which calls the test's
// own only without AddressSanitizer). The aligned forms (std::align_val_t) stay
// the runtime's, which pairs its own aligned new and delete, unless the test
// replaces them too (engine_tests.cpp).
#pragma once
#include <cstddef>
#include <new>

void* operator new[](std::size_t n) {
    return ::operator new(n);
}
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
    try {
        return ::operator new(n);
    } catch (...) {
        return nullptr;
    }
}
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept {
    return ::operator new(n, std::nothrow);
}
// GCC warns that these deletes mismatch their pointers' operator new once
// inlined; each forwards to the test's own pair, so they match.
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
void operator delete[](void* p) noexcept {
    ::operator delete(p);
}
void operator delete(void* p, std::size_t) noexcept {
    ::operator delete(p);
}
void operator delete[](void* p, std::size_t) noexcept {
    ::operator delete(p);
}
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic pop
#endif
