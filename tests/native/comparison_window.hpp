// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-4: an instance playing whose window compares its filters, for the tests
// of what a user does there.
#include "comparison_edit.hpp"
#include "host_report.hpp"
#include "pair_instance.hpp"
#include "require.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace convolver::test::pairs {
struct Window : Instance {
    using Instance::Instance;
    // Chosen with Compare With Another Filter….
    HostChange beside(HostState s, const std::string& path) {
        HostRequest r;
        r.kind = Kind::chosen_file;
        r.source = HostFilterSource::file;
        r.path = path;
        r.beside = true;
        return load(std::move(s), r);
    }
    HostInstance::Compared edit(ComparisonEdit::Kind kind, std::uint32_t letter = 0,
                                bool on = false, std::string name = {}) {
        return core.edit_comparison({kind, letter, on, std::move(name), filter().filters_number()},
                                    settings, false, host);
    }
    // An edit that must change something, without its settings given yet.
    std::optional<HostSettings> does(ComparisonEdit::Kind kind, std::uint32_t letter = 0,
                                     bool on = false, std::string name = {}) {
        const auto done = edit(kind, letter, on, std::move(name));
        require(done.refused.empty(), "refused: " + detail::advice_line(done.refused));
        require(done.installed.has_value(), "nothing changed");
        return done.installed->change.settings;
    }
    HostReport report() {
        HostReportFacts f;
        f.format = "Test #1";
        f.host = host;
        f.settings = settings;
        f.running = true;
        return host_report(filter(), f);
    }
    HostComparison compared() {
        return report().comparison;
    }
};
inline void is(double value, double expected, const std::string& what, double within = .01) {
    require(near_db(value, expected, within),
            what + ": " + std::to_string(value) + ", not " + std::to_string(expected));
}
} // namespace convolver::test::pairs
