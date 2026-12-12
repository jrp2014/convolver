// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <new>

namespace convolver::detail {
// A process-wide object that is built on first use and never destroyed
// (ROBUST-21): a host's thread that still logs, loads or frees a filter
// while the process exits, after static destruction has begun, finds it
// whole. Declare it `static` inside a function: Immortal is trivially
// destructible, so nothing runs at exit or unload. Hold only what owns no
// memory (a lock, fixed-size figures), or what unloading may leak.
template <class T> class Immortal {
  public:
    Immortal() {
        ::new (static_cast<void*>(storage_)) T;
    }
    Immortal(const Immortal&) = delete;
    Immortal& operator=(const Immortal&) = delete;
    T& get() noexcept {
        return *std::launder(reinterpret_cast<T*>(storage_));
    }

  private:
    alignas(T) std::byte storage_[sizeof(T)];
};
} // namespace convolver::detail
