// SPDX-License-Identifier: GPL-2.0-or-later
#include "holder.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <dlfcn.h>
#include <string_view>
#include <vector>
// For the types and the functions' signatures only: no function of libxcb
// is named to the linker (Functions, below).
#include <xcb/xcb.h>

namespace convolver::window {
namespace {
// Every function of libxcb that this file calls, found by name in the
// loaded library.
// NOLINTBEGIN(cppcoreguidelines-macro-usage): one list, used for the members and for finding them.
#define CONVOLVER_XCB_FUNCTIONS(X)                                                                 \
    X(xcb_connect)                                                                                 \
    X(xcb_disconnect)                                                                              \
    X(xcb_connection_has_error)                                                                    \
    X(xcb_get_file_descriptor)                                                                     \
    X(xcb_get_setup)                                                                               \
    X(xcb_setup_roots_iterator)                                                                    \
    X(xcb_screen_next)                                                                             \
    X(xcb_generate_id)                                                                             \
    X(xcb_flush)                                                                                   \
    X(xcb_poll_for_event)                                                                          \
    X(xcb_request_check)                                                                           \
    X(xcb_get_geometry)                                                                            \
    X(xcb_get_geometry_reply)                                                                      \
    X(xcb_query_tree)                                                                              \
    X(xcb_query_tree_reply)                                                                        \
    X(xcb_change_window_attributes)                                                                \
    X(xcb_create_window_checked)                                                                   \
    X(xcb_configure_window)                                                                        \
    X(xcb_map_window)                                                                              \
    X(xcb_open_font_checked)                                                                       \
    X(xcb_query_font)                                                                              \
    X(xcb_query_font_reply)                                                                        \
    X(xcb_create_gc)                                                                               \
    X(xcb_clear_area)                                                                              \
    X(xcb_image_text_8)

struct Functions {
// NOLINTNEXTLINE(bugprone-macro-parentheses): a function's name, not an expression.
#define CONVOLVER_XCB_MEMBER(name) decltype(&::name) name = nullptr;
    CONVOLVER_XCB_FUNCTIONS(CONVOLVER_XCB_MEMBER)
#undef CONVOLVER_XCB_MEMBER
};

struct Library {
    Functions functions;
    std::string problem; // Empty when every function was found.
};

// Loads `name` and finds the functions. The library is not unloaded again:
// it stays for the host's run, as a library that a host's own toolkit
// loaded would.
Library load(const char* name, bool keep) {
    Library library;
    void* const handle = ::dlopen(name, RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        const char* why = ::dlerror();
        library.problem = std::string("the X11 client library ") + name + " cannot be loaded";
        if (why)
            library.problem += std::string(" (") + why + ")";
        return library;
    }
#define CONVOLVER_XCB_FIND(function)                                                               \
    if (library.problem.empty()) {                                                                 \
        /* NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): dlsym()'s own way. */      \
        library.functions.function =                                                               \
            reinterpret_cast<decltype(&::function)>(::dlsym(handle, #function));                   \
        if (!library.functions.function)                                                           \
            library.problem =                                                                      \
                std::string("the X11 client library ") + name + " has no " #function;              \
    }
    CONVOLVER_XCB_FUNCTIONS(CONVOLVER_XCB_FIND)
#undef CONVOLVER_XCB_FIND
    if (!keep || !library.problem.empty())
        ::dlclose(handle);
    return library;
}
// NOLINTEND(cppcoreguidelines-macro-usage)

// The real one, loaded at the first holder of the host's run.
const Library& xcb() {
    static const Library library = load("libxcb.so.1", true);
    return library;
}

template <class Reply> struct Freed {
    void operator()(Reply* reply) const noexcept {
        std::free(reply); // NOLINT(cppcoreguidelines-no-malloc): libxcb's answers are malloc()'s.
    }
};
template <class Reply> using Answer = std::unique_ptr<Reply, Freed<Reply>>;

constexpr std::array<std::string_view, 3> stopped_note{
    "Convolver's window has stopped. Audio is not affected.",
    "Close this window and open it again to bring it back.",
    "The Convolver log says why it stopped.",
};
constexpr std::array<std::string_view, 3> cannot_note{
    "Convolver's window cannot be shown. Audio is not affected.",
    "It needs Qt 6 or GTK 4. The Convolver log says what failed.",
    "Until then, use the host's own controls.",
};
// A line is drawn whole or cut off at the window's edge, never wrapped: in
// the wider of the two fonts (9 pixels a character) and the narrowest
// window a host is asked for (560 pixels), 60 characters fit beside the
// margin.
constexpr bool fits(const std::array<std::string_view, 3>& note) {
    return std::ranges::all_of(note, [](std::string_view line) { return line.size() <= 60; });
}
static_assert(fits(stopped_note) && fits(cannot_note), "a line of a note is cut off");
} // namespace

std::string xcb_problem(const char* library) {
    return load(library, false).problem;
}

struct Holder::Connection {
    const Functions& f;
    xcb_connection_t* c = nullptr;
    xcb_window_t parent = 0;
    xcb_window_t holder = 0;         // 0 once the host's window has gone.
    std::vector<xcb_window_t> above; // The windows above `parent` that are watched.
    // The watched windows that this connection has been told were hidden
    // and not yet told were shown again.
    std::vector<xcb_window_t> hidden;
    std::uint8_t depth = 0;
    std::uint32_t black = 0, white = 0xffffff;
    Note note = Note::none;
    bool font_tried = false;
    xcb_gcontext_t gc = 0; // For the note; 0 when the server has no font for it.
    int ascent = 0, descent = 0;
    bool lost = false;

    explicit Connection(const Functions& functions) : f(functions) {}
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    ~Connection() {
        if (c)
            f.xcb_disconnect(c);
    }

    void tell_of(xcb_window_t window, std::uint32_t events) const {
        f.xcb_change_window_attributes(c, window, XCB_CW_EVENT_MASK, &events);
    }
    // Asks to be told when a window above the host's is shown: a host that
    // hides its plug-in window may unmap only its outermost one. This
    // connection's own interest: the host's selection of events on its
    // windows is untouched.
    //
    // Called again when a watched window has been put somewhere else. A
    // window that stays above the host's stays watched throughout, so that
    // nothing a window manager does meanwhile (it shows a window as it
    // takes it into a frame) is missed: the new ones are asked for first,
    // and only then are those that are no longer above let go.
    void watch_above() {
        std::vector<xcb_window_t> now;
        xcb_window_t at = parent;
        for (int level = 0; level < 64; ++level) {
            const Answer<xcb_query_tree_reply_t> tree(
                f.xcb_query_tree_reply(c, f.xcb_query_tree(c, at), nullptr));
            if (!tree || tree->parent == 0 || tree->parent == tree->root)
                break;
            at = tree->parent;
            if (std::find(above.begin(), above.end(), at) == above.end())
                tell_of(at, XCB_EVENT_MASK_STRUCTURE_NOTIFY);
            now.push_back(at);
        }
        for (const xcb_window_t window : above)
            if (std::find(now.begin(), now.end(), window) == now.end()) {
                tell_of(window, XCB_EVENT_MASK_NO_EVENT);
                std::erase(hidden, window);
            }
        above = std::move(now);
    }
    bool watched(xcb_window_t window) const {
        return window == parent || std::find(above.begin(), above.end(), window) != above.end();
    }
    // The font and colours of the note, once: the larger of the X server's
    // fixed fonts where it has both, black on white whatever the host's
    // window looks like, opaque where the window has an alpha channel.
    void prepare_note() {
        if (font_tried || !holder)
            return;
        font_tried = true;
        const xcb_font_t font = f.xcb_generate_id(c);
        bool opened = false;
        for (const std::string_view name : {std::string_view("9x15"), std::string_view("fixed")}) {
            const Answer<xcb_generic_error_t> refused(f.xcb_request_check(
                c, f.xcb_open_font_checked(c, font, static_cast<std::uint16_t>(name.size()),
                                           name.data())));
            if (!refused) {
                opened = true;
                break;
            }
        }
        if (!opened)
            return;
        const Answer<xcb_query_font_reply_t> metrics(
            f.xcb_query_font_reply(c, f.xcb_query_font(c, font), nullptr));
        if (!metrics)
            return;
        ascent = metrics->font_ascent;
        descent = metrics->font_descent;
        const std::uint32_t opaque = depth == 32 ? 0xff000000U : 0U;
        const std::array<std::uint32_t, 3> values{black | opaque, white | opaque, font};
        gc = f.xcb_generate_id(c);
        f.xcb_create_gc(c, gc, holder, XCB_GC_FOREGROUND | XCB_GC_BACKGROUND | XCB_GC_FONT,
                        values.data());
    }
    void draw() {
        if (!holder)
            return;
        // What an earlier note left, too.
        f.xcb_clear_area(c, 0, holder, 0, 0, 0, 0);
        if (note == Note::none)
            return;
        prepare_note();
        if (!gc)
            return;
        constexpr int margin = 12;
        int y = margin + ascent;
        for (const std::string_view text : note == Note::stopped ? stopped_note : cannot_note) {
            f.xcb_image_text_8(c, static_cast<std::uint8_t>(text.size()), holder, gc, margin,
                               static_cast<std::int16_t>(y), text.data());
            y += ascent + descent + 4;
        }
    }
};

Holder::Holder(std::unique_ptr<Connection> connection) : x_(std::move(connection)) {}
Holder::~Holder() = default;

bool display_named() noexcept {
    const char* display = std::getenv("DISPLAY");
    return display && *display;
}

std::unique_ptr<Holder> Holder::make(unsigned long parent, Problem& problem) {
    // Before the library: where no display is named, nothing is loaded.
    const char* display = std::getenv("DISPLAY");
    if (!display || !*display) {
        problem = {no_display, true};
        return nullptr;
    }
    const Library& library = xcb();
    if (!library.problem.empty()) {
        problem = {library.problem, true};
        return nullptr;
    }
    auto x = std::make_unique<Connection>(library.functions);
    const Functions& f = x->f;
    // NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage): load() found every function.
    x->c = f.xcb_connect(nullptr, nullptr);
    if (!x->c || f.xcb_connection_has_error(x->c)) {
        problem = {std::string("cannot open the X11 display \"") + display + "\"", false};
        return nullptr;
    }
    x->parent = static_cast<xcb_window_t>(parent);
    // Asked to tell first, then read, so that no change between the two is
    // missed.
    x->tell_of(x->parent, XCB_EVENT_MASK_STRUCTURE_NOTIFY);
    const Answer<xcb_get_geometry_reply_t> size(
        f.xcb_get_geometry_reply(x->c, f.xcb_get_geometry(x->c, x->parent), nullptr));
    if (!size || size->width == 0 || size->height == 0) {
        problem = {"the host's window is not there", false};
        return nullptr;
    }
    x->depth = size->depth;
    for (auto screen = f.xcb_setup_roots_iterator(f.xcb_get_setup(x->c)); screen.rem > 0;
         f.xcb_screen_next(&screen))
        if (screen.data->root == size->root) {
            x->black = screen.data->black_pixel;
            x->white = screen.data->white_pixel;
        }
    x->watch_above();
    // As the host's window looks, while nothing is in it; and outside the
    // care of a host that manages its window's children (a GTK socket), as
    // the window program's own window is.
    const xcb_window_t holder = f.xcb_generate_id(x->c);
    const std::array<std::uint32_t, 3> values{XCB_BACK_PIXMAP_PARENT_RELATIVE, 1,
                                              XCB_EVENT_MASK_EXPOSURE};
    const Answer<xcb_generic_error_t> refused(f.xcb_request_check(
        x->c,
        f.xcb_create_window_checked(
            x->c, XCB_COPY_FROM_PARENT, holder, x->parent, 0, 0, size->width, size->height, 0,
            XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT,
            XCB_CW_BACK_PIXMAP | XCB_CW_OVERRIDE_REDIRECT | XCB_CW_EVENT_MASK, values.data())));
    if (refused) {
        problem = {"the X server refused a window in the host's (X11 error " +
                       std::to_string(refused->error_code) + ")",
                   false};
        return nullptr;
    }
    x->holder = holder;
    f.xcb_map_window(x->c, holder);
    f.xcb_flush(x->c);
    return std::unique_ptr<Holder>(new Holder(std::move(x)));
}

int Holder::descriptor() const noexcept {
    return x_->lost ? -1 : x_->f.xcb_get_file_descriptor(x_->c);
}

unsigned long Holder::window() const noexcept {
    return x_->holder;
}

bool Holder::hidden() const noexcept {
    return !x_->hidden.empty();
}

Holder::Seen Holder::look() {
    Seen seen;
    Connection& x = *x_;
    if (x.lost) {
        seen.lost = true;
        return seen;
    }
    const Functions& f = x.f;
    // XReparentWindow unmaps a mapped window, reparents it, then maps
    // it again. Keep those moves out of the host's closes, without
    // missing a close followed by an immediate reopen.
    const bool was_hidden = hidden();
    std::vector<xcb_window_t> unmapped_here;
    for (;;) {
        const Answer<xcb_generic_event_t> event(f.xcb_poll_for_event(x.c));
        if (!event)
            break;
        // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast): xcb's own way to read an event.
        switch (event->response_type & 0x7f) {
        case XCB_CONFIGURE_NOTIFY: {
            const auto* changed =
                reinterpret_cast<const xcb_configure_notify_event_t*>(event.get());
            if (changed->window == x.parent && x.holder && changed->width > 0 &&
                changed->height > 0) {
                const std::array<std::uint32_t, 2> size{changed->width, changed->height};
                f.xcb_configure_window(
                    x.c, x.holder, XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, size.data());
            }
            break;
        }
        case XCB_UNMAP_NOTIFY: {
            const auto* unmapped = reinterpret_cast<const xcb_unmap_notify_event_t*>(event.get());
            if (unmapped->event == unmapped->window && x.watched(unmapped->window) &&
                std::find(x.hidden.begin(), x.hidden.end(), unmapped->window) == x.hidden.end()) {
                x.hidden.push_back(unmapped->window);
                unmapped_here.push_back(unmapped->window);
            }
            break;
        }
        case XCB_MAP_NOTIFY: {
            // Shown again: the last of the windows seen hidden is back. A
            // host showing its window for the first time, after it has
            // attached the view, is not that.
            const auto* mapped = reinterpret_cast<const xcb_map_notify_event_t*>(event.get());
            if (mapped->event == mapped->window && std::erase(x.hidden, mapped->window) > 0) {
                if (std::erase(unmapped_here, mapped->window) > 0)
                    seen.closed = true;
                if (x.hidden.empty())
                    seen.shown = true;
            }
            break;
        }
        case XCB_DESTROY_NOTIFY: {
            const auto* gone = reinterpret_cast<const xcb_destroy_notify_event_t*>(event.get());
            if (gone->window == x.parent) {
                x.holder = 0;
                x.gc = 0;
                seen.gone = true;
            }
            break;
        }
        case XCB_REPARENT_NOTIFY: {
            // The host, or a window manager taking the host's outer window
            // into a frame, has put a watched window somewhere else.
            const auto* moved = reinterpret_cast<const xcb_reparent_notify_event_t*>(event.get());
            if (moved->event == moved->window && x.watched(moved->window) && x.holder) {
                std::erase(unmapped_here, moved->window);
                x.watch_above();
            }
            break;
        }
        case XCB_EXPOSE: {
            const auto* uncovered = reinterpret_cast<const xcb_expose_event_t*>(event.get());
            if (uncovered->window == x.holder && uncovered->count == 0 && x.note != Note::none)
                x.draw();
            break;
        }
        default:
            // Nothing to do: an event that StructureNotify brings and the
            // holder does not use (a window moved in the stack or given
            // another gravity), or the X server's refusal of a request
            // about a window that had just gone.
            break;
        }
        // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
    }
    if (f.xcb_connection_has_error(x.c)) {
        x.lost = true;
        x.holder = 0;
        seen.lost = true;
        return seen;
    }
    // A window manager can also unframe a window that stays hidden.
    if (!was_hidden && hidden())
        seen.closed = true;
    f.xcb_flush(x.c);
    return seen;
}

void Holder::say(Note note) {
    Connection& x = *x_;
    if (x.lost || x.note == note)
        return;
    x.note = note;
    x.draw();
    x.f.xcb_flush(x.c);
}
} // namespace convolver::window
