// SPDX-License-Identifier: GPL-2.0-or-later
#include "cli_entry.hpp"

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    return convolver::cli::native_run(argc, argv);
}
