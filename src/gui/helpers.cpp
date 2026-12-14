// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Small helpers shared by the editor's windows: pictures for GTK and cairo, Win98 widgets, dialogs and menus.
#include <cmath>

#include "gui/app.h"
#include "site/art.h"

namespace wm::gui {

const char* const APP = "WebMaker 98";
const char* const EXT = ".wm98";
const std::vector<double> ZOOMS = {0.25, 0.33, 0.5, 0.67, 0.75, 1.0, 1.25, 1.5, 2.0, 3.0, 4.0};

std::string configDir() { return std::string(g_get_home_dir()) + "/.config/webmaker98"; }
std::string cacheDir() { return std::string(g_get_home_dir()) + "/.cache/webmaker98"; }

GdkPixbuf* toPixbuf(const Image& src) {
    Image im = src.mode == Mode::RGBA ? src : src.convert(Mode::RGBA);
    int w = std::max(1, im.w), h = std::max(1, im.h);
    GdkPixbuf* pb = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, w, h);
    int stride = gdk_pixbuf_get_rowstride(pb);
    guchar* px = gdk_pixbuf_get_pixels(pb);
    for (int y = 0; y < im.h; y++) memcpy(px + (size_t)y * stride, im.p(0, y), (size_t)im.w * 4);
    return pb;
}

cairo_surface_t* toSurface(const Image& src) {
    Image im = src.mode == Mode::RGBA ? src : src.convert(Mode::RGBA);
    int w = std::max(1, im.w), h = std::max(1, im.h);
    cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_surface_flush(s);
    int stride = cairo_image_surface_get_stride(s);
    unsigned char* data = cairo_image_surface_get_data(s);
    for (int y = 0; y < im.h; y++) {
        uint32_t* row = (uint32_t*)(data + (size_t)y * stride);
        const uint8_t* p = im.p(0, y);
        for (int x = 0; x < im.w; x++, p += 4) {
            uint32_t a = p[3];
            uint32_t r = (p[0] * a + 127) / 255, g = (p[1] * a + 127) / 255, b = (p[2] * a + 127) / 255;
            row[x] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    cairo_surface_mark_dirty(s);
    return s;
}

GtkWidget* titleBar(const std::string& text) {
    GtkWidget* ev = gtk_event_box_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(ev), "navybar");
    GtkWidget* l = gtk_label_new((" " + text).c_str());
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(l), "navyhead");
    gtk_widget_set_margin_top(l, 1);
    gtk_widget_set_margin_bottom(l, 1);
    gtk_container_add(GTK_CONTAINER(ev), l);
    return ev;
}

void connectClick(GtkWidget* button, std::function<void()> cb) {
    auto* f = new std::function<void()>(std::move(cb));
    g_signal_connect_data(button, "clicked", WMCB(+[](GtkWidget*, gpointer d) { (*(std::function<void()>*)d)(); }), f,
                          [](gpointer d, GClosure*) { delete (std::function<void()>*)d; }, (GConnectFlags)0);
}

GtkWidget* bevelButton(const std::string& text, std::function<void()> cb, const std::string& tip) {
    GtkWidget* b = gtk_button_new_with_label(text.c_str());
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "bevel");
    gtk_widget_set_focus_on_click(b, FALSE);
    if (!tip.empty()) gtk_widget_set_tooltip_text(b, tip.c_str());
    connectClick(b, std::move(cb));
    return b;
}

void setRgb(cairo_t* cr, const std::string& color, double alpha) {
    RGBA c;
    if (parseColor(color, c)) {
        cairo_set_source_rgba(cr, c.r / 255.0, c.g / 255.0, c.b / 255.0, alpha);
        return;
    }
    GdkRGBA g;
    if (gdk_rgba_parse(&g, color.c_str())) {
        cairo_set_source_rgba(cr, g.red, g.green, g.blue, alpha);
        return;
    }
    cairo_set_source_rgba(cr, 0, 0, 0, alpha);
}

std::string shade(const std::string& color, double k) {
    RGBA c;
    int r = 192, g = 192, b = 192;
    if (parseColor(color, c)) {
        r = c.r;
        g = c.g;
        b = c.b;
    }
    auto f = [k](int v) { return k > 1 ? std::min(255, (int)(v + (255 - v) * (k - 1))) : (int)(v * k); };
    char out[8];
    snprintf(out, sizeof out, "#%02x%02x%02x", f(r), f(g), f(b));
    return out;
}

bool isImagePath(const std::string& path) {
    std::string l = path;
    for (auto& ch : l) ch = g_ascii_tolower(ch);
    for (const char* e : {".png", ".gif", ".jpg", ".jpeg", ".bmp", ".webp"}) {
        size_t n = strlen(e);
        if (l.size() >= n && l.compare(l.size() - n, n, e) == 0) return true;
    }
    return false;
}

std::string baseName(const std::string& path) {
    size_t p = path.rfind('/');
    return p == std::string::npos ? path : path.substr(p + 1);
}

int pyRound(double v) { return (int)std::nearbyint(v); }
std::string pyRoundStr(double v) { return std::to_string(pyRound(v)); }

// ------------------------------------------------------------------ file dialogs
static void addFilters(GtkFileChooser* fc, const std::string& label, const std::vector<std::string>& patterns) {
    GtkFileFilter* f = gtk_file_filter_new();
    gtk_file_filter_set_name(f, label.c_str());
    for (auto& p : patterns) gtk_file_filter_add_pattern(f, p.c_str());
    gtk_file_chooser_add_filter(fc, f);
    GtkFileFilter* all = gtk_file_filter_new();
    gtk_file_filter_set_name(all, "All files");
    gtk_file_filter_add_pattern(all, "*");
    gtk_file_chooser_add_filter(fc, all);
}

static GtkFileChooserNative* chooser(GtkWindow* parent, const std::string& title, GtkFileChooserAction action,
                                     const char* accept, const std::string& dir) {
    GtkFileChooserNative* n = gtk_file_chooser_native_new(title.c_str(), parent, action, accept, "_Cancel");
    if (!dir.empty() && g_file_test(dir.c_str(), G_FILE_TEST_IS_DIR))
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(n), dir.c_str());
    return n;
}

std::string askOpen(GtkWindow* parent, const std::string& title, const std::string& label,
                    const std::vector<std::string>& patterns, const std::string& dir) {
    GtkFileChooserNative* n = chooser(parent, title, GTK_FILE_CHOOSER_ACTION_OPEN, "_Open", dir);
    addFilters(GTK_FILE_CHOOSER(n), label, patterns);
    std::string out;
    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(n)) == GTK_RESPONSE_ACCEPT) {
        gchar* f = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(n));
        if (f) out = f;
        g_free(f);
    }
    g_object_unref(n);
    return out;
}

std::vector<std::string> askOpenMany(GtkWindow* parent, const std::string& title, const std::string& label,
                                     const std::vector<std::string>& patterns, const std::string& dir) {
    GtkFileChooserNative* n = chooser(parent, title, GTK_FILE_CHOOSER_ACTION_OPEN, "_Open", dir);
    gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(n), TRUE);
    addFilters(GTK_FILE_CHOOSER(n), label, patterns);
    std::vector<std::string> out;
    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(n)) == GTK_RESPONSE_ACCEPT) {
        GSList* list = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(n));
        for (GSList* l = list; l; l = l->next) {
            out.push_back((const char*)l->data);
            g_free(l->data);
        }
        g_slist_free(list);
    }
    g_object_unref(n);
    return out;
}

std::string askSave(GtkWindow* parent, const std::string& title, const std::string& defaultName, const std::string& ext,
                    const std::string& dir) {
    GtkFileChooserNative* n =
        chooser(parent, title, GTK_FILE_CHOOSER_ACTION_SAVE, "_Save", dir.empty() ? g_get_home_dir() : dir);
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(n), TRUE);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(n), defaultName.c_str());
    GtkFileFilter* f = gtk_file_filter_new();
    gtk_file_filter_set_name(f, "WebMaker projects");
    gtk_file_filter_add_pattern(f, ("*" + ext).c_str());
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(n), f);
    std::string out;
    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(n)) == GTK_RESPONSE_ACCEPT) {
        gchar* p = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(n));
        if (p) out = p;
        g_free(p);
    }
    g_object_unref(n);
    if (!out.empty() && (out.size() < ext.size() || out.compare(out.size() - ext.size(), ext.size(), ext) != 0)) out += ext;
    return out;
}

std::string askDir(GtkWindow* parent, const std::string& title, const std::string& dir) {
    GtkFileChooserNative* n = chooser(parent, title, GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER, "_Select", dir);
    std::string out;
    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(n)) == GTK_RESPONSE_ACCEPT) {
        gchar* p = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(n));
        if (p) out = p;
        g_free(p);
    }
    g_object_unref(n);
    return out;
}

// ------------------------------------------------------------------ message boxes
static int message(GtkWindow* parent, GtkMessageType type, GtkButtonsType buttons, const std::string& text, bool cancel) {
    GtkWidget* d = gtk_message_dialog_new(parent, GTK_DIALOG_MODAL, type, buttons, "%s", text.c_str());
    gtk_window_set_title(GTK_WINDOW(d), APP);
    if (cancel) gtk_dialog_add_button(GTK_DIALOG(d), "_Cancel", GTK_RESPONSE_CANCEL);
    int r = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    return r;
}

void showInfo(GtkWindow* parent, const std::string& text) { message(parent, GTK_MESSAGE_INFO, GTK_BUTTONS_OK, text, false); }
void showError(GtkWindow* parent, const std::string& text) { message(parent, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, text, false); }
bool askYesNo(GtkWindow* parent, const std::string& text) {
    return message(parent, GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO, text, false) == GTK_RESPONSE_YES;
}
int askYesNoCancel(GtkWindow* parent, const std::string& text) {
    int r = message(parent, GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO, text, true);
    return r == GTK_RESPONSE_YES ? 1 : r == GTK_RESPONSE_NO ? 0 : -1;
}

std::optional<std::string> askString(GtkWindow* parent, const std::string& prompt, const std::string& initial) {
    GtkWidget* d = gtk_dialog_new_with_buttons(APP, parent, GTK_DIALOG_MODAL, "_OK", GTK_RESPONSE_OK, "_Cancel",
                                               GTK_RESPONSE_CANCEL, nullptr);
    gtk_window_set_resizable(GTK_WINDOW(d), FALSE);
    GtkWidget* area = gtk_dialog_get_content_area(GTK_DIALOG(d));
    gtk_container_set_border_width(GTK_CONTAINER(area), 8);
    gtk_box_set_spacing(GTK_BOX(area), 6);
    GtkWidget* l = gtk_label_new(prompt.c_str());
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_box_pack_start(GTK_BOX(area), l, FALSE, FALSE, 0);
    GtkWidget* e = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(e), initial.c_str());
    gtk_entry_set_activates_default(GTK_ENTRY(e), TRUE);
    gtk_entry_set_width_chars(GTK_ENTRY(e), 36);
    gtk_box_pack_start(GTK_BOX(area), e, FALSE, FALSE, 0);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    gtk_widget_show_all(d);
    gtk_widget_grab_focus(e);
    gtk_editable_select_region(GTK_EDITABLE(e), 0, -1);
    std::optional<std::string> out;
    if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK) out = std::string(gtk_entry_get_text(GTK_ENTRY(e)));
    gtk_widget_destroy(d);
    return out;
}

// ------------------------------------------------------------------ menus
void popupMenu(GtkWidget* menu, GdkEvent* event) {
    gtk_menu_attach_to_widget(GTK_MENU(menu), gtk_get_event_widget(event), nullptr);
    g_signal_connect(menu, "deactivate", WMCB(+[](GtkMenuShell* m, gpointer) {
                         // destroy once the chosen item has run
                         g_idle_add(
                             [](gpointer w) -> gboolean {
                                 gtk_widget_destroy(GTK_WIDGET(w));
                                 return G_SOURCE_REMOVE;
                             },
                             m);
                     }),
                     nullptr);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), event);
}

static GtkWidget* itemWithAccel(GtkWidget* item, const std::string& label, const std::string& accel) {
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 24);
    GtkWidget* l = gtk_label_new(label.c_str());
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_box_pack_start(GTK_BOX(box), l, TRUE, TRUE, 0);
    if (!accel.empty()) {
        GtkWidget* a = gtk_label_new(accel.c_str());
        gtk_style_context_add_class(gtk_widget_get_style_context(a), "accel");
        gtk_box_pack_end(GTK_BOX(box), a, FALSE, FALSE, 0);
    }
    gtk_container_add(GTK_CONTAINER(item), box);
    return item;
}

GtkWidget* menuItem(GtkWidget* menu, const std::string& label, std::function<void()> cb, bool enabled,
                    const std::string& accel) {
    GtkWidget* item = accel.empty() ? gtk_menu_item_new_with_label(label.c_str()) : itemWithAccel(gtk_menu_item_new(), label, accel);
    gtk_widget_set_sensitive(item, enabled);
    auto* f = new std::function<void()>(std::move(cb));
    g_signal_connect_data(item, "activate", WMCB(+[](GtkMenuItem*, gpointer d) { (*(std::function<void()>*)d)(); }), f,
                          [](gpointer d, GClosure*) { delete (std::function<void()>*)d; }, (GConnectFlags)0);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    return item;
}

GtkWidget* checkItem(GtkWidget* menu, const std::string& label, bool active, std::function<void(bool)> cb,
                     const std::string& accel) {
    GtkWidget* item = accel.empty() ? gtk_check_menu_item_new_with_label(label.c_str())
                                    : itemWithAccel(gtk_check_menu_item_new(), label, accel);
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(item), active);
    auto* f = new std::function<void(bool)>(std::move(cb));
    g_signal_connect_data(item, "toggled", WMCB(+[](GtkCheckMenuItem* i, gpointer d) {
                              if (g_object_get_data(G_OBJECT(i), "wm-quiet")) return;
                              (*(std::function<void(bool)>*)d)(gtk_check_menu_item_get_active(i));
                          }),
                          f, [](gpointer d, GClosure*) { delete (std::function<void(bool)>*)d; }, (GConnectFlags)0);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    return item;
}

void menuSeparator(GtkWidget* menu) { gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new()); }

GtkWidget* subMenu(GtkWidget* menu, const std::string& label) {
    GtkWidget* item = gtk_menu_item_new_with_label(label.c_str());
    GtkWidget* sub = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(item), sub);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    return sub;
}

}  // namespace wm::gui
