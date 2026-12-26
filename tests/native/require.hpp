// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdexcept>
#include <string>
namespace convolver::test {
// A successful check with a literal message must not allocate.
inline void require(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}
inline void require(bool condition, const std::string& message) {
    if (!condition)
        throw std::runtime_error(message);
}
// Keep the failure on success outside the catch for the operation under test.
template <class F> std::string rejects(F f, const std::string& what) {
    try {
        f();
    } catch (const std::exception& e) {
        return e.what();
    }
    throw std::runtime_error("accepted: " + what);
}
} // namespace convolver::test
