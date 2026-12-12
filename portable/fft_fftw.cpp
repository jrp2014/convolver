// SPDX-License-Identifier: GPL-2.0-or-later
#include "convolver/engine.hpp"
#include "fft.hpp"
#include "kernels.hpp"
#include <array>
#include <cstddef>
#include <cstdlib>
#include <fftw3.h>
#include <mutex>
#include <new>
#include <stdexcept>

namespace convolver {
namespace {
// Never destroyed: a plan freed at exit (by the plug-ins' reclaimer
// thread, PERF-50) after static destruction still finds it.
std::mutex& planner_mutex() {
    alignas(std::mutex) static std::array<std::byte, sizeof(std::mutex)> storage;
    static std::mutex* const mutex = ::new (static_cast<void*>(storage.data())) std::mutex;
    return *mutex;
}
unsigned planning_flags(FftOptions options) {
    unsigned flags = 0;
    switch (options.planning) {
    case FftPlanning::estimate:
        flags = FFTW_ESTIMATE;
        break;
    case FftPlanning::measure:
        flags = FFTW_MEASURE;
        break;
    case FftPlanning::patient:
        flags = FFTW_PATIENT;
        break;
    case FftPlanning::exhaustive:
        flags = FFTW_EXHAUSTIVE;
        break;
    default:
        throw std::invalid_argument("invalid FFT planning mode");
    }
    if (!(options.time_limit_seconds >= 0) || options.time_limit_seconds > 86400)
        throw std::invalid_argument("FFT planning time limit must be 0 to 86400 seconds");
    return flags | (options.wisdom_only ? FFTW_WISDOM_ONLY : 0u);
}
// FFTW's time limit is planner-global; hold it only while this plan is made.
struct TimeLimit {
    explicit TimeLimit(double seconds) {
        fftwf_set_timelimit(seconds > 0 ? seconds : FFTW_NO_TIMELIMIT);
    }
    ~TimeLimit() {
        fftwf_set_timelimit(FFTW_NO_TIMELIMIT);
    }
    TimeLimit(const TimeLimit&) = delete;
    TimeLimit& operator=(const TimeLimit&) = delete;
};
} // namespace
const char* fft_backend_name() noexcept {
    return "FFTW";
}
const char* fft_backend_version() noexcept {
    return fftwf_version;
}
bool fft_supports_wisdom() noexcept {
    return true;
}
void import_fft_wisdom(std::string_view wisdom) {
    if (wisdom.empty() || wisdom.find('\0') != std::string_view::npos)
        throw std::invalid_argument("invalid FFTW wisdom");
    const std::string text(wisdom);
    std::lock_guard lock(planner_mutex());
    if (!fftwf_import_wisdom_from_string(text.c_str()))
        throw std::invalid_argument("invalid or incompatible FFTW wisdom");
}
std::string export_fft_wisdom() {
    std::lock_guard lock(planner_mutex());
    // FFTW allocates exported text with malloc, not its aligned FFT allocator.
    const std::unique_ptr<char, decltype(&std::free)> text(fftwf_export_wisdom_to_string(),
                                                           &std::free);
    if (!text)
        throw std::bad_alloc();
    return text.get();
}
namespace detail {
namespace {
struct Plan {
    fftwf_plan value = nullptr;
    ~Plan() {
        if (value) {
            std::lock_guard lock(planner_mutex());
            fftwf_destroy_plan(value);
        }
    }
};
} // namespace
void check_fft_options(const FftOptions& options) {
    static_cast<void>(planning_flags(options));
}
std::size_t fft_storage(std::size_t n) noexcept {
    // time and shared spectrum (frequency/sum); FFTW needs no extra work buffer.
    return n ? n + (n + 2) : 0;
}
FftScratch::FftScratch(std::size_t max_length)
    : max_length_(max_length), time_(max_length), spectrum_(max_length ? max_length + 2 : 0) {}

struct RealFft::Impl {
    const Kernels& layout = kernels();
    FftScratch owned; // Owned scratch outlives plans, including on exceptions.
    std::size_t n = 0;
    float* time = nullptr;
    float* spectrum = nullptr;
    Plan forward, inverse;
    explicit Impl(std::size_t length, FftOptions options, FftScratch* scratch) : n(length) {
        const auto flags = planning_flags(options);
        FftScratch* active = scratch;
        if (!active) {
            owned = FftScratch(n);
            active = &owned;
        }
        if (active->capacity() < n)
            throw std::invalid_argument("FFT scratch is smaller than transform length");
        time = active->time();
        spectrum = active->spectrum();
        std::lock_guard lock(planner_mutex());
        const TimeLimit limit(options.time_limit_seconds);
        forward.value = fftwf_plan_dft_r2c_1d(static_cast<int>(n), time,
                                              reinterpret_cast<fftwf_complex*>(spectrum), flags);
        inverse.value = fftwf_plan_dft_c2r_1d(
            static_cast<int>(n), reinterpret_cast<fftwf_complex*>(spectrum), time, flags);
        if (!forward.value || !inverse.value)
            throw std::runtime_error(options.wisdom_only
                                         ? "FFTW wisdom has no matching plans for this block size "
                                           "and planning mode; run --tune-fft"
                                         : "FFTW plan creation failed");
    }
};
RealFft::RealFft(std::size_t n, FftOptions options, FftScratch* scratch)
    : impl_(std::make_unique<Impl>(n, options, scratch)) {}
RealFft::~RealFft() = default;
float* RealFft::time() noexcept {
    return impl_->time;
}
float* RealFft::frequency() noexcept {
    return impl_->spectrum;
}
float* RealFft::sum() noexcept {
    return impl_->spectrum;
}
void RealFft::forward() noexcept {
    fftwf_execute(impl_->forward.value);
}
void RealFft::inverse() noexcept {
    fftwf_execute(impl_->inverse.value);
}
// PERF-8: the plans write and read an interleaved spectrum (kept so that
// saved wisdom still matches), so these split it as the engine did.
void RealFft::forward_split(float* to, float scale) noexcept {
    forward();
    impl_->layout.deinterleave(impl_->spectrum, to, impl_->n / 2 + 1, scale);
}
void RealFft::inverse_split(float* re, float* im) noexcept {
    impl_->layout.interleave(re, im, impl_->spectrum, impl_->n / 2 + 1);
    inverse();
}
} // namespace detail
} // namespace convolver
