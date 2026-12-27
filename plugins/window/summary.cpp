// SPDX-License-Identifier: GPL-2.0-or-later
#include "summary.hpp"
#include "window_model.hpp"

namespace convolver::window {
Summary summary_of(const HostReport* report) {
    // This window can load a file; the prototype lists no examples.
    const view::WindowContent content = view::window_content(report, true, view::Examples::none);
    Summary s;
    s.filter = content.filter_name;
    s.description = view::filter_description(content);
    s.status = content.status_name;
    s.status_help = content.status_help;
    s.bypass_help = content.bypass_help;
    if (const auto top = view::top_message(content)) {
        s.headline = top->kind == view::TopKind::notice
                         ? top->headline
                         : std::string(view::kind_word(top->kind)) + ": " + top->headline;
        s.plays = top->plays;
        s.reason = top->reason;
        s.fix = top->fix;
        s.cause = top->cause;
        s.note = top->note;
    }
    return s;
}
} // namespace convolver::window
