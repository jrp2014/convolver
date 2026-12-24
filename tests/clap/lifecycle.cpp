// SPDX-License-Identifier: GPL-2.0-or-later
#include "../plugins/lifecycle.hpp"
#include "host.hpp"
#include <iostream>

namespace convolver::clap_adapter {
std::optional<HostFailure> failure_for_test(const clap_plugin_t*);
}

namespace convolver::clap_test {
namespace lc = plugin_test::lifecycle;
class Driver final : public lc::Driver {
    Host h{clap_entry};
    bool active = false;
    static test::Setup setup(const lc::Host& host) {
        return {host.sample_rate, host.inputs, host.outputs, 512};
    }
    // PLUG-7 models immediate latency changes. Service the restart promptly
    // here. The adapter test also holds it pending over audio and save.
    void service(unsigned before) {
        if (active && before != h.restarts)
            h.restart();
    }

  public:
    lc::Format format() const override {
        using lc::Op;
        lc::Format f;
        f.name = "CLAP";
        f.known = lc::Known::active_only;
        f.state_bypass = true;
        f.state_settings = true;
        f.operations = {Op::state_a,
                        Op::state_b,
                        Op::state_other_rate,
                        Op::state_malformed,
                        Op::state_empty,
                        Op::state_failed,
                        Op::play,
                        Op::bypass,
                        Op::reset,
                        Op::stop,
                        Op::start,
                        Op::reopen,
                        Op::rate,
                        Op::layout,
                        Op::setup,
                        Op::state_a_settings,
                        Op::gain,
                        Op::latency};
        return f;
    }
    void create(const lc::Host& host, bool configured) override {
        active = false;
        if (configured)
            h.create(setup(host));
        else
            h.create_unconfigured();
    }
    void configure(const lc::Host& host) override {
        h.configure(setup(host));
    }
    void destroy() override {
        h.destroy();
        active = false;
    }
    bool restore(std::span<const std::byte> bytes) override {
        auto before = h.restarts;
        bool ok = h.restore(frame(bytes));
        service(before);
        return ok;
    }
    bool start() override {
        active = h.activate();
        return active;
    }
    void stop() override {
        h.deactivate();
        active = false;
    }
    bool process(std::span<const float* const> in, std::span<float* const> out, size_t n) override {
        return h.process({in, out, n});
    }
    void set_bypass(bool on) override {
        h.set_bypass(on);
    }
    void set_gain(double db) override {
        h.flush(identity::vst3_gain_parameter_id, db);
    }
    void set_latency(size_t frames) override {
        auto before = h.restarts;
        auto i = std::ranges::find(host_latencies, frames);
        check(i != host_latencies.end(), "latency index");
        h.flush(identity::vst3_latency_parameter_id,
                static_cast<double>(i - host_latencies.begin()));
        service(before);
    }
    std::optional<size_t> latency() override {
        if (active)
            return h.latency_frames();
        return std::nullopt;
    }
    void reset() override {
        h.reset();
    }
    bool reopen(const lc::Host& host, bool running, bool) override {
        auto data = h.save();
        create(host, false);
        if (!h.restore(data))
            return false;
        configure(host);
        return !running || start();
    }
    HostState saved() override {
        return h.snapshot();
    }
    std::optional<HostFailure> failure() override {
        return clap_adapter::failure_for_test(h.p);
    }
    size_t max_block() const override {
        return 512;
    }
};
} // namespace convolver::clap_test
int main(int argc, char** argv) try {
    namespace lc = convolver::plugin_test::lifecycle;
    if (argc != 2 || !clap_entry.init(argv[0]))
        return 2;
    lc::Options options;
    options.length = std::stoul(argv[1]);
    options.fixed = {lc::parse("state-A setup start play latency listen reopen listen"),
                     lc::parse("start state-A play stop rate start listen stop rate start listen")};
    size_t failures = 0;
    for (auto setup : {lc::Host{48000, 2, 2}, lc::Host{48000, 1, 2}}) {
        convolver::clap_test::Driver driver;
        failures += lc::run(driver, lc::make_filters(setup), options);
    }
    clap_entry.deinit();
    return failures ? 1 : 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
