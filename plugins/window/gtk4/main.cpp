// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype): the GTK 4 face of the Linux window program
// (convolver-window-gtk4): the window's top line and problems area in GTK
// widgets, shown inside the host's X11 window. What it shows and the
// conversation with the plug-in are face.hpp's; putting the window in the
// host's is embed_x11.hpp's. GTK is the desktop's own copy and is loaded
// into this process only, never the host's.
#include "../embed_x11.hpp"
#include "../face.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <gdk/x11/gdkx.h>
#include <glib-unix.h>
#include <gtk/gtk.h>
#include <string>

namespace {
using convolver::window::Session;
using convolver::window::Shown;

constexpr int least_width = 560;
constexpr int least_height = 220;

struct Face {
    Session* session = nullptr;
    unsigned long parent = 0;
    GtkWidget* window = nullptr;
    GtkWidget* filter = nullptr;
    GtkWidget* status = nullptr;
    GtkWidget* bypass = nullptr;
    GtkWidget* description = nullptr;
    GtkWidget* headline = nullptr;
    GtkWidget* message = nullptr;
    GtkWidget* message_scroll = nullptr; // Around message.
    GtkWidget* dialog = nullptr;
    bool showing = false; // refresh() is setting Bypass: not the user's change.
    bool done = false;
};

Display* display_of(GtkWidget* widget) {
    return gdk_x11_display_get_xdisplay(gtk_widget_get_display(widget));
}
Window window_of(GtkWidget* widget) {
    GdkSurface* surface = gtk_native_get_surface(GTK_NATIVE(widget));
    return surface ? gdk_x11_surface_get_xid(surface) : 0;
}

GtkWidget* text_label(bool bold, bool wraps) {
    GtkWidget* label = gtk_label_new(nullptr);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_label_set_selectable(GTK_LABEL(label), TRUE);
    if (wraps)
        gtk_label_set_wrap(GTK_LABEL(label), TRUE);
    if (bold) {
        PangoAttrList* attributes = pango_attr_list_new();
        pango_attr_list_insert(attributes, pango_attr_weight_new(PANGO_WEIGHT_BOLD));
        gtk_label_set_attributes(GTK_LABEL(label), attributes);
        pango_attr_list_unref(attributes);
    }
    return label;
}

void set_text(GtkWidget* label, const std::string& text, bool hide_when_empty) {
    gtk_label_set_text(GTK_LABEL(label), text.c_str());
    if (hide_when_empty)
        gtk_widget_set_visible(label, !text.empty());
}

void refresh(Face& face) {
    const Shown& shown = face.session->shown();
    set_text(face.filter, shown.filter, false);
    gtk_widget_set_tooltip_text(face.filter, shown.filter.c_str());
    set_text(face.status, shown.status, false);
    gtk_widget_set_tooltip_text(face.status, shown.status_help.c_str());
    face.showing = true;
    gtk_check_button_set_active(GTK_CHECK_BUTTON(face.bypass), shown.bypass);
    face.showing = false;
    gtk_widget_set_tooltip_text(face.bypass, shown.bypass_help.c_str());
    set_text(face.description, shown.description, true);
    set_text(face.headline, shown.headline, true);
    set_text(face.message, shown.message, false);
    gtk_widget_set_visible(face.message_scroll, !shown.message.empty());
}

// The size the window needs now, in the screen's pixels.
convolver::window::Size needs(Face& face) {
    int width = 0, height = 0;
    gtk_widget_measure(face.window, GTK_ORIENTATION_HORIZONTAL, -1, &width, nullptr, nullptr,
                       nullptr);
    width = std::max(width, least_width);
    gtk_widget_measure(face.window, GTK_ORIENTATION_VERTICAL, width, &height, nullptr, nullptr,
                       nullptr);
    height = std::max(height, least_height);
    const int scale = gtk_widget_get_scale_factor(face.window);
    return {static_cast<std::uint32_t>(width * scale), static_cast<std::uint32_t>(height * scale)};
}

// The size the host gave, in the screen's pixels.
void take(Face& face, convolver::window::Size size) {
    const int scale = std::max(1, gtk_widget_get_scale_factor(face.window));
    gtk_window_set_default_size(GTK_WINDOW(face.window), static_cast<int>(size.width) / scale,
                                static_cast<int>(size.height) / scale);
    if (const Window own = window_of(face.window))
        convolver::window::resize_in_host(display_of(face.window), own, size.width, size.height);
}

G_GNUC_BEGIN_IGNORE_DEPRECATIONS // GtkFileChooserDialog: GTK 4.6 has no GtkFileDialog.
    void chosen(GtkDialog* dialog, int response, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    if (response == GTK_RESPONSE_ACCEPT) {
        if (GFile* file = gtk_file_chooser_get_file(GTK_FILE_CHOOSER(dialog))) {
            if (char* path = g_file_get_path(file)) {
                face.session->choose(path);
                g_free(path);
            }
            g_object_unref(file);
        }
    }
    face.dialog = nullptr;
    gtk_window_destroy(GTK_WINDOW(dialog));
}

void choose(GtkButton*, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    if (face.dialog) {
        gtk_window_present(GTK_WINDOW(face.dialog));
        return;
    }
    // GTK's dialog, any file (a list may have any name), one at a time,
    // belonging to the host's window so that it stays in front of it.
    face.dialog = gtk_file_chooser_dialog_new(
        "Choose Filter", nullptr, GTK_FILE_CHOOSER_ACTION_OPEN, "_Cancel", GTK_RESPONSE_CANCEL,
        "_Open", GTK_RESPONSE_ACCEPT, nullptr);
    gtk_window_set_modal(GTK_WINDOW(face.dialog), TRUE);
    g_signal_connect(face.dialog, "response", G_CALLBACK(chosen), &face);
    gtk_widget_realize(face.dialog);
    Display* x = display_of(face.dialog);
    if (const Window own = window_of(face.dialog))
        convolver::window::make_transient(x, own, convolver::window::host_window(x, face.parent));
    gtk_window_present(GTK_WINDOW(face.dialog));
}
G_GNUC_END_IGNORE_DEPRECATIONS

void bypass_toggled(GtkCheckButton* button, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    if (!face.showing)
        face.session->set_bypass(gtk_check_button_get_active(button));
}

// A click in the window takes the keyboard for it (embed_x11.hpp).
void clicked(GtkGestureClick* click, int, double, double, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    if (const Window own = window_of(face.window))
        convolver::window::take_keyboard(
            display_of(face.window), own,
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
    if (update.size)
        take(face, *update.size);
    return G_SOURCE_CONTINUE;
}

// The host closed its window, and this one with it. GDK does not expect a
// window of its own to be destroyed by another program and stops on an
// assertion when it learns of it (GTK 4.14), so the X11 event is taken
// before GDK sees it and the program ends here: it has nothing to save.
gboolean x_event(GdkDisplay*, gpointer event, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    const auto* x = static_cast<const XEvent*>(event);
    if (x->type != DestroyNotify || !face.window ||
        x->xdestroywindow.window != window_of(face.window))
        return FALSE;
    face.session->closed_by_host();
    std::_Exit(0);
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
        session.fail(problem);
        return 1;
    }
    // The host's window is an X11 window, on a Wayland desktop too
    // (XWayland). GTK's plain renderer starts several times sooner here and
    // needs no graphics driver in this process; a user's own choice stands.
    ::setenv("GDK_BACKEND", "x11", 1);
    ::setenv("GSK_RENDERER", "cairo", 0);
    // What a screen reader calls the program (GTK gives it the program's
    // name), and the names GTK's file dialog records with a chosen file in
    // the desktop's list of recent files. With an application name and no
    // program name, GTK 4.14 ended the program, in GLib's
    // g_bookmark_file_get_application_info, the second time its dialog
    // opened.
    g_set_prgname("Convolver");
    g_set_application_name("Convolver");
    if (!gtk_init_check()) {
        session.fail("GTK could not start on the X11 display");
        return 1;
    }
    Face face;
    face.session = &session;
    face.parent = arguments->parent;
    face.window = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(face.window), "Convolver");
    gtk_window_set_decorated(GTK_WINDOW(face.window), FALSE);

    GtkWidget* column = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    for (const auto set : {gtk_widget_set_margin_top, gtk_widget_set_margin_bottom,
                           gtk_widget_set_margin_start, gtk_widget_set_margin_end})
        set(column, 12);
    GtkWidget* top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* choose_button = gtk_button_new_with_label("Choose Filter…");
    gtk_widget_set_tooltip_text(
        choose_button,
        "Choose a filter file: a configuration, a configuration list or an impulse response");
    face.filter = text_label(true, false);
    gtk_label_set_ellipsize(GTK_LABEL(face.filter), PANGO_ELLIPSIZE_MIDDLE);
    gtk_widget_set_hexpand(face.filter, TRUE);
    face.status = text_label(false, false);
    face.bypass = gtk_check_button_new_with_label("Bypass");
    gtk_box_append(GTK_BOX(top), choose_button);
    gtk_box_append(GTK_BOX(top), face.filter);
    gtk_box_append(GTK_BOX(top), face.status);
    gtk_box_append(GTK_BOX(top), face.bypass);
    face.description = text_label(false, true);
    face.headline = text_label(true, true);
    face.message = text_label(false, true);
    gtk_box_append(GTK_BOX(column), top);
    gtk_box_append(GTK_BOX(column), face.description);
    gtk_box_append(GTK_BOX(column), face.headline);
    // The explanation scrolls, so that what the window shows never decides
    // how small the host may make it (PLUG-110).
    gtk_widget_set_valign(face.message, GTK_ALIGN_START);
    face.message_scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(face.message_scroll), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(face.message_scroll), face.message);
    gtk_widget_set_vexpand(face.message_scroll, TRUE);
    gtk_box_append(GTK_BOX(column), face.message_scroll);
    gtk_window_set_child(GTK_WINDOW(face.window), column);

    g_signal_connect(choose_button, "clicked", G_CALLBACK(choose), &face);
    g_signal_connect(face.bypass, "toggled", G_CALLBACK(bypass_toggled), &face);
    GtkGesture* click = gtk_gesture_click_new();
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click), GTK_PHASE_CAPTURE);
    g_signal_connect(click, "pressed", G_CALLBACK(clicked), &face);
    gtk_widget_add_controller(face.window, GTK_EVENT_CONTROLLER(click));

    // What the plug-in sent before the window existed: what to show, and
    // the host's size if it has changed since the program was started.
    const Session::Update first = session.read();
    if (first.ended)
        return 0;
    refresh(face);
    const convolver::window::Size size = first.size.value_or(arguments->size);
    take(face, size);
    gtk_widget_realize(face.window);
    if (!convolver::window::place_in_host(display_of(face.window), window_of(face.window),
                                          arguments->parent)) {
        session.missed("the host's window is not there");
        return 1;
    }
    // Again, now that the window exists: its size to the pixel, which
    // GTK's whole units do not reach at an odd size on a scaled desktop.
    take(face, size);
    g_signal_connect(gtk_widget_get_display(face.window), "xevent", G_CALLBACK(x_event), &face);
    gtk_window_present(GTK_WINDOW(face.window));
    g_unix_fd_add(arguments->socket, static_cast<GIOCondition>(G_IO_IN | G_IO_HUP), readable,
                  &face);
    session.shown_in_host(needs(face));
    while (!face.done)
        g_main_context_iteration(nullptr, TRUE);
    return 0;
}
