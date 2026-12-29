// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2 step 7: the plug-in windows' response analysis, off the host's
// threads. The design ("Data flow" in
// docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md): the
// window asks only while its Response workspace is shown, by the identity of
// the configuration that plays; the control side hands the shared, immutable
// configuration to a low-priority thread, which computes analyse_response()
// and nothing that a load, a switch or matching waits for. Results are kept
// by identity, so switching back to a filter shown before redraws at once and
// a window never shows another filter's response.
#pragma once
#include "convolver/engine.hpp"
#include "response.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <thread>

namespace convolver {

// One instance's analyses. Every member is for the control side (any thread,
// never the audio thread); calls may come from several threads at once.
// The thread is started on demand and returns once it has nothing to do, so
// an instance whose window is never shown costs nothing. The destructor
// cancels any analysis and waits for the thread, which takes at most one
// transform (a few tens of milliseconds for a 30 s filter), so a plug-in
// that closes mid-analysis leaves nothing running in its library.
class ResponseAnalysis {
  public:
    enum class State {
        none,      // No filter to analyse.
        analysing, // Asked for and not ready yet: the window says "Analysing…".
        ready,     // `response` holds the analysis.
        failed,    // `failure` says why, in plain words.
    };
    struct Result {
        State state = State::none;
        std::shared_ptr<const FilterResponse> response;
        std::string failure;
        std::uint64_t identity = 0; // The filter's, as asked.
    };
    // The playing filter's, and of the filter it is compared with (EDGE-4),
    // which is none while there is no comparison.
    struct Answer : Result {
        Result other;
    };
    // How many analyses are kept: the playing filter's and the one compared
    // with it or, without a comparison, the one before it, so a switch
    // between two list entries or two versions redraws at once.
    static constexpr std::size_t kept = 2;

    ResponseAnalysis();
    ~ResponseAnalysis();
    ResponseAnalysis(const ResponseAnalysis&) = delete;
    ResponseAnalysis& operator=(const ResponseAnalysis&) = delete;

    // The response of `filter`, whose configuration_identity() is
    // `identity`: ready when it is kept, otherwise analysing, and the
    // thread starts on it, in place of any other filter's analysis (newest
    // request first). A null filter is none. `other` is the filter compared
    // with it, whose analysis starts only once the playing one's is ready,
    // so it never delays or cancels that; what is kept of either stays kept
    // while both are asked for.
    Answer request(const std::shared_ptr<const Configuration>& filter, std::uint64_t identity,
                   const std::shared_ptr<const Configuration>& other = nullptr,
                   std::uint64_t other_identity = 0);
    // The window closed or stopped showing Response: the analysis in
    // progress stops and nothing waits. What is kept stays kept.
    void cancel();
    // The library is closing (unloaded, or the process ends): every
    // instance's analysis stops, leaked instances' included, and their
    // threads are waited for, so none runs code the host is about to unload
    // (ROBUST-20's case, for this thread). No analysis starts afterwards in
    // an instance that already exists. A static object's destructor calls
    // it; tests may too. On Windows with Microsoft's C runtime, which holds
    // the library while a thread it started runs, nothing is waited for,
    // as for the reclaimer (host_processor.cpp).
    static void close_all() noexcept;
    // For tests: whether the thread is running, and how many analyses it
    // has finished or cancelled since construction.
    bool running() const;
    std::uint64_t finished() const;

    // Internal, for the closer at exit or unload (response_worker.cpp).
    struct Registry;
    static void close(Registry&) noexcept;

  private:
    struct Shared;
    static Registry& registry() noexcept;
    // Under the lock: what is known of one filter, and the thread started on
    // it when nothing is. Whether it is still being analysed is in the state.
    Result ask(const std::shared_ptr<const Configuration>& filter, std::uint64_t identity,
               bool start);
    static void run(std::shared_ptr<Shared> shared);
    std::shared_ptr<Shared> shared_;
    std::thread thread_;
    ResponseAnalysis* previous_ = nullptr; // In the registry's list.
    ResponseAnalysis* next_ = nullptr;
};

} // namespace convolver
