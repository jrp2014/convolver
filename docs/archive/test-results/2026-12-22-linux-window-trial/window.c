// SPDX-License-Identifier: GPL-2.0-or-later
// The window program: native GTK 3 controls in a GtkPlug placed in the
// host's window (argv[1]), reporting over the inherited socket (argv[2]).
#include <gtk/gtk.h>
#include <gtk/gtkx.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <gdk/gdkx.h>
static int sock = -1;
static gint64 started;
static void say(const char* what, const char* value) {
    char line[256];
    int n = g_snprintf(line, sizeof line, "%s: %s\n", what, value);
    send(sock, line, (size_t)n, MSG_NOSIGNAL);
}
static void on_entry(GtkEditable* e, gpointer u) { (void)u; say("gain field", gtk_entry_get_text(GTK_ENTRY(e))); }
static void on_bypass(GtkToggleButton* b, gpointer u) { (void)u; say("bypass", gtk_toggle_button_get_active(b) ? "on" : "off"); }
static void on_choose(GtkButton* b, gpointer u) { (void)b; (void)u; say("choose", "clicked"); }
static void on_scale(GtkRange* r, gpointer u) { (void)u; char v[32]; g_snprintf(v, sizeof v, "%.1f", gtk_range_get_value(r)); say("mix", v); }
static gboolean on_press(GtkWidget* w, GdkEvent* e, gpointer u) {
    (void)e; (void)u;
    if (g_getenv("SPIKE_TAKE_FOCUS")) { // what a drawn plug-in window does: take the X focus itself
        GdkWindow* gw = gtk_widget_get_window(gtk_widget_get_toplevel(w));
        XSetInputFocus(GDK_WINDOW_XDISPLAY(gw), GDK_WINDOW_XID(gw), RevertToParent, CurrentTime);
    }
    return FALSE;
}
int main(int argc, char** argv) {
    started = g_get_monotonic_time();
    gtk_init(&argc, &argv);
    Window parent = (Window)strtoul(argv[1], NULL, 10);
    sock = atoi(argv[2]);
    const char* mode = g_getenv("SPIKE_MODE"); // unset: GtkPlug; "reparent": an ordinary window moved into the host's; "floating"
    GtkWidget* plug = !mode ? gtk_plug_new(parent)
                            : gtk_window_new(strcmp(mode, "reparent") == 0 ? GTK_WINDOW_POPUP : GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(plug), "Convolver");
    if (mode && strcmp(mode, "reparent") == 0) {
        gtk_window_set_default_size(GTK_WINDOW(plug), 560, 330);
        gtk_widget_realize(plug);
        GdkWindow* gw = gtk_widget_get_window(plug);
        XReparentWindow(GDK_WINDOW_XDISPLAY(gw), GDK_WINDOW_XID(gw), parent, 0, 0);
    }
    gtk_widget_add_events(plug, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(plug, "button-press-event", G_CALLBACK(on_press), NULL);
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(box), 12);
    GtkWidget* top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* status = gtk_label_new("Playing room-correction.cfg, 2 in, 2 out, 48 kHz");
    gtk_label_set_xalign(GTK_LABEL(status), 0);
    GtkWidget* choose = gtk_button_new_with_mnemonic("_Choose Filter…");
    GtkWidget* bypass = gtk_check_button_new_with_mnemonic("_Bypass");
    gtk_box_pack_start(GTK_BOX(top), status, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(top), choose, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), bypass, FALSE, FALSE, 0);
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget* gl = gtk_label_new_with_mnemonic("_Gain (dB)");
    GtkWidget* gain = gtk_entry_new();
    gtk_label_set_mnemonic_widget(GTK_LABEL(gl), gain);
    GtkWidget* ml = gtk_label_new_with_mnemonic("_Mix");
    GtkWidget* mix = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
    gtk_label_set_mnemonic_widget(GTK_LABEL(ml), mix);
    gtk_range_set_value(GTK_RANGE(mix), 100);
    gtk_box_pack_start(GTK_BOX(row), gl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), gain, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), ml, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), mix, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), top, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(box), row, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(plug), box);
    gtk_widget_add_events(gain, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(gain, "button-press-event", G_CALLBACK(on_press), NULL);
    g_signal_connect(gain, "changed", G_CALLBACK(on_entry), NULL);
    g_signal_connect(bypass, "toggled", G_CALLBACK(on_bypass), NULL);
    g_signal_connect(choose, "clicked", G_CALLBACK(on_choose), NULL);
    g_signal_connect(mix, "value-changed", G_CALLBACK(on_scale), NULL);
    g_signal_connect(plug, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    gtk_widget_show_all(plug);
    gdk_window_resize(gtk_widget_get_window(plug), 560, 330);
    if (!mode && !g_getenv("SPIKE_NO_MAP")) { // a host without XEmbed never maps the window: do it here
        GdkWindow* gw = gtk_widget_get_window(plug);
        XMapRaised(GDK_WINDOW_XDISPLAY(gw), GDK_WINDOW_XID(gw));
    }
    say("window", mode ? mode : gtk_plug_get_embedded(GTK_PLUG(plug)) ? "embedded (XEmbed host)" : "shown without an XEmbed host");
    { char ms[32]; g_snprintf(ms, sizeof ms, "%ld ms after start", (long)((g_get_monotonic_time() - started) / 1000)); say("window shown", ms); }
    gtk_main();
    return 0;
}
