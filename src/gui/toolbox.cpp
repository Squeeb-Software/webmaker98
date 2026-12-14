// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// The Toolbox: element tiles, clip art, badges, backgrounds and the user's own picture library;
// dragging them onto the page.
#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>

#include "core/imageio.h"
#include "gui/app.h"
#include "site/art.h"
#include "site/model.h"
#include "site/online.h"

namespace wm::gui {

using model::gs;

static const GtkTargetEntry TILE_TARGET = {(gchar*)"application/x-webmaker98-tile", GTK_TARGET_SAME_APP, 1};

// ------------------------------------------------------------------ dragging from a tile
struct DragInfo {
    App* app;
    Payload payload;
    GtkWidget* image;  // the tile's picture (for the drag icon)
    std::string text;
    bool dragged = false;
    bool pressed = false;
};

void App::attachDrag(GtkWidget* w, const Payload& p, GtkWidget* image, const std::string& text, bool clickAdds) {
    auto* d = new DragInfo{this, p, image, text};
    g_object_set_data_full(G_OBJECT(w), "wm-drag", d, [](gpointer x) { delete (DragInfo*)x; });
    gtk_drag_source_set(w, GDK_BUTTON1_MASK, &TILE_TARGET, 1, GDK_ACTION_COPY);
    // a raised Win98 button face, sunken while pressed (event boxes don't draw CSS borders)
    g_signal_connect(w, "draw", WMCB(+[](GtkWidget* w, cairo_t* cr, gpointer) -> gboolean {
                         GtkStyleContext* sc = gtk_widget_get_style_context(w);
                         int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
                         if (gtk_style_context_has_class(sc, "webtile"))
                             cairo_set_source_rgb(cr, 1, 1, 1);
                         else if (gtk_widget_get_state_flags(w) & GTK_STATE_FLAG_PRELIGHT)
                             cairo_set_source_rgb(cr, 0xd4 / 255.0, 0xd0 / 255.0, 0xc8 / 255.0);
                         else
                             cairo_set_source_rgb(cr, 0xc0 / 255.0, 0xc0 / 255.0, 0xc0 / 255.0);
                         cairo_rectangle(cr, 0, 0, W, H);
                         cairo_fill(cr);
                         return FALSE;
                     }),
                     nullptr);
    g_signal_connect_after(w, "draw", WMCB(+[](GtkWidget* w, cairo_t* cr, gpointer) -> gboolean {
                               bool down = gtk_style_context_has_class(gtk_widget_get_style_context(w), "pressed");
                               int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
                               auto edge = [&](double r, double g, double b, int inset, bool topLeft) {
                                   cairo_set_source_rgb(cr, r, g, b);
                                   if (topLeft) {
                                       cairo_rectangle(cr, inset, inset, W - 2 * inset, 1);
                                       cairo_rectangle(cr, inset, inset, 1, H - 2 * inset);
                                   } else {
                                       cairo_rectangle(cr, inset, H - 1 - inset, W - 2 * inset, 1);
                                       cairo_rectangle(cr, W - 1 - inset, inset, 1, H - 2 * inset);
                                   }
                                   cairo_fill(cr);
                               };
                               double hi = 1.0, mid = 0x80 / 255.0, lo = 0x40 / 255.0;
                               edge(down ? lo : hi, down ? lo : hi, down ? lo : hi, 0, true);
                               edge(down ? hi : lo, down ? hi : lo, down ? hi : lo, 0, false);
                               edge(down ? mid : 0xdf / 255.0, down ? mid : 0xdf / 255.0, down ? mid : 0xdf / 255.0, 1, true);
                               edge(down ? 0xdf / 255.0 : mid, down ? 0xdf / 255.0 : mid, down ? 0xdf / 255.0 : mid, 1, false);
                               return FALSE;
                           }),
                           nullptr);
    g_signal_connect(w, "button-press-event", WMCB(+[](GtkWidget* w, GdkEventButton* e, gpointer) -> gboolean {
                         auto* d = (DragInfo*)g_object_get_data(G_OBJECT(w), "wm-drag");
                         if (e->button == 1 && e->type == GDK_BUTTON_PRESS) {
                             d->dragged = false;
                             d->pressed = true;
                             gtk_style_context_add_class(gtk_widget_get_style_context(w), "pressed");
                         }
                         if (e->button == 1 && e->type == GDK_2BUTTON_PRESS && d->payload.kind.rfind("web", 0) == 0)
                             d->app->dropCenter(d->payload);  // double-click also works for web pictures
                         return FALSE;
                     }),
                     nullptr);
    g_signal_connect(w, "button-release-event", WMCB(+[](GtkWidget* w, GdkEventButton* e, gpointer clickAdds) -> gboolean {
                         auto* d = (DragInfo*)g_object_get_data(G_OBJECT(w), "wm-drag");
                         gtk_style_context_remove_class(gtk_widget_get_style_context(w), "pressed");
                         if (e->button == 1 && d->pressed && !d->dragged && clickAdds &&
                             d->payload.kind.rfind("web", 0) != 0)
                             d->app->dropCenter(d->payload);  // simple click: add in the middle
                         d->pressed = false;
                         return FALSE;
                     }),
                     GINT_TO_POINTER(clickAdds ? 1 : 0));
    g_signal_connect(w, "drag-begin", WMCB(+[](GtkWidget* w, GdkDragContext* ctx, gpointer) {
                         auto* d = (DragInfo*)g_object_get_data(G_OBJECT(w), "wm-drag");
                         d->dragged = true;
                         d->pressed = false;
                         gtk_style_context_remove_class(gtk_widget_get_style_context(w), "pressed");
                         d->app->dragPayload_ = d->payload;
                         // the ghost: the tile's picture and name on a yellow note
                         GtkWidget* ghost = gtk_window_new(GTK_WINDOW_POPUP);
                         GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
                         gtk_style_context_add_class(gtk_widget_get_style_context(box), "ghost");
                         GdkPixbuf* pb = nullptr;
                         if (d->image && GTK_IS_IMAGE(d->image) &&
                             gtk_image_get_storage_type(GTK_IMAGE(d->image)) == GTK_IMAGE_PIXBUF)
                             pb = gtk_image_get_pixbuf(GTK_IMAGE(d->image));
                         if (pb) gtk_box_pack_start(GTK_BOX(box), gtk_image_new_from_pixbuf(pb), FALSE, FALSE, 0);
                         if (!d->text.empty()) {
                             GtkWidget* l = gtk_label_new(d->text.c_str());
                             gtk_style_context_add_class(gtk_widget_get_style_context(l), "tiny");
                             gtk_box_pack_start(GTK_BOX(box), l, FALSE, FALSE, 0);
                         }
                         gtk_container_add(GTK_CONTAINER(ghost), box);
                         gtk_widget_show_all(ghost);
                         gtk_drag_set_icon_widget(ctx, ghost, -12, -8);
                         g_object_set_data_full(G_OBJECT(w), "wm-ghost", ghost, (GDestroyNotify)gtk_widget_destroy);
                         d->app->hint("Drag onto the page...");
                     }),
                     nullptr);
    g_signal_connect(w, "drag-data-get", WMCB(+[](GtkWidget*, GdkDragContext*, GtkSelectionData* sel, guint, guint, gpointer) {
                         gtk_selection_data_set(sel, gtk_selection_data_get_target(sel), 8, (const guchar*)"tile", 4);
                     }),
                     nullptr);
    g_signal_connect(w, "drag-end", WMCB(+[](GtkWidget* w, GdkDragContext*, gpointer) {
                         g_object_set_data(G_OBJECT(w), "wm-ghost", nullptr);
                     }),
                     nullptr);
    g_signal_connect(w, "drag-failed", WMCB(+[](GtkWidget* w, GdkDragContext*, GtkDragResult, gpointer) -> gboolean {
                         auto* d = (DragInfo*)g_object_get_data(G_OBJECT(w), "wm-drag");
                         d->app->hint("Drop cancelled - drop things onto the page area.");
                         return TRUE;  // no slide-back animation
                     }),
                     nullptr);
}

// The canvas end of a drag: hints while hovering, and the drop itself.
void App::setupCanvasDrop() {
    GtkTargetEntry targets[] = {TILE_TARGET, {(gchar*)"text/uri-list", GTK_TARGET_OTHER_APP, 2}};
    gtk_drag_dest_set(canvas_, (GtkDestDefaults)0, targets, 2, GDK_ACTION_COPY);
    g_signal_connect(canvas_, "drag-motion", WMCB(+[](GtkWidget* w, GdkDragContext* ctx, gint x, gint y, guint t, gpointer d) -> gboolean {
                         App* a = (App*)d;
                         GdkAtom target = gtk_drag_dest_find_target(w, ctx, nullptr);
                         if (target == GDK_NONE) return FALSE;
                         std::string msg = "Let go to drop it here!";
                         bool ours = gdk_atom_name(target) && std::string(gdk_atom_name(target)) == TILE_TARGET.target;
                         if (!ours || a->dragPayload_.kind == "webimg" || a->dragPayload_.kind == "file") {
                             auto [px, py] = a->toPage(x, y);
                             Json h = a->hit(px, py);
                             if (!h.isNull() && gs(h, "type") == "image") msg = "Let go to swap this Picture for the GIF!";
                         }
                         a->hint(msg);
                         gdk_drag_status(ctx, GDK_ACTION_COPY, t);
                         return TRUE;
                     }),
                     this);
    g_signal_connect(canvas_, "drag-leave", WMCB(+[](GtkWidget*, GdkDragContext*, guint, gpointer d) {
                         ((App*)d)->hint("Drag onto the page...");
                     }),
                     this);
    g_signal_connect(canvas_, "drag-drop", WMCB(+[](GtkWidget* w, GdkDragContext* ctx, gint x, gint y, guint t, gpointer d) -> gboolean {
                         App* a = (App*)d;
                         GdkAtom target = gtk_drag_dest_find_target(w, ctx, nullptr);
                         if (target == GDK_NONE) return FALSE;
                         a->dropAt_ = {x, y};
                         gtk_drag_get_data(w, ctx, target, t);
                         return TRUE;
                     }),
                     this);
    g_signal_connect(canvas_, "drag-data-received", WMCB(+[](GtkWidget*, GdkDragContext* ctx, gint, gint, GtkSelectionData* sel, guint info, guint t, gpointer d) {
                         App* a = (App*)d;
                         gtk_drag_finish(ctx, TRUE, FALSE, t);
                         auto [px, py] = a->toPage(a->dropAt_.first, a->dropAt_.second);
                         if (info == 1) {
                             Payload p = a->dragPayload_;
                             // after the drag has finished, so dialogs and downloads don't hold it up
                             auto* job = new std::tuple<App*, Payload, double, double>(a, p, px, py);
                             g_idle_add(
                                 [](gpointer j) -> gboolean {
                                     auto* q = (std::tuple<App*, Payload, double, double>*)j;
                                     std::get<0>(*q)->drop(std::get<1>(*q), std::get<2>(*q), std::get<3>(*q));
                                     delete q;
                                     return G_SOURCE_REMOVE;
                                 },
                                 job);
                             return;
                         }
                         gchar** uris = gtk_selection_data_get_uris(sel);  // files dragged in from a file manager
                         for (int i = 0; uris && uris[i]; i++) {
                             gchar* path = g_filename_from_uri(uris[i], nullptr, nullptr);
                             if (path && isImagePath(path)) {
                                 auto* job = new std::tuple<App*, Payload, double, double>(a, Payload{"file", path}, px, py);
                                 g_idle_add(
                                     [](gpointer j) -> gboolean {
                                         auto* q = (std::tuple<App*, Payload, double, double>*)j;
                                         std::get<0>(*q)->drop(std::get<1>(*q), std::get<2>(*q), std::get<3>(*q));
                                         delete q;
                                         return G_SOURCE_REMOVE;
                                     },
                                     job);
                             }
                             g_free(path);
                         }
                         g_strfreev(uris);
                     }),
                     this);
}

// ------------------------------------------------------------------ tiles
GtkWidget* App::tile(GtkWidget* grid, int row, int col, const Image& img, const std::string& text, const Payload& p,
                     const std::string& tip, GtkWidget** imageOut) {
    GtkWidget* ev = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(ev), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(ev), "tile");
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_widget_set_size_request(box, 92, 58);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
    GdkPixbuf* pb = toPixbuf(img);
    GtkWidget* im = gtk_image_new_from_pixbuf(pb);
    g_object_unref(pb);
    gtk_box_pack_start(GTK_BOX(box), im, TRUE, FALSE, 0);
    if (!text.empty()) {
        GtkWidget* l = gtk_label_new(text.c_str());
        gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(l), 14);
        gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
        gtk_style_context_add_class(gtk_widget_get_style_context(l), "tiny");
        gtk_box_pack_start(GTK_BOX(box), l, FALSE, FALSE, 0);
    }
    gtk_container_add(GTK_CONTAINER(ev), box);
    gtk_widget_set_tooltip_text(ev, tip.c_str());
    gtk_widget_set_hexpand(ev, TRUE);
    gtk_widget_set_margin_start(ev, 2);
    gtk_widget_set_margin_end(ev, 2);
    gtk_widget_set_margin_top(ev, 2);
    gtk_widget_set_margin_bottom(ev, 2);
    attachDrag(ev, p, im, text, true);
    gtk_grid_attach(GTK_GRID(grid), ev, col, row, 1, 1);
    if (imageOut) *imageOut = im;
    return ev;
}

GtkWidget* App::scrollPane(GtkWidget** inner) {
    GtkWidget* sw = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    *inner = gtk_grid_new();
    gtk_grid_set_column_homogeneous(GTK_GRID(*inner), TRUE);
    gtk_container_add(GTK_CONTAINER(sw), *inner);
    return sw;
}

static GtkWidget* fullWidth(GtkWidget* grid, GtkWidget* w, int row) {
    gtk_grid_attach(GTK_GRID(grid), w, 0, row, 2, 1);
    return w;
}

void App::buildToolboxElements() {
    GtkWidget* inner;
    GtkWidget* sw = scrollPane(&inner);
    int i = 0;
    for (auto& kind : model::TOOLBOX_ORDER) {
        const model::ElementSpec* spec = model::spec(kind);
        tile(inner, i / 2, i % 2, art::toolIcon(kind), spec->label, {"element", kind},
             spec->hint + "\n(drag onto the page, or click to add)");
        i++;
    }
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook_), sw, gtk_label_new("Elements"));
}

void App::buildToolboxClipart() {
    clipTab_ = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook_), clipTab_, gtk_label_new("Clip Art"));
    fillClipartTab();
}

static GtkWidget* sectionHeader(const std::string& text) {
    GtkWidget* l = gtk_label_new(text.c_str());
    gtk_style_context_add_class(gtk_widget_get_style_context(l), "navyhead");
    return l;
}

void App::fillClipartTab() {
    GList* kids = gtk_container_get_children(GTK_CONTAINER(clipTab_));
    for (GList* k = kids; k; k = k->next) gtk_widget_destroy(GTK_WIDGET(k->data));
    g_list_free(kids);
    GtkWidget* inner;
    GtkWidget* sw = scrollPane(&inner);
    gtk_box_pack_start(GTK_BOX(clipTab_), sw, TRUE, TRUE, 0);
    GtkWidget* b = bevelButton("Search GifCities for more GIFs...", [this] { openGallery("gif"); });
    gtk_widget_set_margin_start(b, 2);
    gtk_widget_set_margin_end(b, 2);
    gtk_widget_set_margin_top(b, 4);
    gtk_widget_set_margin_bottom(b, 4);
    fullWidth(inner, b, 0);
    int i = 2;
    for (auto& c : art::cliparts()) {
        Image img = art::clipart(c.key).frames.at(0);
        img.thumbnail(40, 32);
        tile(inner, i / 2, i % 2, img, c.label, {"clipart", c.key}, c.label + " (animated)");
        i++;
    }
    GtkWidget* h = sectionHeader("88x31 Badges");
    gtk_widget_set_margin_top(h, 6);
    gtk_widget_set_margin_bottom(h, 2);
    fullWidth(inner, h, i / 2 + 1);
    i = (i / 2 + 2) * 2;
    for (auto& bd : art::badges()) {
        std::string top = bd.top;
        bool prev = false;
        for (auto& ch : top) {  // str.title()
            bool letter = g_ascii_isalpha(ch);
            if (letter) ch = prev ? g_ascii_tolower(ch) : g_ascii_toupper(ch);
            prev = letter;
        }
        tile(inner, i / 2, i % 2, art::badgeImage(bd.key), "", {"badge", bd.key}, top + " " + bd.big);
        i++;
    }
    librarySections(inner, i, "pictures");
    gtk_widget_show_all(clipTab_);
}

void App::buildToolboxBackgrounds() {
    bgTab_ = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook_), bgTab_, gtk_label_new("Backgrounds"));
    fillBackgroundsTab();
}

void App::fillBackgroundsTab() {
    GList* kids = gtk_container_get_children(GTK_CONTAINER(bgTab_));
    for (GList* k = kids; k; k = k->next) gtk_widget_destroy(GTK_WIDGET(k->data));
    g_list_free(kids);
    GtkWidget* inner;
    GtkWidget* sw = scrollPane(&inner);
    gtk_box_pack_start(GTK_BOX(bgTab_), sw, TRUE, TRUE, 0);
    GtkWidget* l = gtk_label_new("Drag a pattern onto the page\n(or click it)");
    gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
    gtk_widget_set_margin_top(l, 4);
    gtk_widget_set_margin_bottom(l, 4);
    fullWidth(inner, l, 0);
    GtkWidget* b = bevelButton("More from Texture Station...", [this] { openGallery("tex"); });
    gtk_widget_set_margin_start(b, 2);
    gtk_widget_set_margin_end(b, 2);
    gtk_widget_set_margin_bottom(b, 4);
    fullWidth(inner, b, 1);
    int i = 4;
    for (auto& bg : art::backgrounds()) {
        auto t = art::background(bg.key);
        Image img(Mode::RGB, 64, 40, rgb(255, 255, 255));
        if (t)
            for (int x = 0; x < 64; x += t->w)
                for (int y = 0; y < 40; y += t->h) img.paste(*t, x, y);
        tile(inner, i / 2, i % 2, img, bg.label, {"bg", bg.key}, "Background: " + bg.label);
        i++;
    }
    librarySections(inner, i, "backgrounds");
    gtk_widget_show_all(bgTab_);
}

// ------------------------------------------------------------------ the user's own library
static bool isDir(const std::string& p) { return g_file_test(p.c_str(), G_FILE_TEST_IS_DIR); }

static bool dirHasEntries(const std::string& p) {
    GDir* d = g_dir_open(p.c_str(), 0, nullptr);
    if (!d) return false;
    bool any = g_dir_read_name(d) != nullptr;
    g_dir_close(d);
    return any;
}

// User folders of this kind, plus the auto folder of things saved from the web.
std::vector<std::tuple<std::string, std::string, bool>> App::libraryFolders(const std::string& kind) {
    std::vector<std::tuple<std::string, std::string, bool>> out;
    for (auto& d : library.arr()) {
        if (gs(d, "kind") != kind) continue;
        std::string p = gs(d, "path");
        std::string t = p;
        while (!t.empty() && t.back() == '/') t.pop_back();
        std::string name = baseName(t);
        out.push_back({p, name.empty() ? p : name, true});
    }
    std::string autoDir = online::libraryDir() + "/" + (kind == "pictures" ? "gifs" : "textures");
    if (isDir(autoDir) && dirHasEntries(autoDir))
        out.push_back({autoDir, kind == "pictures" ? "Saved from GifCities" : "Saved from Texture Station", false});
    return out;
}

static void scanInto(const std::string& folder, std::vector<std::string>& found, size_t limit) {
    GDir* d = g_dir_open(folder.c_str(), 0, nullptr);
    if (!d) return;
    std::vector<std::string> files, dirs;
    while (const char* n = g_dir_read_name(d)) {
        std::string full = folder + "/" + n;
        if (g_file_test(full.c_str(), G_FILE_TEST_IS_DIR)) {
            // os.walk lists links to folders but doesn't go into them
            if (n[0] != '.' && !g_file_test(full.c_str(), G_FILE_TEST_IS_SYMLINK)) dirs.push_back(n);
        } else {
            files.push_back(n);
        }
    }
    g_dir_close(d);
    std::sort(files.begin(), files.end());
    std::sort(dirs.begin(), dirs.end());
    for (auto& f : files) {
        if (isImagePath(f)) {
            found.push_back(folder + "/" + f);
            if (found.size() >= limit) return;
        }
    }
    for (auto& sub : dirs) {
        scanInto(folder + "/" + sub, found, limit);
        if (found.size() >= limit) return;
    }
}

static std::vector<std::string> scan(const std::string& folder, size_t limit = 300) {
    std::vector<std::string> found;
    std::string f = folder;
    while (f.size() > 1 && f.back() == '/') f.pop_back();
    scanInto(f, found, limit);
    return found;
}

int App::librarySections(GtkWidget* grid, int i, const std::string& kind) {
    int row = i / 2 + 1;
    std::string payloadKind = kind == "pictures" ? "file" : "filebg";
    Image blank(Mode::RGBA, 40, 32, rgb(0, 0, 0, 0));
    for (auto& [folder, label, removable] : libraryFolders(kind)) {
        GtkWidget* head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_style_context_add_class(gtk_widget_get_style_context(head), "navybar");
        GtkWidget* l = gtk_label_new((" " + label).c_str());
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(l), "navyhead");
        gtk_widget_set_tooltip_text(l, folder.c_str());
        gtk_box_pack_start(GTK_BOX(head), l, TRUE, TRUE, 0);
        if (removable) {
            GtkWidget* x = gtk_event_box_new();
            GtkWidget* xl = gtk_label_new(" x ");
            gtk_style_context_add_class(gtk_widget_get_style_context(xl), "navyhead");
            gtk_container_add(GTK_CONTAINER(x), xl);
            gtk_widget_set_tooltip_text(x, "Remove this folder from the library (your files are not deleted)");
            std::string p = folder;
            auto* fn = new std::function<void()>([this, p] { removeLibraryFolder(p); });
            g_signal_connect_data(x, "button-press-event", WMCB(+[](GtkWidget*, GdkEvent*, gpointer d) -> gboolean {
                                      auto f = *(std::function<void()>*)d;  // the tabs are rebuilt by it
                                      g_idle_add(
                                          [](gpointer q) -> gboolean {
                                              auto* ff = (std::function<void()>*)q;
                                              (*ff)();
                                              delete ff;
                                              return G_SOURCE_REMOVE;
                                          },
                                          new std::function<void()>(f));
                                      return TRUE;
                                  }),
                                  fn, [](gpointer d, GClosure*) { delete (std::function<void()>*)d; }, (GConnectFlags)0);
            gtk_box_pack_end(GTK_BOX(head), x, FALSE, FALSE, 0);
        }
        gtk_widget_set_margin_top(head, 8);
        gtk_widget_set_margin_bottom(head, 2);
        fullWidth(grid, head, row);
        row++;
        bool exists = isDir(folder);
        std::vector<std::string> files = exists ? scan(folder) : std::vector<std::string>{};
        if (files.empty()) {
            GtkWidget* m = gtk_label_new(exists ? "(no pictures found here)" : "(folder not found)");
            gtk_style_context_add_class(gtk_widget_get_style_context(m), "dim");
            fullWidth(grid, m, row);
            row++;
        }
        int k = 0;
        for (auto& path : files) {
            std::string name = baseName(path);
            glong n = g_utf8_strlen(name.c_str(), -1);
            std::string shortName = name;
            if (n > 15) {
                gchar* cut = g_utf8_substring(name.c_str(), 0, 13);
                shortName = std::string(cut) + "…";
                g_free(cut);
            }
            GtkWidget* image = nullptr;
            tile(grid, row + k / 2, k % 2, blank, shortName, {payloadKind, path},
                 name + (kind == "backgrounds" ? "\n(drag onto the page to use as the background)"
                                               : "\n(drag onto the page, or onto a Picture to swap it)"),
                 &image);
            queueThumb(image, path, kind == "backgrounds" ? 64 : 40, kind == "backgrounds" ? 40 : 32, kind == "backgrounds");
            k++;
        }
        row += ((int)files.size() + 1) / 2;
    }
    GtkWidget* b = bevelButton(std::string("+ Add a folder of my own ") + (kind == "pictures" ? "pictures..." : "backgrounds..."),
                               [this, kind] { addLibraryFolder(kind); });
    gtk_widget_set_margin_start(b, 2);
    gtk_widget_set_margin_end(b, 2);
    gtk_widget_set_margin_top(b, 8);
    gtk_widget_set_margin_bottom(b, 8);
    fullWidth(grid, b, row + 1);
    return row + 2;
}

void App::addLibraryFolder(const std::string& kind) {
    std::string p = askDir(window(), std::string("Choose a folder of ") + (kind == "pictures" ? "pictures and GIFs" : "backgrounds"),
                           recentDir);
    if (p.empty()) return;
    gchar* abs = g_canonicalize_filename(p.c_str(), nullptr);
    p = abs;
    g_free(abs);
    for (auto& d : library.arr())
        if (gs(d, "path") == p && gs(d, "kind") == kind) {
            hint("That folder is already in your library.");
            return;
        }
    library.push(Json::object({{"path", p}, {"kind", kind}}));
    recentDir = p;
    saveSettings();
    refreshLibraryTabs();
    size_t n = scan(p).size();
    hint("Added '" + baseName(p) + "' to your library (" + std::to_string(n) + " pictures). Find it in the " +
         (kind == "pictures" ? "Clip Art" : "Backgrounds") + " tab.");
}

void App::removeLibraryFolder(const std::string& p) {
    if (!askYesNo(window(), "Remove this folder from your library?\n\n" + p + "\n\n(Your files stay where they are.)")) return;
    Json keep = Json::array();
    for (auto& d : library.arr())
        if (gs(d, "path") != p) keep.push(d);
    library = keep;
    saveSettings();
    refreshLibraryTabs();
}

void App::refreshLibraryTabs(bool quiet) {
    fillClipartTab();
    fillBackgroundsTab();
    if (!quiet) hint("Library refreshed.");
}

void App::fillLibraryMenu() {
    GtkWidget* m = libraryMenu_;
    GList* kids = gtk_container_get_children(GTK_CONTAINER(m));
    for (GList* k = kids; k; k = k->next) gtk_widget_destroy(GTK_WIDGET(k->data));
    g_list_free(kids);
    menuItem(m, "Add Folder of Pictures / GIFs...", [this] { addLibraryFolder("pictures"); });
    menuItem(m, "Add Folder of Backgrounds...", [this] { addLibraryFolder("backgrounds"); });
    menuItem(m, "Refresh Library", [this] { refreshLibraryTabs(); });
    if (library.size()) {
        menuSeparator(m);
        for (auto& d : library.arr()) {
            std::string p = gs(d, "path");
            menuItem(m, "Remove: " + p + "  (" + gs(d, "kind") + ")", [this, p] { removeLibraryFolder(p); });
        }
    }
    menuSeparator(m);
    menuItem(m, "Search GifCities...", [this] { openGallery("gif"); });
    menuItem(m, "Texture Station...", [this] { openGallery("tex"); });
    gtk_widget_show_all(m);
}

void App::openGallery(const std::string& tab) { openWebGallery(this, tab); }

// ------------------------------------------------------------------ thumbnails, made in the background
void App::queueThumb(GtkWidget* image, const std::string& path, int w, int h, bool tileIt) {
    g_object_ref(image);
    {
        std::lock_guard<std::mutex> lock(thumbMutex_);
        thumbJobs_.push_back({image, path, w, h, tileIt});
    }
    thumbCv_->notify_one();
}

struct ThumbDone {
    GtkWidget* image;
    Image img;
    bool ok;
};

void App::thumbWorker() {
    while (true) {
        ThumbJob job;
        {
            std::unique_lock<std::mutex> lock(thumbMutex_);
            thumbCv_->wait(lock, [this] { return quitting_ || !thumbJobs_.empty(); });
            if (quitting_) return;
            job = thumbJobs_.front();
            thumbJobs_.pop_front();
        }
        auto* done = new ThumbDone{job.image, Image(), false};
        Image src;
        if (loadImage(job.path, src)) {
            src = src.convert(Mode::RGBA);
            if (job.tile) {
                Image img(Mode::RGB, job.w, job.h, rgb(255, 255, 255));
                Image t = src;
                t.thumbnail(job.w, job.h);
                if (src.w <= job.w && src.h <= job.h) t = src;
                for (int x = 0; x < job.w; x += std::max(1, t.w))
                    for (int y = 0; y < job.h; y += std::max(1, t.h)) img.paste(t, x, y);
                done->img = img;
            } else {
                src.thumbnail(job.w, job.h);
                done->img = src;
            }
            done->ok = true;
        }
        g_idle_add(
            [](gpointer d) -> gboolean {
                auto* r = (ThumbDone*)d;
                if (r->ok && gtk_widget_get_parent(r->image)) {  // the tile may be gone already
                    GdkPixbuf* pb = toPixbuf(r->img);
                    gtk_image_set_from_pixbuf(GTK_IMAGE(r->image), pb);
                    g_object_unref(pb);
                }
                g_object_unref(r->image);
                delete r;
                return G_SOURCE_REMOVE;
            },
            done);
    }
}

// ------------------------------------------------------------------ dropping things on the page
void App::dropCenter(const Payload& p) {
    GtkAdjustment* ha = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(scroller_));
    GtkAdjustment* va = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller_));
    double cx = gtk_adjustment_get_value(ha) + gtk_widget_get_allocated_width(scroller_) / 2.0;
    double cy = gtk_adjustment_get_value(va) + gtk_widget_get_allocated_height(scroller_) / 3.0;
    auto [px, py] = toPage(cx, cy);
    drop(p, px, py);
}

void App::drop(const Payload& p, double px, double py) {
    const std::string& kind = p.kind;
    const std::string& name = p.name;
    if (kind == "webimg" || kind == "webbg") {
        dropWeb(kind, name, px, py);
        return;
    }
    if (kind == "file" || kind == "filebg") {
        dropFile(kind, name, px, py);
        return;
    }
    Json pg = page();
    if (kind == "bg") {
        pushUndo();
        pg.set("bg_pattern", name);
        pg.set("bg_image", "");
        pg.set("theme", "(custom)");
        markDirty();
        redraw();
        showProps();
        std::string label;
        for (auto& b : art::backgrounds())
            if (b.key == name) label = b.label;
        hint("Background set to '" + label + "'.");
        return;
    }
    Json el;
    if (kind == "element") {
        el = model::newElement(name);
        if (name == "bloglist") {
            Json blog = model::blogOf(project, pg);
            if (blog.isNull()) {
                auto bl = model::blogs(project);
                if (!bl.empty()) blog = bl[0];
            }
            el.set("blog", blog.isNull() ? Json("") : blog.get("id"));
        }
    } else if (kind == "clipart") {
        el = model::newElement("clipart");
        el.set("art", name);
        const art::ClipInfo* ci = art::clipInfo(name);
        if (ci) {
            el.set("w", ci->w);
            el.set("h", ci->h);
        }
    } else {  // badge
        el = model::newElement("badge");
        el.set("preset", name);
    }
    long long W = pg.i("width");
    el.set("w", std::min(el.i("w"), W));
    el.set("x", snapv(px - el.i("w") / 2.0));
    el.set("y", snapv(py - el.i("h") / 2.0));
    el.set("x", std::max<long long>(0, std::min(el.i("x"), W - el.i("w"))));
    el.set("y", std::max<long long>(0, el.i("y")));
    pushUndo();
    pg.get("elements").push(el);
    growPage(el);
    select(gs(el, "id"));
    markDirty();
    redraw();
    showProps();
    gtk_widget_grab_focus(canvas_);
    hint("Added " + model::spec(gs(el, "type"))->label + ". Drag it around, or change it on the right.");
}

void App::dropWeb(const std::string& kind, const std::string& url, double px, double py) {
    hint("Downloading...");
    while (gtk_events_pending()) gtk_main_iteration_do(FALSE);
    std::string path;
    try {
        path = online::keep(url, kind == "webimg" ? "gifs" : "textures");
    } catch (const std::exception& ex) {
        showError(window(), std::string("Couldn't download that picture:\n") + ex.what());
        return;
    }
    dropFile(kind == "webimg" ? "file" : "filebg", path, px, py);
    refreshLibraryTabs(true);
}

void App::dropFile(const std::string& kind, const std::string& path, double px, double py) {
    int w, h;
    std::string err;
    Image probe;
    if (!imageSize(path, w, h)) {
        if (!loadImage(path, probe, &err)) {
            showError(window(), "Couldn't open that picture:\n" + (err.empty() ? std::string("cannot identify image file") : err));
            return;
        }
        w = probe.w;
        h = probe.h;
    }
    pushUndo();
    Json pg = page();
    if (kind == "filebg") {
        pg.set("bg_image", path);
        pg.set("theme", "(custom)");
        settingTheme_ = true;
        if (!gtk_combo_box_set_active_id(GTK_COMBO_BOX(themeCombo_), "(custom)"))
            gtk_entry_set_text(GTK_ENTRY(gtk_bin_get_child(GTK_BIN(themeCombo_))), "(custom)");
        settingTheme_ = false;
        select("");
        markDirty();
        redraw();
        showProps();
        hint("New background: " + baseName(path) + ". Choose Tile, Stretch, Fill... under Layout in Page Settings (right).");
        return;
    }
    Json hitEl = hit(px, py);
    Json el;
    if (!hitEl.isNull() && gs(hitEl, "type") == "gallery") {
        Json pics = hitEl.setdefault("pictures", Json::array());
        bool have = false;
        for (auto& q : pics.arr())
            if (S(q) == path) have = true;
        if (!have) pics.push(Json(path));
        fitGallery(hitEl);
        el = hitEl;
        hint("Added to the gallery (" + std::to_string(pics.size()) + " pictures).");
    } else if (!hitEl.isNull() && gs(hitEl, "type") == "image") {
        hitEl.set("src", path);
        el = hitEl;
        hint("Picture swapped.");
    } else {
        el = model::newElement("image");
        int maxw = (int)pg.i("width");
        if (w > maxw) {
            h = (int)(h * (double)maxw / w);
            w = maxw;
        }
        el.set("src", path);
        el.set("w", std::max(4, w));
        el.set("h", std::max(4, h));
        el.set("alt", "");
        el.set("x", std::max<long long>(0, std::min<long long>(snapv(px - el.i("w") / 2.0), maxw - el.i("w"))));
        el.set("y", std::max<long long>(0, snapv(py - el.i("h") / 2.0)));
        pg.get("elements").push(el);
        hint("Added " + baseName(path) + ". Resize it with the blue handles.");
    }
    growPage(el);
    select(gs(el, "id"));
    markDirty();
    redraw();
    showProps();
}

}  // namespace wm::gui
