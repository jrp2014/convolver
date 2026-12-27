// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype): the GTK 4 face of the Linux window program
// (convolver-window-gtk4): the window's top line and problems area in GTK
// widgets, shown inside the window the plug-in gives it: the holder that
// the plug-in keeps in the host's X11 window and at its size (holder.hpp),
// "the host's window" below. What it shows and the conversation with the
// plug-in are face.hpp's; putting the window in the host's is
// embed_x11.hpp's. It does what the Qt 6 face does (qt6/main.cpp), control
// for control, so that the two can be compared. GTK is the desktop's own
// copy and is loaded into this process only, never the host's.
#include "../embed_x11.hpp"
#include "../face.hpp"
#include <X11/Xlib-xcb.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <gdk/x11/gdkx.h>
#include <glib-unix.h>
#include <gtk/gtk.h>
#include <string>
#include <string_view>
#include <xcb/xcb.h>

// GTK 4.18 marks its X11 calls as deprecated and offers nothing in their
// place for a window in another program's X11 window, and GTK 4.10 marks
// GtkFileChooserDialog so in favour of GtkFileDialog, which GTK 4.6 does
// not have and which cannot be made to belong to another program's window.
G_GNUC_BEGIN_IGNORE_DEPRECATIONS

namespace {
using convolver::window::KeyboardWait;
using convolver::window::Session;
using convolver::window::Shown;

// The prototype's least size before the desktop's scale, as the other
// windows' least width and a height for the top line and a short message.
constexpr int least_width = 560;
constexpr int least_height = 220;
constexpr int margin = 12;
// How often running the window is put back where it belongs (x_event()).
constexpr int most_put_back = 8;

struct Face {
    Session* session = nullptr;
    unsigned long parent = 0; // The host's window that this one fills.
    Display* x = nullptr;
    Window own = 0; // This window, once it is in the host's.
    GtkWidget* window = nullptr;
    GtkWidget* choose = nullptr;
    GtkWidget* filter = nullptr;
    GtkWidget* status = nullptr;
    GtkWidget* bypass = nullptr;
    GtkWidget* details = nullptr;        // The description, a problem and its explanation.
    GtkWidget* details_scroll = nullptr; // Around details.
    std::string parts[3];                // What details shows.
    GtkWidget* dialog = nullptr;
    bool closed_for_user = false; // end_choice() closed the dialog, not the user.
    bool showing = false;         // refresh() is setting Bypass: not the user's change.
    bool done = false;
    int put_back = 0;  // Times running that the window was put back at the host's top left.
    KeyboardWait wait; // The looks for the keyboard since the dialog closed.
    guint looking = 0; // The timer of the next look; 0 when none is due.
};

Window window_of(GtkWidget* widget) {
    GdkSurface* surface = gtk_native_get_surface(GTK_NATIVE(widget));
    return surface ? gdk_x11_surface_get_xid(surface) : 0;
}
// The part of a window's number that its own program chooses
// (keyboard_holder()).
unsigned long id_mask(Display* x) {
    xcb_connection_t* connection = XGetXCBConnection(x);
    return connection ? xcb_get_setup(connection)->resource_id_mask : 0;
}

// The desktop's scale as GTK has it: windows by whole numbers, and the
// text's resolution for the rest (150% is a scale of 1 with text at 144
// dots to the inch).
int whole_scale(const Face& face) {
    return std::max(1, gtk_widget_get_scale_factor(face.window));
}
double text_scale() {
    int dpi = -1; // In 1024ths of a dot to the inch.
    g_object_get(gtk_settings_get_default(), "gtk-xft-dpi", &dpi, nullptr);
    return dpi > 0 ? dpi / (96.0 * 1024.0) : 1.0;
}

// A text as GTK can take it. GTK takes UTF-8 alone, and a file's name on
// Linux is any bytes: told a name in another encoding, GTK 4.14 ended the
// program as it offered the name to a screen reader. Each byte that is not
// part of a UTF-8 letter is shown as the replacement character, as Qt
// shows it.
std::string valid(const std::string& text) {
    if (g_utf8_validate_len(text.data(), text.size(), nullptr))
        return text;
    char* made = g_utf8_make_valid(text.data(), static_cast<gssize>(text.size()));
    std::string out = made;
    g_free(made);
    return out;
}

// A tooltip that shows `text` as it is (GTK takes this text as plain text,
// never as its markup), which a screen reader is told as well. `text` is
// valid().
void tell(GtkWidget* widget, const std::string& text) {
    gtk_widget_set_tooltip_text(widget, text.empty() ? nullptr : text.c_str());
    if (text.empty())
        gtk_accessible_reset_property(GTK_ACCESSIBLE(widget), GTK_ACCESSIBLE_PROPERTY_DESCRIPTION);
    else
        gtk_accessible_update_property(GTK_ACCESSIBLE(widget), GTK_ACCESSIBLE_PROPERTY_DESCRIPTION,
                                       text.c_str(), -1);
}

// What the window says under its top line: the filter's description, a
// problem's headline in bold and its explanation, as one text. It wraps to
// the window's width, breaking a long word or path where it must; it
// scrolls when it is longer than the room; it can be selected and copied;
// and what it says never decides how small the host may make the window
// (PLUG-110). The text is put in as it is.
void show_parts(Face& face, const std::string& description, const std::string& headline,
                const std::string& message) {
    const std::string parts[3] = {valid(description), valid(headline), valid(message)};
    if (std::equal(std::begin(parts), std::end(parts), std::begin(face.parts)))
        return;
    std::copy(std::begin(parts), std::end(parts), std::begin(face.parts));
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(face.details));
    gtk_text_buffer_set_text(buffer, "", 0);
    GtkTextIter end;
    bool any = false;
    for (int part = 0; part < 3; ++part) {
        if (parts[part].empty())
            continue;
        gtk_text_buffer_get_end_iter(buffer, &end);
        if (any)
            gtk_text_buffer_insert(buffer, &end, "\n", 1);
        // A part is set a little below the one before it.
        gtk_text_buffer_insert_with_tags_by_name(
            buffer, &end, parts[part].data(), static_cast<int>(parts[part].size()),
            part == 1 ? "bold" : "plain", any ? "apart" : nullptr, nullptr);
        any = true;
    }
    GtkTextIter start;
    gtk_text_buffer_get_start_iter(buffer, &start);
    gtk_text_buffer_place_cursor(buffer, &start);
    gtk_widget_set_visible(face.details_scroll, any);
}

void refresh(Face& face) {
    const Shown& shown = face.session->shown();
    // The filter's name on one line, as it is. One that does not fit is
    // shortened in its middle, since a file name's end says what kind of
    // file it is; the whole name is the tooltip and what a screen reader
    // is told.
    const std::string filter = valid(shown.filter);
    gtk_label_set_text(GTK_LABEL(face.filter), filter.c_str());
    tell(face.filter, filter);
    gtk_label_set_text(GTK_LABEL(face.status), valid(shown.status).c_str());
    tell(face.status, valid(shown.status_help));
    face.showing = true;
    gtk_check_button_set_active(GTK_CHECK_BUTTON(face.bypass), shown.bypass);
    face.showing = false;
    tell(face.bypass, valid(shown.bypass_help));
    show_parts(face, shown.description, shown.headline, shown.message);
}

// The size the window needs, in the screen's pixels: what its controls
// need at the desktop's scale and text size, whatever the texts say.
convolver::window::Size needs(const Face& face) {
    int width = 0, height = 0;
    gtk_widget_measure(face.window, GTK_ORIENTATION_HORIZONTAL, -1, &width, nullptr, nullptr,
                       nullptr);
    const double text = text_scale();
    width = std::max(width, static_cast<int>(std::lround(least_width * text)));
    gtk_widget_measure(face.window, GTK_ORIENTATION_VERTICAL, width, &height, nullptr, nullptr,
                       nullptr);
    height = std::max(height, static_cast<int>(std::lround(least_height * text)));
    const int scale = whole_scale(face);
    return {static_cast<std::uint32_t>(width * scale), static_cast<std::uint32_t>(height * scale)};
}

// The size of the host's window, in the screen's pixels: this window fills
// it.
void take(Face& face, convolver::window::Area size) {
    const int scale = whole_scale(face);
    // A host may briefly give us a single pixel. GTK subtracts the
    // margins before allocating the box, which would leave a negative
    // size. Keep the X11 window in place until its contents fit again.
    const auto border = static_cast<unsigned>(2 * margin * scale);
    gtk_widget_set_visible(gtk_window_get_child(GTK_WINDOW(face.window)),
                           size.width > border && size.height > border);
    // At least 1: to GTK, 0 asks for the size it would choose itself.
    gtk_window_set_default_size(GTK_WINDOW(face.window),
                                std::max(1, static_cast<int>(size.width) / scale),
                                std::max(1, static_cast<int>(size.height) / scale));
    // GTK's whole units do not reach every size in pixels on a scaled
    // desktop (an odd one at 200%): the window itself is given the host's
    // size exactly.
    if (const Window own = window_of(face.window))
        convolver::window::resize_in_host(face.x, own, size.width, size.height);
}

// By the time the window manager has had its turn after a dialog closed,
// the user may have gone on: with the dialog open again the keyboard is
// the dialog's, and with a window of another program's it stays there.
// When the window looks, and what it does about what it finds, is
// KeyboardWait's.
gboolean keyboard_back_here(gpointer data) {
    auto& face = *static_cast<Face*>(data);
    face.looking = 0;
    if (!face.dialog && !face.done && face.own && gtk_widget_get_mapped(face.window)) {
        const auto next = face.wait.found(convolver::window::keyboard_holder(
            face.x, convolver::window::host_window(face.x, face.parent), face.own,
            id_mask(face.x)));
        if (next.then == KeyboardWait::Then::take)
            convolver::window::take_keyboard(face.x, face.own, 0 /* CurrentTime */);
        else if (next.then == KeyboardWait::Then::look)
            face.looking = g_timeout_add(static_cast<guint>(next.after), keyboard_back_here, &face);
    }
    return G_SOURCE_REMOVE;
}

void chosen(GtkDialog* dialog, int response, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    std::string path;
    if (response == GTK_RESPONSE_ACCEPT) {
        if (GFile* file = gtk_file_chooser_get_file(GTK_FILE_CHOOSER(dialog))) {
            if (char* name = g_file_get_path(file)) {
                path = name;
                g_free(name);
            }
            g_object_unref(file);
        }
    }
    face.session->choose(path); // Empty: no choice.
    face.dialog = nullptr;
    gtk_window_destroy(GTK_WINDOW(dialog));
    // The keyboard was the dialog's; when the user closes it the window
    // manager hands the keyboard to a window of the host's choosing
    // (Ardour's editor, in Ardour 8.4), and the next Space would start the
    // transport. It comes back to this window, where the user was. After
    // the window manager has had its turn, or its choice would follow this
    // one. Not when the dialog was closed for them (end_choice): they may
    // be anywhere.
    face.wait.dialog_closed(
        face.closed_for_user, [&] { g_clear_handle_id(&face.looking, g_source_remove); },
        [&](int delay) {
            face.looking = g_timeout_add(static_cast<guint>(delay), keyboard_back_here, &face);
        });
}

void choose(GtkButton*, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    if (face.dialog) {
        gtk_window_present(GTK_WINDOW(face.dialog));
        return;
    }
    // GTK's own dialog, any file (a list may have any name), one at a
    // time; in front of the host's window, to which it belongs.
    face.dialog = gtk_file_chooser_dialog_new(
        "Choose Filter", nullptr, GTK_FILE_CHOOSER_ACTION_OPEN, "_Cancel", GTK_RESPONSE_CANCEL,
        "_Open", GTK_RESPONSE_ACCEPT, nullptr);
    gtk_window_set_modal(GTK_WINDOW(face.dialog), TRUE);
    face.session->choosing();
    face.closed_for_user = false;
    g_signal_connect(face.dialog, "response", G_CALLBACK(chosen), &face);
    gtk_widget_realize(face.dialog);
    if (const Window own = window_of(face.dialog))
        convolver::window::make_transient(face.x, own,
                                          convolver::window::host_window(face.x, face.parent));
    gtk_window_present(GTK_WINDOW(face.dialog));
}

// The host closed the editor or replaced the project. The old dialog's
// answer would be discarded.
void end_choice(Face& face) {
    if (!face.dialog)
        return;
    face.closed_for_user = true;
    gtk_dialog_response(GTK_DIALOG(face.dialog), GTK_RESPONSE_CANCEL);
}

// "toggled", not a click: a screen reader's toggle and the keyboard change
// the box without one. refresh() shows the plug-in's value without sending
// it back.
void bypass_toggled(GtkCheckButton* button, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    if (!face.showing)
        face.session->set_bypass(gtk_check_button_get_active(button));
}

// A click in the window takes the keyboard for it (embed_x11.hpp).
void clicked(GtkGestureClick* click, int, double, double, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    if (face.own)
        convolver::window::take_keyboard(
            face.x, face.own,
            gtk_event_controller_get_current_event_time(GTK_EVENT_CONTROLLER(click)));
}
gboolean readable(int, GIOCondition, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    const Session::Update update = face.session->read();
    if (update.ended) {
        face.done = true;
        return G_SOURCE_REMOVE;
    }
    if (update.content)
        refresh(face);
    if (update.choice_over)
        end_choice(face);
    return G_SOURCE_CONTINUE;
}

// What the X server says about the host's window, read before GDK reads
// it. The window the plug-in was given is the one source of this window's
// size and lifetime: when the host resizes it, this window fills it again,
// and when the host destroys it (and this window with it), the program
// says so and ends. GDK does not expect a window of its own to be
// destroyed by another program, so it is not shown that event. Where the
// window is on the screen GTK asks the X server when it needs to (for a
// tooltip), so unlike Qt it is told nothing when the host's window moves.
gboolean x_event(GdkDisplay*, gpointer event, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    const auto* x = static_cast<const XEvent*>(event);
    if (x->type == DestroyNotify) {
        const Window gone = x->xdestroywindow.window;
        if ((face.own && gone == face.own) || gone == face.parent) {
            if (!face.done)
                face.session->closed_by_host();
            face.done = true;
            face.own = 0;
            return TRUE;
        }
    } else if (x->type == ConfigureNotify) {
        const auto& changed = x->xconfigure;
        if (changed.window == face.parent && changed.width > 0 && changed.height > 0) {
            face.put_back = 0;
            take(face,
                 {static_cast<unsigned>(changed.width), static_cast<unsigned>(changed.height)});
        } else if (face.own && changed.window == face.own && !changed.send_event &&
                   (changed.x != 0 || changed.y != 0) && face.put_back < most_put_back) {
            // Something moved this window in the host's: it goes back
            // to fill it. GDK itself does, since some GTK after 4.14 (seen
            // in 4.22): it keeps a place for each of its windows, for a
            // new one the middle of the screen, and sets that place again
            // when it resizes the window itself, as it does when the
            // window is first shown. The X server takes the place as one
            // in the host's window, so the window opened far outside what
            // the host shows. Put back, GDK is told by the X server where
            // the window is and leaves it there. Not without end: against
            // something that moves it each time, the host's next resize
            // tries again.
            ++face.put_back;
            if (const auto size = convolver::window::area_of(face.x, face.parent))
                take(face, *size);
        }
    }
    return FALSE;
}

// What GTK writes goes to the host's output, which this program shares.
// One line is left out: GTK says at each opening of the file dialog that
// it has no parent among GTK's own windows, and it cannot have one, since
// it belongs to the host's window (make_transient()).
GLogWriterOutput written(GLogLevelFlags level, const GLogField* fields, gsize count, gpointer) {
    for (gsize field = 0; field < count; ++field) {
        if (std::strcmp(fields[field].key, "MESSAGE") != 0 || !fields[field].value)
            continue;
        const auto* words = static_cast<const char*>(fields[field].value);
        const std::string_view message(words, fields[field].length < 0
                                                  ? std::strlen(words)
                                                  : static_cast<std::size_t>(fields[field].length));
        if (message.find("mapped without a transient parent") != std::string_view::npos)
            return G_LOG_WRITER_HANDLED;
    }
    return g_log_writer_default(level, fields, count, nullptr);
}

GtkWidget* line(bool bold) {
    GtkWidget* label = gtk_label_new(nullptr);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    if (bold) {
        PangoAttrList* attributes = pango_attr_list_new();
        pango_attr_list_insert(attributes, pango_attr_weight_new(PANGO_WEIGHT_BOLD));
        gtk_label_set_attributes(GTK_LABEL(label), attributes);
        pango_attr_list_unref(attributes);
    }
    return label;
}

void build(Face& face) {
    face.window = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(face.window), "Convolver");
    gtk_window_set_decorated(GTK_WINDOW(face.window), FALSE);
    GtkWidget* column = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    for (const auto set : {gtk_widget_set_margin_top, gtk_widget_set_margin_bottom,
                           gtk_widget_set_margin_start, gtk_widget_set_margin_end})
        set(column, margin);
    GtkWidget* top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    face.choose = gtk_button_new_with_label("Choose Filter…");
    gtk_widget_set_tooltip_text(
        face.choose,
        "Choose a filter file: a configuration, a configuration list or an impulse response");
    face.filter = line(true);
    // A long name never asks for more room than a few letters: it cannot
    // make the window wider than the host's.
    gtk_label_set_ellipsize(GTK_LABEL(face.filter), PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_width_chars(GTK_LABEL(face.filter), 8);
    // The name can be selected and copied, which in GTK makes it one of
    // Tab's stops (a selectable label that is told not to take the
    // keyboard stops Tab at the control before it, in GTK 4.14).
    gtk_label_set_selectable(GTK_LABEL(face.filter), TRUE);
    gtk_widget_set_hexpand(face.filter, TRUE);
    face.status = line(false);
    face.bypass = gtk_check_button_new_with_label("Bypass");
    gtk_box_append(GTK_BOX(top), face.choose);
    gtk_box_append(GTK_BOX(top), face.filter);
    gtk_box_append(GTK_BOX(top), face.status);
    gtk_box_append(GTK_BOX(top), face.bypass);

    face.details = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(face.details), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(face.details), FALSE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(face.details), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_accepts_tab(GTK_TEXT_VIEW(face.details), FALSE); // Tab moves on.
    // What a screen reader calls it; it reads the text itself from it.
    gtk_accessible_update_property(GTK_ACCESSIBLE(face.details), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   "Details", -1);
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(face.details));
    gtk_text_buffer_create_tag(buffer, "plain", nullptr);
    gtk_text_buffer_create_tag(buffer, "bold", "weight", PANGO_WEIGHT_BOLD, nullptr);
    gtk_text_buffer_create_tag(buffer, "apart", "pixels-above-lines", 5, nullptr);
    gtk_widget_add_css_class(face.details, "convolver-details");
    face.details_scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(face.details_scroll), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(face.details_scroll), face.details);
    gtk_widget_set_vexpand(face.details_scroll, TRUE);
    gtk_widget_set_visible(face.details_scroll, FALSE); // Until there is something to say.
    gtk_box_append(GTK_BOX(column), top);
    gtk_box_append(GTK_BOX(column), face.details_scroll);
    gtk_window_set_child(GTK_WINDOW(face.window), column);
    // The text has the window's own background, not a text box's.
    GtkCssProvider* look = gtk_css_provider_new();
    gtk_css_provider_load_from_data(
        look, "textview.convolver-details, textview.convolver-details text { background: none; }",
        -1);
    gtk_style_context_add_provider_for_display(gtk_widget_get_display(face.window),
                                               GTK_STYLE_PROVIDER(look),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(look);

    g_signal_connect(face.choose, "clicked", G_CALLBACK(choose), &face);
    g_signal_connect(face.bypass, "toggled", G_CALLBACK(bypass_toggled), &face);
    GtkGesture* click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 0); // Any button.
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click), GTK_PHASE_CAPTURE);
    g_signal_connect(click, "pressed", G_CALLBACK(clicked), &face);
    gtk_widget_add_controller(face.window, GTK_EVENT_CONTROLLER(click));
}
} // namespace

int main(int argc, char** argv) {
    const auto arguments = convolver::window::arguments(argc, argv);
    if (!arguments) {
        std::fprintf(stderr, "%s\n", convolver::window::usage);
        return 64;
    }
    Session session(arguments->socket);
    if (const std::string problem = convolver::window::display_problem(); !problem.empty()) {
        // No display named: none of this host's windows can be shown. A
        // display that is named and does not answer may answer the next
        // time (an X server with every place for a client taken has one
        // free again later), so that is this opening's fault alone.
        const char* named = std::getenv("DISPLAY");
        if (!named || !*named)
            session.fail(problem);
        else
            session.missed(problem);
        return 1;
    }
    // The host's window is an X11 window, on a Wayland desktop too
    // (XWayland). The window is drawn by GTK's plain renderer, which needs
    // no graphics driver; a user's own choice of renderer stands. GDK
    // readies OpenGL as it opens an X11 display whichever renderer draws,
    // which brought the graphics driver into this process all the same
    // (with Mesa's driver for no graphics card: two thirds of the
    // program's memory, nine threads and half its time to start), so with
    // the plain renderer GDK is told to leave OpenGL alone: `GDK_DISABLE`
    // since GTK 4.16, a word in `GDK_DEBUG` before it.
    ::setenv("GDK_BACKEND", "x11", 1);
    ::setenv("GSK_RENDERER", "cairo", 0);
    if (const char* renderer = std::getenv("GSK_RENDERER");
        renderer && std::string_view(renderer) == "cairo") {
        // Added to what the variable holds already, which stands.
        const bool newer = gtk_get_major_version() > 4 || gtk_get_minor_version() >= 16;
        const char* name = newer ? "GDK_DISABLE" : "GDK_DEBUG";
        const char* held = std::getenv(name);
        const std::string word = newer ? "gl" : "gl-disable";
        const std::string words = held && *held ? std::string(held) + "," + word : word;
        ::setenv(name, words.c_str(), 1);
        // The plain renderer redraws only where it finds a change, and it
        // can leave a pixel or two of a line's earlier words beside the
        // new ones (GTK 4.22 with Noto Sans at 10 points, which is what
        // "Sans" means on Ubuntu; a plain GTK window does the same). So
        // this program's windows are drawn whole each time: Convolver's
        // is small and changes seldom, and GTK's file dialog costs a
        // little more of the processor while it is open. GTK takes the
        // word outside its own debug builds from 4.14; before that it
        // would only complain. A user's "all" holds the word already, and
        // GTK reads any word beside "all" as one to leave out.
        const std::string_view drawing = std::getenv("GSK_DEBUG") ? std::getenv("GSK_DEBUG") : "";
        const auto holds = [&](std::string_view sought) {
            for (std::size_t from = 0; from <= drawing.size();) {
                const std::size_t to =
                    std::min(drawing.find_first_of(":;, \t", from), drawing.size());
                if (drawing.substr(from, to - from) == sought)
                    return true;
                from = to + 1;
            }
            return false;
        };
        const bool taken = gtk_get_major_version() > 4 || gtk_get_minor_version() >= 14;
        if (taken && !holds("all") && !holds("full-redraw")) {
            const std::string whole = "full-redraw";
            ::setenv("GSK_DEBUG",
                     (drawing.empty() ? whole : std::string(drawing) + "," + whole).c_str(), 1);
        }
    }
    g_log_set_writer_func(written, nullptr, nullptr);
    // What a screen reader calls the program (GTK gives it the program's
    // name), and the names GTK's file dialog records with a chosen file in
    // the desktop's list of recent files. With an application name and no
    // program name, GTK 4.14 ended the program, in GLib's
    // g_bookmark_file_get_application_info, the second time its dialog
    // opened.
    g_set_prgname("Convolver");
    g_set_application_name("Convolver");
    if (!gtk_init_check()) {
        session.missed("GTK could not start on the X11 display");
        return 1;
    }
    GdkDisplay* display = gdk_display_get_default();
    if (!display || !GDK_IS_X11_DISPLAY(display)) {
        session.fail("GTK gave no X11 connection");
        return 1;
    }
    Face face;
    face.session = &session;
    face.parent = arguments->parent;
    face.x = gdk_x11_display_get_xdisplay(display);
    build(face);
    // What the plug-in sent before the window existed: what to show.
    if (session.read().ended)
        return 0;
    refresh(face);
    // The host's window says how large this one is, now and whenever the
    // host resizes it, and ends this program when the host destroys it:
    // what the X server tells of it is listened for first, then asked for,
    // then the size is read, so that no change between them is missed.
    g_signal_connect(display, "xevent", G_CALLBACK(x_event), &face);
    convolver::window::follow(face.x, face.parent);
    const auto size = convolver::window::area_of(face.x, face.parent);
    if (size)
        take(face, *size);
    gtk_widget_realize(face.window);
    // GDK draws a window's next picture only once the window manager has
    // said that it showed the last one, where the window manager says such
    // things (Mutter does, on a GNOME desktop). This window is not the
    // window manager's, so nothing would ever be said: the window showed
    // its first picture for good, while its controls went on working.
    if (GdkSurface* surface = gtk_native_get_surface(GTK_NATIVE(face.window)))
        gdk_x11_surface_set_frame_sync_enabled(surface, FALSE);
    const Window own = window_of(face.window);
    if (!size || !own || !convolver::window::place_in_host(face.x, own, face.parent)) {
        session.missed("the host's window is not there");
        return 1;
    }
    face.own = own;
    take(face, *size); // Again, now that the window exists: exact to the pixel.
    gtk_widget_set_visible(face.window, TRUE);
    g_unix_fd_add(arguments->socket, static_cast<GIOCondition>(G_IO_IN | G_IO_HUP), readable,
                  &face);
    session.shown_in_host(needs(face));
    while (!face.done)
        g_main_context_iteration(nullptr, TRUE);
    return 0;
}

G_GNUC_END_IGNORE_DEPRECATIONS
