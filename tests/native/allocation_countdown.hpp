// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <new>
namespace convolver::test {
// Allocations allowed on this thread before the next one fails.
// A negative value permits unlimited allocations.
inline thread_local long allocations_left = -1;
inline void count_allocation() {
    if (allocations_left == 0)
        throw std::bad_alloc();
    if (allocations_left > 0)
        --allocations_left;
}
} // namespace convolver::test
