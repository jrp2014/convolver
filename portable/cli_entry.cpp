// SPDX-License-Identifier: GPL-2.0-or-later
#include "cli_entry.hpp"
#include <csignal>
#include <iostream>

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
#ifdef SIGPIPE
    std::signal(SIGPIPE, SIG_IGN);
#endif
    const int status = convolver::cli::native_run(argc, argv);
    // Flush buffered reports before advertising success, including --compare.
    // A failed confirmation must never roll back a completed export.
    std::cout.flush();
    if (!std::cout) {
        std::cerr << "Cannot write the report to standard output. Check the destination "
                     "or the program reading the pipe.\n";
        return status == 0 ? 1 : status;
    }
    return status;
}
