// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../plugins/audio_guard.hpp"
#include "../plugins/harness.hpp"
#include "bytes.hpp"
#include "convolver_identities.hpp"
#include <array>
#include <clap/clap.h>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace convolver::clap_test {
namespace test = plugin_test;
using Bytes = std::vector<std::byte>;
inline void check(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}

struct Module {
#ifdef _WIN32
    HMODULE library;
#else
    void* library;
#endif
    const clap_plugin_entry_t* entry;
    explicit Module(const char* path) {
#ifdef _WIN32
        library = LoadLibraryA(path);
        entry = library ? reinterpret_cast<const clap_plugin_entry_t*>(
                              GetProcAddress(library, "clap_entry"))
                        : nullptr;
#else
        library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        entry = library ? static_cast<const clap_plugin_entry_t*>(dlsym(library, "clap_entry"))
                        : nullptr;
#endif
        check(entry && entry->init(path), "load CLAP module");
    }
    ~Module() {
        entry->deinit();
#ifdef _WIN32
        FreeLibrary(library);
#else
        dlclose(library);
#endif
    }
};

struct Reader {
    std::span<const std::byte> bytes;
    size_t limit = 4096;
    bool fail_at_end = false;
    clap_istream_t stream{this, [](const clap_istream_t* s, void* data, uint64_t n) -> int64_t {
                              auto& r = *static_cast<Reader*>(s->ctx);
                              if (r.bytes.empty() && r.fail_at_end)
                                  return -1;
                              auto count =
                                  std::min({r.bytes.size(), r.limit, static_cast<size_t>(n)});
                              if (count)
                                  std::memcpy(data, r.bytes.data(), count);
                              r.bytes = r.bytes.subspan(count);
                              return static_cast<int64_t>(count);
                          }};
};
struct Writer {
    Bytes bytes;
    size_t limit = 4096;
    clap_ostream_t stream{this,
                          [](const clap_ostream_t* s, const void* data, uint64_t n) -> int64_t {
                              auto& w = *static_cast<Writer*>(s->ctx);
                              auto count = std::min(static_cast<size_t>(n), w.limit);
                              auto* p = static_cast<const std::byte*>(data);
                              w.bytes.insert(w.bytes.end(), p, p + count);
                              return static_cast<int64_t>(count);
                          }};
};
inline Bytes frame(std::span<const std::byte> payload) {
    Bytes result(4);
    detail::write_le32(result, static_cast<uint32_t>(payload.size()));
    result.insert(result.end(), payload.begin(), payload.end());
    return result;
}
struct Event {
    clap_event_param_value_t value;
    Event(clap_id id, double v, uint32_t at = 0)
        : value{{sizeof(value), at, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0},
                id,
                nullptr,
                -1,
                -1,
                -1,
                -1,
                v} {}
    clap_input_events_t input{
        this, [](const clap_input_events_t*) { return 1u; },
        [](const clap_input_events_t* list, uint32_t i) -> const clap_event_header_t* {
            return i ? nullptr : &static_cast<Event*>(list->ctx)->value.header;
        }};
};
class Host final : public test::Adapter {
    const clap_plugin_factory_t* factory;
    test::Setup setup{};
    bool active = false, callback = false, bypassed = false;
    using H = const clap_host_t*;
    static Host& self(H h) {
        return *static_cast<Host*>(h->host_data);
    }
    static const void* extension(H, const char* id) {
        static const clap_host_latency_t change{[](H h) {
            auto& s = self(h);
            ++s.notifications;
            s.inside_change = s.latency_frames();
        }};
        static const clap_host_tail_t tail{[](H h) { ++self(h).tails; }};
        static const clap_host_preset_load_t preset{
            [](H h, uint32_t, const char*, const char*, int32_t, const char* message) {
                self(h).preset_error = message ? message : "";
            },
            [](H h, uint32_t, const char*, const char*) { ++self(h).loaded; }};
        if (!std::strcmp(id, CLAP_EXT_PRESET_LOAD))
            return &preset;
        if (!std::strcmp(id, CLAP_EXT_LATENCY))
            return &change;
        if (!std::strcmp(id, CLAP_EXT_TAIL))
            return &tail;
        return nullptr;
    }
    clap_host_t host{CLAP_VERSION,      this,
                     "Convolver tests", "Convolver",
                     nullptr,           "1.0",
                     extension,         [](H h) {++self(h).restarts; },
                     [](H) {},          [](H h) {self(h).callback=true; }};

  public:
    const clap_plugin_t* p = nullptr;
    unsigned restarts = 0, notifications = 0, tails = 0;
    size_t inside_change = 0;
    std::string preset_error;
    unsigned loaded = 0;
    explicit Host(const clap_plugin_entry_t& entry)
        : factory(static_cast<const clap_plugin_factory_t*>(
              entry.get_factory(CLAP_PLUGIN_FACTORY_ID))) {
        check(factory && factory->get_plugin_count(factory) == 1, "factory");
    }
    ~Host() override {
        destroy();
    }
    std::string format() const override {
        return "CLAP";
    }
    template <class T> const T& ext(const char* id) const {
        auto* x = static_cast<const T*>(p->get_extension(p, id));
        check(x != nullptr, id);
        return *x;
    }
    void destroy() override {
        if (!p)
            return;
        if (active)
            deactivate();
        p->destroy(p);
        p = nullptr;
    }
    bool create_unconfigured() override {
        destroy();
        callback = bypassed = false;
        preset_error.clear();
        restarts = notifications = tails = loaded = 0;
        p = factory->create_plugin(factory, &host, identity::clap_id.data());
        check(p && p->init(p), "create");
        return true;
    }
    void configure(const test::Setup& next) override {
        setup = next;
        clap_audio_port_configuration_request_t r[] = {
            {true, 0, static_cast<uint32_t>(setup.inputs), nullptr, nullptr},
            {false, 0, static_cast<uint32_t>(setup.outputs), nullptr, nullptr}};
        check(ext<clap_plugin_configurable_audio_ports_t>(CLAP_EXT_CONFIGURABLE_AUDIO_PORTS)
                  .apply_configuration(p, r, 2),
              "configure");
    }
    void create(const test::Setup& next) override {
        create_unconfigured();
        configure(next);
        check(activate(), "initial activation");
        std::array<float, identity::max_channels> in{}, out{};
        std::array<const float*, identity::max_channels> ins{};
        std::array<float*, identity::max_channels> outs{};
        for (size_t i = 0; i < ins.size(); ++i) {
            ins[i] = &in[i];
            outs[i] = &out[i];
        }
        check(process({{ins.data(), next.inputs}, {outs.data(), next.outputs}, 1}), "prime");
        deactivate();
    }
    bool activate() override {
        if (!p->activate(p, setup.sample_rate, 1, static_cast<uint32_t>(setup.max_block)))
            return false;
        active = true;
        test::audio_guard::Scope audio;
        return p->start_processing(p);
    }
    void deactivate() override {
        {
            test::audio_guard::Scope audio;
            p->stop_processing(p);
        }
        p->deactivate(p);
        active = false;
    }
    void reset() override {
        test::audio_guard::Scope audio;
        p->reset(p);
    }
    // Whether the plug-in asked for on_main_thread() since the last pump().
    bool callback_requested() const noexcept {
        return callback;
    }
    void pump() {
        if (callback) {
            callback = false;
            p->on_main_thread(p);
        }
    }
    void flush(clap_id id, double value) {
        Event e(id, value);
        auto& params = ext<clap_plugin_params_t>(CLAP_EXT_PARAMS);
        if (active) {
            test::audio_guard::Scope audio;
            params.flush(p, &e.input, nullptr);
        } else
            params.flush(p, &e.input, nullptr);
        pump();
    }
    void set_bypass(bool b) override {
        bypassed = b;
        flush(identity::vst3_bypass_parameter_id, b ? 1 : 0);
    }
    size_t latency_frames() override {
        return ext<clap_plugin_latency_t>(CLAP_EXT_LATENCY).get(p);
    }
    size_t tail_frames() override {
        // PLUG-2 compares the filter alone. CLAP reports the output tail including latency.
        auto total = ext<clap_plugin_tail_t>(CLAP_EXT_TAIL).get(p);
        auto delay = latency_frames();
        check(total >= delay, "tail shorter than latency");
        return total - delay;
    }
    bool process(const test::Block& b) override {
        std::array<float*, identity::max_channels> ins{}, outs{};
        for (size_t i = 0; i < b.inputs.size(); ++i)
            ins[i] = const_cast<float*>(b.inputs[i]);
        std::copy(b.outputs.begin(), b.outputs.end(), outs.begin());
        clap_audio_buffer_t input{ins.data(), nullptr, static_cast<uint32_t>(b.inputs.size()), 0,
                                  b.silent_inputs};
        clap_audio_buffer_t output{outs.data(), nullptr, static_cast<uint32_t>(b.outputs.size()), 0,
                                   0};
        clap_process_t d{};
        d.steady_time = -1;
        d.frames_count = static_cast<uint32_t>(b.frames);
        d.audio_inputs = &input;
        d.audio_outputs = &output;
        d.audio_inputs_count = d.audio_outputs_count = 1;
        bool ok;
        {
            test::audio_guard::Scope audio;
            ok = p->process(p, &d) != CLAP_PROCESS_ERROR;
        }
        pump();
        return ok;
    }
    Bytes save(size_t limit = 4096) {
        Writer w;
        w.limit = limit;
        check(ext<clap_plugin_state_t>(CLAP_EXT_STATE).save(p, &w.stream), "save");
        return w.bytes;
    }
    HostState snapshot() {
        auto bytes = save();
        check(bytes.size() >= 4 && detail::read_le32(bytes) <= bytes.size() - 4, "CNVS length");
        return decode_host_state(std::span(bytes).subspan(4, detail::read_le32(bytes)));
    }
    std::optional<Configuration> saved() override {
        return snapshot().configuration;
    }
    bool restore(std::span<const std::byte> data, size_t limit = 4096) {
        Reader reader{data, limit};
        return ext<clap_plugin_state_t>(CLAP_EXT_STATE).load(p, &reader.stream);
    }
    void restart() {
        deactivate();
        check(activate(), "restart");
    }
    bool load(const test::Filter& filter) override {
        return *load_with_settings(filter, {});
    }
    std::optional<bool> load_with_settings(const test::Filter& filter,
                                           const HostSettings& settings) override {
        HostState state;
        state.configuration = filter.configuration;
        state.settings = settings;
        state.bypass = bypassed;
        auto before = restarts;
        bool result = restore(frame(encode_host_state(state)));
        if (restarts != before)
            restart();
        return result;
    }
};
} // namespace convolver::clap_test
