// SPDX-License-Identifier: GPL-2.0-or-later
#include "host.hpp"
int main(int argc, char** argv) {
    if (argc != 3)
        return 2;
    convolver::clap_test::Module module(argv[1]);
    convolver::clap_test::Host host(*module.entry);
    return convolver::plugin_test::run(host, argv[2]);
}
