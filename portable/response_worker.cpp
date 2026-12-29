// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2 step 7: see response_worker.hpp.
#include "response_worker.hpp"
#include "immortal.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <exception>
#include <mutex>
#include <new>
#include <optional>
#include <string_view>
#include <utility>
#if defined(__APPLE__)
#include <pthread/qos.h>
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace convolver {
namespace {
// The analysis gives way to the host's own threads: macOS's utility quality
// of service, Windows' below-normal priority. Elsewhere (no window) the
// thread keeps the default.
void lower_priority() noexcept {
#if defined(__APPLE__)
    pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
#elif defined(_WIN32)
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
}
} // namespace

struct ResponseAnalysis::Shared {
    struct Kept {
        bool occupied = false;
        std::uint64_t identity = 0;
        std::shared_ptr<const FilterResponse> response; // Null: failed.
        std::string failure;
    };
    mutable std::mutex mutex;
    std::shared_ptr<const Configuration> pending;
    std::uint64_t pending_identity = 0;
    std::optional<std::uint64_t> working; // The identity being analysed, nullopt for none.
    std::atomic<bool> cancel{false};
    bool running = false, stopping = false;
    std::array<Kept, kept> results; // The one asked for last first.
    std::uint64_t finished = 0;

    // What is kept of `identity`, moved to the front: the one asked for
    // longest ago is the one replaced.
    const Kept* find(std::uint64_t identity) {
        const auto at = std::ranges::find_if(
            results, [identity](const Kept& k) { return k.occupied && k.identity == identity; });
        if (at == results.end())
            return nullptr;
        std::rotate(results.begin(), at, at + 1);
        return &results.front();
    }
    void keep(Kept k) {
        k.occupied = true;
        const auto at = std::ranges::find_if(results, [&](const Kept& existing) {
            return existing.occupied && existing.identity == k.identity;
        });
        if (at != results.end()) {
            *at = std::move(k);
            std::rotate(results.begin(), at, at + 1);
            return;
        }
        std::shift_right(results.begin(), results.end(), 1);
        results.front() = std::move(k);
    }
};

// Every live instance, for close_all(): a list through the instances
// themselves, so the registry owns no memory. Built in storage that is
// never destroyed (ROBUST-21), so an instance destroyed after static
// destruction has begun (by a later exit handler) still finds it; the
// closer's destructor, where a static registry's would run, closes.
struct ResponseAnalysis::Registry {
    std::mutex mutex;
    ResponseAnalysis* head = nullptr;
};
namespace {
struct Closer {
    ResponseAnalysis::Registry& registry;
    explicit Closer(ResponseAnalysis::Registry& r) noexcept : registry(r) {}
    Closer(const Closer&) = delete;
    Closer& operator=(const Closer&) = delete;
    ~Closer() {
        ResponseAnalysis::close(registry);
    }
};
} // namespace
ResponseAnalysis::Registry& ResponseAnalysis::registry() noexcept {
    static detail::Immortal<Registry> r;
    static const Closer closer(r.get());
    return r.get();
}

ResponseAnalysis::ResponseAnalysis() : shared_(std::make_shared<Shared>()) {
    auto& r = registry();
    const std::lock_guard lock(r.mutex);
    next_ = r.head;
    if (next_)
        next_->previous_ = this;
    r.head = this;
}

void ResponseAnalysis::close_all() noexcept {
    close(registry());
}

void ResponseAnalysis::close(Registry& r) noexcept {
#ifdef _WIN32
    // At process exit Windows has already ended every other thread, one
    // perhaps while it held a lock, which then never frees. (A MinGW build,
    // which no package uses, waits for the threads under the loader lock,
    // as the reclaimer does in host_processor.cpp.)
    std::unique_lock lock(r.mutex, std::try_to_lock);
    if (!lock.owns_lock())
        return;
#else
    // Held while the threads are waited for, so that an instance destroyed
    // meanwhile waits too before it frees what its thread uses.
    std::unique_lock lock(r.mutex);
#endif
    for (auto* a = r.head; a; a = a->next_) {
        auto& s = *a->shared_;
        std::unique_lock own(s.mutex, std::defer_lock);
#ifdef _WIN32
        if (!own.try_lock())
            continue;
#else
        own.lock();
#endif
        s.stopping = true;
        s.pending.reset();
        s.cancel = true;
        auto thread = std::move(a->thread_);
        own.unlock();
        if (thread.joinable()) {
#if defined(_WIN32) && defined(_MSC_VER) // There the C runtime holds the library.
            thread.detach();
#else
            thread.join(); // One transform at most.
#endif
        }
    }
}

ResponseAnalysis::~ResponseAnalysis() {
    {
        auto& r = registry();
        const std::lock_guard lock(r.mutex);
        (previous_ ? previous_->next_ : r.head) = next_;
        if (next_)
            next_->previous_ = previous_;
    }
    {
        const std::lock_guard lock(shared_->mutex);
        shared_->stopping = true;
        shared_->pending.reset();
        shared_->cancel = true;
    }
    if (thread_.joinable())
        thread_.join();
}

ResponseAnalysis::Answer
ResponseAnalysis::request(const std::shared_ptr<const Configuration>& filter,
                          std::uint64_t identity, const std::shared_ptr<const Configuration>& other,
                          std::uint64_t other_identity) {
    Answer answer;
    const std::lock_guard lock(shared_->mutex);
    static_cast<Result&>(answer) = ask(filter, identity, true);
    if (filter)
        answer.other = ask(other, other_identity, answer.state == State::ready);
    return answer;
}

ResponseAnalysis::Result ResponseAnalysis::ask(const std::shared_ptr<const Configuration>& filter,
                                               std::uint64_t identity, bool start) {
    Result answer;
    answer.identity = identity;
    if (!filter)
        return answer;
    if (const auto* k = shared_->find(identity)) {
        answer.state = k->response ? State::ready : State::failed;
        answer.response = k->response;
        try {
            if (!k->response && k->failure.empty())
                answer.failure =
                    "Convolver ran out of memory analysing this filter. It still plays.";
            else
                answer.failure = k->failure;
        } catch (const std::bad_alloc&) {
            // The caller can still see State::failed when there is no room for text.
        }
        return answer;
    }
    answer.state = State::analysing;
    if (!start || shared_->stopping)
        return answer;
    if (shared_->working == identity && !shared_->cancel)
        return answer;
    shared_->pending = filter;
    shared_->pending_identity = identity;
    if (shared_->working) // Another filter's analysis: the newest request wins.
        shared_->cancel = true;
    if (shared_->running)
        return answer;
    // A thread that ran out of work has returned, or is returning without
    // the lock, so joining it here takes no time.
    if (thread_.joinable())
        thread_.join();
    try {
        shared_->running = true;
        thread_ = std::thread([shared = shared_] { run(shared); });
    } catch (const std::exception&) { // No thread: say so rather than wait for ever.
        shared_->running = false;
        shared_->pending.reset();
        answer.state = State::failed;
        answer.failure = "Convolver could not start the analysis: the system has no thread for it.";
    }
    return answer;
}

void ResponseAnalysis::cancel() {
    const std::lock_guard lock(shared_->mutex);
    shared_->pending.reset();
    if (shared_->working)
        shared_->cancel = true;
}

bool ResponseAnalysis::running() const {
    const std::lock_guard lock(shared_->mutex);
    return shared_->running;
}

std::uint64_t ResponseAnalysis::finished() const {
    const std::lock_guard lock(shared_->mutex);
    return shared_->finished;
}

void ResponseAnalysis::run(std::shared_ptr<Shared> shared) {
    lower_priority();
    auto& s = *shared;
    std::unique_lock lock(s.mutex);
    while (s.pending && !s.stopping) {
        const auto filter = std::exchange(s.pending, nullptr);
        const auto identity = s.pending_identity;
        if (s.find(identity))
            continue;
        s.working = identity;
        s.cancel = false;
        lock.unlock();
        Shared::Kept result;
        result.identity = identity;
        bool cancelled = false;
        try {
            result.response = std::make_shared<const FilterResponse>(
                analyse_response(*filter, ResponseOptions{}, &s.cancel));
        } catch (const ResponseCancelled&) {
            cancelled = true;
        } catch (const std::bad_alloc&) {
            // Leave both fields empty. The caller supplies the memory diagnostic.
        } catch (const std::exception& e) {
            try {
                std::string_view why = e.what();
                constexpr std::string_view prefix = "response analysis: ";
                if (why.starts_with(prefix))
                    why.remove_prefix(prefix.size());
                result.failure = "Convolver could not analyse this filter: " + std::string(why) +
                                 ". It still plays.";
            } catch (const std::bad_alloc&) {
                // Formatting can also exhaust memory. Use the same empty result.
            }
        }
        lock.lock();
        s.working.reset();
        ++s.finished;
        if (!cancelled)
            s.keep(std::move(result));
    }
    s.running = false;
}

} // namespace convolver
