// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-7 for LV2: the plug-in loaded through lilv and driven by the lifecycle
// sequences of tests/plugins/lifecycle.hpp, against the reference model of the
// shared adapter contract and of the LV2 state and worker specifications.
// Beyond the other formats: an empty state map, filter files chosen on the
// filter parameter and queued for the host's worker (which this host runs only
// when a sequence says so, so requests can be outstanding across any other
// operation, teardown included), a host that cannot queue work, a request
// that overtakes one the worker is preparing, and a host with no worker.
#include "../plugins/audio_guard.hpp"
#include "../plugins/lifecycle.hpp"
#include "../plugins/load_timing.hpp"
#include "convolver/io.hpp"
#include "host.hpp"
#include "plugin.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <lv2/atom/atom.h>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <utility>

using namespace convolver;
namespace lc = convolver::plugin_test::lifecycle;
namespace guard = convolver::plugin_test::audio_guard;
// LV2-13: whether the guard sees the plug-in library's allocations (below).
#if defined(CONVOLVER_LV2_ASAN_ON_MACOS)
constexpr bool guard_sees_plugin = false;
#else
constexpr bool guard_sees_plugin = true;
#endif
namespace host = convolver::lv2_test;
namespace timing = convolver::plugin_test::load_timing;
namespace fs = std::filesystem;

namespace {
std::vector<std::byte> encoded(const std::optional<Configuration>& c) {
    HostState s;
    s.configuration = c;
    return encode_host_state(s);
}

// A as a filter file: one WAV channel per path and a .cfg routing them. The
// file must load as exactly A, or the sequences would compare A's file
// with something else.
void write_filter(const fs::path& cfg, const Configuration& c) {
    const auto wav = cfg.parent_path() / (cfg.stem().string() + ".wav");
    std::size_t frames = 0;
    for (const auto& p : c.paths)
        frames = std::max(frames, p.impulse.size());
    std::vector<float> samples(frames * c.paths.size());
    for (std::size_t k = 0; k < c.paths.size(); ++k)
        for (std::size_t t = 0; t < c.paths[k].impulse.size(); ++t)
            samples[t * c.paths.size() + k] = c.paths[k].impulse[t];
    fs::remove(wav);
    AudioWriter writer(wav, {c.sample_rate, c.paths.size()},
                       OutputEncoding{Container::wav, SampleType::float32});
    writer.write(samples);
    writer.close();
    const auto routes = [](const std::vector<Route>& list) {
        std::string text;
        for (const auto& r : list) {
            if (!text.empty())
                text += ' ';
            // "channel.fraction": the fraction is the gain; whole gain 1.
            text += std::to_string(r.channel);
            if (r.gain != 1) {
                auto g = std::to_string(r.gain);
                text += g.substr(g.find('.'));
            }
        }
        return text;
    };
    std::ofstream out(cfg);
    out << c.sample_rate << ' ' << c.input_channels << ' ' << c.output_channels << " 0\n";
    for (std::size_t i = 0; i < c.input_channels; ++i)
        out << (i ? " 0" : "0");
    out << '\n';
    for (std::size_t o = 0; o < c.output_channels; ++o)
        out << (o ? " 0" : "0");
    out << '\n';
    for (std::size_t k = 0; k < c.paths.size(); ++k)
        out << wav.filename().string() << '\n'
            << k << '\n'
            << routes(c.paths[k].inputs) << '\n'
            << routes(c.paths[k].outputs) << '\n';
    out.close();
    if (!out || encoded(load_configuration(cfg, c.sample_rate)) != encoded(c))
        throw std::runtime_error("the filter file " + cfg.string() + " does not load as A");
}

class Lv2 final : public lc::Driver {
  public:
    Lv2(host::World& world, host::Worker worker) : world_(world), worker_(worker) {}
    lc::Format format() const override {
        using lc::Op;
        lc::Format f;
        f.name = worker_ == host::Worker::none ? "LV2 without a worker" : "LV2";
        // Contract, loading and failure: LV2 knows the rate at instantiation
        // and its ports are fixed, so both kinds of check run in restore().
        f.known = lc::Known::always;
        f.worker = worker_ != host::Worker::none;
        f.status = true;
        f.path = true;
        f.operations = {Op::state_a,
                        Op::state_b,
                        Op::state_other_rate,
                        Op::state_malformed,
                        Op::state_empty,
                        Op::state_failed,
                        Op::state_b_starved,
                        Op::state_b_shortage,
                        Op::state_malformed_starved,
                        Op::play,
                        Op::bypass,
                        Op::reset,
                        Op::stop,
                        Op::start,
                        Op::reopen,
                        Op::empty_map,
                        Op::file_a,
                        Op::file_missing,
                        Op::file_refused,
                        Op::gain};
        if (f.worker) {
            f.operations.push_back(Op::work);
            f.operations.push_back(Op::overtake);
        }
        // LV2-13: running out of memory is the guard's work too (below).
        if (!guard_sees_plugin)
            std::erase_if(f.operations, [](Op op) {
                return op == Op::state_b_starved || op == Op::state_b_shortage ||
                       op == Op::state_malformed_starved;
            });
        return f;
    }
    void create(const lc::Host& h, bool) override {
        destroy();
        host_ = h;
        plugin_ = instance();
    }
    void configure(const lc::Host&) override {
        throw std::logic_error("LV2 fixes the rate and channels at instantiation");
    }
    void destroy() override {
        plugin_.reset(); // Drops queued work, as hosts stop their worker first.
    }
    bool restore(std::span<const std::byte> bytes) override {
        return plugin_->restore(bytes, world_.urids().map(LV2_ATOM__Chunk)) == LV2_STATE_SUCCESS;
    }
    std::optional<bool> restore_starved(std::span<const std::byte> bytes, std::size_t allowed,
                                        bool once) override {
        plugin_->starve_restore = std::pair(allowed, once);
        const auto status = plugin_->restore(bytes, world_.urids().map(LV2_ATOM__Chunk));
        plugin_->starve_restore.reset();
        return status == LV2_STATE_SUCCESS;
    }
    bool restore_empty_map() override {
        return plugin_->restore_empty() == LV2_STATE_SUCCESS;
    }
    bool start() override {
        plugin_->activate();
        return true;
    }
    void stop() override {
        plugin_->deactivate();
    }
    bool process(std::span<const float* const> in, std::span<float* const> out,
                 std::size_t frames) override {
        plugin_->run(in, out, static_cast<std::uint32_t>(frames));
        return true;
    }
    void set_bypass(bool on) override {
        plugin_->enabled = on ? 0.f : 1.f; // lv2:enabled, read at the next run().
    }
    // LV2-7's Gain port, read at the next run(). Latency goes through the
    // worker, whose queue the model follows for files only, so the
    // sequences leave it at its default.
    void set_gain(double db) override {
        plugin_->gain = static_cast<float>(db);
    }
    // The latency port as the last run() wrote it; read only while active,
    // after refresh().
    std::optional<std::size_t> latency() override {
        if (!plugin_->active())
            return std::nullopt;
        return static_cast<std::size_t>(plugin_->latency);
    }
    void reset() override {
        // Contract, format notes: activation is LV2's reset.
        plugin_->deactivate();
        plugin_->activate();
    }
    bool reopen(const lc::Host& h, bool active, bool bypass) override {
        const auto saved = plugin_->save();
        const auto gain = plugin_->gain;
        create(h, true);
        set_bypass(bypass); // The host restores its port values.
        plugin_->gain = gain;
        const bool accepted = plugin_->restore(saved.all) == LV2_STATE_SUCCESS;
        if (plugin_->log.contains(LV2_LOG__Error, "had failed to load when it was saved") !=
            decode_host_state(saved.bytes).failed)
            throw std::runtime_error(
                "the log explains a saved failure when a session is reopened, and only then");
        if (active)
            plugin_->activate();
        return accepted;
    }
    HostState saved() override {
        return decode_host_state(plugin_->save().bytes);
    }
    std::string saved_path() override {
        return plugin_->save().path();
    }
    void refresh() override {
        // The first run() delivers the worker's answers after it, the
        // second shows them, as a host's next two cycles would.
        plugin_->run_empty();
        plugin_->run_empty();
    }
    int status() override {
        return static_cast<int>(plugin_->status);
    }
    std::optional<HostFailure> failure() override {
        return plugin_->failure();
    }
    std::size_t max_block() const override {
        return 512;
    }
    void choose_file(const fs::path& path, bool refused) override {
        plugin_->scheduling_fails = refused;
        queued_ = path;
        plugin_->set_filter(path.string());
        plugin_->run_empty();
        plugin_->scheduling_fails = false;
    }
    void work() override {
        plugin_->run_deferred_work();
    }
    void overtake(const fs::path& path) override {
        // The worker takes the queued request on its own thread and pauses
        // once it has prepared the filter, before its final check for a newer
        // request (or, for a missing file, once it has failed to read it);
        // meanwhile run() receives a new request.
        plugin_->pause_at(fs::exists(queued_) ? lv2::WorkerPoint::prepared
                                              : lv2::WorkerPoint::read);
        queued_ = path;
        std::thread worker([&] { plugin_->run_deferred_work(1); });
        plugin_->wait_until_paused();
        plugin_->set_filter(path.string());
        plugin_->run_empty();
        plugin_->resume();
        worker.join();
    }

    // The filter parameter, as a host's generic UI sets it: the request
    // arrives in the next run(), and the host's worker, this thread, loads
    // it. Held: the worker's time; true once the file plays.
    timing::Outcome request_file(const fs::path& path, timing::Audio& audio) {
        audio.before_next([&] { plugin_->set_filter(path.string()); });
        if (plugin_->queued_work() != 1)
            return {};
        const auto begun = std::chrono::steady_clock::now();
        plugin_->run_deferred_work();
        const std::chrono::duration<double> held = std::chrono::steady_clock::now() - begun;
        audio.wait_callbacks(2); // The answer arrives after the next run().
        return {saved_path() == path.string(), held};
    }

    // ROBUST-30: taking an answer the host refused is audio-thread work.
    void check_refused_response(const lc::Host& h, const fs::path& path) {
        create(h, true);
        start();
        plugin_->responses_fail = true;
        choose_file(path, false);
        work();
        guard::take();
        plugin_->run_empty();
        const auto seen = guard::take();
        if (seen.allocations || seen.locks)
            throw std::runtime_error("taking a refused worker answer allocated or locked");
        if (plugin_->notified != std::vector{path.string()})
            throw std::runtime_error("run() did not report the file after a refused answer");
        destroy();
    }

    // EDGE-20: memory runs out as the plug-in starts, so a silent processor
    // plays; a file chosen then plays in it, with the mutes the session has.
    void check_mute_after_failed_start(const lc::Host& h, const fs::path& path) {
        create(h, true);
        HostState mute;
        mute.outputs.emplace(1).front().muted = true;
        const auto chunk = world_.urids().map("http://lv2plug.in/ns/ext/atom#Chunk");
        if (plugin_->restore(encode_host_state(mute), chunk) != LV2_STATE_SUCCESS)
            throw std::runtime_error("a state with only a mute was refused");
        plugin_->starve_activate = true;
        start();
        if (!failure())
            throw std::runtime_error("the start did not fail");
        choose_file(path, false);
        work();
        const std::vector<float> ones(512, 1.f);
        std::vector<std::vector<float>> played(h.outputs, std::vector<float>(512));
        std::vector<float*> out;
        for (auto& c : played)
            out.push_back(c.data());
        for (int block = 0; block < 32; ++block)
            plugin_->run(std::vector<const float*>(h.inputs, ones.data()), out, 512);
        const auto silent = [](const std::vector<float>& c) {
            return std::ranges::all_of(c, [](float v) { return v == 0; });
        };
        if (failure() || !silent(played[0]) || silent(played[1]))
            throw std::runtime_error("a mute was lost after a failed start");
        destroy();
    }

    // The guard must see the plug-in's own allocations and locks, which only
    // happens if the plug-in library resolves them to this executable.
    // LV2-13: AddressSanitizer on macOS interposes operator new for every
    // library, the plug-in's included, so there the guard cannot see the
    // plug-in's allocations (and macOS counts no locks): the sequences still
    // run, with the audio-thread checks and the out-of-memory restores
    // (which the guard brings about) left out, as the output says.
    void check_guard() {
        if (!guard_sees_plugin) {
            static bool said = false;
            if (!std::exchange(said, true))
                std::cout << "lv2.lifecycle: no audio-thread allocation checks or "
                             "out-of-memory restores under AddressSanitizer on macOS, which "
                             "takes the plug-in's operator new; a build without it runs them\n";
            return;
        }
        auto p = instance();
        const auto* state = static_cast<const LV2_State_Interface*>(
            lilv_instance_get_extension_data(p->instance(), LV2_STATE__interface));
        const auto store = [](LV2_State_Handle, std::uint32_t, const void*, std::size_t,
                              std::uint32_t, std::uint32_t) { return LV2_STATE_SUCCESS; };
        guard::take();
        {
            guard::Scope watched; // save() locks, and encodes the state.
            state->save(lilv_instance_get_handle(p->instance()), store, nullptr, 0, nullptr);
        }
        const auto seen = guard::take();
        if (!seen.allocations || (guard::counts_locks() && !seen.locks))
            throw std::runtime_error(
                "the plug-in's allocations or locks do not reach the audio-thread guard (is "
                "the test executable built with ENABLE_EXPORTS?)");
    }

  private:
    std::unique_ptr<host::Plugin> instance() {
        host::Features features;
        features.worker = worker_;
        features.max_block = static_cast<std::int32_t>(max_block());
        auto p = std::make_unique<host::Plugin>(world_, world_.plugin(host_.inputs, host_.outputs),
                                                host_.sample_rate, features);
        if (!p->instantiated())
            throw std::runtime_error("instantiation failed");
        return p;
    }
    host::World& world_;
    host::Worker worker_;
    fs::path queued_; // The file of the newest request sent to the worker.
    lc::Host host_{48000, 2, 2};
    std::unique_ptr<host::Plugin> plugin_;
};
} // namespace

// The loading-responsiveness timings (tests/plugins/load_timing.hpp): state
// restored while the host holds back run() (restore() is not thread-safe),
// and a file chosen on the filter parameter, loaded by the worker.
int load_timing(host::World& world, const fs::path& work, int argc, char** argv) {
    timing::Options options;
    options.work_directory = work;
    timing::read_flags(options, argc, argv, 4);
    options.reset_holds_audio = true; // Deactivate and activate.
    Lv2 driver(world, host::Worker::deferred);
    // Neither holds the host's own thread while audio plays: the host stops
    // audio for restore(), and the worker has its own thread.
    const std::vector<timing::Entry> entries{{"restore",
                                              [&](const timing::Filter& f, timing::Audio&) {
                                                  return timing::Outcome{driver.restore(f.state),
                                                                         std::nullopt};
                                              },
                                              true, false},
                                             {"worker",
                                              [&](const timing::Filter& f, timing::Audio& audio) {
                                                  return driver.request_file(f.file, audio);
                                              },
                                              false, false}};
    return timing::exit_code(timing::run(driver, entries, timing::workloads(options), options));
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: " << argv[0]
                  << " BUNDLE_DIRECTORY WORK_DIRECTORY [LENGTH | --load-timing [--long] [--warm] "
                     "[--small-blocks]]\n";
        return 2;
    }
    try {
        host::World world(argv[1]);
        const fs::path work = argv[2];
        if (argc > 3 && std::strcmp(argv[3], "--load-timing") == 0)
            return load_timing(world, work, argc, argv);
        lc::Options options;
        options.length = argc > 3 ? std::stoul(argv[3]) : 3;
        // Found by these sequences: a refused first load right after an empty
        // state was restored while active played the unfiltered input
        // (HostProcessor adopted the empty instance's identity after mute()).
        for (const char* s :
             {"start state-A play state-empty file-refused listen",
              "start state-A play empty-map file-refused listen",
              "start file-A state-empty file-refused listen",
              // PLUG-23: bypass after a failed load is silent, not dry. The
              // shorter enumerations never reach it.
              "start state-failed bypass reset listen",
              // Out of memory at each allocation of a state
              // restore: first load, replacement, inactive,
              // and over a filter file.
              "start state-B-starved listen", "start state-A play state-B-starved listen",
              "state-A state-B-starved start listen", "start file-A state-B-starved listen",
              // ROBUST-3: memory runs out just after a failed first load is
              // recorded, before audio and while it plays.
              "start state-malformed-starved listen", "start play state-malformed-starved listen"})
            if (guard_sees_plugin || std::string_view(s).find("starved") == std::string_view::npos)
                options.fixed.push_back(lc::parse(s));
        std::size_t failures = 0;
        // The last two layouts, one operation shorter for time: one output, which
        // bypass treats differently after a failed load (PLUG-23), and more
        // outputs than inputs by far.
        for (const auto& [h, shorter] :
             {std::pair{lc::Host{48000, 2, 2}, 0U}, std::pair{lc::Host{48000, 1, 2}, 0U},
              std::pair{lc::Host{48000, 1, 1}, 1U}, std::pair{lc::Host{48000, 2, 6}, 1U}}) {
            auto filters = lc::make_filters(h);
            const auto folder =
                work / ("lifecycle-" + std::to_string(h.inputs) + "-" + std::to_string(h.outputs));
            fs::create_directories(folder);
            filters.a_file = folder / "a.cfg";
            filters.missing_file = folder / "missing.cfg";
            fs::remove(filters.missing_file);
            write_filter(filters.a_file, filters.a);
            for (const auto worker : {host::Worker::deferred, host::Worker::none}) {
                Lv2 driver(world, worker);
                driver.check_guard();
                if (worker == host::Worker::deferred && guard_sees_plugin)
                    driver.check_refused_response(h, filters.a_file);
                if (worker == host::Worker::deferred && guard_sees_plugin && h.outputs > 1)
                    driver.check_mute_after_failed_start(h, filters.a_file);
                auto o = options;
                o.length = std::max<std::size_t>(o.length, shorter + 1) - shorter;
                if (worker == host::Worker::none)
                    o.length = std::min<std::size_t>(o.length, 2);
                else
                    // Starts with a request queued for the worker, so it can be
                    // outstanding across every other operation.
                    o.starts = {{true, {}},
                                {true, {lc::Op::start, lc::Op::state_a, lc::Op::play}},
                                {true, {lc::Op::start, lc::Op::file_a}}};
                failures += lc::run(driver, filters, o);
            }
        }
        std::cout << "LV2 lifecycle sequences: " << failures << " failed\n";
        return failures ? 1 : 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
