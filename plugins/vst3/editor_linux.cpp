// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 and VST3-13 (built only with CONVOLVER_BUILD_LINUX_WINDOW;
// docs/project/plans/2026-12-22-linux-plugin-window.md): Convolver's window
// on Linux. The view has no controls itself.
// It puts one plain window, the holder, in the host's X11 window
// (plugins/window/holder.hpp), starts the window program that ships beside
// the plug-in's library (program.hpp) with the holder to put its controls
// in, and answers the program's messages (messages.hpp) with the calls the
// macOS and Windows views make on the controller. So no toolkit is loaded
// into the host, the X11 client library only when a host opens the window,
// and a window program that fails, hangs or is killed leaves the host, the
// host's window and the audio as they were.
//
// Who owns which state and for how long is the plan's "Who owns what",
// which this file follows: the host process's facts are the three statics
// below, the instance's are the controller's, and everything else belongs
// to one opening of the view (Opening), made at attached() and gone at
// removed(): the holder and its X11 connection among them. The host's X11
// window is the one source of the window's size and lifetime, which the
// holder follows and the program after it: the view sends no sizes.
//
// Everything here runs on the host's UI thread, driven by the host's run
// loop (Linux::IRunLoop): the program's socket and the X11 connection when
// they are readable, and a timer that sends the summary when it has
// changed. Nothing waits for the program.
#include "comparison_view.hpp"
#include "editor.hpp"
#include "gain_rules.hpp"
#include "holder.hpp"
#include "messages.hpp"
#include "pluginterfaces/gui/iplugview.h"
#include "processor.hpp"
#include "program.hpp"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "summary.hpp"
#include "text.hpp"
#include "window_model.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace convolver::vst3 {
namespace {
using namespace Steinberg;
using namespace Steinberg::Vst;
using Clock = std::chrono::steady_clock;

// The small window is the top line, two filters compared, the message under
// them, the playback settings and the speakers: the window programs' least size at a desktop
// scale of 100% (a program that needs more says so, and the host is asked
// once).
constexpr int32 opening_width = static_cast<int32>(view::layout::width);
constexpr int32 opening_height = 620;
// A program that has not shown its window by then is stopped.
constexpr auto most_start = std::chrono::seconds(10);
// A program that has not read for this long is said so in the log, once.
constexpr auto slow_reader = std::chrono::seconds(10);
// The most messages from the program that one call from the host's run loop
// handles.
constexpr int most_messages = 16;
// The playback settings' parameters, in window::Setting's order.
constexpr std::array<ParamID, window::setting_count> setting_ids{
    gain_id, gain_mode_id, mix_id, latency_id, width_id, match_loudness_id, report_filter_delay_id};
constexpr std::array<const char*, window::setting_count> setting_names{
    view::words::gain,
    view::words::gain_mode,
    view::words::mix,
    view::words::latency,
    view::words::width,
    view::words::match_loudness,
    view::words::report_filter_delay};

// The host process's facts.
void anchor() {}
// The window programs beside this library in the order to try them (Qt 6's,
// then GTK 4's), looked for once: the view, its offer (create_editor()) and
// Status (has_editor()) then always agree, and Status, which asks often,
// reads no folder. Empty when there is none.
const std::vector<std::string>& programs() {
    static const std::vector<std::string> found =
        window::face_programs(window::module_folder(reinterpret_cast<const void*>(&anchor)));
    return found;
}
std::size_t place_of(const std::string& path) {
    const auto& all = programs();
    return static_cast<std::size_t>(std::find(all.begin(), all.end(), path) - all.begin());
}
// The first of them not shown unable to run in this host's run (its toolkit
// is not installed, say), which is the one a window starts; past the last
// when none can. Moved on only by the evidence that sets `unavailable` for
// a lone program (stop()), and back by a program that shows a window.
std::atomic<std::size_t> able{0};
// Why each program before `able` cannot run, for the log when none can.
std::mutex unable_lock;
std::vector<std::string>& unable() {
    static std::vector<std::string> why(programs().size());
    return why;
}
// What the system's loader ends a program with when a library is missing.
constexpr const char* no_library = "exited with status 127";
// The desktop library a window program is built on, where that is known.
std::string toolkit_of(const std::string& path) {
    if (path.ends_with("-qt6"))
        return "Qt 6";
    if (path.ends_with("-gtk4"))
        return "GTK 4";
    return {};
}
// No window can be shown in this host's run. Set only by evidence about the
// whole process (cannot_here()), cleared by any window that shows.
std::atomic<bool> unavailable{false};
// A window has been shown in this host's run: this host and this desktop
// can show one, so no later failure is evidence about the whole process.
std::atomic<bool> shown_once{false};

class Editor final : public EditorView, public Linux::IEventHandler, public Linux::ITimerHandler {
  public:
    explicit Editor(Controller& owner) : EditorView(&owner), controller_(owner) {
        rect = ViewRect(0, 0, opening_width, opening_height);
    }
    ~Editor() override {
        detach();
    }
    Editor(const Editor&) = delete;
    Editor& operator=(const Editor&) = delete;

    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
        return type && std::strcmp(type, kPlatformTypeX11EmbedWindowID) == 0 ? kResultTrue
                                                                             : kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent, FIDString type) override;
    tresult PLUGIN_API removed() override {
        detach();
        return EditorView::removed();
    }
    // onSize() is EditorView's: the host's size is kept for getSize(), and
    // the program reads its window's size from the host's X11 window.
    tresult PLUGIN_API canResize() override {
        return kResultTrue;
    }
    tresult PLUGIN_API checkSizeConstraint(ViewRect* size) override {
        if (!size)
            return kInvalidArgument;
        const ViewRect least =
            opening_ ? opening_->least : ViewRect(0, 0, opening_width, opening_height);
        if (size->getWidth() < least.getWidth())
            size->right = size->left + least.getWidth();
        if (size->getHeight() < least.getHeight())
            size->bottom = size->top + least.getHeight();
        return kResultTrue;
    }
    void PLUGIN_API onFDIsSet(Linux::FileDescriptor /*fd*/) override {
        // What a message leads to calls the host (an edit, a request for
        // room, a restart), and a host may close the window and let go of
        // the view in answer: the view stays until this call is over.
        const IPtr<Editor> self(this);
        read();
    }
    void PLUGIN_API onTimer() override;

    OBJ_METHODS(Editor, EditorView)
    DEFINE_INTERFACES
    DEF_INTERFACE(Linux::IEventHandler)
    DEF_INTERFACE(Linux::ITimerHandler)
    END_DEFINE_INTERFACES(EditorView)
    REFCOUNT_METHODS(EditorView)

  private:
    // One opening is in one of these (the plan's "One opening").
    enum class State {
        detached, // No opening: not in the host's window.
        starting, // The program runs and has the summary; no window yet.
        active,   // Its window is shown.
        // No window: the holder says so. The program is started again
        // when the X server says the host has shown its window (look()).
        stopped,
    };
    // What belongs to one opening, from attached() to removed(): made fresh
    // each time, so nothing of an earlier opening (what its controls
    // needed, whether the host was asked for room, a request's number) can
    // reach a later one.
    // NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): one for each open window.
    struct Opening {
        IPtr<Linux::IRunLoop> loop;
        bool timed = false;   // The host's loop took the timer.
        bool watched = false; // The host's loop took the program's socket.
        bool looking = false; // The host's loop took the X11 connection.
        // The plain window in the host's that the program's window sits in,
        // with its X11 connection: the opening's, whatever its programs do.
        std::unique_ptr<window::Holder> holder;
        // The host's window has gone, or the X11 connection has: nothing
        // can be shown until the host makes a new window.
        bool nowhere = false;
        std::unique_ptr<window::Program> program;
        std::string path;
        bool greeted = false;
        // What the program's controls need, in the screen's pixels: the
        // opening size until the program says.
        ViewRect least{0, 0, opening_width, opening_height};
        bool asked = false; // The host was asked for that room, once.
        Clock::time_point started;
        // What the program said of itself before it ended.
        std::string said;
        bool cannot_run = false;  // "failed": it cannot run in this host's run at all.
        bool this_time = false;   // "missed": the host's window had gone.
        bool host_closed = false; // "closed": the host closed its window first.
        // The request number the newest summary carries, and its value at
        // the last restore: a file choice must carry the first, a Bypass
        // change at least the second.
        std::uint64_t request = 1;
        std::uint64_t since_restore = 1;
        std::uint64_t restored_at = 0;   // The processor's stamp when last looked at.
        std::optional<std::string> sent; // The summary the program has.
        // A send found the program gone. What it sent before it went (why
        // it could show no window, say) is read before it is judged.
        bool gone = false;
        std::optional<Clock::time_point> no_room_since;
        bool slow_logged = false;
        // Which settings the program was last told take no changes (in
        // window::Setting's order), and how many texts typed in a box were
        // refused.
        std::array<bool, window::setting_count> fixed{};
        std::uint32_t refused = 0;
        // What the window has a screen reader say, and the outcome of a
        // load asked for in the window that the next summary is to say.
        window::Said reader;
        std::optional<bool> loaded;
        bool loaded_beside = false; // It was a file to compare with.
        // EDGE-20: the question or notice about the speakers.
        window::Asking asking;
        // PLUG-119: the note beside Gain mode after Manual was chosen in
        // this window, until Gain, Gain mode or the filter changes.
        ManualGainNote manual_note;
        // EDGE-4: the note in the description's place, and which side played
        // in the last summary, of two that it showed.
        view::ComparisonNote comparison_note;
        std::optional<std::size_t> played;
    };

    // Ends the opening: stops the program, leaves the host's run loop.
    void detach();
    // Stops the program, if any, and no longer listens to it; says how it
    // ended, whether it could be collected and, if not, whether it will be
    // once it has ended (window::Program::awaited()).
    struct Ending {
        std::string how;
        bool collected = true;
        bool awaited = false;
    };
    Ending end_program();
    // end_program(), and leaves the host's run loop.
    Ending halt();
    // Starts the opening's program in the holder, listens to it and says
    // hello. Why it could not, or nothing.
    std::string launch();
    // Deals with what the X server has said (Holder::look()). The host
    // showing its window again starts the program of a stopped opening
    // again: the user reopening the window is the retry, in a host that
    // only hides its window too, which tells the view nothing.
    void look();
    // Has the holder say what a stopped opening is, and nothing otherwise.
    void note();
    // The program ended, or did what only a broken one does (`fault`, empty
    // for none): the opening is Stopped, the log says why, and the failure
    // goes no further than its evidence.
    void stop(const std::string& fault);
    // Evidence, before any window, that the opening's program cannot run in
    // this host's run (`why`): the next program in programs() is started in
    // its place, in this opening and in every later one, and where there is
    // none left, no window can be shown here (cannot_here()). Each program
    // is tried once: nothing is started again that has shown it cannot run.
    void passed_over(const std::string& path, const std::string& why);
    // Evidence that no window can be shown in this host's run: says so in
    // the log, and has the view not offered again and Status stop naming
    // the window's chooser (has_editor()), unless a window has been shown
    // in this run. Always kResultFalse, for attached().
    tresult cannot_here(const std::string& why);
    // This opening failed, for a reason of its own: says so in the log and
    // holds nothing against another instance or the next opening. Always
    // kResultFalse.
    tresult not_now(const std::string& why);
    // Notes a restore since the last look: requests made before it are old.
    void note_restore();
    // Sends the summary if it differs from what the program has.
    void send_summary();
    // Reads what the program has sent, at most `most_messages` of it.
    void read();
    // send_summary() and then, if it found the program gone, read().
    void tell();
    void handle(const window::Message& message);
    // The settings as the controller has them, and the host's side of
    // their edits (the plan's "The small window's settings").
    window::SettingsNow settings_now();
    view::SettingEdits::Host host_edits();
    // What the user did to a setting in the window.
    void change(std::uint64_t number, const window::Edit& edit);
    // And to a tick box, by one edit, so that the host records one change.
    void tick(window::Setting setting, bool on);
    // EDGE-20: what the user pressed in the speakers' rows or beside the
    // message.
    void press(std::uint64_t number, const window::Press& press);
    // EDGE-4: what the user did to the filters compared or chose in the
    // filter menu, and an edit of theirs passed on.
    void compare(std::uint64_t number, const std::string& name, ComparisonEdit edit);
    void send_comparison(const ComparisonEdit& edit);
    // PLUG-119: Manual chosen in the window's Gain mode menu
    // (gain_rules.hpp). False when there is no gain to take over, and
    // Manual is a choice like any other.
    bool choose_manual();
    void read_manual(const HostReport* report, const window::SettingsNow& now);

    // The X11 connection's place in the host's run loop. A handler of its
    // own: leaving the loop names only the handler, and the program's
    // socket comes and goes while the connection stays.
    class Display final : public Linux::IEventHandler {
      public:
        explicit Display(Editor& editor) : editor_(editor) {}
        void PLUGIN_API onFDIsSet(Linux::FileDescriptor /*fd*/) override {
            const IPtr<Editor> self(&editor_); // As in the editor's own.
            editor_.look();
        }
        tresult PLUGIN_API queryInterface(const TUID _iid, void** obj) override {
            QUERY_INTERFACE(_iid, obj, FUnknown::iid, Linux::IEventHandler)
            QUERY_INTERFACE(_iid, obj, Linux::IEventHandler::iid, Linux::IEventHandler)
            *obj = nullptr;
            return kNoInterface;
        }
        // Part of the editor, and kept as long.
        uint32 PLUGIN_API addRef() override {
            return editor_.addRef();
        }
        uint32 PLUGIN_API release() override {
            return editor_.release();
        }

      private:
        Editor& editor_;
    };

    Controller& controller_;
    // At most one edit is open with the host, and none outlives the
    // program, the opening or a restore (end_program(), note_restore()).
    view::SettingEdits edits_{host_edits()};
    Display display_{*this};
    State state_ = State::detached;
    std::optional<Opening> opening_;
};

tresult PLUGIN_API Editor::attached(void* parent, FIDString type) {
    if (!parent || isPlatformTypeSupported(type) != kResultTrue)
        return kResultFalse;
    const IPtr<Editor> self(this); // As in onFDIsSet(): the log and the report may call the host.
    detach();                      // A host that attaches again without removing first.
    Opening& o = opening_.emplace(Opening{});
    o.loop = FUnknownPtr<Linux::IRunLoop>(plugFrame);
    if (!o.loop) {
        opening_.reset();
        return cannot_here("this host gives plug-ins no run loop (VST3's Linux::IRunLoop)");
    }
    // Without the timer the window would not follow the plug-in, and a
    // program that never shows its window would never be stopped.
    if (o.loop->registerTimer(this, view::refresh_ms) != kResultOk) {
        opening_.reset();
        return not_now("this host's run loop did not take the window's timer");
    }
    o.timed = true;
    window::Holder::Problem problem;
    o.holder = window::Holder::make(
        static_cast<unsigned long>(reinterpret_cast<std::uintptr_t>(parent)), problem);
    if (!o.holder) {
        detach();
        return problem.whole_host ? cannot_here(problem.why) : not_now(problem.why);
    }
    if (o.loop->registerEventHandler(&display_, o.holder->descriptor()) != kResultOk) {
        detach();
        return not_now("this host's run loop did not take the window's X11 connection");
    }
    o.looking = true;
    if (const std::string why = launch(); !why.empty()) {
        detach();
        return not_now(why);
    }
    o.restored_at = controller_.restored_at();
    state_ = State::starting;
    // Queued for the program before it reads: it shows the summary as it
    // opens.
    tell();
    look();        // What came in with the X server's answers while the holder was made.
    if (!opening_) // The report's own callbacks closed the window.
        return kResultFalse;
    const tresult result = EditorView::attached(parent, type);
    if (result != kResultOk)
        detach();
    return result;
}

Editor::Ending Editor::end_program() {
    // The host is not left holding an edit for a window that has gone.
    edits_.close();
    if (!opening_)
        return {};
    Opening& o = *opening_;
    if (o.loop && o.watched)
        o.loop->unregisterEventHandler(this);
    o.watched = false;
    if (!o.program)
        return {};
    Ending ending{o.program->stop(), o.program->collected(), o.program->awaited()};
    o.program.reset();
    return ending;
}

Editor::Ending Editor::halt() {
    if (!opening_)
        return {};
    const Ending ending = end_program();
    // Ending an open edit calls the host, which may remove the view again.
    if (!opening_)
        return ending;
    Opening& o = *opening_;
    if (o.loop && o.timed)
        o.loop->unregisterTimer(this);
    o.timed = false;
    if (o.loop && o.looking)
        o.loop->unregisterEventHandler(&display_);
    o.looking = false;
    o.loop = nullptr;
    return ending;
}

std::string Editor::launch() {
    Opening& o = *opening_;
    // Nothing of an earlier program of this opening reaches this one.
    o.greeted = o.cannot_run = o.this_time = o.host_closed = o.gone = o.slow_logged = false;
    o.said.clear();
    o.sent.reset();
    o.no_room_since.reset();
    const auto& all = programs();
    const std::size_t first = able.load();
    o.path = first < all.size() ? all[first] : std::string();
    std::string error = all.empty() ? "no window program is installed beside the plug-in"
                                    : "none of the window programs beside the plug-in can run here";
    if (!o.path.empty())
        o.program = window::Program::start(o.path, o.holder->window(), error);
    if (!o.program)
        return error;
    const std::string name = "the window program " + o.path;
    // A window nobody listens to would show and answer nothing.
    if (!o.loop || o.loop->registerEventHandler(this, o.program->socket()) != kResultOk)
        return "this host's run loop did not take the socket of " + name + ", which " +
               end_program().how;
    o.watched = true;
    o.started = Clock::now();
    switch (o.program->send(window::Kind::hello, window::number(window::protocol_version))) {
    case window::Sent::sent:
        break;
    case window::Sent::gone:
        // Ended already (a missing library ends it in the loader within a
        // millisecond). Not judged here: what it said before it went is
        // read first, and the same ending gets the same verdict whether it
        // is seen now or a moment later on the socket (tell(), stop()).
        o.gone = true;
        break;
    case window::Sent::no_room:
        return name + " did not take its first message and " + end_program().how;
    }
    return {};
}

void Editor::look() {
    if (!opening_ || !opening_->holder)
        return;
    Opening& o = *opening_;
    const window::Holder::Seen seen = o.holder->look();
    if (seen.lost) {
        if (!o.looking)
            return;
        // A descriptor that has failed would be readable for ever.
        o.loop->unregisterEventHandler(&display_);
        o.looking = false;
        o.nowhere = true;
        controller_.log("Convolver's window lost its connection to the X11 display. It comes back "
                        "when the host makes a new plug-in window; the host's own controls work "
                        "meanwhile.");
        return;
    }
    if (seen.gone)
        o.nowhere = true;
    // The view stays attached in a host that only hides its window.
    // The next summary closes any dialog opened before the hide.
    if (seen.closed) {
        ++o.request;
        o.asking.drop();
        edits_.close();
        if (!opening_)
            return;
    }
    if (!seen.shown || state_ != State::stopped || o.nowhere)
        return;
    // Not where no window can be shown in this host's run at all.
    if (unavailable.load())
        return note();
    if (const std::string why = launch(); !why.empty()) {
        not_now(why);
        return;
    }
    state_ = State::starting;
    note();
    tell();
}

void Editor::note() {
    if (!opening_ || !opening_->holder)
        return;
    using Note = window::Holder::Note;
    opening_->holder->say(state_ != State::stopped || opening_->nowhere ? Note::none
                          : unavailable.load()                          ? Note::cannot
                                                                        : Note::stopped);
}

void Editor::detach() {
    if (!opening_)
        return;
    const bool ran = opening_->program != nullptr;
    const std::string path = opening_->path;
    // The program first, then the opening's X11 connection, and with it
    // the holder.
    const Ending ending = halt();
    opening_.reset();
    state_ = State::detached;
    // What becomes of a program that was not collected is said only as far
    // as it is known: one that was not left for the collecting thread (the
    // kernel would not wait for it, or there was no memory to list it) may
    // have ended or still be running, and is no one's here.
    if (ran && !ending.collected)
        controller_.log(
            "Convolver's window closed, but the window program " + path + " " + ending.how +
            (ending.awaited ? ". It is collected when it ends."
                            : ". Convolver cannot collect it: it is left to the host."));
}

void Editor::passed_over(const std::string& path, const std::string& why) {
    // A window has been shown in this host: this one's fault is its own.
    if (shown_once) {
        not_now(why);
        return;
    }
    const auto& all = programs();
    const std::size_t place = place_of(path);
    std::string every;
    {
        const std::lock_guard<std::mutex> lock(unable_lock);
        if (place < unable().size())
            unable()[place] = why;
        for (const std::string& one : unable())
            if (!one.empty())
                every += (every.empty() ? "" : "; ") + one;
    }
    const std::size_t next = std::min(std::max(able.load(), place + 1), all.size());
    able = next;
    if (next >= all.size()) {
        cannot_here(all.size() > 1 ? "none of its window programs can run here: " + every : why);
        return;
    }
    controller_.log("Convolver's window: " + why +
                    ", so it is not started again until the host is restarted. The window "
                    "program " +
                    all[next] + " is started in its place.");
    if (!opening_ || opening_->program || opening_->nowhere)
        return;
    if (const std::string failed = launch(); !failed.empty()) {
        not_now(failed);
        return;
    }
    state_ = State::starting;
    tell();
}

// No window can be shown in this host's run: the log says why, once.
void give_up(Controller& controller, const std::string& why) {
    unavailable = true;
    controller.log("Convolver's window cannot be shown: " + why +
                   ". The host's own controls still work; the window is not offered again "
                   "until the host is restarted.");
    // Status and the report then say how to load a filter without the
    // window, and the host is told that they changed.
    static_cast<void>(controller.report());
}

tresult Editor::cannot_here(const std::string& why) {
    // A window has been shown in this host: this one's fault is its own.
    if (shown_once)
        return not_now(why);
    give_up(controller_, why);
    return kResultFalse;
}

tresult Editor::not_now(const std::string& why) {
    controller_.log("Convolver's window could not be shown this time: " + why +
                    ". Close and reopen the plug-in's window to try again; the host's own "
                    "controls work meanwhile.");
    return kResultFalse;
}

void Editor::stop(const std::string& fault) {
    if (!opening_ || !opening_->program)
        return;
    const State was = state_;
    const Opening& o = *opening_;
    const std::string path = o.path, said = o.said;
    const bool cannot_run = o.cannot_run, this_time = o.this_time, host_closed = o.host_closed;
    const Ending ending = end_program();
    // Ending an open edit calls the host, which may have removed the view.
    if (!opening_)
        return;
    state_ = State::stopped;
    // The host closed its window before telling the view: nothing is wrong,
    // and there is no window to show anything in.
    if (host_closed) {
        opening_->nowhere = true;
        return;
    }
    std::string text = "the window program " + path + " ";
    if (fault.empty())
        // Still running with its end of the socket closed.
        text += ending.how == "was stopped" ? "closed its connection and was stopped" : ending.how;
    else
        text += fault + (ending.collected ? " and was stopped" : "; it " + ending.how);
    if (!said.empty())
        text += " (" + said + ")";
    if (was == State::active) {
        controller_.log("Convolver's window closed: " + text +
                        ". Close and reopen the plug-in's window to start it again.");
    } else {
        // Before any window. Evidence about the whole process: the program
        // says it cannot run here, ends by itself without a word (a desktop
        // library it needs is missing), or is another version's. Anything
        // else (a crash, a hang, a broken message, the host's window gone)
        // is this opening's.
        const bool by_itself = fault.empty() && ending.how.starts_with("exited with status");
        const bool other_version = fault == "is from another version of Convolver";
        if (!this_time && (cannot_run || by_itself || other_version)) {
            if (by_itself && ending.how == no_library)
                if (const std::string toolkit = toolkit_of(path); !toolkit.empty())
                    text += ", as a program does when a library it needs is not installed (it "
                            "needs " +
                            toolkit + ")";
            passed_over(path, text);
        } else {
            not_now(text);
        }
    }
    // The holder says so, in the host's window itself. The user reopening
    // the window is the retry (look()).
    note();
}

void Editor::note_restore() {
    if (!opening_)
        return;
    const auto at = controller_.restored_at();
    if (at == opening_->restored_at)
        return;
    opening_->restored_at = at;
    opening_->since_restore = ++opening_->request;
    opening_->asking.drop();
    // An edit begun on the project that was replaced is over.
    edits_.close();
}

window::SettingsNow Editor::settings_now() {
    window::SettingsNow now;
    for (std::size_t i = 0; i < setting_ids.size(); ++i) {
        Parameter* p = controller_.getParameterObject(setting_ids[i]);
        if (!p)
            continue;
        window::SettingNow& one = now.*window::each_setting[i];
        one.value = p->toPlain(controller_.getParamNormalized(setting_ids[i]));
        one.minimum = p->toPlain(0);
        one.maximum = p->toPlain(1);
        const int32 steps = p->getInfo().stepCount;
        if ((p->getInfo().flags & ParameterInfo::kIsList) == 0 || steps < 1)
            continue;
        for (int32 entry = 0; entry <= steps; ++entry) {
            String128 name{};
            p->toString(p->toNormalized(entry), name);
            one.entries.push_back(from_string128(name));
        }
    }
    return now;
}

view::SettingEdits::Host Editor::host_edits() {
    return {[this](std::size_t i) {
                if (i < setting_ids.size())
                    controller_.beginEdit(setting_ids[i]);
            },
            [this](std::size_t i) {
                if (i < setting_ids.size())
                    controller_.endEdit(setting_ids[i]);
            },
            [this](std::size_t i, double value) {
                Parameter* p = i < setting_ids.size()
                                   ? controller_.getParameterObject(setting_ids[i])
                                   : nullptr;
                if (p)
                    controller_.edit_from_window(setting_ids[i], p->toNormalized(value));
            }};
}

void Editor::change(std::uint64_t number, const window::Edit& edit) {
    using Action = window::Edit::Action;
    const auto i = static_cast<std::size_t>(edit.setting);
    if (!opening_ || i >= setting_ids.size())
        return;
    note_restore();
    if (!opening_)
        return;
    if (number < opening_->since_restore) {
        edits_.close();
        // One line for a drag, not one for each place it passed.
        if (edit.action != Action::move && edit.action != Action::end)
            controller_.log(std::string("A change to ") + setting_names[i] +
                            " made in Convolver's window before the project was restored was "
                            "not applied.");
        return;
    }
    // The window was told that the setting takes no changes: one made
    // before it showed that is dropped, and an open edit of it ends.
    if (opening_->fixed[i]) {
        edits_.hold(i);
        return;
    }
    const window::SettingsNow now = settings_now();
    const window::SettingNow& setting = now.*window::each_setting[i];
    switch (edit.action) {
    case Action::begin:
        return edits_.begin(i);
    case Action::move:
        return edits_.set(i, window::value_at(edit.setting, edit.position, setting));
    case Action::end:
        if (edits_.open(i))
            edits_.close();
        return;
    case Action::reset: {
        Parameter* p = controller_.getParameterObject(setting_ids[i]);
        if (p)
            edits_.reset(i, p->toPlain(p->getInfo().defaultNormalizedValue));
        return;
    }
    case Action::choose:
        // The menus' entries never change: an entry past the last is not a
        // late choice, and is not passed on.
        if (edit.entry >= setting.entries.size())
            return;
        // Manual, from a mode that sets the gain itself: the gain that
        // plays is taken over with it, or the choice is refused.
        if (edit.setting == window::Setting::gain_mode && edit.entry == 0 &&
            std::lround(setting.value) != 0 && choose_manual())
            return;
        edits_.set(i, edit.entry);
        return;
    case Action::typed: {
        edits_.typing(i);
        const auto typed = edits_.commit(i, edit.text, setting.minimum, setting.maximum);
        // Passing the value on calls the host, which may close the window.
        if (opening_ && typed.outcome == view::SettingEdits::Typed::Outcome::refused)
            ++opening_->refused;
        return;
    }
    case Action::tick:
    case Action::untick:
        return tick(edit.setting, edit.action == Action::tick);
    }
}

void Editor::tick(window::Setting setting, bool on) {
    edits_.close(); // Ends an open edit, which tells the host.
    if (!opening_)
        return;
    if (setting == window::Setting::match_loudness) {
        // EDGE-14: it takes Gain and its mode with it, from the gain that
        // plays now, as in the other windows
        // (ManualGainNote::match_loudness()).
        const auto report = controller_.report();
        if (!opening_)
            return;
        read_manual(report ? &*report : nullptr, settings_now());
        const auto chosen = opening_->manual_note.match_loudness(
            report ? report->reverb.match_gain : MatchGain{}, on);
        if (chosen.refused) {
            ++opening_->refused;
            return;
        }
        if (chosen.gain_db) {
            controller_.manual_from_window(*chosen.gain_db, on);
            return;
        }
    }
    const ParamID id = setting_ids[static_cast<std::size_t>(setting)];
    controller_.beginEdit(id);
    controller_.edit_from_window(id, on ? 1.0 : 0.0);
    controller_.endEdit(id);
}

void Editor::press(std::uint64_t number, const window::Press& press) {
    using What = window::Press::What;
    note_restore();
    if (!opening_)
        return;
    if (number < opening_->since_restore) {
        // (An answer needs no line: its question went with the project.)
        if (press.what != What::yes && press.what != What::no)
            controller_.log("A change to the speakers made in Convolver's window before the "
                            "project was restored was not applied.");
        return;
    }
    // The speakers as they are now, not as the last summary had them.
    const auto report = controller_.report();
    if (!opening_)
        return;
    const auto answer = opening_->asking.pressed(press, report ? &*report : nullptr);
    if (answer.filters)
        return send_comparison(*answer.filters);
    const auto& edit = answer.outputs;
    if (!edit)
        return;
    // Tells the host that the project changed, and the host may close the
    // window in answer.
    const Advice why = controller_.edit_outputs(*edit);
    if (why.empty())
        return;
    controller_.log("Convolver's window: " + why.problem + ". " + why.fix);
    if (opening_)
        ++opening_->refused;
}

void Editor::compare(std::uint64_t number, const std::string& name, ComparisonEdit edit) {
    note_restore();
    if (!opening_)
        return;
    if (number < opening_->since_restore) {
        controller_.log("A change to the filters compared, made in Convolver's window before the "
                        "project was restored, was not applied.");
        return;
    }
    if (edit.kind == ComparisonEdit::Kind::rename)
        edit.name = view::typed_slot_name(name);
    const auto report = controller_.report();
    if (!opening_)
        return;
    if (report && edit.kind == ComparisonEdit::Kind::rename) {
        // The name it has: left as it was.
        for (const auto& side : report->comparison.sides)
            if (report->comparison.filters == edit.filters && side.letter == edit.letter &&
                side.title == edit.name)
                return;
    }
    if (!opening_->asking.asks_first(edit, report ? &*report : nullptr))
        send_comparison(edit);
}

void Editor::send_comparison(const ComparisonEdit& edit) {
    using Kind = ComparisonEdit::Kind;
    edits_.close(); // Tells the host, which may close the window.
    if (!opening_)
        return;
    if (edit.kind == Kind::remove || edit.kind == Kind::clear_matching)
        opening_->manual_note.ending();
    const Advice refused = controller_.edit_comparison(edit);
    if (!opening_)
        return;
    opening_->comparison_note.acted(refused);
    if (refused.empty())
        return;
    ++opening_->refused;
    opening_->reader.also(opening_->comparison_note.text());
}

void Editor::read_manual(const HostReport* report, const window::SettingsNow& now) {
    opening_->manual_note.read(report ? report->filter_request : 0,
                               report ? report->reported_gain_mode : GainMode::set,
                               report ? report->manual_gain_db : std::nullopt, now.gain_mode.value,
                               now.gain.value, now.match_loudness.value >= 0.5);
}

bool Editor::choose_manual() {
    // The gain that plays now, not the one the last summary was made from.
    const auto report = controller_.report();
    // The report's own callbacks may have closed the window: nothing to
    // choose in.
    if (!opening_)
        return true;
    read_manual(report ? &*report : nullptr, settings_now());
    const ManualGain chosen = opening_->manual_note.choose();
    if (chosen.gain_db) {
        edits_.close(); // Ends an open edit, which tells the host.
        if (!opening_)
            return true;
        // It may change nothing (the host refused the Gain, or restored a
        // project meanwhile): the summary that follows reads the settings
        // again, and the note goes if they are not what it is about.
        controller_.manual_from_window(*chosen.gain_db);
    }
    // Refused: the window rings the bell, as for a text that is not a
    // number. (Its menu is put back by the summary that follows every
    // change, sent even when it says what the last one said.)
    if (chosen.refused && opening_)
        ++opening_->refused;
    return chosen.refused || chosen.gain_db.has_value();
}

void Editor::send_summary() {
    if (!opening_ || !opening_->program)
        return;
    const auto report = controller_.report();
    // The report's own callbacks may have closed the window.
    if (!opening_ || !opening_->program)
        return;
    note_restore();
    if (!opening_ || !opening_->program)
        return;
    Opening& o = *opening_;
    const window::SettingsNow now = settings_now();
    // EDGE-4: when a filter asked for is heard, which only a comparison shows.
    const auto meters =
        report && report->comparison.active ? controller_.meters() : std::optional<HostMeters>();
    window::Summary summary = window::summary_of(report ? &*report : nullptr, now,
                                                 controller_.getParamNormalized(bypass_id) >= 0.5,
                                                 meters ? meters->waiting : std::nullopt);
    if (report)
        o.comparison_note.read(*report, false, true);
    if (!o.comparison_note.text().empty())
        summary.description = o.comparison_note.text();
    std::optional<std::size_t> plays;
    if (summary.compared.shown)
        plays = summary.compared.sides[0].plays ? 0 : 1;
    if (plays && o.played && plays != o.played)
        o.reader.also(summary.compared.sides[*plays].spoken);
    o.played = plays;
    o.asking.show(report ? &*report : nullptr, summary);
    // PLUG-119: the note of a Manual chosen here, in the mode's note's
    // place, as the other windows show it.
    read_manual(report ? &*report : nullptr, now);
    if (!o.manual_note.text().empty())
        summary.gain_mode.note = o.manual_note.text();
    summary.request = o.request;
    summary.since = o.since_restore;
    summary.refused = o.refused;
    // What a screen reader is to say of this report, and of a load asked
    // for in the window that has just finished.
    const auto loaded = std::exchange(o.loaded, std::nullopt);
    if (o.loaded_beside && loaded == true)
        o.reader.also(o.comparison_note.text()); // What to do with the two.
    o.reader.next(report ? &*report : nullptr, loaded, o.loaded_beside);
    summary.said = o.reader.words();
    summary.said_count = o.reader.count();
    // A setting that takes no changes takes no more of an edit that was
    // open: Gain once a Gain mode sets it, Mix once there is no dry
    // signal, Width once it does nothing to the filter. The window program
    // lets go of the slider when it reads this and sends no end of its own.
    // (Ending an edit tells the host, which may close the window.)
    for (const auto& [setting, slider] : {std::pair{window::Setting::gain, &summary.gain},
                                          {window::Setting::mix, &summary.mix},
                                          {window::Setting::width, &summary.width}}) {
        const auto i = static_cast<std::size_t>(setting);
        o.fixed[i] = !slider->takes;
        if (o.fixed[i])
            edits_.hold(i);
        if (!opening_ || !opening_->program)
            return;
    }
    std::string bytes = window::summary(summary);
    if (o.sent == bytes)
        return;
    switch (o.program->send(window::Kind::summary, bytes)) {
    case window::Sent::sent:
        o.sent = std::move(bytes);
        o.no_room_since.reset();
        return;
    case window::Sent::no_room:
        // The program is not reading just now (busy, or stopped by a
        // debugger). Nothing is queued here: the timer tries again with
        // what is true then, and a slow program is never ended for it.
        if (!o.no_room_since)
            o.no_room_since = Clock::now();
        else if (!o.slow_logged && Clock::now() - *o.no_room_since > slow_reader) {
            o.slow_logged = true;
            controller_.log("Convolver's window may be out of date: the window program " + o.path +
                            " has not read its messages for 10 seconds. The plug-in plays as "
                            "the host's Status parameter says.");
        }
        return;
    case window::Sent::gone:
        o.gone = true; // read() comes to its end, after what it sent.
        return;
    }
}

void Editor::handle(const window::Message& message) {
    using window::Kind;
    Opening& o = *opening_;
    if (message.kind == Kind::hello) {
        if (window::read_number(message.payload) != window::protocol_version)
            return stop("is from another version of Convolver");
        o.greeted = true;
        return;
    }
    if (!o.greeted)
        return stop("sent a message before its hello");
    switch (message.kind) {
    case Kind::shown: {
        const auto needs = window::read_size(message.payload);
        if (!needs || needs->width == 0 || needs->height == 0 || needs->width > 32767 ||
            needs->height > 32767)
            return stop("sent a window size that cannot be read");
        o.least =
            ViewRect(0, 0, static_cast<int32>(needs->width), static_cast<int32>(needs->height));
        state_ = State::active;
        shown_once = true;
        // It can run here, whatever another opening's program showed.
        if (const std::size_t place = place_of(o.path); place < able.load())
            able = place;
        const bool asked = o.asked;
        o.asked = true;
        // Another instance's window was given up while this one was
        // starting: a window is on the screen, so the window is offered
        // again and Status names its chooser again.
        if (unavailable.exchange(false)) {
            controller_.log("Convolver's window is shown after all, so it is offered again.");
            static_cast<void>(controller_.report());
            if (!opening_)
                return;
        }
        if (asked)
            return;
        // Once an opening, and only to make room for the controls (a
        // scaled desktop): a size the host has already given that holds
        // them stands, and otherwise the window's size is the host's and
        // the user's alone (PLUG-110). The program takes its size from the
        // host's X11 window, whatever the host answers here.
        ViewRect wanted(0, 0, std::max(rect.getWidth(), o.least.getWidth()),
                        std::max(rect.getHeight(), o.least.getHeight()));
        const ViewRect before = rect;
        if (plugFrame &&
            (wanted.getWidth() != rect.getWidth() || wanted.getHeight() != rect.getHeight()) &&
            plugFrame->resizeView(this, &wanted) == kResultTrue &&
            rect.getWidth() == before.getWidth() && rect.getHeight() == before.getHeight())
            rect = wanted; // Only for a host that resized without calling onSize().
        return;
    }
    case Kind::closed:
        o.host_closed = true;
        return;
    case Kind::load:
    case Kind::load_beside: {
        const auto asked = window::read_request(message.payload);
        if (!asked || asked->what.empty())
            return stop("sent a file choice that cannot be read");
        note_restore();
        if (!opening_)
            return;
        if (o.nowhere || o.holder->hidden() || asked->number != o.request) {
            controller_.log("A filter chosen in Convolver's window was not loaded, because the "
                            "window closed, the project was restored or another filter was chosen "
                            "after its file dialog opened: " +
                            asked->what);
            return send_summary();
        }
        ++o.request; // Dealt with: a later answer to the same summary is old.
        o.asking.drop();
        // The summary then says what happened: the new filter, or the
        // refusal and what still plays.
        // Loading tells the host of each setting a chosen preset changes,
        // and the host may remove the view while it is told.
        const auto loaded = controller_.load_file(
            asked->what, message.kind == Kind::load_beside ? FileLoad::beside : FileLoad::chosen);
        if (!opening_)
            return;
        o.loaded = loaded;
        o.loaded_beside = message.kind == Kind::load_beside;
        return send_summary();
    }
    case Kind::set_bypass: {
        const auto asked = window::read_request(message.payload);
        const auto on = asked ? window::read_flag(asked->what) : std::nullopt;
        if (!on)
            return stop("sent a Bypass value that cannot be read");
        note_restore();
        if (!opening_)
            return;
        if (asked->number < o.since_restore) {
            controller_.log("A Bypass change made in Convolver's window before the project was "
                            "restored was not applied.");
        } else {
            controller_.beginEdit(bypass_id);
            controller_.edit_from_window(bypass_id, *on ? 1.0 : 0.0);
            controller_.endEdit(bypass_id);
            if (!opening_)
                return;
        }
        opening_->sent.reset(); // The program shows what the plug-in then has, even if unchanged.
        return send_summary();
    }
    case Kind::edit: {
        const auto asked = window::read_request(message.payload);
        const auto edit = asked ? window::read_edit(asked->what) : std::nullopt;
        if (!edit)
            return stop("sent a change to a setting that cannot be read");
        if (edit->action == window::Edit::Action::choose) {
            const auto now = settings_now();
            const auto& menu =
                edit->setting == window::Setting::latency ? now.latency : now.gain_mode;
            if (edit->entry >= menu.entries.size())
                return stop("chose an entry that a setting's menu does not have");
        }
        change(asked->number, *edit);
        // The host may have closed the window in answer.
        if (!opening_ || !opening_->program)
            return;
        opening_->sent.reset(); // The program shows what the plug-in then has.
        return send_summary();
    }
    case Kind::press: {
        const auto asked = window::read_request(message.payload);
        const auto pressed = asked ? window::read_press(asked->what) : std::nullopt;
        if (!pressed)
            return stop("sent a press of a button that cannot be read");
        press(asked->number, *pressed);
        if (!opening_ || !opening_->program)
            return;
        opening_->sent.reset(); // The program shows what the plug-in then has.
        return send_summary();
    }
    case Kind::act: {
        const auto asked = window::read_request(message.payload);
        const auto act = asked ? window::read_act(asked->what) : std::nullopt;
        const auto edit = act ? decode_comparison_edit(act->act) : std::nullopt;
        if (!edit)
            return stop("sent a change to the filters compared that cannot be read");
        compare(asked->number, act->name, *edit);
        if (!opening_ || !opening_->program)
            return;
        opening_->sent.reset(); // The program shows what the plug-in then has.
        return send_summary();
    }
    case Kind::failed:
        o.said = message.payload;
        o.cannot_run = true;
        return;
    case Kind::missed:
        o.said = message.payload;
        o.this_time = true;
        return;
    case Kind::hello:
    case Kind::summary:
        return stop("sent a message only the plug-in sends");
    }
}

void Editor::tell() {
    // A program already found gone is sent nothing more.
    if (!(opening_ && opening_->gone))
        send_summary();
    if (opening_ && opening_->program && opening_->gone)
        read();
}

void Editor::read() {
    window::Message message;
    // Only so many messages at a time: the descriptor stays readable, so the
    // host calls again, and a program that sends without pause cannot keep
    // the host's thread here.
    for (int left = most_messages; left > 0 && opening_ && opening_->program; --left) {
        switch (opening_->program->receive(message)) {
        case window::Received::message:
            // The host may service the socket before the display, with
            // both a choice and the unmap already waiting.
            if (message.kind == window::Kind::load || message.kind == window::Kind::load_beside)
                look();
            if (opening_ && opening_->program)
                handle(message);
            break;
        case window::Received::nothing:
            return;
        case window::Received::ended:
            return stop({});
        case window::Received::unreadable:
            return stop("sent a message that cannot be read");
        }
    }
}

void PLUGIN_API Editor::onTimer() {
    const IPtr<Editor> self(this); // As in onFDIsSet(): reading the report may call the host.
    // The X server's answers can bring events in with them, which the
    // connection's descriptor then does not show.
    look();
    if (state_ == State::starting && opening_ && Clock::now() - opening_->started > most_start) {
        // Not before what it has already sent is read: a host that was
        // busy for those seconds has not called for the socket yet.
        read();
        if (state_ == State::starting && opening_ && opening_->program)
            return stop("did not show its window within 10 seconds");
    }
    tell();
}
} // namespace

IPlugView* create_editor(Controller& controller) {
    if (has_editor())
        return new Editor(controller);
    // A window program is here and no display is named: the log says so
    // the first time a host asks for the view, as it does of a window
    // that could not be shown. (Not once a window has been shown in this
    // run, which outranks any later evidence: cannot_here().)
    if (!programs().empty() && !unavailable && !shown_once && !window::display_named())
        give_up(controller, window::no_display);
    return nullptr;
}

bool has_editor() noexcept {
    // Whether this build came with a window program, a display is named,
    // and nothing has shown that no window can be shown in this host's
    // run: Status and the report stop naming the window's chooser as the
    // view stops being offered. With no display named no view is offered
    // at all, since a host may make an X11 window of its own for a view
    // before it attaches it: REAPER 7.86 does, and ended with a
    // segmentation fault in XCreateWindow when it rendered, with no
    // display, a project that was saved with Convolver's window open.
    try {
        return !programs().empty() && !unavailable && window::display_named();
    } catch (...) { // No memory to look: no window.
        return false;
    }
}
} // namespace convolver::vst3
