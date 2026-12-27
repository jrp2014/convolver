// SPDX-License-Identifier: GPL-2.0-or-later
// The trial with GTK 4, which has no embedding widget: an ordinary GTK 4
// window whose X11 window is made unmanaged and moved into the host's
// window (argv[1]), reporting over the socket (argv[2]).
#include <gdk/x11/gdkx.h>
#include <gtk/gtk.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <X11/Xlib.h>
static int sock = -1;
static gint64 started;
static Window parent;
static GtkWidget* win;
static void say(const char* what, const char* value) {
    char line[256];
    int n = g_snprintf(line, sizeof line, "%s: %s\n", what, value);
    send(sock, line, (size_t)n, MSG_NOSIGNAL);
}
static void on_entry(GtkEditable* e, gpointer u) { (void)u; say("gain field", gtk_editable_get_text(e)); }
static void on_bypass(GtkCheckButton* b, gpointer u) { (void)u; say("bypass", gtk_check_button_get_active(b) ? "on" : "off"); }
static void on_choose(GtkButton* b, gpointer u) { (void)b; (void)u; say("choose", "clicked"); }
static void take_focus(void) {
    GdkSurface* s = gtk_native_get_surface(GTK_NATIVE(win));
    XSetInputFocus(gdk_x11_display_get_xdisplay(gdk_surface_get_display(s)), gdk_x11_surface_get_xid(s), RevertToParent, CurrentTime);
}
static void on_pressed(GtkGestureClick* g, int n, double x, double y, gpointer u) {
    (void)g; (void)n; (void)x; (void)y; (void)u;
    if (g_getenv("SPIKE_TAKE_FOCUS")) take_focus();
}
static void on_map(GtkWidget* w, gpointer u) {
    (void)w; (void)u;
    char ms[32];
    g_snprintf(ms, sizeof ms, "%ld ms after start", (long)((g_get_monotonic_time() - started) / 1000));
    say("window shown", ms);
}
int main(int argc, char** argv) {
    started = g_get_monotonic_time();
    gtk_init();
    parent = (Window)strtoul(argv[1], NULL, 10);
    sock = atoi(argv[2]);
    win = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(win), "Convolver");
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(win), 560, 330);
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 12);
    gtk_widget_set_margin_start(box, 12); gtk_widget_set_margin_end(box, 12);
    GtkWidget* top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* status = gtk_label_new("Playing room-correction.cfg, 2 in, 2 out, 48 kHz");
    gtk_label_set_xalign(GTK_LABEL(status), 0);
    gtk_widget_set_hexpand(status, TRUE);
    GtkWidget* choose = gtk_button_new_with_mnemonic("_Choose Filter…");
    GtkWidget* bypass = gtk_check_button_new_with_mnemonic("_Bypass");
    gtk_box_append(GTK_BOX(top), status); gtk_box_append(GTK_BOX(top), choose); gtk_box_append(GTK_BOX(top), bypass);
    GtkWidget* middle = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(middle, TRUE);
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* gl = gtk_label_new_with_mnemonic("_Gain (dB)");
    GtkWidget* gain = gtk_entry_new();
    gtk_label_set_mnemonic_widget(GTK_LABEL(gl), gain);
    GtkWidget* ml = gtk_label_new_with_mnemonic("_Mix");
    GtkWidget* mix = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
    gtk_label_set_mnemonic_widget(GTK_LABEL(ml), mix);
    gtk_range_set_value(GTK_RANGE(mix), 100);
    gtk_widget_set_hexpand(mix, TRUE);
    gtk_box_append(GTK_BOX(row), gl); gtk_box_append(GTK_BOX(row), gain); gtk_box_append(GTK_BOX(row), ml); gtk_box_append(GTK_BOX(row), mix);
    gtk_box_append(GTK_BOX(box), top);
    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(box), middle);
    gtk_box_append(GTK_BOX(box), row);
    gtk_window_set_child(GTK_WINDOW(win), box);
    g_signal_connect(gain, "changed", G_CALLBACK(on_entry), NULL);
    g_signal_connect(bypass, "toggled", G_CALLBACK(on_bypass), NULL);
    g_signal_connect(choose, "clicked", G_CALLBACK(on_choose), NULL);
    GtkGesture* click = gtk_gesture_click_new();
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click), GTK_PHASE_CAPTURE);
    g_signal_connect(click, "pressed", G_CALLBACK(on_pressed), NULL);
    gtk_widget_add_controller(win, GTK_EVENT_CONTROLLER(click));
    g_signal_connect(win, "map", G_CALLBACK(on_map), NULL);
    // Realize without mapping, tell the window manager to leave the window
    // alone, move it into the host's window, then show it.
    gtk_widget_realize(win);
    GdkSurface* s = gtk_native_get_surface(GTK_NATIVE(win));
    Display* d = gdk_x11_display_get_xdisplay(gdk_surface_get_display(s));
    Window xid = gdk_x11_surface_get_xid(s);
    XSetWindowAttributes attributes;
    attributes.override_redirect = True;
    XChangeWindowAttributes(d, xid, CWOverrideRedirect, &attributes);
    XReparentWindow(d, xid, parent, 0, 0);
    XSync(d, False);
    gtk_window_present(GTK_WINDOW(win));
    say("window", "GTK 4, reparent");
    while (g_list_model_get_n_items(gtk_window_get_toplevels()) > 0) g_main_context_iteration(NULL, TRUE);
    return 0;
}
