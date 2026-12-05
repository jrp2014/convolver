// SPDX-License-Identifier: GPL-2.0-or-later
#include <convolver/engine.hpp>
#ifdef CONSUMER_IO
#include <convolver/inspection.hpp>
#include <convolver/io.hpp>
#include <filesystem>
#endif
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

// REL-19: the plug-ins' host layer and the parts of a message (Advice) are
// not part of the installed library.
#if defined(CONSUMER_INSTALLED) && __has_include(<convolver/host.hpp>)
#error "convolver/host.hpp is installed, or the source headers are on the include path"
#endif
#if defined(CONSUMER_INSTALLED) && __has_include(<convolver/advice.hpp>)
#error "convolver/advice.hpp is installed, or the source headers are on the include path"
#endif

int main() {
    try {
        const std::vector<float> h = {1, -.5f, .25f}, x = {1, .5f, -1, 0, .25f};
        convolver::Configuration c{48000, 1, 1, 0, {}, {}, {{h, {{0, 1}}, {{0, 1}}}}};
#ifdef CONSUMER_IO
        const auto path = std::filesystem::path("consumer-impulse.wav");
        convolver::AudioWriter writer(path, {48000, 1},
                                      {convolver::Container::wav, convolver::SampleType::float32});
        writer.write(h);
        writer.close();
        c = convolver::load_configuration(path, 48000, 1);
        convolver::InspectionOptions options;
        options.latency_frames = 16;
        const auto report = convolver::inspect_configuration(path, options);
        if (!report.valid ||
            report.configurations.at(0).analysis->latency_frames != options.latency_frames ||
            report.configurations.at(0).analysis->tail_frames != h.size() - 1)
            throw std::runtime_error("installed inspection API mismatch");
        std::filesystem::remove(path);
#endif
        convolver::Engine engine(c, 3);
        const auto latency = engine.latency_frames();
        std::vector<float> out(x.size() + engine.tail_frames() + latency);
        engine.process(x, std::span<float>(out).first(x.size()), x.size());
        engine.process({}, std::span<float>(out).subspan(x.size()), out.size() - x.size());
        std::vector<double> expected(out.size());
        for (std::size_t i = 0; i < x.size(); ++i)
            for (std::size_t j = 0; j < h.size(); ++j)
                expected[latency + i + j] += double(x[i]) * h[j];
        for (std::size_t i = 0; i < out.size(); ++i)
            if (!std::isfinite(out[i]) || std::abs(out[i] - expected[i]) > 2e-5)
                throw std::runtime_error("external consumer convolution mismatch");
        std::cout << convolver::fft_backend_name() << ": external consumer passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
