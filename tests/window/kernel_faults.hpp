// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112: the kernel's answers about a started window program that cannot
// be had to order (a wait that is interrupted or refused, a program the
// host has already collected when its handle is asked for). A test program
// that includes this, in one of its sources only, has its own waitid() and
// syscall() standing before the C library's for everything linked into it,
// the plug-in's side included, and they give the answer a case asks for.
#pragma once
#include <array>
#include <atomic>
#include <cerrno>
#include <climits>
#include <cstdarg>
#include <dlfcn.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

namespace faults {
std::atomic<int> waitid_error{0}; // What waitid() fails with,
std::atomic<int> waitid_calls{0}; // for this many calls more.
std::atomic<int> handle_error{0}; // What the next pidfd_open fails with.
std::atomic<int> waits{0};        // How many times waitid() was called.
void wait_fails(int error, int calls = INT_MAX) {
    waitid_error = error;
    waitid_calls = calls;
}
} // namespace faults

extern "C" {
// NOLINTBEGIN(cert-dcl37-c,cert-dcl51-cpp,bugprone-reserved-identifier,cppcoreguidelines-pro-type-vararg,cppcoreguidelines-pro-bounds-array-to-pointer-decay,cppcoreguidelines-pro-type-reinterpret-cast)
// A call with fewer arguments than six passes on what happens to be in the
// rest, which the kernel does not read; the address sanitizer is kept from
// checking those reads.
__attribute__((no_sanitize("address"))) long syscall(long number, ...) noexcept {
    static const auto real = reinterpret_cast<long (*)(long, ...)>(::dlsym(RTLD_NEXT, "syscall"));
    std::array<long, 6> given{};
    va_list list;
    va_start(list, number);
    for (long& one : given)
        one = va_arg(list, long);
    va_end(list);
    if (number == SYS_pidfd_open)
        if (const int error = faults::handle_error.exchange(0)) {
            errno = error;
            return -1;
        }
    return real(number, given[0], given[1], given[2], given[3], given[4], given[5]);
}
int waitid(idtype_t type, id_t id, siginfo_t* info, int options) {
    ++faults::waits;
    if (faults::waitid_calls.load() > 0 && faults::waitid_calls.fetch_sub(1) > 0) {
        errno = faults::waitid_error;
        return -1;
    }
    return static_cast<int>(::syscall(SYS_waitid, type, id, info, options, nullptr));
}
// NOLINTEND(cert-dcl37-c,cert-dcl51-cpp,bugprone-reserved-identifier,cppcoreguidelines-pro-type-vararg,cppcoreguidelines-pro-bounds-array-to-pointer-decay,cppcoreguidelines-pro-type-reinterpret-cast)
}
