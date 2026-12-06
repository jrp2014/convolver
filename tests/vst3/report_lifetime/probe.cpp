// SPDX-License-Identifier: GPL-2.0-or-later
#include <iostream>
#include <vector>

struct Facts {
    std::vector<int> reference{1, 2, 3};
};

struct Report : Facts {
    inline static bool alive;
    Report() {
        alive = true;
    }
    ~Report() {
        alive = false;
    }
};

struct OldReport {
    inline static bool alive;
    std::vector<int> reference{1, 2, 3};
    OldReport() {
        alive = true;
    }
    ~OldReport() {
        alive = false;
    }
};

int main() {
    // Read the independent live flags before touching the bound member.
    auto&& old_rows = OldReport{}.reference;
    std::cout << "direct member owner alive: " << OldReport::alive << '\n';
    auto&& rows = Report{}.reference;
    std::cout << "inherited member owner alive: " << Report::alive << '\n';
    const Report report;
    std::cout << "named owner has " << report.reference.size() << " rows\n";
    return 0;
}
