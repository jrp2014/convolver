// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112, VST3-13: the GTK 4 face of the Linux window program
// (convolver-window-gtk4): the window's top line, problems area and settings in GTK
// widgets, shown inside the window the plug-in gives it: the holder that
// the plug-in keeps in the host's X11 window and at its size (holder.hpp),
// "the host's window" below. What it shows and the conversation with the
// plug-in are face.hpp's; putting the window in the host's is
// embed_x11.hpp's. It does what the Qt 6 face does (qt6/main.cpp), control
// for control, so that the two can be compared. GTK is the desktop's own
// copy and is loaded into this process only, never the host's.
#include "../embed_x11.hpp"
#include "../face.hpp"
#include "../mark.hpp"
#include <X11/Xlib-xcb.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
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
using convolver::window::ClickKeyboard;
using convolver::window::FilterItem;
using convolver::window::KeyboardWait;
using convolver::window::Press;
using convolver::window::Session;
using convolver::window::Setting;
using convolver::window::Shown;

// The window's least size before the desktop's scale: the other windows'
// least width, and a height for the top line, two filters compared, a short
// message, the playback settings and the speakers (the plug-in opens the
// host's window at this size).
constexpr int least_width = 560;
constexpr int least_height = 620;
constexpr int margin = 12;
constexpr int spacing = 8; // Between a row's controls.
// How often running the window is put back where it belongs (x_event()).
constexpr int most_put_back = 8;

// A slider's row: its name, the slider, the box for its value and the unit.
// A note under or beside a setting, in a slot as tall as the longest text
// it can show needs at the window's least width, so that a note coming,
// going or changing moves no control.
struct Note {
    GtkWidget* label = nullptr;
    std::string room;
    int width = -1;
};
struct Row {
    Setting setting{};
    GtkWidget* label = nullptr;
    GtkWidget* slider = nullptr;
    GtkWidget* box = nullptr;
    GtkWidget* unit = nullptr;
    bool typed = false; // The user changed the box's text and has not entered it.
    // Under the slider of a row that has them (add_ends()).
    GtkWidget* low = nullptr;
    GtkWidget* middle = nullptr;
    GtkWidget* high = nullptr;
    Note note;
};

// A menu's row: its name, the menu and its note.
struct Choice {
    GtkWidget* label = nullptr;
    GtkWidget* menu = nullptr;
    Note note;
};
// A tick box beside a menu, and its note.
struct Box {
    GtkWidget* box = nullptr;
    Note note;
};

// EDGE-4: one of the two filters compared: the button that plays it or, of
// the one that plays, its name, and beside it its level and timing.
struct Side {
    GtkWidget* play = nullptr;
    GtkWidget* play_label = nullptr; // Its words, shortened in the middle.
    GtkWidget* plays = nullptr;
    Note detail;
};

struct Face {
    Session* session = nullptr;
    unsigned long parent = 0; // The host's window that this one fills.
    Display* x = nullptr;
    Window own = 0; // This window, once it is in the host's.
    GtkWidget* window = nullptr;
    GtkWidget* choose = nullptr;
    GtkWidget* filter = nullptr;
    GtkWidget* mark = nullptr; // The status's symbol, in front of its word.
    GtkWidget* status = nullptr;
    GtkWidget* bypass = nullptr;
    GtkWidget* details = nullptr;        // The description, a problem and its explanation.
    GtkWidget* details_scroll = nullptr; // Around details.
    GtkWidget* controls = nullptr;       // Everything in the window, with its margins.
    std::string parts[3];                // What details shows.
    // EDGE-4: the filter menu's button, the two filters compared and, in the
    // message's place, the name of one.
    GtkWidget* more = nullptr;
    GtkWidget* comparison = nullptr;
    GtkWidget* question = nullptr;
    GtkWidget* levels = nullptr;
    GtkWidget* timing = nullptr;
    Side sides[2];
    GtkWidget* naming = nullptr;
    GtkWidget* asks = nullptr;
    GtkWidget* name = nullptr;
    std::string offered; // The name in the box as it opened.
    Row gain, mix, width;
    Choice gain_mode, latency;
    Box match, report_delay;
    // EDGE-20: beside the message, the buttons that answer it; and the
    // speakers' rows.
    GtkWidget* yes = nullptr;
    GtkWidget* no = nullptr;
    GtkWidget* speakers = nullptr;
    Note adjusted;
    GtkWidget* never = nullptr;
    GtkWidget* reset = nullptr;
    std::uint32_t asked = 0;     // The question or notice shown; 0 for none.
    GtkWidget* before = nullptr; // Had the keyboard when it came (a weak pointer).
    GtkWidget* dialog = nullptr;
    bool closed_for_user = false; // end_choice() closed the dialog, not the user.
    bool showing = false;         // refresh() is setting a control: not the user's change.
    bool done = false;
    int put_back = 0;    // Times running that the window was put back at the host's top left.
    KeyboardWait wait;   // The looks for the keyboard since the dialog closed.
    ClickKeyboard click; // The last click, for the keyboard a host takes back after it.
    guint settling = 0;  // The timer of the next look after a click; 0 for none.
    guint looking = 0;   // The timer of the next look; 0 when none is due.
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

// The slider's travel, in its own steps.
constexpr int steps = 1000;

int natural_width(GtkWidget* widget) {
    int natural = 0;
    gtk_widget_measure(widget, GTK_ORIENTATION_HORIZONTAL, -1, nullptr, &natural, nullptr, nullptr);
    return natural;
}
// The height of one line of the widget's text, and of `text` wrapped at
// `width`, in the widget's font.
int text_height(GtkWidget* widget, const std::string& text, int width) {
    PangoLayout* layout = gtk_widget_create_pango_layout(widget, text.c_str());
    if (GTK_IS_LABEL(widget))
        pango_layout_set_attributes(layout, gtk_label_get_attributes(GTK_LABEL(widget)));
    if (width > 0) {
        pango_layout_set_width(layout, width * PANGO_SCALE);
        pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
    }
    int height = 0;
    pango_layout_get_pixel_size(layout, nullptr, &height);
    g_object_unref(layout);
    return height;
}

void show_note(Note& note, const std::string& text, const std::string& room, int width) {
    gtk_label_set_text(GTK_LABEL(note.label), text.c_str());
    // The whole note, should a larger text than the desktop's cut it.
    tell(note.label, text);
    if (room == note.room && width == note.width)
        return;
    note.room = room;
    note.width = width;
    const int line = text_height(note.label, "X", 0);
    const int height = room.empty() ? 0 : text_height(note.label, room, width);
    gtk_label_set_lines(GTK_LABEL(note.label), line > 0 ? std::max(1, height / line) : 1);
    gtk_widget_set_size_request(note.label, -1, height);
    gtk_widget_set_visible(note.label, !room.empty());
}

void show_slider(Face& face, Row& row, const convolver::window::Slider& shown) {
    const std::string name = valid(shown.name);
    gtk_label_set_text(GTK_LABEL(row.label), name.c_str());
    std::string unit = valid(shown.unit);
    unit.erase(0, unit.find_first_not_of(' '));
    gtk_label_set_text(GTK_LABEL(row.unit), unit.c_str());
    gtk_range_set_value(GTK_RANGE(row.slider),
                        shown.position / (convolver::window::whole / double(steps)));
    // What a screen reader reads for the value, not the slider's steps.
    gtk_accessible_update_property(GTK_ACCESSIBLE(row.slider), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   name.c_str(), GTK_ACCESSIBLE_PROPERTY_VALUE_TEXT,
                                   valid(shown.spoken).c_str(), -1);
    tell(row.slider, valid(shown.slider_help));
    gtk_widget_set_sensitive(row.slider, shown.takes);
    gtk_accessible_update_property(GTK_ACCESSIBLE(row.box), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   (name + " value").c_str(), -1);
    tell(row.box, valid(shown.box_help));
    // Not editable, not insensitive: the number stays as readable as the rest.
    gtk_editable_set_editable(GTK_EDITABLE(row.box), shown.takes);
    // Text the user is typing stays until it is entered or left.
    if (!row.typed || !shown.takes) {
        // What was selected to type over stays selected, whatever comes.
        auto* const box = GTK_EDITABLE(row.box);
        const std::string was = gtk_editable_get_text(box), now = valid(shown.text);
        if (now != was) {
            int from = 0, to = 0;
            const int length = static_cast<int>(g_utf8_strlen(was.c_str(), -1));
            const bool all =
                gtk_editable_get_selection_bounds(box, &from, &to) && to - from == length;
            face.showing = true;
            if (all) {
                // Put beside the old text, which goes last, so that something
                // is selected all the time: GTK (4.6 and 4.22) takes a
                // selection given up and taken again within a millisecond for
                // a lost one, as for the name (VST3-55, below).
                int end = length;
                gtk_editable_insert_text(box, now.c_str(), -1, &end);
                gtk_editable_select_region(box, 0, -1);
                gtk_editable_delete_text(box, 0, length);
            } else
                gtk_editable_set_text(box, now.c_str());
            face.showing = false;
        }
        row.typed = false;
    }
    if (!row.low)
        return;
    gtk_label_set_text(GTK_LABEL(row.low), valid(shown.low).c_str());
    gtk_label_set_text(GTK_LABEL(row.middle), valid(shown.middle).c_str());
    gtk_label_set_text(GTK_LABEL(row.high), valid(shown.high).c_str());
}

void show_box(Face& face, const Box& box, const convolver::window::TickBox& shown) {
    face.showing = true;
    gtk_check_button_set_label(GTK_CHECK_BUTTON(box.box), valid(shown.name).c_str());
    gtk_check_button_set_active(GTK_CHECK_BUTTON(box.box), shown.ticked);
    face.showing = false;
    tell(box.box, valid(shown.help));
}

void show_menu(Face& face, Choice& choice, const convolver::window::Menu& shown) {
    GtkWidget* menu = choice.menu;
    gtk_label_set_text(GTK_LABEL(choice.label), valid(shown.name).c_str());
    GListModel* has = gtk_drop_down_get_model(GTK_DROP_DOWN(menu));
    bool same = has && g_list_model_get_n_items(has) == shown.entries.size();
    for (guint i = 0; same && i < shown.entries.size(); ++i)
        same = valid(shown.entries[i]) == gtk_string_list_get_string(GTK_STRING_LIST(has), i);
    face.showing = true;
    if (!same) {
        GtkStringList* entries = gtk_string_list_new(nullptr);
        for (const auto& entry : shown.entries)
            gtk_string_list_append(entries, valid(entry).c_str());
        gtk_drop_down_set_model(GTK_DROP_DOWN(menu), G_LIST_MODEL(entries));
        g_object_unref(entries);
    }
    gtk_drop_down_set_selected(GTK_DROP_DOWN(menu),
                               shown.entries.empty() ? GTK_INVALID_LIST_POSITION : shown.chosen);
    face.showing = false;
    gtk_accessible_update_property(GTK_ACCESSIBLE(menu), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   valid(shown.name).c_str(), -1);
    tell(menu, valid(shown.help));
}

// EDGE-20: the speakers' rows, and the buttons beside the message.
void show_speakers(Face& face, const Shown& all, int room) {
    const auto& shown = all.speakers;
    const std::string whole = valid(shown.whole);
    show_note(face.adjusted, valid(shown.text), valid(shown.text_room), room);
    tell(face.adjusted.label, whole);
    face.showing = true;
    gtk_check_button_set_label(GTK_CHECK_BUTTON(face.never), valid(shown.box).c_str());
    gtk_check_button_set_active(GTK_CHECK_BUTTON(face.never), shown.ticked);
    face.showing = false;
    tell(face.never, valid(shown.box_help));
    // The keyboard goes to a new question's Cancel, and back to where it
    // was once the button that has it goes. A notice's OK takes it from
    // nothing, and keeps it for as long as the notice shows.
    const bool asks = !shown.no.empty(), answers = !shown.yes.empty();
    GtkWidget* now = gtk_window_get_focus(GTK_WINDOW(face.window));
    const bool typing = now && gtk_widget_is_ancestor(now, face.name);
    const bool held = now && (now == face.yes || now == face.no || typing);
    const bool goes = held && !(typing ? all.naming : now == face.yes ? answers : asks);
    // EDGE-4: a filter's name asked for takes the message's place.
    // Rename chosen again leaves what was typed, and has the keyboard.
    const bool opens = all.naming && !gtk_widget_get_visible(face.naming);
    const bool fresh = all.naming && shown.asks != face.asked;
    if (opens) {
        const std::string name = valid(all.filter_menu.asks);
        gtk_label_set_text(GTK_LABEL(face.asks), name.c_str());
        gtk_editable_set_text(GTK_EDITABLE(face.name), valid(all.filter_menu.now).c_str());
        face.offered = gtk_editable_get_text(GTK_EDITABLE(face.name));
        gtk_accessible_update_property(GTK_ACCESSIBLE(face.name), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                       name.c_str(), -1);
        const std::string leave = valid(all.filter_menu.asks_help);
        tell(face.name, leave);
        gtk_entry_set_placeholder_text(GTK_ENTRY(face.name), leave.c_str());
    }
    if (answers && !held && shown.asks != face.asked)
        g_set_weak_pointer(&face.before, now);
    gtk_button_set_label(GTK_BUTTON(face.reset), valid(shown.reset).c_str());
    const std::string help = valid(shown.reset_help);
    tell(face.reset, help);
    // With what there is to reset, which a screen reader otherwise finds
    // only by going to look.
    gtk_accessible_update_property(GTK_ACCESSIBLE(face.reset), GTK_ACCESSIBLE_PROPERTY_DESCRIPTION,
                                   (whole + " " + help).c_str(), -1);
    const std::string question =
        valid(all.naming ? all.filter_menu.asks : all.headline + "\n" + all.message);
    for (const auto& [button, words] :
         {std::pair{face.yes, &shown.yes}, std::pair{face.no, &shown.no}}) {
        gtk_button_set_label(GTK_BUTTON(button), valid(*words).c_str());
        gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_DESCRIPTION,
                                       question.c_str(), -1);
    }
    gtk_widget_set_sensitive(face.reset, shown.resets);
    // VST3-55: the box lets go of its selection as it closes, not as it next
    // opens, where it selects the name at once. GTK 4.6 hands the selection
    // back to the X server and takes it again there, and within the same
    // millisecond it takes the first for the loss of the second: nothing was
    // selected, and what the user typed was added to the old name.
    if (!all.naming && gtk_widget_get_visible(face.naming))
        gtk_editable_select_region(GTK_EDITABLE(face.name), 0, 0);
    if (asks) {
        gtk_widget_set_visible(face.no, TRUE);
        gtk_widget_set_visible(face.naming, all.naming);
        if (opens)
            gtk_widget_grab_focus(face.name); // Which selects all of it.
        else if (fresh)
            gtk_entry_grab_focus_without_selecting(GTK_ENTRY(face.name));
        else if (shown.asks != face.asked)
            gtk_widget_grab_focus(face.no);
    } else if (goes) {
        // Before they go: GTK would choose a place for it itself.
        gtk_widget_grab_focus(face.before && gtk_widget_is_sensitive(face.before) ? face.before
                                                                                  : face.never);
        g_clear_weak_pointer(&face.before);
    }
    gtk_widget_set_visible(face.naming, all.naming);
    const bool says = std::any_of(std::begin(face.parts), std::end(face.parts),
                                  [](const std::string& part) { return !part.empty(); });
    gtk_widget_set_visible(face.details_scroll, says && !all.naming);
    gtk_widget_set_visible(face.no, asks);
    gtk_widget_set_visible(face.yes, answers);
    face.asked = answers ? shown.asks : 0;
}

// EDGE-4: the two filters compared.
void show_comparison(Face& face, const Shown& all) {
    const auto& shown = all.compared;
    const std::string menu = valid(all.filter_menu.name);
    gtk_accessible_update_property(GTK_ACCESSIBLE(face.more), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   menu.c_str(), -1);
    tell(face.more, valid(all.filter_menu.help));
    // Two lines beside each filter, at the window's least width.
    const int half =
        (static_cast<int>(std::lround(least_width * text_scale())) - 2 * margin - spacing) / 2;
    for (std::size_t i = 0; i < 2; ++i)
        show_note(face.sides[i].detail, shown.shown ? valid(shown.sides[i].detail) : std::string(),
                  "X\nX", half);
    GtkWidget* const now = gtk_window_get_focus(GTK_WINDOW(face.window));
    if (!shown.shown) {
        if (now && gtk_widget_is_ancestor(now, face.comparison))
            gtk_widget_grab_focus(face.more);
        gtk_widget_set_visible(face.comparison, FALSE);
        return;
    }
    gtk_label_set_text(GTK_LABEL(face.question), valid(shown.question).c_str());
    face.showing = true;
    for (const auto& [box, has] :
         {std::pair{face.levels, &shown.levels}, std::pair{face.timing, &shown.timing}}) {
        gtk_check_button_set_label(GTK_CHECK_BUTTON(box), valid(has->name).c_str());
        gtk_check_button_set_active(GTK_CHECK_BUTTON(box), has->ticked);
        gtk_widget_set_sensitive(box, has->enabled);
        gtk_widget_set_visible(box, has->shown);
        tell(box, valid(has->help));
    }
    face.showing = false;
    for (std::size_t i = 0; i < 2; ++i) {
        const auto& has = shown.sides[i];
        Side& side = face.sides[i];
        const std::string title = valid(has.title), spoken = valid(has.spoken),
                          help = valid(has.help);
        gtk_label_set_text(GTK_LABEL(side.play_label), title.c_str());
        gtk_label_set_text(GTK_LABEL(side.plays), title.c_str());
        gtk_widget_set_sensitive(side.play, has.enabled || now == side.play);
        for (GtkWidget* one : {side.play, side.plays}) {
            tell(one, help);
            gtk_accessible_update_property(GTK_ACCESSIBLE(one), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                           spoken.c_str(), -1);
        }
        tell(side.detail.label, help);
    }
    gtk_widget_set_visible(face.comparison, TRUE);
    // The filter that plays has no button: the keyboard goes from it to the
    // other's, so that the same key switches back. Before the button goes, as
    // GTK would choose a place itself.
    for (std::size_t i = 0; i < 2; ++i)
        if (!shown.sides[i].plays)
            gtk_widget_set_visible(face.sides[i].play, TRUE);
    for (std::size_t i = 0; i < 2; ++i)
        if (shown.sides[i].plays && now == face.sides[i].play)
            gtk_widget_grab_focus(face.sides[1 - i].play);
    for (std::size_t i = 0; i < 2; ++i) {
        gtk_widget_set_visible(face.sides[i].play, !shown.sides[i].plays);
        gtk_widget_set_visible(face.sides[i].plays, shown.sides[i].plays);
        gtk_widget_set_sensitive(face.sides[i].play, shown.sides[i].enabled);
    }
}

// The status's symbol in its colour (mark.hpp).
void draw_mark(GtkDrawingArea* area, cairo_t* cairo, int width, int height, gpointer data) {
    const auto& shown = static_cast<const Face*>(data)->session->shown();
    const auto shape = convolver::window::mark_shape(shown.mark);
    GtkStyleContext* style = gtk_widget_get_style_context(GTK_WIDGET(area));
    const auto parts = [](const GdkRGBA& c) {
        return convolver::window::Colour{c.red, c.green, c.blue};
    };
    GdkRGBA text{}, behind{};
    gtk_style_context_get_color(style, &text);
    // GTK's themes name the window's background; for one that does not, the
    // far end from its text.
    if (!gtk_style_context_lookup_color(style, "theme_bg_color", &behind)) {
        const bool dark = convolver::window::contrast(parts(text), {0, 0, 0}) >
                          convolver::window::contrast(parts(text), {1, 1, 1});
        behind = dark ? GdkRGBA{0, 0, 0, 1} : GdkRGBA{1, 1, 1, 1};
    }
    const auto background = parts(behind);
    const auto colour = convolver::window::mark_colour(shown.tone, parts(text), background);
    const auto paint = [cairo](const convolver::window::Colour& c) {
        cairo_set_source_rgb(cairo, c.red, c.green, c.blue);
    };
    const auto through = [cairo](const std::vector<convolver::window::Point>& points) {
        for (const auto& point : points)
            cairo_line_to(cairo, point.x, point.y);
    };
    const int side = std::min(width, height);
    if (side <= 0 || (shape.circle <= 0 && shape.corners.empty() && shape.strokes.empty()))
        return;
    cairo_translate(cairo, (width - side) / 2.0, (height - side) / 2.0);
    cairo_scale(cairo, side, side);
    cairo_set_line_width(cairo, convolver::window::mark_line);
    cairo_set_line_cap(cairo, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cairo, CAIRO_LINE_JOIN_ROUND);
    paint(colour);
    if (shape.circle > 0)
        cairo_arc(cairo, 0.5, 0.5, shape.circle, 0, 2 * G_PI);
    else
        through(shape.corners);
    cairo_close_path(cairo);
    if (shape.filled) {
        cairo_fill(cairo);
        paint(background);
    } else {
        cairo_stroke(cairo);
    }
    for (const auto& stroke : shape.strokes) {
        through(stroke);
        cairo_stroke(cairo);
    }
}

// The symbol, a little larger than the word's letters, and the word.
void show_status(Face& face, const Shown& shown) {
    gtk_label_set_text(GTK_LABEL(face.status), valid(shown.status).c_str());
    const std::string help = valid(shown.status_help);
    tell(face.status, help);
    // One tooltip over both; a screen reader is offered the word alone.
    gtk_widget_set_tooltip_text(face.mark, help.empty() ? nullptr : help.c_str());
    PangoContext* context = gtk_widget_get_pango_context(face.status);
    const PangoFontDescription* font = pango_context_get_font_description(context);
    double size = pango_font_description_get_size(font) / static_cast<double>(PANGO_SCALE);
    if (!pango_font_description_get_size_is_absolute(font))
        size *= text_scale() * 96 / 72;
    const int side = static_cast<int>(std::lround(size * 1.2));
    gtk_widget_set_size_request(face.mark, side, side);
    gtk_widget_set_visible(face.mark, !convolver::window::mark_shape(shown.mark).empty());
    gtk_widget_queue_draw(face.mark);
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
    show_status(face, shown);
    face.showing = true;
    gtk_check_button_set_active(GTK_CHECK_BUTTON(face.bypass), shown.bypass);
    face.showing = false;
    tell(face.bypass, valid(shown.bypass_help));
    show_parts(face, shown.description, shown.headline, shown.message);
    show_slider(face, face.gain, shown.gain);
    show_slider(face, face.mix, shown.mix);
    show_slider(face, face.width, shown.width);
    // The notes' slots are for the window's least width, where each note's
    // longest text is tallest.
    gtk_label_set_text(GTK_LABEL(face.gain_mode.label), valid(shown.gain_mode.name).c_str());
    gtk_label_set_text(GTK_LABEL(face.latency.label), valid(shown.latency.name).c_str());
    gtk_label_set_text(GTK_LABEL(face.speakers), valid(shown.speakers.name).c_str());
    const int names = std::max({natural_width(face.gain.label), natural_width(face.gain_mode.label),
                                natural_width(face.mix.label), natural_width(face.width.label),
                                natural_width(face.latency.label), natural_width(face.speakers)});
    const int room =
        static_cast<int>(std::lround(least_width * text_scale())) - 2 * margin - names - spacing;
    show_menu(face, face.gain_mode, shown.gain_mode);
    show_menu(face, face.latency, shown.latency);
    show_box(face, face.match, shown.match_loudness);
    show_box(face, face.report_delay, shown.report_filter_delay);
    const auto left = [room](const Choice& choice, const Box& box) {
        return room - natural_width(choice.menu) - natural_width(box.box) - 2 * spacing;
    };
    const auto put = [](Note& note, const auto& has, int width) {
        show_note(note, valid(has.note), valid(has.note_room), width);
    };
    put(face.gain_mode.note, shown.gain_mode, room);
    put(face.match.note, shown.match_loudness, left(face.gain_mode, face.match));
    for (const auto& [row, has] :
         {std::pair{&face.mix, &shown.mix}, std::pair{&face.width, &shown.width}}) {
        put(row->note, *has, room);
        for (GtkWidget* end : {row->low, row->middle, row->high})
            gtk_widget_set_visible(end, has->note.empty() &&
                                            *gtk_label_get_text(GTK_LABEL(end)) != '\0');
    }
    put(face.latency.note, shown.latency, left(face.latency, face.report_delay));
    put(face.report_delay.note, shown.report_filter_delay, room);
    show_comparison(face, shown);
    show_speakers(face, shown, room);
}

// The size the window needs, in the screen's pixels: what its controls
// need at the desktop's scale and text size, whatever the texts say.
convolver::window::Size needs(const Face& face) {
    // The room of two filters compared, of the message and of a question's
    // two buttons is kept while there is none, so that one appearing does
    // not change the window's size: they are measured as if they were shown.
    GtkWidget* const parts[] = {face.comparison,     face.sides[0].play, face.sides[1].play,
                                face.details_scroll, face.yes,           face.no};
    bool shown[std::size(parts)] = {};
    for (std::size_t i = 0; i < std::size(parts); ++i) {
        shown[i] = gtk_widget_get_visible(parts[i]);
        gtk_widget_set_visible(parts[i], TRUE);
    }
    // The controls' own need: the window's is next to nothing (a smaller
    // window shows what fits of them, build()).
    int width = 0, height = 0;
    gtk_widget_measure(face.controls, GTK_ORIENTATION_HORIZONTAL, -1, &width, nullptr, nullptr,
                       nullptr);
    const double text = text_scale();
    width = std::max(width, static_cast<int>(std::lround(least_width * text)));
    gtk_widget_measure(face.controls, GTK_ORIENTATION_VERTICAL, width, &height, nullptr, nullptr,
                       nullptr);
    for (std::size_t i = 0; i < std::size(parts); ++i)
        gtk_widget_set_visible(parts[i], shown[i]);
    height = std::max(height, static_cast<int>(std::lround(least_height * text)));
    const int scale = whole_scale(face);
    return {static_cast<std::uint32_t>(width * scale), static_cast<std::uint32_t>(height * scale)};
}

// The size of the host's window, in the screen's pixels: this window fills
// it.
void take(Face& face, convolver::window::Area size) {
    const int scale = whole_scale(face);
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

long long clock_now();
void look_after_click(Face& face);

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
        if (next.then == KeyboardWait::Then::take) {
            convolver::window::take_keyboard(face.x, face.own, 0 /* CurrentTime */);
            // A host may answer this as it answers a click
            // (ClickKeyboard::taken): look again.
            face.click.taken(clock_now());
            look_after_click(face);
        } else if (next.then == KeyboardWait::Then::look) {
            face.looking = g_timeout_add(static_cast<guint>(next.after), keyboard_back_here, &face);
        }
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

void open_dialog(Face& face, bool beside) {
    g_clear_handle_id(&face.settling, g_source_remove);
    if (face.dialog) {
        gtk_window_present(GTK_WINDOW(face.dialog));
        return;
    }
    // GTK's own dialog, any file (a list may have any name), one at a
    // time; in front of the host's window, to which it belongs.
    const std::string title =
        beside ? valid(face.session->shown().filter_menu.beside_title) : "Choose Filter";
    face.dialog =
        gtk_file_chooser_dialog_new(title.c_str(), nullptr, GTK_FILE_CHOOSER_ACTION_OPEN, "_Cancel",
                                    GTK_RESPONSE_CANCEL, "_Open", GTK_RESPONSE_ACCEPT, nullptr);
    gtk_window_set_modal(GTK_WINDOW(face.dialog), TRUE);
    face.session->choosing(beside);
    face.closed_for_user = false;
    g_signal_connect(face.dialog, "response", G_CALLBACK(chosen), &face);
    gtk_widget_realize(face.dialog);
    if (const Window own = window_of(face.dialog))
        convolver::window::make_transient(face.x, own,
                                          convolver::window::host_window(face.x, face.parent));
    gtk_window_present(GTK_WINDOW(face.dialog));
}

void choose(GtkButton*, gpointer data) {
    open_dialog(*static_cast<Face*>(data), false);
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

// A button beside the message or beside a name asked for (EDGE-4), or Reset
// All Alignment.
void answered(Face& face, Press::What what) {
    if (!face.session->shown().naming || what == Press::What::reset)
        return face.session->pressed(what);
    // A name left as it was offered is not sent: the box may hold less than
    // the filter's own name (its length, bytes that are no text).
    const std::string name = gtk_editable_get_text(GTK_EDITABLE(face.name));
    face.session->named(what == Press::What::yes && name != face.offered ? std::optional(name)
                                                                         : std::nullopt);
    refresh(face);
}
void button_pressed(GtkButton* button, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    GtkWidget* const pressed = GTK_WIDGET(button);
    answered(face, pressed == face.yes  ? Press::What::yes
                   : pressed == face.no ? Press::What::no
                                        : Press::What::reset);
}
void name_entered(GtkEntry*, gpointer data) {
    answered(*static_cast<Face*>(data), Press::What::yes);
}

// EDGE-4: the comparison's controls and the filter menu.
void side_pressed(GtkButton* button, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    face.session->play(GTK_WIDGET(button) == face.sides[0].play ? 0 : 1);
}
void match_toggled(GtkCheckButton* button, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    if (face.showing)
        return;
    const bool on = gtk_check_button_get_active(button);
    if (GTK_WIDGET(button) == face.levels)
        face.session->match_levels(on);
    else
        face.session->match_timing(on);
}
GtkWidget* line(bool bold);
struct Chosen {
    Face* face;
    FilterItem item;
};
void item_chosen(GtkButton*, gpointer data) {
    // A copy: the menu goes with what it leads to.
    const Chosen chosen = *static_cast<Chosen*>(data);
    Face& face = *chosen.face;
    gtk_menu_button_popdown(GTK_MENU_BUTTON(face.more));
    gtk_widget_grab_focus(face.more); // From the item, which goes.
    switch (chosen.item.does) {
    case FilterItem::Does::act:
        return face.session->act(chosen.item);
    case FilterItem::Does::choose:
        return open_dialog(face, false);
    case FilterItem::Does::beside:
        return open_dialog(face, true);
    case FilterItem::Does::name:
        face.session->name(chosen.item);
        return refresh(face);
    }
}
// What the filter menu offers now, as it opens. Buttons in a popover, not a
// GMenu: GTK 4.14 tells a screen reader no name of a GMenu's items.
void fill_menu(GtkMenuButton* button, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    GtkWidget* items = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    for (const FilterItem& item : face.session->shown().filter_menu.items) {
        if (item.separated)
            gtk_box_append(GTK_BOX(items), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
        const std::string title = valid(item.title);
        auto* one = static_cast<GtkWidget*>(g_object_new(
            GTK_TYPE_BUTTON, "accessible-role",
            item.checked ? GTK_ACCESSIBLE_ROLE_MENU_ITEM_CHECKBOX : GTK_ACCESSIBLE_ROLE_MENU_ITEM,
            "has-frame", FALSE, nullptr));
        GtkWidget* words = line(false);
        gtk_label_set_text(GTK_LABEL(words), (item.checked ? "✓ " + title : title).c_str());
        gtk_button_set_child(GTK_BUTTON(one), words);
        gtk_widget_set_sensitive(one, item.enabled);
        tell(one, valid(item.help));
        gtk_accessible_update_property(GTK_ACCESSIBLE(one), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                       title.c_str(), -1);
        if (item.checked)
            gtk_accessible_update_state(GTK_ACCESSIBLE(one), GTK_ACCESSIBLE_STATE_CHECKED,
                                        GTK_ACCESSIBLE_TRISTATE_TRUE, -1);
        g_signal_connect_data(
            one, "clicked", G_CALLBACK(item_chosen), new Chosen{&face, item},
            [](gpointer chosen, GClosure*) { delete static_cast<Chosen*>(chosen); },
            static_cast<GConnectFlags>(0));
        gtk_box_append(GTK_BOX(items), one);
    }
    GtkWidget* menu = gtk_popover_new();
    gtk_popover_set_child(GTK_POPOVER(menu), items);
    // Under the button and to its right, as the menus of the other windows.
    gtk_popover_set_has_arrow(GTK_POPOVER(menu), FALSE);
    gtk_widget_set_halign(menu, GTK_ALIGN_START);
    gtk_menu_button_set_popover(button, menu);
}
// Escape on one of a question's buttons answers it with no.
gboolean button_key(GtkEventControllerKey*, guint key, guint, GdkModifierType, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    if (key != GDK_KEY_Escape || !gtk_widget_get_visible(face.no))
        return FALSE;
    answered(face, Press::What::no);
    return TRUE;
}
void never_toggled(GtkCheckButton* button, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    if (!face.showing)
        face.session->pressed(gtk_check_button_get_active(button) ? Press::What::tick
                                                                  : Press::What::untick);
}

// What the user does to a slider. A press holds it and the release lets it
// go, which a host records as one change; Ctrl-click puts the setting's
// default back and does not move the handle to the pointer. GTK's range
// has no signal for either, so the presses are read as they arrive.
gboolean slider_event(GtkEventControllerLegacy* controller, GdkEvent* event, gpointer data) {
    auto& row = *static_cast<Row*>(data);
    auto& face = *static_cast<Face*>(g_object_get_data(
        G_OBJECT(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(controller))), "face"));
    switch (gdk_event_get_event_type(event)) {
    case GDK_BUTTON_PRESS:
        if (gdk_button_event_get_button(event) != GDK_BUTTON_PRIMARY)
            break;
        if (gdk_event_get_modifier_state(event) & GDK_CONTROL_MASK) {
            face.session->slider_reset(row.setting);
            return TRUE;
        }
        face.session->slider_held(row.setting);
        break;
    case GDK_TOUCH_BEGIN:
        face.session->slider_held(row.setting);
        break;
    case GDK_BUTTON_RELEASE:
        if (gdk_button_event_get_button(event) != GDK_BUTTON_PRIMARY)
            break;
        [[fallthrough]];
    case GDK_TOUCH_END:
    case GDK_TOUCH_CANCEL:
        face.session->slider_released(row.setting);
        break;
    default:
        break;
    }
    return FALSE;
}
// The user moved a slider, by the pointer, a key or the wheel: never
// refresh() showing the plug-in's value.
gboolean slider_moved(GtkRange*, GtkScrollType, double value, gpointer data) {
    auto& row = *static_cast<Row*>(data);
    auto& face = *static_cast<Face*>(g_object_get_data(G_OBJECT(row.slider), "face"));
    const double within = std::clamp(value, 0.0, double(steps));
    face.session->slider_moved(
        row.setting, static_cast<std::uint32_t>(
                         std::lround(within * (convolver::window::whole / double(steps)))));
    return FALSE;
}
// Return in a setting's box, or leaving it: text the user changed is sent,
// and the plug-in answers with the value it then has.
void enter(Row& row) {
    if (!row.typed)
        return;
    row.typed = false;
    auto& face = *static_cast<Face*>(g_object_get_data(G_OBJECT(row.slider), "face"));
    face.session->entered(row.setting, gtk_editable_get_text(GTK_EDITABLE(row.box)));
}
void box_changed(GtkEditable* box, gpointer data) {
    auto& row = *static_cast<Row*>(data);
    const auto& face = *static_cast<Face*>(g_object_get_data(G_OBJECT(row.slider), "face"));
    if (!face.showing && gtk_editable_get_editable(box))
        row.typed = true;
}
void box_entered(GtkEntry*, gpointer data) {
    enter(*static_cast<Row*>(data));
}
void box_left(GtkEventControllerFocus*, gpointer data) {
    enter(*static_cast<Row*>(data));
}
// Escape in a setting's box drops text the user has not entered.
gboolean box_key(GtkEventControllerKey*, guint key, guint, GdkModifierType, gpointer data) {
    auto& row = *static_cast<Row*>(data);
    if (key != GDK_KEY_Escape || !row.typed)
        return FALSE;
    row.typed = false;
    refresh(*static_cast<Face*>(g_object_get_data(G_OBJECT(row.slider), "face")));
    return TRUE;
}
void menu_chosen(GtkDropDown* menu, GParamSpec*, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    const guint entry = gtk_drop_down_get_selected(menu);
    if (face.showing || entry == GTK_INVALID_LIST_POSITION)
        return;
    face.session->chosen(
        menu == GTK_DROP_DOWN(face.gain_mode.menu) ? Setting::gain_mode : Setting::latency, entry);
}

void box_toggled(GtkCheckButton* box, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    if (!face.showing)
        face.session->ticked(GTK_WIDGET(box) == face.match.box ? Setting::match_loudness
                                                               : Setting::report_filter_delay,
                             gtk_check_button_get_active(box));
}

// A load finished: its result, for a screen reader. GTK has a call for
// that from 4.14, and releases are built with an older GTK, so the call
// is looked up in the GTK the program runs with; with an older one nothing
// is said.
void say(Face& face, const std::string& words) {
    using Announce = void (*)(GtkAccessible*, const char*, int);
    static const auto announce =
        reinterpret_cast<Announce>(dlsym(RTLD_DEFAULT, "gtk_accessible_announce"));
    constexpr int medium = 1; // GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM.
    if (announce && !words.empty())
        announce(GTK_ACCESSIBLE(face.window), words.c_str(), medium);
}

long long clock_now() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

gboolean settled(gpointer data) {
    auto& face = *static_cast<Face*>(data);
    face.settling = 0;
    if (face.click.recent(clock_now()) && !face.dialog && !face.done && face.own &&
        gtk_widget_get_mapped(face.window)) {
        convolver::window::recover_click(face.x, face.parent, face.own, id_mask(face.x));
        look_after_click(face);
    }
    return G_SOURCE_REMOVE;
}
void look_after_click(Face& face) {
    g_clear_handle_id(&face.settling, g_source_remove);
    if (const auto after = face.click.next_look())
        face.settling = g_timeout_add(static_cast<guint>(*after), settled, &face);
}

// A click in the window takes the keyboard for it, and takes it again
// from a host that took it back at once: ClickKeyboard's rule
// (embed_x11.hpp).
void clicked(GtkGestureClick* click, int, double, double, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    if (!face.own)
        return;
    const unsigned long time =
        gtk_event_controller_get_current_event_time(GTK_EVENT_CONTROLLER(click));
    convolver::window::take_keyboard(face.x, face.own, time);
    face.click.clicked(clock_now(), time);
    look_after_click(face);
}
// The window no longer has the keyboard, as GTK says it ("is-active"):
// GDK reads the X server's own events for that, which come to it through
// the input extension and not as the plain FocusOut.
void keyboard_lost(GtkWindow* window, GParamSpec*, gpointer data) {
    auto& face = *static_cast<Face*>(data);
    if (gtk_window_is_active(window))
        return;
    const auto time = face.click.lost(clock_now());
    if (!time || face.dialog || face.done || !face.own || !gtk_widget_get_mapped(face.window))
        return;
    if (convolver::window::keyboard_holder(
            face.x, convolver::window::host_window(face.x, face.parent), face.own,
            id_mask(face.x)) == convolver::window::Keyboard::free)
        convolver::window::take_keyboard(face.x, face.own, *time);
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
    // Text entered in a setting's box was not a number.
    if (update.refused)
        gdk_display_beep(gtk_widget_get_display(face.window));
    if (update.say)
        say(face, valid(face.session->shown().said));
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

void add_slider(Face& face, GtkWidget* rows, int at, Setting setting, Row& row) {
    row.setting = setting;
    row.label = line(false);
    row.slider = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, steps, steps / 200.0);
    gtk_range_set_increments(GTK_RANGE(row.slider), steps / 200.0, steps / 20.0);
    gtk_scale_set_draw_value(GTK_SCALE(row.slider), FALSE);
    gtk_widget_set_hexpand(row.slider, TRUE);
    g_object_set_data(G_OBJECT(row.slider), "face", &face);
    row.box = gtk_entry_new();
    // Room for the longest value text, a value just inside an end of its
    // range (-99.999999): a narrower box cut the last digit off (jrp's
    // desktop run of 27 December 2026).
    gtk_editable_set_width_chars(GTK_EDITABLE(row.box), 10);
    gtk_editable_set_max_width_chars(GTK_EDITABLE(row.box), 10);
    gtk_editable_set_alignment(GTK_EDITABLE(row.box), 1);
    row.unit = line(false);
    gtk_grid_attach(GTK_GRID(rows), row.label, 0, at, 1, 1);
    gtk_grid_attach(GTK_GRID(rows), row.slider, 1, at, 1, 1);
    gtk_grid_attach(GTK_GRID(rows), row.box, 2, at, 1, 1);
    gtk_grid_attach(GTK_GRID(rows), row.unit, 3, at, 1, 1);
    GtkEventController* presses = gtk_event_controller_legacy_new();
    gtk_event_controller_set_propagation_phase(presses, GTK_PHASE_CAPTURE);
    g_signal_connect(presses, "event", G_CALLBACK(slider_event), &row);
    gtk_widget_add_controller(row.slider, presses);
    g_signal_connect(row.slider, "change-value", G_CALLBACK(slider_moved), &row);
    g_signal_connect(row.box, "changed", G_CALLBACK(box_changed), &row);
    g_signal_connect(row.box, "activate", G_CALLBACK(box_entered), &row);
    GtkEventController* focus = gtk_event_controller_focus_new();
    g_signal_connect(focus, "leave", G_CALLBACK(box_left), &row);
    gtk_widget_add_controller(row.box, focus);
    GtkEventController* keys = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    g_signal_connect(keys, "key-pressed", G_CALLBACK(box_key), &row);
    gtk_widget_add_controller(row.box, keys);
}
GtkWidget* add_note(Note& note);
void add_menu(Face& face, GtkWidget* rows, int at, Choice& choice) {
    choice.label = line(false);
    choice.menu = gtk_drop_down_new(nullptr, nullptr);
    // What a screen reader calls the menu.
    gtk_accessible_update_relation(GTK_ACCESSIBLE(choice.menu), GTK_ACCESSIBLE_RELATION_LABELLED_BY,
                                   choice.label, nullptr, -1);
    g_signal_connect(choice.menu, "notify::selected", G_CALLBACK(menu_chosen), &face);
    gtk_grid_attach(GTK_GRID(rows), choice.label, 0, at, 1, 1);
}
GtkWidget* add_box(Face& face, Box& box) {
    box.box = gtk_check_button_new_with_label("");
    g_signal_connect(box.box, "toggled", G_CALLBACK(box_toggled), &face);
    return box.box;
}
// A menu's row: the menu, then its tick box and `note` in either order. The
// note has what width is left, and is level with the others' middle.
void beside(GtkWidget* rows, int at, GtkWidget* menu, GtkWidget* first, GtkWidget* second,
            const Note& note) {
    GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing);
    for (GtkWidget* one : {menu, first, second})
        gtk_box_append(GTK_BOX(line), one);
    gtk_label_set_yalign(GTK_LABEL(note.label), 0.5);
    gtk_widget_set_valign(note.label, GTK_ALIGN_CENTER);
    gtk_grid_attach(GTK_GRID(rows), line, 1, at, 3, 1);
}
// The words under a slider's ends and its middle, and in their place its
// note: why it does nothing, when they say nothing either.
void add_ends(GtkWidget* rows, int at, Row& row) {
    GtkWidget* ends = gtk_center_box_new();
    row.low = line(false);
    row.middle = line(false);
    row.high = line(false);
    gtk_center_box_set_start_widget(GTK_CENTER_BOX(ends), row.low);
    gtk_center_box_set_center_widget(GTK_CENTER_BOX(ends), row.middle);
    gtk_center_box_set_end_widget(GTK_CENTER_BOX(ends), row.high);
    gtk_widget_set_valign(ends, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(rows), ends, 1, at, 1, 1);
    gtk_grid_attach(GTK_GRID(rows), add_note(row.note), 1, at, 3, 1);
}
GtkWidget* add_note(Note& note) {
    note.label = gtk_label_new(nullptr);
    gtk_label_set_xalign(GTK_LABEL(note.label), 0);
    gtk_label_set_yalign(GTK_LABEL(note.label), 0);
    gtk_label_set_wrap(GTK_LABEL(note.label), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(note.label), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_ellipsize(GTK_LABEL(note.label), PANGO_ELLIPSIZE_END);
    PangoAttrList* small = pango_attr_list_new();
    pango_attr_list_insert(small, pango_attr_scale_new(0.9));
    gtk_label_set_attributes(GTK_LABEL(note.label), small);
    pango_attr_list_unref(small);
    gtk_widget_set_hexpand(note.label, TRUE);
    gtk_widget_set_valign(note.label, GTK_ALIGN_START);
    gtk_widget_set_visible(note.label, FALSE); // Until the plug-in says what it can show.
    return note.label;
}

GtkWidget* add_button(Face& face) {
    GtkWidget* made = gtk_button_new_with_label("");
    g_signal_connect(made, "clicked", G_CALLBACK(button_pressed), &face);
    GtkEventController* keys = gtk_event_controller_key_new();
    g_signal_connect(keys, "key-pressed", G_CALLBACK(button_key), &face);
    gtk_widget_add_controller(made, keys);
    return made;
}

// EDGE-4: under the top line, a row for each of the two filters compared.
GtkWidget* make_comparison(Face& face) {
    GtkWidget* rows = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(rows), spacing);
    gtk_grid_set_row_spacing(GTK_GRID(rows), 4);
    gtk_grid_set_column_homogeneous(GTK_GRID(rows), TRUE);
    face.question = line(false);
    gtk_label_set_ellipsize(GTK_LABEL(face.question), PANGO_ELLIPSIZE_END);
    GtkWidget* boxes = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing);
    face.levels = gtk_check_button_new_with_label("");
    face.timing = gtk_check_button_new_with_label("");
    for (GtkWidget* box : {face.levels, face.timing}) {
        g_signal_connect(box, "toggled", G_CALLBACK(match_toggled), &face);
        gtk_box_append(GTK_BOX(boxes), box);
    }
    gtk_grid_attach(GTK_GRID(rows), face.question, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(rows), boxes, 1, 0, 1, 1);
    for (int i = 0; i < 2; ++i) {
        Side& side = face.sides[i];
        side.play = gtk_button_new();
        side.play_label = gtk_label_new(nullptr);
        side.plays = line(true);
        // A name asks for no more room than a few letters, as at the top.
        for (GtkWidget* label : {side.play_label, side.plays}) {
            gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_MIDDLE);
            gtk_label_set_width_chars(GTK_LABEL(label), 8);
        }
        gtk_button_set_child(GTK_BUTTON(side.play), side.play_label);
        gtk_widget_add_css_class(side.play, "convolver-side");
        g_signal_connect(side.play, "clicked", G_CALLBACK(side_pressed), &face);
        GtkWidget* cell = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_widget_set_hexpand(side.play, TRUE);
        gtk_widget_set_hexpand(side.plays, TRUE);
        gtk_box_append(GTK_BOX(cell), side.play);
        gtk_box_append(GTK_BOX(cell), side.plays);
        gtk_grid_attach(GTK_GRID(rows), cell, 0, i + 1, 1, 1);
        gtk_grid_attach(GTK_GRID(rows), add_note(side.detail), 1, i + 1, 1, 1);
        gtk_label_set_yalign(GTK_LABEL(side.detail.label), 0.5);
        gtk_widget_set_visible(side.plays, FALSE);
    }
    gtk_widget_set_visible(rows, FALSE);
    return rows;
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
    face.mark = GTK_WIDGET(g_object_new(GTK_TYPE_DRAWING_AREA, "accessible-role",
                                        GTK_ACCESSIBLE_ROLE_PRESENTATION, nullptr));
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(face.mark), draw_mark, &face, nullptr);
    gtk_widget_set_valign(face.mark, GTK_ALIGN_CENTER);
    face.status = line(true);
    GtkWidget* status = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
    gtk_box_append(GTK_BOX(status), face.mark);
    gtk_box_append(GTK_BOX(status), face.status);
    gtk_widget_set_margin_end(status, spacing); // So that the word is not read as Bypass's.
    face.bypass = gtk_check_button_new_with_label("Bypass");
    // EDGE-4: the filter menu, on a button of its own: Choose Filter… stays
    // one click.
    face.more = gtk_menu_button_new();
    gtk_menu_button_set_create_popup_func(GTK_MENU_BUTTON(face.more), fill_menu, &face, nullptr);
    gtk_box_append(GTK_BOX(top), face.choose);
    gtk_box_append(GTK_BOX(top), face.more);
    gtk_box_append(GTK_BOX(top), face.filter);
    gtk_box_append(GTK_BOX(top), status);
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
    // Its scroll bar stays in sight: one that shows only under the pointer
    // leaves nothing to say that a text goes on.
    gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(face.details_scroll), FALSE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(face.details_scroll), face.details);
    gtk_widget_set_vexpand(face.details_scroll, TRUE);
    // Room for a short explanation; a longer one scrolls.
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(face.details_scroll),
                                               3 * text_height(face.details, "X", 0));
    gtk_widget_set_visible(face.details_scroll, FALSE); // Until there is something to say.
    gtk_box_append(GTK_BOX(column), top);
    face.comparison = make_comparison(face);
    gtk_box_append(GTK_BOX(column), face.comparison);
    // Beside the message, the buttons that answer it (EDGE-20).
    gtk_widget_set_hexpand(face.details_scroll, TRUE);
    GtkWidget* message = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing);
    GtkWidget* answers = gtk_box_new(GTK_ORIENTATION_VERTICAL, spacing);
    face.yes = add_button(face);
    face.no = add_button(face);
    gtk_box_append(GTK_BOX(answers), face.yes);
    gtk_box_append(GTK_BOX(answers), face.no);
    gtk_box_append(GTK_BOX(message), face.details_scroll);
    // EDGE-4: in its place while the window asks for a filter's name.
    face.naming = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_hexpand(face.naming, TRUE);
    face.asks = line(false);
    face.name = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(face.name), 200);
    g_signal_connect(face.name, "activate", G_CALLBACK(name_entered), &face);
    GtkEventController* keys = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    g_signal_connect(keys, "key-pressed", G_CALLBACK(button_key), &face);
    gtk_widget_add_controller(face.name, keys);
    gtk_box_append(GTK_BOX(face.naming), face.asks);
    gtk_box_append(GTK_BOX(face.naming), face.name);
    gtk_widget_set_visible(face.naming, FALSE);
    gtk_box_append(GTK_BOX(message), face.naming);
    gtk_box_append(GTK_BOX(message), answers);
    gtk_box_append(GTK_BOX(column), message);
    // The playback settings: Gain, Gain mode, Mix, Width, Latency. The
    // plug-in gives every text. Beside a menu are its tick box and a short
    // note, under them a longer one, in slots of their own.
    GtkWidget* rows = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(rows), spacing);
    gtk_grid_set_row_spacing(GTK_GRID(rows), 4);
    gtk_widget_set_valign(rows, GTK_ALIGN_END);
    gtk_widget_set_vexpand(rows, TRUE); // The room, when there is nothing to explain.
    add_slider(face, rows, 0, Setting::gain, face.gain);
    add_menu(face, rows, 1, face.gain_mode);
    GtkWidget* match = add_box(face, face.match);
    GtkWidget* match_note = add_note(face.match.note);
    beside(rows, 1, face.gain_mode.menu, match, match_note, face.match.note);
    gtk_grid_attach(GTK_GRID(rows), add_note(face.gain_mode.note), 1, 2, 3, 1);
    add_slider(face, rows, 3, Setting::mix, face.mix);
    add_ends(rows, 4, face.mix);
    add_slider(face, rows, 5, Setting::width, face.width);
    add_ends(rows, 6, face.width);
    add_menu(face, rows, 7, face.latency);
    GtkWidget* latency_note = add_note(face.latency.note);
    beside(rows, 7, face.latency.menu, latency_note, add_box(face, face.report_delay),
           face.latency.note);
    gtk_grid_attach(GTK_GRID(rows), add_note(face.report_delay.note), 1, 8, 3, 1);
    // EDGE-20: what the project does with each speaker, in words, and under
    // it the box and the reset button.
    face.speakers = line(false);
    gtk_widget_set_valign(face.speakers, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(rows), face.speakers, 0, 9, 1, 1);
    gtk_grid_attach(GTK_GRID(rows), add_note(face.adjusted), 1, 9, 3, 1);
    GtkWidget* safety = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing);
    face.never = gtk_check_button_new_with_label("");
    face.reset = add_button(face);
    gtk_widget_set_hexpand(face.reset, TRUE);
    gtk_widget_set_halign(face.reset, GTK_ALIGN_END);
    gtk_box_append(GTK_BOX(safety), face.never);
    gtk_box_append(GTK_BOX(safety), face.reset);
    gtk_grid_attach(GTK_GRID(rows), safety, 0, 10, 4, 1);
    gtk_box_append(GTK_BOX(column), rows);
    // A host can give the window less room than its controls need: a
    // single pixel during a resize, half the width at 200% as REAPER 7.86
    // opens the window (seen in its first second), or a host that does not
    // grant the size asked for. The controls then keep their least size
    // and the window shows what fits of them; for controls laid out in
    // less, GTK writes a warning at every pass ("Trying to measure GtkGrid
    // … for width of 258, but it needs at least 286", GTK 4.22).
    face.controls = column;
    GtkWidget* shows = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(shows), GTK_POLICY_EXTERNAL,
                                   GTK_POLICY_EXTERNAL);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(shows), column);
    gtk_window_set_child(GTK_WINDOW(face.window), shows);
    // The text has the window's own background, not a text box's.
    GtkCssProvider* look = gtk_css_provider_new();
    gtk_css_provider_load_from_data(
        look,
        "textview.convolver-details, textview.convolver-details text { background: none; }"
        // Three rows of two filters in a small window.
        "button.convolver-side { padding-top: 1px; padding-bottom: 1px; min-height: 22px; }",
        -1);
    gtk_style_context_add_provider_for_display(gtk_widget_get_display(face.window),
                                               GTK_STYLE_PROVIDER(look),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(look);

    g_signal_connect(face.choose, "clicked", G_CALLBACK(choose), &face);
    g_signal_connect(face.bypass, "toggled", G_CALLBACK(bypass_toggled), &face);
    g_signal_connect(face.never, "toggled", G_CALLBACK(never_toggled), &face);
    GtkGesture* click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 0); // Any button.
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click), GTK_PHASE_CAPTURE);
    g_signal_connect(click, "pressed", G_CALLBACK(clicked), &face);
    g_signal_connect(face.window, "notify::is-active", G_CALLBACK(keyboard_lost), &face);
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
    // since GTK 4.16, a word in `GDK_DEBUG` before it. GTK takes that word
    // outside its own debug builds from 4.8: GTK 4.6, which releases are
    // built with, would only complain of it on the host's standard error,
    // so there OpenGL is readied.
    ::setenv("GDK_BACKEND", "x11", 1);
    ::setenv("GSK_RENDERER", "cairo", 0);
    if (const char* renderer = std::getenv("GSK_RENDERER");
        renderer && std::string_view(renderer) == "cairo") {
        const unsigned minor = gtk_get_major_version() > 4 ? 99 : gtk_get_minor_version();
        if (minor >= 8) {
            // Added to what the variable holds already, which stands.
            const bool newer = minor >= 16;
            const char* name = newer ? "GDK_DISABLE" : "GDK_DEBUG";
            const char* held = std::getenv(name);
            const std::string word = newer ? "gl" : "gl-disable";
            const std::string words = held && *held ? std::string(held) + "," + word : word;
            ::setenv(name, words.c_str(), 1);
        }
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
        const char* const debug = std::getenv("GSK_DEBUG");
        const std::string_view drawing = debug ? debug : "";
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
        if (minor >= 14 && !holds("all") && !holds("full-redraw")) {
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
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): GLib's flags are combined.
    g_unix_fd_add(arguments->socket, static_cast<GIOCondition>(G_IO_IN | G_IO_HUP), readable,
                  &face);
    session.shown_in_host(needs(face));
    while (!face.done)
        g_main_context_iteration(nullptr, TRUE);
    g_clear_handle_id(&face.settling, g_source_remove);
    g_clear_handle_id(&face.looking, g_source_remove);
    g_clear_weak_pointer(&face.before);
    return 0;
}

G_GNUC_END_IGNORE_DEPRECATIONS
