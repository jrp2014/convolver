// SPDX-License-Identifier: GPL-2.0-or-later
// CI-37: run every case of a test program, so that one failed check does not
// hide the cases after it (each hidden failure cost another CI round). A case
// fails when it throws; the runner prints its name and reason and goes on.
// No framework: a case is a name and a function, as the programs already
// had, and require() still throws.
#pragma once
#include <cstddef>
#include <exception>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace convolver::test {
struct Case {
    std::string name;
    std::function<void()> run;
};
// CI-74: the cases a command line names, so that CTest can run a long case
// as a test of its own, beside the others. With no arguments, every case;
// with names, those cases; after --except, every case but those. A name no
// case has throws std::invalid_argument, so a renamed case cannot leave a
// CTest entry that runs nothing, and neither can a selection left empty.
inline std::vector<Case> select_cases(const std::vector<Case>& cases, int argc,
                                      const char* const* argv) {
    std::vector<std::string> names(argv + (argc > 0 ? 1 : 0), argv + argc);
    const bool except = !names.empty() && names.front() == "--except";
    if (except)
        names.erase(names.begin());
    for (const auto& name : names) {
        bool known = false;
        for (const auto& c : cases)
            known = known || c.name == name;
        if (!known)
            throw std::invalid_argument("no case is called '" + name + "'");
    }
    if (names.empty() && !except)
        return cases;
    std::vector<Case> chosen;
    for (const auto& c : cases) {
        bool named = false;
        for (const auto& name : names)
            named = named || c.name == name;
        if (named != except)
            chosen.push_back(c);
    }
    if (chosen.empty())
        throw std::invalid_argument("the arguments leave no case to run");
    return chosen;
}
// Runs `cases` in order and returns how many failed. `after_failure`, when
// given, runs first after a failed case, to undo what the case may have left
// set (an allocation guard, a forced code path) before the report is printed
// and the next case starts. Ends with a count when any case failed.
inline std::size_t run_cases(const std::vector<Case>& cases,
                             const std::function<void()>& after_failure = {}) {
    std::size_t failed = 0;
    for (const auto& c : cases) {
        std::string reason;
        try {
            c.run();
            continue;
        } catch (const std::exception& e) {
            if (after_failure)
                after_failure();
            reason = e.what();
        } catch (...) {
            if (after_failure)
                after_failure();
            reason = "an exception that is not a std::exception";
        }
        ++failed;
        std::cerr << "FAILED " << c.name << ": " << reason << '\n';
    }
    if (failed)
        std::cerr << failed << " of " << cases.size() << " cases failed\n";
    return failed;
}
// TEST-4: run_cases() on the cases the arguments name (select_cases()), so
// that one failed case can be run again alone. Returns how many cases
// failed, or 1 after printing the reason when the arguments name a case
// that does not exist or leave none.
inline std::size_t run_selected(const std::vector<Case>& cases, int argc, const char* const* argv,
                                const std::function<void()>& after_failure = {}) {
    std::vector<Case> chosen;
    try {
        chosen = select_cases(cases, argc, argv);
    } catch (const std::invalid_argument& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return run_cases(chosen, after_failure);
}
} // namespace convolver::test
