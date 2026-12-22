// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype, built only with CONVOLVER_BUILD_LINUX_WINDOW; step
// 1 of docs/project/plans/2026-12-22-linux-plugin-window.md, towards
// VST3-13): Convolver's window on Linux. The view shows nothing itself. It
// starts the window program that ships beside the plug-in's library
// (plugins/window/program.hpp), gives it the host's X11 window to put its
// controls in, and answers its messages (messages.hpp) with the calls the
// macOS and Windows views make on the controller. So no toolkit and no
// desktop library is loaded into the host, and a window program that
// fails, hangs or is killed leaves the host and the audio as they were.
//
// Everything here runs on the host's UI thread, driven by the host's run
// loop (Linux::IRunLoop): the program's socket when it is readable, and a
// timer that sends the report when it has changed. Nothing waits for the
// program.
#include "editor.hpp"
#include "host_report.hpp"
#include "messages.hpp"
#include "pluginterfaces/gui/iplugview.h"
#include "processor.hpp"
#include "program.hpp"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "window_model.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <string>

namespace convolver::vst3 {
namespace {
using namespace Steinberg;
using namespace Steinberg::Vst;
using Clock = std::chrono::steady_clock;

// The prototype's window is the top line and the message under it; the
// stable frame's sizes (PLUG-110) come with the full window.
constexpr int32 opening_width = static_cast<int32>(view::layout::width);
constexpr int32 opening_height = 220;
// A program that has not shown its window by then is taken to have failed.
constexpr auto most_start = std::chrono::seconds(10);
// A program that ends after showing its window is started again, unless it
// had only just been started (so one that fails each time is not restarted
// for ever).
constexpr auto least_run = std::chrono::seconds(5);

// The most messages from the program that one call from the host's run loop
// handles.
constexpr int most_messages = 16;

void anchor() {}
// The window program beside this library, looked for once: the view, its
// offer (create_editor()) and Status (has_editor()) then always agree, and
// Status, which asks often, reads no folder. Empty when there is none.
const std::string& program_path() {
    static const std::string found =
        window::face_program(window::module_folder(reinterpret_cast<const void*>(&anchor)));
    return found;
}

// Set once a window program has ended without showing its window: the view
// is then not offered again, so the host shows its own controls instead of
// an empty window. Until the host is restarted.
std::atomic<bool> unavailable{false};
// Set once any instance's window has been shown in this host's run: this
// host and this desktop can show it, so whatever stops another window
// showing afterwards (a second instance's program that fails, say) is
// logged and holds nothing against the windows that work or the next
// opening.
std::atomic<bool> shown_once{false};
// The window programs in a row, in any instance, that did not show their
// window in time. One may be the machine's load; a second is taken as the
// program's own fault.
std::atomic<int> slow_starts{0};

// What the prototype's window shows of the report: its top line (the
// filter, the status, a problem and what still plays). The parts that grow
// with a filter list and that this window does not show are left out (each
// file's path and stamp, the outputs, the audio facts, the reference lines,
// the settings and the full explanation): with them the report of a valid
// list of a few hundred files is more than one message holds, and the
// window would say it had no status for a filter that plays.
HostReport top_line(HostReport report) {
    report.filter_files.clear();
    report.filter_stamps.clear();
    report.audio.clear();
    report.reference.clear();
    report.outputs.clear();
    report.settings.clear();
    report.explanation.clear();
    return report;
}

class Editor final : public EditorView, public Linux::IEventHandler, public Linux::ITimerHandler {
  public:
    explicit Editor(Controller& controller) : EditorView(&controller), controller_(controller) {
        rect = ViewRect(0, 0, opening_width, opening_height);
    }
    ~Editor() override {
        close();
    }
    Editor(const Editor&) = delete;
    Editor& operator=(const Editor&) = delete;

    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
        return type && std::strcmp(type, kPlatformTypeX11EmbedWindowID) == 0 ? kResultTrue
                                                                             : kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent, FIDString type) override;
    tresult PLUGIN_API removed() override {
        close();
        return EditorView::removed();
    }
    tresult PLUGIN_API onSize(ViewRect* size) override;
    tresult PLUGIN_API canResize() override {
        return kResultTrue;
    }
    tresult PLUGIN_API checkSizeConstraint(ViewRect* size) override {
        if (!size)
            return kInvalidArgument;
        if (size->getWidth() < least_.getWidth())
            size->right = size->left + least_.getWidth();
        if (size->getHeight() < least_.getHeight())
            size->bottom = size->top + least_.getHeight();
        return kResultTrue;
    }
    void PLUGIN_API onFDIsSet(Linux::FileDescriptor fd) override;
    void PLUGIN_API onTimer() override;

    OBJ_METHODS(Editor, EditorView)
    DEFINE_INTERFACES
    DEF_INTERFACE(Linux::IEventHandler)
    DEF_INTERFACE(Linux::ITimerHandler)
    END_DEFINE_INTERFACES(EditorView)
    REFCOUNT_METHODS(EditorView)

  private:
    // Starts the program for the host's window, has the host watch its
    // socket, and sends it hello and what to show. False, with `why` saying
    // what failed and nothing left running or registered, when any of that
    // could not be done.
    // `lasting`: whether the same would happen at the next opening.
    bool start(std::string& why, bool& lasting);
    // Stops the program, if any, and leaves the host's run loop.
    void close();
    // Stops the program and has the host stop watching its socket; says how
    // the program ended and whether it could be collected
    // (window::Program::stop()).
    struct Ending {
        std::string how;
        bool collected = true;
    };
    Ending stop_program();
    // The window cannot be shown in this host: says so in the log, and has
    // the view not offered again and Status stop naming the window's
    // chooser (has_editor()). Always kResultFalse, for attached().
    tresult give_up(const std::string& why);
    // The window cannot be shown this time, for a reason that may pass:
    // says so in the log and holds nothing against the next opening.
    // Always kResultFalse.
    tresult not_now(const std::string& why);
    // The program's socket ended, or the program did what only a broken one
    // does (`fault`, empty for none): collects it, logs how it ended, and
    // starts it again if it had shown its window for a while.
    void ended(const std::string& fault);
    // Sends the report and Bypass if they differ from what was last sent;
    // a program that does not take them is ended (ended()).
    void send_state();
    // The same, but only says whether the program took them.
    bool send_changes();
    void handle(const window::Message& message);

    Controller& controller_;
    IPtr<Linux::IRunLoop> loop_; // The host's, while attached.
    bool timed_ = false;         // The host's loop took the timer.
    bool watched_ = false;       // The host's loop took the program's socket.
    std::unique_ptr<window::Program> program_;
    std::string path_;         // The program's.
    unsigned long parent_ = 0; // The host's X11 window.
    bool greeted_ = false;     // The program said hello.
    bool shown_ = false;       // It said its window is shown.
    bool again_ = false;       // It was started in place of one that ended.
    bool host_closed_ = false; // It said the host closed its window.
    bool passing_ = false;     // Why it ends may pass: nothing is held against the window.
    // The least size: the opening size until the program says what its
    // controls need at the desktop's scale, which the host is asked for
    // once, as the window opens.
    ViewRect least_{0, 0, opening_width, opening_height};
    bool asked_ = false;
    Clock::time_point started_; // When it was started.
    std::string failure_;       // Why it can show no window, in its words.
    std::optional<std::string> sent_report_;
    std::optional<bool> sent_bypass_;
    bool too_long_logged_ = false;
};

tresult PLUGIN_API Editor::attached(void* parent, FIDString type) {
    if (!parent || isPlatformTypeSupported(type) != kResultTrue)
        return kResultFalse;
    const IPtr<Editor> self(this); // As in onFDIsSet(): giving up reads the report.
    close();                       // A host that attaches again without removing first.
    again_ = false;
    // Each opening is its own: a view the host keeps and opens again, on a
    // desktop whose scale has changed since, asks for the room its
    // controls need now, and its least size is the new program's.
    asked_ = false;
    least_ = ViewRect(0, 0, opening_width, opening_height);
    too_long_logged_ = false;
    loop_ = FUnknownPtr<Linux::IRunLoop>(plugFrame);
    if (!loop_)
        return give_up("this host gives plug-ins no run loop (VST3's Linux::IRunLoop)");
    parent_ = static_cast<unsigned long>(reinterpret_cast<std::uintptr_t>(parent));
    // Without the timer the window would not follow the plug-in, and a
    // program that never shows its window would never be stopped.
    if (loop_->registerTimer(this, view::refresh_ms) != kResultOk) {
        loop_ = nullptr;
        return give_up("this host's run loop did not take the window's timer");
    }
    timed_ = true;
    std::string why;
    bool lasting = true;
    if (!start(why, lasting)) {
        close();
        return lasting ? give_up(why) : not_now(why);
    }
    const tresult result = EditorView::attached(parent, type);
    if (result != kResultOk)
        close();
    return result;
}

tresult Editor::give_up(const std::string& why) {
    // A window has been shown in this host: this one's fault is its own.
    if (shown_once)
        return not_now(why);
    unavailable = true;
    controller_.log("Convolver's window cannot be shown: " + why +
                    ". The host's own controls still work; the window is not offered again "
                    "until the host is restarted.");
    // Status and the report then say how to load a filter without the
    // window, and the host is told that they changed.
    static_cast<void>(controller_.report());
    return kResultFalse;
}

tresult Editor::not_now(const std::string& why) {
    controller_.log("Convolver's window could not be shown this time: " + why +
                    ". Close and reopen the plug-in's window to try again; the host's own "
                    "controls work meanwhile.");
    return kResultFalse;
}

bool Editor::start(std::string& why, bool& lasting) {
    path_ = program_path();
    std::string error = "no window program is installed beside the plug-in";
    lasting = true;
    program_ = path_.empty()
                   ? nullptr
                   : window::Program::start(path_, parent_,
                                            {static_cast<std::uint32_t>(rect.getWidth()),
                                             static_cast<std::uint32_t>(rect.getHeight())},
                                            error, lasting);
    if (!program_) {
        why = error;
        return false;
    }
    lasting = true; // Whatever fails from here on is the host's way or the program's.
    greeted_ = shown_ = host_closed_ = passing_ = false;
    started_ = Clock::now();
    failure_.clear();
    sent_report_.reset();
    sent_bypass_.reset();
    const std::string name = "the window program " + path_;
    // A window nobody listens to would show and answer nothing.
    if (loop_->registerEventHandler(this, program_->socket()) != kResultOk) {
        why = "this host's run loop did not take the socket of " + name + ", which " +
              stop_program().how;
        return false;
    }
    watched_ = true;
    // Queued for the program before it reads: it shows its first report as
    // it opens.
    if (!program_->send(window::Kind::hello, window::number(window::protocol_version)) ||
        !send_changes()) {
        why = name + " did not take its first messages and " + stop_program().how;
        return false;
    }
    return true;
}

Editor::Ending Editor::stop_program() {
    if (!program_)
        return {};
    if (loop_ && watched_)
        loop_->unregisterEventHandler(this);
    watched_ = false;
    Ending ending{program_->stop(), program_->collected()};
    program_.reset();
    return ending;
}

void Editor::close() {
    if (const Ending ending = stop_program(); !ending.collected)
        controller_.log("Convolver's window closed, but the window program " + path_ + " " +
                        ending.how + ". It is collected when it ends.");
    if (loop_ && timed_)
        loop_->unregisterTimer(this);
    timed_ = false;
    loop_ = nullptr;
}

void Editor::ended(const std::string& fault) {
    if (!program_)
        return;
    const Ending ending = stop_program();
    std::string text = "the window program " + path_ + " ";
    if (fault.empty())
        // Still running with its end of the socket closed.
        text += ending.how == "was stopped" ? "closed its connection and was stopped" : ending.how;
    else
        text += fault + (ending.collected ? " and was stopped" : "; it " + ending.how);
    if (!failure_.empty())
        text += " (" + failure_ + ")";
    // The host closed its window before telling the view: nothing is wrong,
    // and there is no window to start a program for.
    if (host_closed_)
        return;
    const std::string reopen = ". Close and reopen the plug-in's window to start it again.";
    if (!shown_ && again_) {
        controller_.log("Convolver's window closed: " + text + reopen);
        return;
    }
    if (!shown_ && passing_) {
        not_now(text);
        return;
    }
    if (!shown_) {
        give_up(text);
        return;
    }
    const bool again = Clock::now() - started_ >= least_run;
    controller_.log("Convolver's window closed: " + text +
                    (again ? ". Starting it again." : reopen));
    if (again) {
        again_ = true;
        std::string why;
        bool lasting = true;
        if (!start(why, lasting))
            controller_.log("Convolver's window could not be started again: " + why + reopen);
    }
}

void Editor::send_state() {
    if (program_ && !send_changes())
        ended("stopped reading its messages");
}

bool Editor::send_changes() {
    const auto report = controller_.report();
    // The report's own callbacks may have closed the window.
    if (!program_)
        return true;
    std::string bytes = report ? encode_report(top_line(*report)) : std::string();
    if (bytes.size() > window::most_payload) {
        // Only texts of thousands of characters each could do this now.
        if (!too_long_logged_)
            controller_.log("Convolver's window cannot show the plug-in's status, which the "
                            "host's Status parameter still gives: what the window shows of it "
                            "is " +
                            std::to_string(bytes.size()) + " bytes, more than one message (" +
                            std::to_string(window::most_payload) + " bytes) holds.");
        too_long_logged_ = true;
        bytes.clear();
    }
    if (sent_report_ != bytes) {
        if (!program_->send(window::Kind::report, bytes))
            return false;
        sent_report_ = std::move(bytes);
    }
    const bool bypass = controller_.getParamNormalized(bypass_id) >= 0.5;
    if (sent_bypass_ != bypass) {
        if (!program_->send(window::Kind::bypass, window::flag(bypass)))
            return false;
        sent_bypass_ = bypass;
    }
    return true;
}

void Editor::handle(const window::Message& message) {
    using window::Kind;
    if (message.kind == Kind::hello) {
        const auto version = window::read_number(message.payload);
        if (version != window::protocol_version)
            return ended("is from another version of Convolver");
        greeted_ = true;
        return;
    }
    if (!greeted_)
        return ended("sent a message before its hello");
    switch (message.kind) {
    case Kind::shown: {
        const auto needs = window::read_size(message.payload);
        if (!needs || needs->width == 0 || needs->height == 0 || needs->width > 32767 ||
            needs->height > 32767)
            return ended("sent a window size that cannot be read");
        shown_ = true;
        slow_starts = 0;
        shown_once = true;
        // Another instance's window gave up while this one was starting,
        // or the host opened a view it already had: a window is on the
        // screen, so the window is offered again and Status names its
        // chooser again.
        if (unavailable.exchange(false)) {
            controller_.log("Convolver's window is shown after all, so it is offered again.");
            static_cast<void>(controller_.report());
            if (!program_)
                return;
        }
        least_ =
            ViewRect(0, 0, static_cast<int32>(needs->width), static_cast<int32>(needs->height));
        if (asked_)
            return;
        asked_ = true;
        // Only as the window opens, and only to make room for the controls
        // (a scaled desktop): a size the host has already given that holds
        // them stands, and later the window's size is the host's and the
        // user's alone (PLUG-110).
        ViewRect wanted(0, 0, std::max(rect.getWidth(), least_.getWidth()),
                        std::max(rect.getHeight(), least_.getHeight()));
        if (plugFrame &&
            (wanted.getWidth() != rect.getWidth() || wanted.getHeight() != rect.getHeight()) &&
            plugFrame->resizeView(this, &wanted) == kResultTrue &&
            (wanted.getWidth() != rect.getWidth() || wanted.getHeight() != rect.getHeight()))
            onSize(&wanted); // A host that resized its window without telling the view.
        return;
    }
    case Kind::closed:
        host_closed_ = true;
        return;
    case Kind::load:
        // The report then says what happened: the new filter, or the
        // refusal and what still plays.
        controller_.load_file(message.payload);
        return send_state();
    case Kind::set_bypass: {
        const auto on = window::read_flag(message.payload);
        if (!on)
            return ended("sent a Bypass value that cannot be read");
        controller_.beginEdit(bypass_id);
        controller_.edit_from_window(bypass_id, *on ? 1.0 : 0.0);
        controller_.endEdit(bypass_id);
        sent_bypass_.reset(); // The program shows what the plug-in then has, even if unchanged.
        return send_state();
    }
    case Kind::failed:
        failure_ = message.payload;
        return;
    case Kind::missed:
        failure_ = message.payload;
        passing_ = true;
        return;
    case Kind::hello:
    case Kind::report:
    case Kind::bypass:
    case Kind::size:
        return ended("sent a message only the plug-in sends");
    }
}

void PLUGIN_API Editor::onFDIsSet(Linux::FileDescriptor) {
    // What a message leads to calls the host (an edit, a size, a restart),
    // and a host may close the window and let go of the view in answer:
    // the view stays until this call is over.
    const IPtr<Editor> self(this);
    window::Message message;
    // `program_` may be another after a message: one that was started again.
    // Only so many messages at a time: the descriptor stays readable, so the
    // host calls again, and a program that sends without pause cannot keep
    // the host's thread here.
    int left = most_messages;
    for (auto* reading = program_.get(); reading && reading == program_.get() && left > 0; --left) {
        switch (program_->receive(message)) {
        case window::Received::message:
            handle(message);
            break;
        case window::Received::nothing:
            return;
        case window::Received::ended:
            return ended({});
        case window::Received::unreadable:
            return ended("sent a message that cannot be read");
        }
    }
}

void PLUGIN_API Editor::onTimer() {
    const IPtr<Editor> self(this); // As in onFDIsSet(): reading the report may call the host.
    if (program_ && !shown_ && Clock::now() - started_ > most_start) {
        passing_ = slow_starts++ == 0;
        return ended("did not show its window within 10 seconds");
    }
    send_state();
}

tresult PLUGIN_API Editor::onSize(ViewRect* size) {
    // As in onFDIsSet(): ending a program that has gone reads the report,
    // which may call the host.
    const IPtr<Editor> self(this);
    const tresult result = EditorView::onSize(size);
    if (size && program_ && size->getWidth() > 0 && size->getHeight() > 0 &&
        !program_->send(window::Kind::size,
                        window::size({static_cast<std::uint32_t>(size->getWidth()),
                                      static_cast<std::uint32_t>(size->getHeight())})))
        ended("stopped reading its messages");
    return result;
}
} // namespace

IPlugView* create_editor(Controller& controller) {
    if (!has_editor())
        return nullptr;
    return new Editor(controller);
}

bool has_editor() noexcept {
    // Whether this build came with a window program, and the window has not
    // been given up in this host: Status and the report then stop naming
    // its chooser as the view stops being offered.
    try {
        return !program_path().empty() && !unavailable;
    } catch (...) { // No memory to look: no window.
        return false;
    }
}
} // namespace convolver::vst3
