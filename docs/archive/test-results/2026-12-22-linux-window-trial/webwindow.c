// SPDX-License-Identifier: GPL-2.0-or-later
// The same trial with a web page: a WebKitGTK view in a GTK 3 window moved
// into the host's window (argv[1]), reporting over the socket (argv[2]).
#include <gdk/gdkx.h>
#include <gtk/gtk.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <webkit2/webkit2.h>
static int sock = -1;
static gint64 started;
static void say(const char* what, const char* value) {
    char line[256];
    int n = g_snprintf(line, sizeof line, "%s: %s\n", what, value);
    send(sock, line, (size_t)n, MSG_NOSIGNAL);
}
static void on_message(WebKitUserContentManager* m, WebKitJavascriptResult* r, gpointer u) {
    (void)m; (void)u;
    char* text = jsc_value_to_string(webkit_javascript_result_get_js_value(r));
    say("page", text);
    g_free(text);
}
static void on_load(WebKitWebView* v, WebKitLoadEvent e, gpointer u) {
    (void)v; (void)u;
    if (e == WEBKIT_LOAD_FINISHED) {
        char ms[32];
        g_snprintf(ms, sizeof ms, "%ld ms after start", (long)((g_get_monotonic_time() - started) / 1000));
        say("page loaded", ms);
    }
}
static gboolean on_press(GtkWidget* w, GdkEvent* e, gpointer u) {
    (void)e; (void)u;
    GdkWindow* gw = gtk_widget_get_window(gtk_widget_get_toplevel(w));
    XSetInputFocus(GDK_WINDOW_XDISPLAY(gw), GDK_WINDOW_XID(gw), RevertToParent, CurrentTime);
    return FALSE;
}
static const char* page =
    "<!doctype html><html lang='en'><meta charset='utf-8'><title>Convolver</title>"
    "<style>body{font:14px system-ui,sans-serif;margin:12px;display:flex;flex-direction:column;height:calc(100vh - 24px)}"
    ".top,.bottom{display:flex;gap:8px;align-items:center}.top span{flex:1}main{flex:1;border-top:1px solid #ccc;margin-top:8px}"
    "input[type=range]{flex:1}</style>"
    "<div class='top'><span role='status'>Playing room-correction.cfg, 2 in, 2 out, 48 kHz</span>"
    "<button id='choose'>Choose Filter…</button><label><input type='checkbox' id='bypass'> Bypass</label></div><main></main>"
    "<div class='bottom'><label for='gain'>Gain (dB)</label><input id='gain' type='text' size='8'>"
    "<label for='mix'>Mix</label><input id='mix' type='range' min='0' max='100' value='100'></div>"
    "<script>const s=t=>window.webkit.messageHandlers.host.postMessage(t);"
    "choose.onclick=()=>s('choose clicked');bypass.onchange=()=>s('bypass '+(bypass.checked?'on':'off'));"
    "gain.oninput=()=>s('gain field '+gain.value);mix.oninput=()=>s('mix '+mix.value);</script></html>";
int main(int argc, char** argv) {
    started = g_get_monotonic_time();
    gtk_init(&argc, &argv);
    Window parent = (Window)strtoul(argv[1], NULL, 10);
    sock = atoi(argv[2]);
    GtkWidget* win = gtk_window_new(GTK_WINDOW_POPUP);
    gtk_window_set_title(GTK_WINDOW(win), "Convolver");
    gtk_window_set_default_size(GTK_WINDOW(win), 560, 330);
    gtk_widget_realize(win);
    GdkWindow* gw = gtk_widget_get_window(win);
    XReparentWindow(GDK_WINDOW_XDISPLAY(gw), GDK_WINDOW_XID(gw), parent, 0, 0);
    WebKitUserContentManager* manager = webkit_user_content_manager_new();
    g_signal_connect(manager, "script-message-received::host", G_CALLBACK(on_message), NULL);
    webkit_user_content_manager_register_script_message_handler(manager, "host");
    GtkWidget* view = webkit_web_view_new_with_user_content_manager(manager);
    g_signal_connect(view, "load-changed", G_CALLBACK(on_load), NULL);
    gtk_widget_add_events(view, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(view, "button-press-event", G_CALLBACK(on_press), NULL);
    gtk_container_add(GTK_CONTAINER(win), view);
    webkit_web_view_load_html(WEBKIT_WEB_VIEW(view), page, NULL);
    gtk_widget_show_all(win);
    say("window", "web view, reparent");
    gtk_main();
    return 0;
}
