// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// The Properties panel: a row for each setting of the selected item (or of the page).
#include <cmath>

#include "core/fonts.h"
#include "core/imageio.h"
#include "gui/app.h"
#include "gui/richbox.h"
#include "site/art.h"
#include "site/imagefx.h"
#include "site/model.h"
#include "site/wordart.h"

namespace wm::gui {

using model::gs;

static std::string idKey(const Json& j, const std::string& what) {
    char b[64];
    snprintf(b, sizeof b, "%p|", j.id());
    return b + what;
}

static void idle(App* a, std::function<void(App*)> fn) {
    auto* p = new std::pair<App*, std::function<void(App*)>>(a, std::move(fn));
    g_idle_add(
        [](gpointer d) -> gboolean {
            auto* q = (std::pair<App*, std::function<void(App*)>>*)d;
            q->second(q->first);
            delete q;
            return G_SOURCE_REMOVE;
        },
        p);
}

static GtkWidget* smallLabel(const std::string& text, const char* cls = "small") {
    GtkWidget* l = gtk_label_new(text.c_str());
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(l), cls);
    return l;
}

static GtkWidget* hbox(int spacing = 2) { return gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing); }

static void addClass(GtkWidget* w, const char* c) { gtk_style_context_add_class(gtk_widget_get_style_context(w), c); }

static GtkWidget* separatorRow() {
    GtkWidget* s = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_margin_top(s, 6);
    gtk_widget_set_margin_bottom(s, 6);
    gtk_widget_set_margin_start(s, 4);
    gtk_widget_set_margin_end(s, 4);
    return s;
}

// A button with a picture and a little label under it, sunken and navy when it's the current choice.
static GtkWidget* pictureChoice(const Image& img, const std::string& label, bool on, const std::string& tip, int width,
                                std::function<void()> cb) {
    GtkWidget* b = gtk_button_new();
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GdkPixbuf* pb = toPixbuf(img);
    gtk_box_pack_start(GTK_BOX(box), gtk_image_new_from_pixbuf(pb), FALSE, FALSE, 0);
    g_object_unref(pb);
    if (!label.empty()) {
        GtkWidget* l = gtk_label_new(label.c_str());
        addClass(l, "tiny");
        gtk_box_pack_start(GTK_BOX(box), l, FALSE, FALSE, 0);
    }
    gtk_container_add(GTK_CONTAINER(b), box);
    addClass(b, "choice");
    if (on) addClass(b, "on");
    if (width > 0) gtk_widget_set_size_request(b, width, -1);
    if (!tip.empty()) gtk_widget_set_tooltip_text(b, tip.c_str());
    connectClick(b, std::move(cb));
    return b;
}

static std::string pyTitle(const std::string& s) {  // str.title()
    std::string o = s;
    bool prevLetter = false;
    for (auto& c : o) {
        bool letter = g_ascii_isalpha(c);
        if (letter) c = prevLetter ? g_ascii_tolower(c) : g_ascii_toupper(c);
        prevLetter = letter;
    }
    return o;
}

class PropsBuilder {
public:
    PropsBuilder(App* a, GtkWidget* grid, Json target, bool isPage) : a(a), grid(grid), target(target), isPage(isPage) {}
    App* a;
    GtkWidget* grid;
    Json target;
    bool isPage;
    int row = 1;

    void full(GtkWidget* w, int padTop = 0) {
        gtk_widget_set_margin_top(w, padTop);
        gtk_grid_attach(GTK_GRID(grid), w, 0, row++, 2, 1);
    }
    void prop(const model::Field& f);
    void setter(const Json& v, bool rebuild = false) { a->setProp(target, key, v, rebuild); }
    std::string key;

    void colorRow(GtkWidget* cell, const model::Field& f);
    void linkRow(GtkWidget* cell);
    void dateRow(GtkWidget* cell);
    void postDateRow(GtkWidget* cell);
    void blogPickRow(GtkWidget* cell);
    void cellsEditor(GtkWidget* cell);
    void picturesEditor(GtkWidget* cell);
    void piceditRow(GtkWidget* cell);
    void imageGrid(GtkWidget* cell, const std::vector<std::tuple<std::string, Image, std::string>>& items,
                   const std::string& current, int cols, int tw, int th, std::function<void(std::string)> onPick);
};

static GtkWidget* spin(int lo, int hi, double step, long long val, int chars) {
    GtkWidget* s = gtk_spin_button_new_with_range(lo, hi, step);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(s), 0);
    gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(s), FALSE);
    gtk_spin_button_set_update_policy(GTK_SPIN_BUTTON(s), GTK_UPDATE_ALWAYS);
    gtk_entry_set_width_chars(GTK_ENTRY(s), chars);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(s), (double)val);
    gtk_entry_set_text(GTK_ENTRY(s), std::to_string(val).c_str());
    return s;
}

static bool parseInt(const char* t, long long& v) {  // int() of what's typed
    std::string s = model::pyStrip(t ? t : "");
    if (s.empty()) return false;
    char* end = nullptr;
    errno = 0;
    long long r = strtoll(s.c_str(), &end, 10);
    if (*end || errno) return false;
    v = r;
    return true;
}

template <class F>
static void onChanged(GtkWidget* w, F fn) {
    auto* cb = new std::function<void()>(fn);
    g_signal_connect_data(w, "changed", WMCB(+[](GtkWidget*, gpointer d) { (*(std::function<void()>*)d)(); }), cb,
                          [](gpointer d, GClosure*) { delete (std::function<void()>*)d; }, (GConnectFlags)0);
}

void PropsBuilder::prop(const model::Field& f) {
    key = f.key;
    const std::string& kind = f.kind;
    GtkWidget* lbl = gtk_label_new((f.label + ":").c_str());
    gtk_label_set_xalign(GTK_LABEL(lbl), 1);
    gtk_widget_set_valign(lbl, GTK_ALIGN_START);
    gtk_widget_set_margin_start(lbl, 4);
    gtk_widget_set_margin_end(lbl, 4);
    gtk_widget_set_margin_top(lbl, 5);
    gtk_grid_attach(GTK_GRID(grid), lbl, 0, row, 1, 1);
    GtkWidget* cell = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(cell, TRUE);
    gtk_widget_set_margin_end(cell, 6);
    gtk_widget_set_margin_top(cell, 2);
    gtk_widget_set_margin_bottom(cell, 2);
    gtk_grid_attach(GTK_GRID(grid), cell, 1, row, 1, 1);
    row++;
    Json val = target.get(key);
    App* app = a;
    Json tgt = target;
    std::string k = key;
    auto set = [app, tgt, k](const Json& v, bool rebuild = false) { app->setProp(tgt, k, v, rebuild); };

    if (kind == "text") {
        GtkWidget* e = gtk_entry_new();
        gtk_entry_set_text(GTK_ENTRY(e), val.truthy() ? S(val).c_str() : "");
        gtk_box_pack_start(GTK_BOX(cell), e, FALSE, FALSE, 0);
        onChanged(e, [e, set] { set(Json(std::string(gtk_entry_get_text(GTK_ENTRY(e))))); });
        if ((k == "text" || k == "title") && !a->textWidget) a->textWidget = e;

    } else if (kind == "multiline") {
        auto* box = new RichBox(a, cell, target);
        GtkWidget* b = bevelButton("Write in a big window ↗", [app, tgt] { app->popOutText(tgt); },
                                   "Opens a big window for writing - handy for long text");
        gtk_widget_set_halign(b, GTK_ALIGN_START);
        gtk_widget_set_margin_top(b, 3);
        gtk_box_pack_start(GTK_BOX(cell), b, FALSE, FALSE, 0);
        GtkWidget* l = smallLabel("Highlight words, then press B / I / U / Link", "hint-small");
        gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
        gtk_box_pack_start(GTK_BOX(cell), l, FALSE, FALSE, 0);
        a->textWidget = box->view();

    } else if (kind == "int") {
        int lo = f.lo, hi = f.hi;
        GtkWidget* s = spin(lo, hi, 1, val.asInt(), 8);
        gtk_widget_set_halign(s, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(cell), s, FALSE, FALSE, 0);
        onChanged(s, [s, set, lo, hi, app] {
            long long v;
            if (app->loading || !parseInt(gtk_entry_get_text(GTK_ENTRY(s)), v)) return;
            if (v >= lo) set(Json(std::min<long long>(hi, v)));  // wait while a number is still being typed
        });
        if (k == "x" || k == "y" || k == "w" || k == "h") a->geom_[k] = s;

    } else if (kind == "pageheight") {
        int lo = f.lo, hi = f.hi;
        GtkWidget* top = hbox(3);
        GtkWidget* s = spin(lo, hi, 100, val.asInt(), 6);
        gtk_box_pack_start(GTK_BOX(top), s, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(top), gtk_label_new("pixels"), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(cell), top, FALSE, FALSE, 0);
        onChanged(s, [s, app, lo, hi] {
            long long v;
            if (app->loading || !parseInt(gtk_entry_get_text(GTK_ENTRY(s)), v)) return;
            Json pg = app->page();
            if (lo <= v && v <= hi && v != pg.i("height")) {
                app->pushUndo(idKey(pg, "page-height"));
                pg.set("height", v);
                app->markDirty();
                app->redraw();
            }
        });
        GtkWidget* btns = hbox(2);
        gtk_widget_set_margin_top(btns, 2);
        gtk_box_pack_start(GTK_BOX(btns), bevelButton("Longer", [app] { app->pageLonger(); }, "Add 500 pixels to the bottom of the page"), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(btns), bevelButton("Fit", [app] { app->pageFit(); }, "Make the page just long enough for what's on it"), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(cell), btns, FALSE, FALSE, 0);

    } else if (kind == "bool") {
        GtkWidget* c = gtk_check_button_new();
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(c), val.truthy());
        gtk_box_pack_start(GTK_BOX(cell), c, FALSE, FALSE, 0);
        g_signal_connect_data(c, "toggled", WMCB(+[](GtkToggleButton* t, gpointer d) {
                                  (*(std::function<void(bool)>*)d)(gtk_toggle_button_get_active(t));
                              }),
                              new std::function<void(bool)>([set](bool on) { set(Json(on)); }),
                              [](gpointer d, GClosure*) { delete (std::function<void(bool)>*)d; }, (GConnectFlags)0);

    } else if (kind == "choice" || kind == "font" || kind == "theme") {
        std::vector<std::string> values;
        std::string shown;
        if (kind == "font") {
            values = model::FONTS;
            if (isPage) values.erase(values.begin());
            shown = val.truthy() ? S(val) : "(theme default)";
        } else if (kind == "theme") {
            for (auto& t : model::themes()) values.push_back(t.name);
            shown = S(val);
        } else {
            values = f.choices;
            shown = val.isNull() ? "None" : S(val);
        }
        GtkWidget* cb = gtk_combo_box_text_new();
        bool found = false;
        for (auto& v : values) {
            gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(cb), v.c_str(), v.c_str());
            if (v == shown) found = true;
        }
        if (!found) gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(cb), shown.c_str(), shown.c_str());
        gtk_combo_box_set_active_id(GTK_COMBO_BOX(cb), shown.c_str());
        gtk_box_pack_start(GTK_BOX(cell), cb, FALSE, FALSE, 0);
        std::string kd = kind;
        onChanged(cb, [cb, set, kd, app] {
            gchar* t = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(cb));
            std::string v = t ? t : "";
            g_free(t);
            if (app->loading) return;
            if (kd == "font" && v == "(theme default)") v = "";
            if (kd == "theme") {
                idle(app, [v](App* a) { a->setTheme(v); });
                return;
            }
            set(Json(v));
        });

    } else if (kind == "color") {
        colorRow(cell, f);

    } else if (kind == "image" || kind == "audio") {
        GtkWidget* top = hbox(2);
        GtkWidget* name = gtk_label_new(val.truthy() ? baseName(S(val)).c_str() : "(none)");
        gtk_label_set_xalign(GTK_LABEL(name), 0);
        gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
        gtk_label_set_width_chars(GTK_LABEL(name), 7);
        addClass(name, "field");
        gtk_box_pack_start(GTK_BOX(top), name, TRUE, TRUE, 0);
        std::string kd = kind;
        gtk_box_pack_start(GTK_BOX(top), bevelButton("Browse...", [app, tgt, k, kd] { app->chooseFile(tgt, k, kd); }), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(top), bevelButton("x", [set] { set(Json(""), true); }, "Remove"), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(cell), top, FALSE, FALSE, 0);
        if (kind == "image" && !isPage && val.truthy()) {
            GtkWidget* b = bevelButton("Use picture's real size", [app] { app->naturalSize(); });
            gtk_widget_set_halign(b, GTK_ALIGN_START);
            gtk_widget_set_margin_top(b, 2);
            gtk_box_pack_start(GTK_BOX(cell), b, FALSE, FALSE, 0);
        }

    } else if (kind == "link") {
        linkRow(cell);

    } else if (kind == "pagelayout" || kind == "frames") {
        bool frames = kind == "frames";
        const auto& options = frames ? model::FRAME_MODES : model::PAGE_LAYOUTS;
        std::string cur = frames ? (!model::menuPage(a->project).isNull() ? gs(a->project, "frames", "off") : "off")
                                 : (val.truthy() ? S(val) : "none");
        GtkWidget* g = gtk_grid_new();
        gtk_grid_set_row_spacing(GTK_GRID(g), 2);
        gtk_grid_set_column_spacing(GTK_GRID(g), 2);
        int i = 0;
        for (auto& o : options) {
            std::string ok = o.key;
            GtkWidget* b = pictureChoice(art::layoutIcon(o.key, frames), o.label, o.key == cur, o.extra, 50,
                                         [app, ok, frames] { frames ? app->setFrames(ok) : app->setLayout(ok); });
            gtk_grid_attach(GTK_GRID(g), b, i % 3, i / 3, 1, 1);
            i++;
        }
        gtk_widget_set_halign(g, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(cell), g, FALSE, FALSE, 0);
        if (!frames && (cur == "left" || cur == "right" || cur == "top-left")) {
            GtkWidget* b = bevelButton("Nav Bar into sidebar", [app] { app->navbarToSidebar(); },
                                       "Put a Nav Bar down the sidebar (makes one if there isn't one)");
            gtk_widget_set_halign(b, GTK_ALIGN_START);
            gtk_widget_set_margin_top(b, 3);
            gtk_box_pack_start(GTK_BOX(cell), b, FALSE, FALSE, 0);
        }
        if (frames) {
            if (cur != "off") {
                GtkWidget* c = gtk_check_button_new_with_label("Frame borders");
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(c), a->project.get("frame_border", Json(true)).truthy());
                g_signal_connect(c, "toggled", WMCB(+[](GtkToggleButton* t, gpointer d) {
                                     App* ap = (App*)d;
                                     ap->pushUndo();
                                     ap->project.set("frame_border", (bool)gtk_toggle_button_get_active(t));
                                     ap->markDirty();
                                 }),
                                 a);
                gtk_box_pack_start(GTK_BOX(cell), c, FALSE, FALSE, 0);
                if (gs(a->page(), "role") != "menu") {
                    GtkWidget* b = bevelButton("Edit the Menu frame", [app] { app->goToMenuPage(); });
                    gtk_widget_set_halign(b, GTK_ALIGN_START);
                    gtk_box_pack_start(GTK_BOX(cell), b, FALSE, FALSE, 0);
                }
            }
            gtk_box_pack_start(GTK_BOX(cell), smallLabel("(for the whole site)"), FALSE, FALSE, 0);
        }

    } else if (kind == "sidepattern") {
        std::string sc = target.str("side_color", "#000080");
        std::vector<std::tuple<std::string, Image, std::string>> items;
        items.push_back({"none", Image(Mode::RGB, 40, 30, colorOr(sc, rgb(0, 0, 128))), "No pattern"});
        for (auto& bg : art::backgrounds()) {
            auto tile = art::background(bg.key);
            Image img(Mode::RGB, 40, 30, colorOr(sc, rgb(0, 0, 128)));
            if (tile)
                for (int x = 0; x < 40; x += tile->w)
                    for (int y = 0; y < 30; y += tile->h) img.paste(*tile, x, y);
            items.push_back({bg.key, img, bg.label});
        }
        imageGrid(cell, items, val.truthy() ? S(val) : "none", 4, 32, 24, [set](std::string kk) { set(Json(kk), true); });

    } else if (kind == "menusize") {
        std::string mode = gs(a->project, "frames", "left");
        bool topMode = mode == "top";
        std::string kk = topMode ? "height" : "width";
        int lo = topMode ? 30 : 60, hi = topMode ? 600 : 500;
        GtkWidget* top = hbox(3);
        GtkWidget* s = spin(lo, hi, 10, target.i(kk), 6);
        gtk_box_pack_start(GTK_BOX(top), s, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(top), gtk_label_new(topMode ? "pixels tall" : "pixels wide"), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(cell), top, FALSE, FALSE, 0);
        onChanged(s, [s, app, tgt, kk, lo, hi] {
            long long v;
            if (app->loading || !parseInt(gtk_entry_get_text(GTK_ENTRY(s)), v)) return;
            if (lo <= v && v <= hi) {
                app->pushUndo(idKey(tgt, "menu-size"));
                Json t = tgt;
                if (kk == "width")
                    t.set(kk, std::to_string(v));
                else
                    t.set(kk, v);
                app->markDirty();
                app->redraw();
            }
        });

    } else if (kind == "wa_shape" || kind == "wa_fill" || kind == "bullet") {
        struct It {
            std::string k;
            Image img;
            std::string lbl, tip;
        };
        std::vector<It> items;
        if (kind == "wa_shape") {
            for (auto& s : wordart::shapes()) items.push_back({s.key, wordart::shapeIcon(s.key), s.label, s.tip});
        } else if (kind == "wa_fill") {
            for (auto& fl : wordart::fills())
                items.push_back({fl.key, wordart::fillIcon(fl.key, gs(target, "color1"), gs(target, "color2")), fl.label, fl.label});
        } else {
            for (auto& b : art::bullets()) {
                Image img;
                if (b.key == "number") {
                    img = Image(Mode::RGBA, 24, 24, rgb(0, 0, 0, 0));
                    Draw(img).text(2, 4, "1.", art::font(15, "bold"), rgb(0, 0, 0));
                } else {
                    img = art::bulletFrames(b.key, 24).frames.at(0);
                }
                std::string short_ = b.key != "number" ? model::pySplit(b.label).back() : "1. 2.";
                items.push_back({b.key, img, short_, b.label});
            }
        }
        GtkWidget* g = gtk_grid_new();
        gtk_grid_set_row_spacing(GTK_GRID(g), 2);
        gtk_grid_set_column_spacing(GTK_GRID(g), 2);
        int i = 0;
        std::string cur = S(val);
        for (auto& it : items) {
            std::string kk = it.k;
            GtkWidget* b = pictureChoice(it.img, it.lbl, it.k == cur, it.tip, 56, [set, kk] { set(Json(kk), true); });
            gtk_grid_attach(GTK_GRID(g), b, i % 3, i / 3, 1, 1);
            i++;
        }
        gtk_widget_set_halign(g, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(cell), g, FALSE, FALSE, 0);

    } else if (kind == "lines") {
        GtkWidget* tv = gtk_text_view_new();
        gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(tv), GTK_WRAP_NONE);
        addClass(tv, "richsmall");
        GtkTextBuffer* buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv));
        std::string txt = val.truthy() ? S(val) : "";
        gtk_text_buffer_set_text(buf, txt.c_str(), (int)txt.size());
        GtkWidget* sw = gtk_scrolled_window_new(nullptr, nullptr);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(sw), GTK_SHADOW_IN);
        gtk_widget_set_size_request(sw, -1, 6 * 16 + 8);
        gtk_container_add(GTK_CONTAINER(sw), tv);
        gtk_box_pack_start(GTK_BOX(cell), sw, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(cell), smallLabel("One item on each line"), FALSE, FALSE, 0);
        auto commit = [buf, set] {
            GtkTextIter s, e;
            gtk_text_buffer_get_bounds(buf, &s, &e);
            char* raw = gtk_text_buffer_get_text(buf, &s, &e, TRUE);
            std::string t = raw;
            g_free(raw);
            set(Json(t));
        };
        auto* cb = new std::function<void()>(commit);
        g_signal_connect_data(buf, "changed", WMCB(+[](GtkTextBuffer*, gpointer d) { (*(std::function<void()>*)d)(); }), cb,
                              [](gpointer d, GClosure*) { delete (std::function<void()>*)d; }, (GConnectFlags)0);
        new SpellCheck(a, tv, commit);
        if (!a->textWidget) a->textWidget = tv;

    } else if (kind == "date") {
        dateRow(cell);
    } else if (kind == "postdate") {
        postDateRow(cell);
    } else if (kind == "blogpick") {
        blogPickRow(cell);
    } else if (kind == "blogposts") {
        auto ps = model::posts(a->project, target);
        GtkWidget* h = hbox(6);
        gtk_box_pack_start(GTK_BOX(h), gtk_label_new((std::to_string(ps.size()) + " post" + (ps.size() != 1 ? "s" : "")).c_str()), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(h), bevelButton("+ New Post", [app] { app->addPost(); }, "Write a new post for this blog"), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(cell), h, FALSE, FALSE, 0);
    } else if (kind == "cells") {
        cellsEditor(cell);
    } else if (kind == "pictures") {
        picturesEditor(cell);
    } else if (kind == "picedit") {
        piceditRow(cell);

    } else if (kind == "filter" || kind == "frame") {
        bool filt = kind == "filter";
        auto items = filt ? imagefx::filterPreviews(target) : imagefx::framePreviews(target);
        std::map<std::string, std::string> labels;
        if (filt)
            for (auto& x : imagefx::filters()) labels[x.key] = x.label;
        else
            for (auto& x : imagefx::frames()) labels[x.key] = x.label;
        std::string cur = val.truthy() ? S(val) : "none";
        GtkWidget* g = gtk_grid_new();
        gtk_grid_set_row_spacing(GTK_GRID(g), 2);
        gtk_grid_set_column_spacing(GTK_GRID(g), 2);
        int i = 0;
        for (auto& it : items) {
            std::string kk = it.key;
            GtkWidget* b = pictureChoice(it.img, labels[kk], kk == cur, it.tip, 56, [app, tgt, k, kk] { app->pickFx(tgt, k, kk); });
            gtk_grid_attach(GTK_GRID(g), b, i % 3, i / 3, 1, 1);
            i++;
        }
        gtk_widget_set_halign(g, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(cell), g, FALSE, FALSE, 0);
        if (filt && !target.get("src").truthy())
            gtk_box_pack_start(GTK_BOX(cell), smallLabel("(choose a picture first)"), FALSE, FALSE, 0);

    } else if (kind == "bgmode") {
        std::string cur = val.truthy() ? S(val) : "tile";
        GtkWidget* g = gtk_grid_new();
        gtk_grid_set_row_spacing(GTK_GRID(g), 2);
        gtk_grid_set_column_spacing(GTK_GRID(g), 2);
        int i = 0;
        for (auto& m : model::BG_MODES) {
            std::string mk = m.key;
            GtkWidget* b = pictureChoice(art::bgModeIcon(m.key), m.label, m.key == cur, model::BG_MODE_HINTS.at(m.key), 50,
                                         [app, tgt, mk] { app->setProp(tgt, "bg_mode", Json(mk), true); });
            gtk_grid_attach(GTK_GRID(g), b, i % 3, i / 3, 1, 1);
            i++;
        }
        gtk_widget_set_halign(g, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(cell), g, FALSE, FALSE, 0);
        std::string pat = target.has("bg_pattern") && !target.get("bg_pattern").isNull() ? S(target.get("bg_pattern")) : "";
        if (!(target.get("bg_image").truthy() || !(pat.empty() || pat == "none")))
            gtk_box_pack_start(GTK_BOX(cell), smallLabel("(choose a background picture first)"), FALSE, FALSE, 0);

    } else if (kind == "clipart" || kind == "badge" || kind == "background") {
        std::vector<std::tuple<std::string, Image, std::string>> items;
        int cols, tw, th;
        if (kind == "clipart") {
            for (auto& c : art::cliparts()) items.push_back({c.key, art::clipart(c.key).frames.at(0), c.label});
            cols = 3;
            tw = th = 40;
        } else if (kind == "badge") {
            for (auto& b : art::badges()) items.push_back({b.key, art::badgeImage(b.key), pyTitle(b.top) + " " + b.big});
            cols = 2;
            tw = 88;
            th = 31;
        } else {
            std::string bgc = target.get("bg_color", Json("#ffffff")).isString() ? S(target.get("bg_color", Json("#ffffff"))) : "#ffffff";
            for (auto& bg : art::backgrounds()) {
                auto tile = art::background(bg.key);
                Image img(Mode::RGB, 40, 30, colorOr(bgc, rgb(255, 255, 255)));
                if (tile)
                    for (int x = 0; x < 40; x += tile->w)
                        for (int y = 0; y < 30; y += tile->h) img.paste(*tile, x, y);
                items.push_back({bg.key, img, bg.label});
            }
            cols = 3;
            tw = 40;
            th = 30;
        }
        std::string kd = kind;
        imageGrid(cell, items, S(val), cols, tw, th, [app, tgt, k, kd](std::string v) { app->pickArt(tgt, k, kd, v); });
    }
}

void PropsBuilder::imageGrid(GtkWidget* cell, const std::vector<std::tuple<std::string, Image, std::string>>& items,
                             const std::string& current, int cols, int tw, int th, std::function<void(std::string)> onPick) {
    GtkWidget* g = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(g), 2);
    gtk_grid_set_column_spacing(GTK_GRID(g), 2);
    int i = 0;
    for (auto& [k, img, tip] : items) {
        Image im = img;
        im.thumbnail(tw, th);
        std::string kk = k;
        GtkWidget* b = pictureChoice(im, "", k == current, tip, -1, [onPick, kk] { onPick(kk); });
        gtk_grid_attach(GTK_GRID(g), b, i % cols, i / cols, 1, 1);
        i++;
    }
    gtk_widget_set_halign(g, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(cell), g, FALSE, FALSE, 0);
}

static bool validColor(const std::string& v) {
    GdkRGBA c;
    return gdk_rgba_parse(&c, v.c_str());
}

void PropsBuilder::colorRow(GtkWidget* cell, const model::Field& f) {
    Json pg = a->page();
    std::string fallback = key == "color" ? gs(pg, "text_color") : "";
    if (!isPage && key == "color" && gs(target, "type") == "heading") fallback = gs(pg, "heading_color");
    if (!isPage && key == "color" && (gs(target, "type") == "link" || gs(target, "type") == "email"))
        fallback = gs(pg, "link_color");
    Json val = target.get(key);
    std::string opts = f.opt;
    GtkWidget* top = hbox(2);
    GtkWidget* sw = gtk_drawing_area_new();
    gtk_widget_set_size_request(sw, 28, 22);
    gtk_widget_add_events(sw, GDK_BUTTON_PRESS_MASK);
    GtkWidget* e = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(e), 9);
    gtk_entry_set_text(GTK_ENTRY(e), val.truthy() ? S(val).c_str() : "");
    struct Ctx {
        GtkWidget *sw, *e;
        std::string fallback, opts;
    };
    auto* ctx = new Ctx{sw, e, fallback, opts};
    g_object_set_data_full(G_OBJECT(sw), "ctx", ctx, [](gpointer d) { delete (Ctx*)d; });
    g_signal_connect(sw, "draw", WMCB(+[](GtkWidget* w, cairo_t* cr, gpointer d) -> gboolean {
                         auto* c = (Ctx*)d;
                         std::string v = model::pyStrip(gtk_entry_get_text(GTK_ENTRY(c->e)));
                         std::string col = !v.empty() ? v : (c->opts == "theme" ? c->fallback : "");
                         int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
                         std::string text;
                         GdkRGBA rgba;
                         if (col.empty()) {
                             setRgb(cr, GRAY);
                             text = "none";
                         } else if (gdk_rgba_parse(&rgba, col.c_str())) {
                             gdk_cairo_set_source_rgba(cr, &rgba);
                         } else {
                             setRgb(cr, GRAY);
                             text = "?";
                         }
                         cairo_rectangle(cr, 0, 0, W, H);
                         cairo_fill(cr);
                         // sunken edge
                         setRgb(cr, DARK);
                         cairo_rectangle(cr, 0, 0, W, 1);
                         cairo_rectangle(cr, 0, 0, 1, H);
                         cairo_fill(cr);
                         setRgb(cr, WHITE);
                         cairo_rectangle(cr, 0, H - 1, W, 1);
                         cairo_rectangle(cr, W - 1, 0, 1, H);
                         cairo_fill(cr);
                         if (!text.empty()) {
                             PangoLayout* l = gtk_widget_create_pango_layout(w, text.c_str());
                             int tw, th;
                             pango_layout_get_pixel_size(l, &tw, &th);
                             setRgb(cr, "#000000");
                             cairo_move_to(cr, (W - tw) / 2.0, (H - th) / 2.0);
                             pango_cairo_show_layout(cr, l);
                             g_object_unref(l);
                         }
                         return TRUE;
                     }),
                     ctx);
    App* app = a;
    Json tgt = target;
    std::string k = key;
    onChanged(e, [e, sw, app, tgt, k] {
        std::string v = model::pyStrip(gtk_entry_get_text(GTK_ENTRY(e)));
        if (!v.empty() && !validColor(v)) return;
        gtk_widget_queue_draw(sw);
        app->setProp(tgt, k, Json(v));
    });
    auto pick = [e, app, fallback] {
        std::string cur = gtk_entry_get_text(GTK_ENTRY(e));
        if (cur.empty()) cur = !fallback.empty() ? fallback : "#ffffff";
        GtkWidget* d = gtk_color_chooser_dialog_new("Pick a colour", app->window());
        GdkRGBA c;
        if (gdk_rgba_parse(&c, cur.c_str())) gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(d), &c);
        gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(d), FALSE);
        if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK) {
            gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(d), &c);
            char hex[8];
            snprintf(hex, sizeof hex, "#%02x%02x%02x", (int)std::lround(c.red * 255), (int)std::lround(c.green * 255),
                     (int)std::lround(c.blue * 255));
            gtk_widget_destroy(d);
            gtk_entry_set_text(GTK_ENTRY(e), hex);
            return;
        }
        gtk_widget_destroy(d);
    };
    auto* pickFn = new std::function<void()>(pick);
    g_signal_connect_data(sw, "button-press-event", WMCB(+[](GtkWidget*, GdkEvent*, gpointer d) -> gboolean {
                              (*(std::function<void()>*)d)();
                              return TRUE;
                          }),
                          pickFn, [](gpointer d, GClosure*) { delete (std::function<void()>*)d; }, (GConnectFlags)0);
    gtk_box_pack_start(GTK_BOX(top), sw, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), e, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(top), bevelButton("Pick...", pick), FALSE, FALSE, 0);
    if (opts == "theme" || opts == "none")
        gtk_box_pack_start(GTK_BOX(top),
                           bevelButton("x", [e] { gtk_entry_set_text(GTK_ENTRY(e), ""); },
                                       opts == "theme" ? "Use theme colour" : "No colour (see-through)"),
                           FALSE, FALSE, 1);
    gtk_box_pack_start(GTK_BOX(cell), top, FALSE, FALSE, 0);
    // quick web-safe swatches
    GtkWidget* quick = hbox(0);
    gtk_widget_set_margin_top(quick, 2);
    for (const char* col : {"#000000", "#ffffff", "#ff0000", "#ffff00", "#00ff00", "#00ffff", "#0000ff", "#ff00ff",
                            "#ff8000", "#800080", "#008000", "#000080", "#808080", "#c0c0c0"}) {
        GtkWidget* q = gtk_drawing_area_new();
        gtk_widget_set_size_request(q, 14, 16);
        gtk_widget_add_events(q, GDK_BUTTON_PRESS_MASK);
        g_object_set_data(G_OBJECT(q), "col", (gpointer)col);
        g_signal_connect(q, "draw", WMCB(+[](GtkWidget* w, cairo_t* cr, gpointer) -> gboolean {
                             int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
                             setRgb(cr, (const char*)g_object_get_data(G_OBJECT(w), "col"));
                             cairo_paint(cr);
                             setRgb(cr, WHITE);
                             cairo_rectangle(cr, 0, 0, W, 1);
                             cairo_rectangle(cr, 0, 0, 1, H);
                             cairo_fill(cr);
                             setRgb(cr, DARK);
                             cairo_rectangle(cr, 0, H - 1, W, 1);
                             cairo_rectangle(cr, W - 1, 0, 1, H);
                             cairo_fill(cr);
                             return TRUE;
                         }),
                         nullptr);
        g_signal_connect(q, "button-press-event", WMCB(+[](GtkWidget* w, GdkEvent*, gpointer d) -> gboolean {
                             gtk_entry_set_text(GTK_ENTRY(d), (const char*)g_object_get_data(G_OBJECT(w), "col"));
                             return TRUE;
                         }),
                         e);
        gtk_box_pack_start(GTK_BOX(quick), q, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(cell), quick, FALSE, FALSE, 0);
}

void PropsBuilder::linkRow(GtkWidget* cell) {
    GtkWidget* cb = gtk_combo_box_text_new_with_entry();
    for (auto& c : a->linkChoices()) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(cb), c.c_str());
    GtkWidget* e = gtk_bin_get_child(GTK_BIN(cb));
    gtk_entry_set_text(GTK_ENTRY(e), a->linkToDisplay(S(target.get(key))).c_str());
    gtk_box_pack_start(GTK_BOX(cell), cb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cell), smallLabel("Pick a page, or type a web address", "hint-small"), FALSE, FALSE, 0);
    App* app = a;
    Json tgt = target;
    std::string k = key;
    onChanged(e, [e, app, tgt, k] { app->setProp(tgt, k, Json(app->linkFromDisplay(gtk_entry_get_text(GTK_ENTRY(e))))); });
}

void PropsBuilder::dateRow(GtkWidget* cell) {
    Json val = target.get(key);
    GtkWidget* top = hbox(4);
    GtkWidget* e = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(e), 11);
    gtk_entry_set_text(GTK_ENTRY(e), val.truthy() ? S(val).c_str() : "");
    gtk_box_pack_start(GTK_BOX(top), e, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), smallLabel("year-month-day"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cell), top, FALSE, FALSE, 0);
    GtkWidget* info = smallLabel("", "hint-small");
    gtk_box_pack_start(GTK_BOX(cell), info, FALSE, FALSE, 0);
    auto show = [e, info] {
        auto n = model::daysUntil(gtk_entry_get_text(GTK_ENTRY(e)));
        std::string t;
        if (!n)
            t = "Not a date yet - like 2026-12-25";
        else if (*n == 0)
            t = "That's today!";
        else {
            long m = std::labs(*n);
            t = std::to_string(m) + " day" + (m != 1 ? "s" : "") + " " + (*n > 0 ? "from today" : "ago");
        }
        gtk_label_set_text(GTK_LABEL(info), t.c_str());
    };
    show();
    App* app = a;
    Json tgt = target;
    std::string k = key;
    onChanged(e, [e, show, app, tgt, k] {
        show();
        std::string t = gtk_entry_get_text(GTK_ENTRY(e));
        if (model::daysUntil(t)) app->setProp(tgt, k, Json(model::pyStrip(t)));
    });
    GtkWidget* quick = hbox(2);
    gtk_widget_set_margin_top(quick, 2);
    model::Date today = model::today();
    struct Q {
        const char* label;
        int m, d;
        const char *after, *done;
    };
    for (Q q : {Q{"Christmas", 12, 25, "days until Christmas!", "Merry Christmas!!!"},
                Q{"Halloween", 10, 31, "days until Halloween!", "Happy Halloween!!!"},
                Q{"New Year", 1, 1, "days until the New Year!", "Happy New Year!!!"}}) {
        model::Date dt{today.y, q.m, q.d};
        if (dt < today) dt.y++;
        std::string iso = dt.iso();
        std::string after = q.after, done = q.done;
        gtk_box_pack_start(GTK_BOX(quick),
                           bevelButton(q.label,
                                       [app, tgt, iso, after, done] {
                                           Json t = tgt;
                                           app->pushUndo();
                                           t.set("date", iso);
                                           t.set("after", after);
                                           t.set("done", done);
                                           app->markDirty();
                                           app->redrawElement(t);
                                           idle(app, [](App* a2) { a2->showProps(); });
                                       },
                                       std::string("Count down to ") + q.label + " (sets the words too)"),
                           FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(cell), quick, FALSE, FALSE, 0);
}

void PropsBuilder::postDateRow(GtkWidget* cell) {
    Json val = target.get(key);
    GtkWidget* top = hbox(4);
    GtkWidget* e = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(e), 11);
    gtk_entry_set_text(GTK_ENTRY(e), val.truthy() ? S(val).c_str() : "");
    gtk_box_pack_start(GTK_BOX(top), e, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cell), top, FALSE, FALSE, 0);
    GtkWidget* info = smallLabel("", "hint-small");
    gtk_box_pack_start(GTK_BOX(cell), info, FALSE, FALSE, 0);
    auto dateOf = [](const std::string& t) { return model::postDate(Json::object({{"date", t}})); };
    auto show = [e, info, dateOf] {
        auto d = dateOf(gtk_entry_get_text(GTK_ENTRY(e)));
        gtk_label_set_text(GTK_LABEL(info), d ? model::formatDate(d).c_str() : "Not a date - like 2026-12-25 (year-month-day)");
    };
    show();
    App* app = a;
    Json tgt = target;
    std::string k = key;
    onChanged(e, [e, show, dateOf, app, tgt, k] {
        show();
        auto d = dateOf(gtk_entry_get_text(GTK_ENTRY(e)));
        if (d && Json(d->iso()) != tgt.get(k)) {
            auto old = model::postDate(tgt);
            app->setProp(tgt, k, Json(d->iso()));
            app->postDateChanged(tgt, old);
        }
    });
    gtk_box_pack_start(GTK_BOX(top), bevelButton("Today", [e] { gtk_entry_set_text(GTK_ENTRY(e), model::today().iso().c_str()); },
                                                 "Date the post today"),
                       FALSE, FALSE, 0);
}

void PropsBuilder::blogPickRow(GtkWidget* cell) {
    auto bl = model::blogs(a->project);
    App* app = a;
    if (bl.empty()) {
        gtk_box_pack_start(GTK_BOX(cell), smallLabel("You don't have a blog yet.", "hint"), FALSE, FALSE, 0);
        GtkWidget* b = bevelButton("Make a Blog...", [app] { app->addBlog(); });
        gtk_widget_set_halign(b, GTK_ALIGN_START);
        gtk_widget_set_margin_top(b, 2);
        gtk_box_pack_start(GTK_BOX(cell), b, FALSE, FALSE, 0);
        return;
    }
    Json val = target.get(key);
    Json cur = val.truthy() ? model::findPage(a->project, S(val)) : Json();
    bool in = false;
    for (auto& b : bl)
        if (b.same(cur)) in = true;
    if (!in) cur = bl[0];
    GtkWidget* cb = gtk_combo_box_text_new();
    int active = 0, i = 0;
    for (auto& b : bl) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(cb), gs(b, "title").c_str());
        if (b.same(cur)) active = i;
        i++;
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(cb), active);
    gtk_box_pack_start(GTK_BOX(cell), cb, FALSE, FALSE, 0);
    Json tgt = target;
    std::string k = key;
    bool page = isPage;
    onChanged(cb, [cb, bl, app, tgt, k, page] {
        int idx = gtk_combo_box_get_active(GTK_COMBO_BOX(cb));
        if (idx < 0 || app->loading) return;
        app->setProp(tgt, k, bl[idx].get("id"));
        if (page) app->refreshPages();
    });
}

void PropsBuilder::cellsEditor(GtkWidget* cell) {
    Json el = target;
    auto rows = model::tableRows(el);
    Json cells = Json::array();
    for (auto& r : rows) {
        Json jr = Json::array();
        for (auto& c : r) jr.push(Json(c));
        cells.push(jr);
    }
    el.set("cells", cells);
    int nc = (int)rows[0].size();
    GtkWidget* g = gtk_grid_new();
    int width = std::max(2, std::min(12, 23 / nc - 1));  // fits the panel with up to 8 columns
    App* app = a;
    bool header = el.get("header").truthy();
    for (size_t i = 0; i < rows.size(); i++) {
        for (int j = 0; j < nc; j++) {
            GtkWidget* e = gtk_entry_new();
            gtk_entry_set_width_chars(GTK_ENTRY(e), width);
            gtk_entry_set_text(GTK_ENTRY(e), rows[i][j].c_str());
            addClass(e, "cell");
            if (i == 0 && header) addClass(e, "headcell");
            gtk_widget_set_hexpand(e, TRUE);
            gtk_grid_attach(GTK_GRID(g), e, j, (int)i, 1, 1);
            int ii = (int)i;
            onChanged(e, [e, app, el, ii, j] {
                std::string v = gtk_entry_get_text(GTK_ENTRY(e));
                Json r = el.get("cells").at(ii);
                if (app->loading || S(r.at(j)) == v) return;
                app->pushUndo(idKey(el, "cell|" + std::to_string(ii) + "|" + std::to_string(j)));
                r.arr()[j] = Json(v);
                app->markDirty();
                app->redrawElement(el);
                if (ii == 0) app->updateLayerName(el);
            });
            if (i == 0 && j == 0 && !a->textWidget) a->textWidget = e;
        }
    }
    gtk_box_pack_start(GTK_BOX(cell), g, FALSE, FALSE, 0);
    GtkWidget* bar = hbox(2);
    gtk_widget_set_margin_top(bar, 3);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("+ Row", [app, el] { app->tableChange(el, 1, 0); }, "Add a row at the bottom"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("- Row", [app, el] { app->tableChange(el, -1, 0); }, "Remove the bottom row"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("+ Col", [app, el] { app->tableChange(el, 0, 1); }, "Add a column on the right"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("- Col", [app, el] { app->tableChange(el, 0, -1); }, "Remove the right-hand column"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cell), bar, FALSE, FALSE, 0);
}

void App::tableChange(Json el, int drows, int dcols) {
    auto rows = model::tableRows(el);
    int nr = (int)rows.size(), nc = (int)rows[0].size();
    if (!(1 <= nr + drows && nr + drows <= 40 && 1 <= nc + dcols && nc + dcols <= 8)) {
        gtk_widget_error_bell(win_);
        return;
    }
    pushUndo();
    long long h = el.i("h");
    if (drows > 0) {
        rows.push_back(std::vector<std::string>(nc));
        el.set("h", h + std::max<long long>(20, h / std::max(1, nr)));
    } else if (drows < 0) {
        rows.pop_back();
        el.set("h", std::max<long long>(20, h - h / std::max(1, nr)));
    }
    for (auto& r : rows) {
        if (dcols > 0) r.push_back("");
        else if (dcols < 0) r.pop_back();
    }
    Json cells = Json::array();
    for (auto& r : rows) {
        Json jr = Json::array();
        for (auto& c : r) jr.push(Json(c));
        cells.push(jr);
    }
    el.set("cells", cells);
    growPage(el);
    markDirty();
    redraw();
    idle(this, [](App* a) { a->showProps(); });
}

void PropsBuilder::picturesEditor(GtkWidget* cell) {
    Json el = target;
    Json pics = el.setdefault("pictures", Json::array());
    GtkWidget* lb = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(lb), GTK_SELECTION_SINGLE);
    for (auto& p : pics.arr()) {
        std::string path = S(p);
        std::string t = baseName(path) + (g_file_test(path.c_str(), G_FILE_TEST_IS_REGULAR) ? "" : "  (missing!)");
        GtkWidget* l = gtk_label_new(t.c_str());
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
        gtk_list_box_insert(GTK_LIST_BOX(lb), l, -1);
    }
    GtkWidget* sw = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(sw), GTK_SHADOW_IN);
    int n = std::min(8, std::max(3, (int)pics.size()));
    gtk_widget_set_size_request(sw, -1, n * 19 + 4);
    addClass(lb, "listbox");
    gtk_container_add(GTK_CONTAINER(sw), lb);
    gtk_box_pack_start(GTK_BOX(cell), sw, FALSE, FALSE, 0);
    a->galleryList_ = lb;
    App* app = a;
    auto chosen = [lb]() -> int {
        GtkListBoxRow* r = gtk_list_box_get_selected_row(GTK_LIST_BOX(lb));
        return r ? gtk_list_box_row_get_index(r) : -1;
    };
    auto move = [app, el, chosen](int d) {
        int i = chosen();
        Json ps = el.get("pictures");
        if (i < 0 || !(0 <= i + d && i + d < (int)ps.size())) return;
        app->pushUndo();
        std::swap(ps.arr()[i], ps.arr()[i + d]);
        app->markDirty();
        app->redrawElement(el);
        int to = i + d;
        idle(app, [to](App* a2) {
            a2->showProps();
            a2->selectGalleryRow(to);
        });
    };
    auto remove = [app, el, chosen] {
        int i = chosen();
        if (i < 0) return;
        app->pushUndo();
        el.get("pictures").eraseAt((size_t)i);
        app->fitGallery(el);
        app->markDirty();
        app->redraw();
        idle(app, [](App* a2) { a2->showProps(); });
    };
    GtkWidget* bar = hbox(2);
    gtk_widget_set_margin_top(bar, 3);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("Add...", [app, el] { app->addGalleryPictures(el); }, "Add pictures from your computer"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("Remove", remove, "Take the selected picture out"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("▲", [move] { move(-1); }, "Move earlier"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("▼", [move] { move(1); }, "Move later"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cell), bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cell), smallLabel("Clicking a thumbnail on your web page\nshows the full picture."), FALSE, FALSE, 0);
}

void App::selectGalleryRow(int i) {
    if (!galleryList_ || !GTK_IS_LIST_BOX(galleryList_)) return;
    GtkListBoxRow* r = gtk_list_box_get_row_at_index(GTK_LIST_BOX(galleryList_), i);
    if (r) gtk_list_box_select_row(GTK_LIST_BOX(galleryList_), r);
}

void PropsBuilder::piceditRow(GtkWidget* cell) {
    Json el = target;
    App* app = a;
    bool has = el.get("src").truthy();
    GtkWidget* top = hbox(2);
    GtkWidget* bot = hbox(2);
    gtk_widget_set_margin_top(bot, 2);
    struct B {
        GtkWidget* parent;
        const char* text;
        std::function<void()> cmd;
        const char* tip;
    };
    for (auto& b : std::vector<B>{
             {top, "Crop...", [app, el] { app->cropPicture(el); }, "Cut away the edges of the picture"},
             {top, "⟲", [app, el] { app->rotatePicture(el, -90); }, "Turn left"},
             {top, "⟳", [app, el] { app->rotatePicture(el, 90); }, "Turn right"},
             {top, "↔", [app, el] { app->flipPicture(el, "flip_h"); }, "Flip left-right (mirror)"},
             {top, "↕", [app, el] { app->flipPicture(el, "flip_v"); }, "Flip upside down"},
             {bot, "Undo edits", [app, el] { app->resetPicture(el); }, "Remove crop, turns, flips, filter and frame"}}) {
        GtkWidget* w = bevelButton(b.text, b.cmd, b.tip);
        gtk_widget_set_sensitive(w, has);
        gtk_box_pack_start(GTK_BOX(b.parent), w, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(cell), top, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cell), bot, FALSE, FALSE, 0);
}

// ------------------------------------------------------------------ the panel
void App::showProps() {
    loading = true;
    GtkWidget* old = propsBox_;
    propsBox_ = gtk_grid_new();
    gtk_widget_set_hexpand(propsBox_, TRUE);
    geom_.clear();
    galleryList_ = nullptr;
    textWidget = nullptr;
    if (old) gtk_widget_destroy(old);
    GtkWidget* holder = gtk_bin_get_child(GTK_BIN(props_));  // the viewport the scrolled window made last time
    if (holder)
        gtk_container_add(GTK_CONTAINER(holder), propsBox_);
    else
        gtk_container_add(GTK_CONTAINER(props_), propsBox_);
    GtkWidget* inner = propsBox_;
    Json el = selEl();
    auto group = selEls();
    if (group.size() > 1) {
        multiProps(inner, group);
    } else {
        Json target;
        model::Schema schema;
        auto intro = [&](const std::string& text) {
            GtkWidget* l = gtk_label_new(text.c_str());
            gtk_label_set_xalign(GTK_LABEL(l), 0);
            gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
            gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
            gtk_widget_set_size_request(l, 280, -1);
            gtk_style_context_add_class(gtk_widget_get_style_context(l), "hint");
            gtk_widget_set_margin_start(l, 4);
            gtk_widget_set_margin_top(l, 4);
            gtk_widget_set_margin_bottom(l, 2);
            gtk_grid_attach(GTK_GRID(inner), l, 0, 0, 2, 1);
        };
        if (!el.isNull()) {
            const model::ElementSpec* spec = model::spec(gs(el, "type"));
            gtk_label_set_text(GTK_LABEL(propsTitle_), (" Properties - " + (spec ? spec->label : gs(el, "type"))).c_str());
            intro(spec ? spec->hint : "");
            if (spec) schema = spec->schema;
            schema.insert(schema.end(), model::GEOMETRY_SCHEMA.begin(), model::GEOMETRY_SCHEMA.end());
            target = el;
        } else {
            gtk_label_set_text(GTK_LABEL(propsTitle_), " Page Settings");
            intro("Click an item on the page to change it.\nThese settings are for the whole page.");
            Json pg = page();
            schema = model::PAGE_SCHEMA;
            if (gs(pg, "role") == "menu")
                schema = model::MENU_PAGE_SCHEMA;
            else if (gs(pg, "role") == "blog")
                schema = model::BLOG_SCHEMA;
            else if (pg.get("blog").truthy())
                schema = model::POST_SCHEMA;
            target = pg;
        }
        PropsBuilder pb(this, inner, target, el.isNull());
        std::string type = el.isNull() ? "" : gs(el, "type");
        for (auto& f : schema) {
            const std::string& key = f.key;
            if (type == "wordart") {
                if ((key == "color1" || key == "color2") && gs(el, "fill") != "custom") continue;
                if (key == "outline_color" && !el.get("outline").truthy()) continue;
            }
            if (type == "countdown" && key == "style" && gs(el, "show") == "days + time") continue;
            if (type == "table") {
                if (key == "border_width" && gs(el, "border") != "3D") continue;
                if ((key == "header_bg" || key == "header_color") && !el.get("header").truthy()) continue;
            }
            if (type == "image") {
                if ((key == "frame_size" || key == "frame_color") && gs(el, "frame", "none") == "none") continue;
                if (key == "frame_color" && el.has("frame") && imagefx::frameWithoutColor(gs(el, "frame"))) continue;
            }
            if (el.isNull()) {
                Json pg = page();
                if (key == "height" && gs(pg, "role") == "menu" && gs(project, "frames") == "top") continue;
                std::string lay = gs(pg, "layout", "none");
                if (key.rfind("side_", 0) == 0 && lay == "none") continue;
                if (key == "side_size" && !(lay == "left" || lay == "right" || lay == "top-left")) continue;
                if (key == "top_size" && !(lay == "top" || lay == "top-left")) continue;
                if (key == "layout" || key == "frames") pb.full(separatorRow());
            }
            if (key == "x") pb.full(separatorRow());
            pb.prop(f);
        }
        if (!el.isNull()) {
            pb.full(separatorRow());
            GtkWidget* bar = hbox(1);
            gtk_widget_set_margin_start(bar, 4);
            gtk_box_pack_start(GTK_BOX(bar), bevelButton("Front", [this] { restack("front"); }), FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(bar), bevelButton("Back", [this] { restack("back"); }), FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(bar), bevelButton("Centre", [this] { centerSelected(); }), FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(bar), bevelButton("Copy", [this] { duplicate(); }), FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(bar), bevelButton("Delete", [this] { deleteSelected(); }), FALSE, FALSE, 0);
            pb.full(bar);
            GtkWidget* l = smallLabel("Line up with the page:", "hint");
            gtk_widget_set_margin_start(l, 4);
            pb.full(l, 6);
            GtkWidget* ab = alignButtons({"left", "hcenter", "right", "top", "vmiddle", "bottom"});
            gtk_widget_set_margin_start(ab, 4);
            gtk_widget_set_margin_bottom(ab, 6);
            gtk_widget_set_halign(ab, GTK_ALIGN_START);
            pb.full(ab);
        }
    }
    gtk_widget_show_all(props_);
    gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(props_)), 0);
    loading = false;
}

void App::multiProps(GtkWidget* inner, const std::vector<Json>& group) {
    gtk_label_set_text(GTK_LABEL(propsTitle_), (" Properties - " + std::to_string(group.size()) + " items").c_str());
    std::vector<std::pair<std::string, int>> kinds;
    for (auto& g : group) {
        const model::ElementSpec* sp = model::spec(gs(g, "type"));
        std::string label = sp ? sp->label : gs(g, "type");
        bool found = false;
        for (auto& kv : kinds)
            if (kv.first == label) {
                kv.second++;
                found = true;
            }
        if (!found) kinds.push_back({label, 1});
    }
    std::string what;
    for (auto& kv : kinds) what += (what.empty() ? "" : ", ") + std::to_string(kv.second) + " " + kv.first;
    int row = 0;
    GtkWidget* l = gtk_label_new(("Selected: " + what + ".\nShift+click to add or remove items. Drag any of them to move them all.").c_str());
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    gtk_widget_set_size_request(l, 270, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(l), "hint");
    gtk_widget_set_margin_start(l, 4);
    gtk_widget_set_margin_top(l, 4);
    gtk_widget_set_margin_bottom(l, 6);
    gtk_grid_attach(GTK_GRID(inner), l, 0, row++, 2, 1);
    std::vector<std::pair<std::string, std::vector<std::string>>> sections = {
        {"Line up", {"left", "hcenter", "right", "top", "vmiddle", "bottom"}},
        {"Spread out", {"dist_h", "dist_v", "center_page"}},
        {"Match size (to the blue-outlined one)", {"same_w", "same_h", "same_size"}}};
    for (auto& [title, ks] : sections) {
        GtkWidget* t = gtk_label_new((title + ":").c_str());
        gtk_label_set_xalign(GTK_LABEL(t), 0);
        gtk_style_context_add_class(gtk_widget_get_style_context(t), "bold");
        gtk_widget_set_margin_start(t, 4);
        gtk_grid_attach(GTK_GRID(inner), t, 0, row++, 2, 1);
        GtkWidget* f = alignButtons(ks);
        gtk_widget_set_halign(f, GTK_ALIGN_START);
        gtk_widget_set_margin_start(f, 4);
        gtk_widget_set_margin_bottom(f, 6);
        gtk_grid_attach(GTK_GRID(inner), f, 0, row++, 2, 1);
    }
    gtk_grid_attach(GTK_GRID(inner), separatorRow(), 0, row++, 2, 1);
    GtkWidget* bar = hbox(1);
    gtk_widget_set_margin_start(bar, 4);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("Front", [this] { restack("front"); }), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("Back", [this] { restack("back"); }), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("Copy", [this] { duplicate(); }), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("Delete", [this] { deleteSelected(); }), FALSE, FALSE, 0);
    gtk_grid_attach(GTK_GRID(inner), bar, 0, row++, 2, 1);
}

void App::syncGeometry(const Json& el) {
    if (geom_.empty() || !selEl().same(el)) return;
    loading = true;
    for (auto& [k, w] : geom_) {
        std::string v = std::to_string(el.i(k));
        if (v != gtk_entry_get_text(GTK_ENTRY(w))) {
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(w), (double)el.i(k));
            gtk_entry_set_text(GTK_ENTRY(w), v.c_str());
        }
    }
    loading = false;
}

void App::setProp(Json target, const std::string& key, const Json& value, bool rebuild) {
    if (loading || target.get(key) == value) return;
    pushUndo(idKey(target, key));
    bool isPage = target.same(page());
    if (isPage && key == "title") retitle(target, S(value));
    target.set(key, value);
    markDirty();
    if (isPage) {
        if (key == "bg_pattern" || key == "bg_image" || key == "bg_color") {
            target.set("theme", "(custom)");
            settingTheme_ = true;
            if (!gtk_combo_box_set_active_id(GTK_COMBO_BOX(themeCombo_), "(custom)"))
                gtk_entry_set_text(GTK_ENTRY(gtk_bin_get_child(GTK_BIN(themeCombo_))), "(custom)");
            settingTheme_ = false;
        }
        if (key == "title") refreshPages();
        redraw();
    } else {
        if (gs(target, "type") == "gallery" && (key == "columns" || key == "gap" || key == "w")) {
            fitGallery(target);
            redraw();
            return;
        }
        bool done = false;
        if (key == "x" || key == "y" || key == "w" || key == "h") {
            long long oldH = page().i("height");
            growPage(target);
            if (page().i("height") != oldH) {
                redraw();
                done = true;
            }
        }
        if (!done) {
            redrawElement(target);
            if (key == "text" || key == "label" || key == "name" || key == "art" || key == "preset" || key == "src" ||
                key == "title" || key == "items" || key == "after")
                updateLayerName(target);
        }
        if (done) return;
    }
    if (rebuild) idle(this, [](App* a) { a->showProps(); });
}

void App::chooseFile(Json target, const std::string& key, const std::string& kind) {
    std::string p;
    if (kind == "image")
        p = askOpen(window(), "Choose a picture", "Pictures",
                    {"*.png", "*.gif", "*.jpg", "*.jpeg", "*.bmp", "*.webp", "*.PNG", "*.GIF", "*.JPG", "*.JPEG"}, recentDir);
    else
        p = askOpen(window(), "Choose a music file", "Music",
                    {"*.mid", "*.midi", "*.mp3", "*.ogg", "*.wav", "*.MID", "*.MP3"}, recentDir);
    if (p.empty()) return;
    gchar* dir = g_path_get_dirname(p.c_str());
    recentDir = dir;
    g_free(dir);
    saveSettings();
    bool isPage = target.same(page());
    if (!isPage && kind == "image" && !target.get("src").truthy()) {
        // first picture: size the element to match the picture's shape
        int w, h;
        if (!imageSize(p, w, h)) {
            showError(window(), "Sorry, that file doesn't look like a picture.");
            return;
        }
        int maxw = (int)std::min<long long>(page().i("width"), 400);
        if (w > maxw) {
            h = (int)(h * (double)maxw / w);
            w = maxw;
        }
        pushUndo();
        target.set("w", std::max(8, w));
        target.set("h", std::max(8, h));
    }
    pushUndo();
    target.set(key, p);
    if (!isPage && kind == "image") {
        target.set("crop", Json::array({0, 0, 1, 1}));
        target.set("rotate", 0);
        target.set("flip_h", false);
        target.set("flip_v", false);
    }
    if (isPage) target.set("theme", "(custom)");
    markDirty();
    if (!isPage) growPage(target);
    redraw();
    idle(this, [](App* a) { a->showProps(); });
}

void App::fitGallery(Json el) {  // make the gallery exactly as tall as its rows of thumbnails
    if (el.get("pictures").truthy()) {
        el.set("h", model::galleryLayout(el).total);
        growPage(el);
    }
}

void App::addGalleryPictures(Json el, std::vector<std::string> paths) {
    if (paths.empty())
        paths = askOpenMany(window(), "Add pictures to the gallery", "Pictures",
                            {"*.png", "*.gif", "*.jpg", "*.jpeg", "*.bmp", "*.webp", "*.PNG", "*.GIF", "*.JPG", "*.JPEG"},
                            recentDir);
    if (paths.empty()) return;
    gchar* dir = g_path_get_dirname(paths[0].c_str());
    recentDir = dir;
    g_free(dir);
    saveSettings();
    pushUndo();
    Json pics = el.setdefault("pictures", Json::array());
    std::vector<std::string> have;
    for (auto& p : pics.arr()) have.push_back(S(p));
    for (auto& p : paths)
        if (std::find(have.begin(), have.end(), p) == have.end()) pics.push(Json(p));
    fitGallery(el);
    markDirty();
    redraw();
    idle(this, [](App* a) { a->showProps(); });
    hint("Gallery: " + std::to_string(pics.size()) + " pictures.");
}

// ------------------------------------------------------------------ picture editing
void App::pickFx(Json el, const std::string& key, const std::string& value) {
    if (el.get(key) == Json(value)) return;
    pushUndo();
    el.set(key, value);
    if (key == "frame" && value != "none") el.set("frame_color", imagefx::frameColor(value));
    markDirty();
    redrawElement(el);
    idle(this, [](App* a) { a->showProps(); });
    std::string label;
    if (key == "filter") {
        for (auto& f : imagefx::filters())
            if (f.key == value) label = f.label;
    } else {
        for (auto& f : imagefx::frames())
            if (f.key == value) label = f.label;
    }
    hint(std::string(key == "filter" ? "Filter" : "Frame") + ": " + label);
}

// After a crop or turn, change the picture's height (or width) to match its new shape.
void App::keepShape(Json el, const std::string& keep) {
    int sw, sh;
    if (!imagefx::sourceSize(el, sw, sh)) return;
    int l = 0, t = 0, r = 0, b = 0;
    if (gs(el, "frame", "none") != "none")
        imagefx::insets(gs(el, "frame", "none"), (int)el.i("frame_size", 10), (int)el.i("w"), (int)el.i("h"), l, t, r, b);
    if (keep == "w") {
        long long iw = el.i("w") - l - r;
        el.set("h", std::max<long long>(8, pyRound(iw * (double)sh / std::max(1, sw)) + t + b));
    } else {
        long long ih = el.i("h") - t - b;
        el.set("w", std::max<long long>(8, pyRound(ih * (double)sw / std::max(1, sh)) + l + r));
    }
}

void App::rotatePicture(Json el, int deg) {
    pushUndo();
    long long rot = el.get("rotate").truthy() ? el.i("rotate") : 0;
    el.set("rotate", ((rot + deg) % 360 + 360) % 360);
    double cx = el.i("x") + el.i("w") / 2.0, cy = el.i("y") + el.i("h") / 2.0;
    Json w = el.get("w"), h = el.get("h");
    el.set("w", h);
    el.set("h", w);
    el.set("x", (long long)(cx - el.i("w") / 2.0));
    el.set("y", (long long)(cy - el.i("h") / 2.0));
    keepShape(el);
    growPage(el);
    markDirty();
    redraw();
    idle(this, [](App* a) { a->showProps(); });
}

void App::flipPicture(Json el, const std::string& key) {
    pushUndo();
    el.set(key, !el.get(key).truthy());
    markDirty();
    redrawElement(el);
}

void App::resetPicture(Json el) {
    pushUndo();
    long long rot = el.get("rotate").truthy() ? el.i("rotate") : 0;
    bool turned = ((rot % 180) + 180) % 180 == 90;
    el.set("crop", Json::array({0, 0, 1, 1}));
    el.set("rotate", 0);
    el.set("flip_h", false);
    el.set("flip_v", false);
    el.set("filter", "none");
    el.set("frame", "none");
    if (turned) {
        Json w = el.get("w"), h = el.get("h");
        el.set("w", h);
        el.set("h", w);
    }
    keepShape(el);
    markDirty();
    redraw();
    idle(this, [](App* a) { a->showProps(); });
    hint("Picture is back to how it was.");
}

void App::cropPicture(Json el) {
    if (!el.get("src").truthy() || !g_file_test(gs(el, "src").c_str(), G_FILE_TEST_IS_REGULAR)) return;
    openCropDialog(this, el);
}

void App::pickArt(Json target, const std::string& key, const std::string& kind, const std::string& value) {
    if (kind == "background") {
        pushUndo();
        target.set("bg_pattern", value);
        target.set("bg_image", "");
        target.set("theme", "(custom)");
        markDirty();
        redraw();
        idle(this, [](App* a) { a->showProps(); });
        return;
    }
    pushUndo();
    if (kind == "clipart" && gs(target, "art") != value) {
        const art::ClipInfo* o = art::clipInfo(gs(target, "art"));
        const art::ClipInfo* n = art::clipInfo(value);
        if (o && n) {
            double scale = std::max(0.25, target.d("w") / o->w);
            target.set("w", (long long)(n->w * scale));
            target.set("h", (long long)(n->h * scale));
        }
    }
    target.set(key, value);
    markDirty();
    redrawElement(target);
    idle(this, [](App* a) { a->showProps(); });
}

// ------------------------------------------------------------------ links
std::vector<std::string> App::linkChoices() {
    std::vector<std::string> out = {"(nothing)"};
    for (auto& p : project.get("pages").arr()) out.push_back("Page: " + gs(p, "title"));
    out.push_back("http://");
    out.push_back("mailto:");
    return out;
}

std::string App::linkToDisplay(const std::string& v) {
    if (v.empty()) return "(nothing)";
    if (v.rfind("page:", 0) == 0) {
        for (auto& p : project.get("pages").arr())
            if (gs(p, "id") == v.substr(5)) return "Page: " + gs(p, "title");
        return "(nothing)";
    }
    return v;
}

std::string App::linkFromDisplay(const std::string& in) {
    std::string v = model::pyStrip(in);
    if (v == "(nothing)") return "";
    if (v.rfind("Page: ", 0) == 0)
        for (auto& p : project.get("pages").arr())
            if (gs(p, "title") == v.substr(6)) return "page:" + gs(p, "id");
    return v;
}

// Small dialog: a link target, "" to remove the link, or nothing if cancelled.
std::optional<std::string> App::askLink(const std::string& current, GtkWindow* parent) {
    if (!parent) parent = window();
    GtkWidget* win = gtk_dialog_new();
    gtk_window_set_title(GTK_WINDOW(win), "Make a Link");
    gtk_window_set_transient_for(GTK_WINDOW(win), parent);
    gtk_window_set_modal(GTK_WINDOW(win), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
    GtkWidget* area = gtk_dialog_get_content_area(GTK_DIALOG(win));
    gtk_box_pack_start(GTK_BOX(area), titleBar("Make a Link"), FALSE, FALSE, 0);
    GtkWidget* body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(body), 10);
    GtkWidget* l = gtk_label_new(
        "Link the highlighted words to a page, or type a web address\n(like http://www.example.com or mailto:me@example.com):");
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_box_pack_start(GTK_BOX(body), l, FALSE, FALSE, 0);
    GtkWidget* cb = gtk_combo_box_text_new_with_entry();
    auto choices = linkChoices();
    for (size_t i = 1; i < choices.size(); i++) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(cb), choices[i].c_str());
    GtkWidget* e = gtk_bin_get_child(GTK_BIN(cb));
    gtk_entry_set_width_chars(GTK_ENTRY(e), 44);
    gtk_entry_set_text(GTK_ENTRY(e), (!current.empty() ? linkToDisplay(current) : std::string("http://")).c_str());
    gtk_entry_set_activates_default(GTK_ENTRY(e), TRUE);
    gtk_box_pack_start(GTK_BOX(body), cb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(area), body, FALSE, FALSE, 0);
    GtkWidget* ok = gtk_dialog_add_button(GTK_DIALOG(win), "OK", 1);
    if (!current.empty()) gtk_dialog_add_button(GTK_DIALOG(win), "Remove Link", 2);
    gtk_dialog_add_button(GTK_DIALOG(win), "Cancel", GTK_RESPONSE_CANCEL);
    gtk_widget_set_can_default(ok, TRUE);
    gtk_widget_grab_default(ok);
    gtk_widget_show_all(win);
    gtk_widget_grab_focus(e);
    gtk_editable_select_region(GTK_EDITABLE(e), 0, -1);
    int r = gtk_dialog_run(GTK_DIALOG(win));
    std::optional<std::string> result;
    if (r == 1) {
        std::string v = linkFromDisplay(gtk_entry_get_text(GTK_ENTRY(e)));
        result = (v == "http://" || v == "https://" || v == "mailto:") ? "" : v;
    } else if (r == 2) {
        result = "";
    }
    gtk_widget_destroy(win);
    return result;
}

// ------------------------------------------------------------------ writing
void App::richChanged(const Json& target, RichBox* source) {
    for (RichBox* box : std::vector<RichBox*>(richBoxes.begin(), richBoxes.end()))
        if (box != source && box->target.same(target) && box->alive()) box->load();
    std::string t = gs(target, "type");
    if (source && source->big && (t == "text" || t == "box" || t == "window")) fitTextBox(target, true);
}

void App::popOutText(Json target) {
    auto it = popouts.find(gs(target, "id"));
    if (it != popouts.end()) {
        gtk_window_present(GTK_WINDOW(it->second.first));
        gtk_widget_grab_focus(it->second.second->view());
        return;
    }
    GtkWidget* win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), ("Write - " + layerName(target) + " - " + APP).c_str());
    gtk_window_set_default_size(GTK_WINDOW(win), 780, 580);
    gtk_widget_set_size_request(win, 420, 260);
    gtk_window_set_icon(GTK_WINDOW(win), gtk_window_get_icon(window()));
    GtkWidget* outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(win), outer);
    GtkWidget* body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_set_border_width(GTK_CONTAINER(body), 6);
    gtk_box_pack_start(GTK_BOX(outer), body, TRUE, TRUE, 0);
    GtkWidget* status = hbox(4);
    addClass(status, "statusbar");
    gtk_box_pack_start(GTK_BOX(outer), status, FALSE, FALSE, 0);
    GtkWidget* count = gtk_label_new("");
    gtk_widget_set_margin_start(count, 6);
    gtk_box_pack_start(GTK_BOX(status), count, FALSE, FALSE, 0);
    GtkWidget* tip = gtk_label_new("Goes straight onto your page.  Right-click a red word for spelling ideas.");
    addClass(tip, "hint");
    gtk_box_pack_start(GTK_BOX(status), tip, FALSE, FALSE, 10);
    auto* box = new RichBox(this, body, target, true);
    popouts[gs(target, "id")] = {win, box};
    box->onEdit = [box, count] {
        std::string t = box->plainText();
        int n = 0;
        bool in = false;
        for (const char* p = t.c_str(); *p; p = g_utf8_next_char(p)) {
            bool sp = g_unichar_isspace(g_utf8_get_char(p));
            if (!sp && !in) n++;
            in = !sp;
        }
        gtk_label_set_text(GTK_LABEL(count), (std::to_string(n) + " word" + (n != 1 ? "s" : "")).c_str());
    };
    box->onEdit();
    auto close = [this, box, win] {
        popouts.erase(gs(box->target, "id"));
        gtk_widget_destroy(win);
    };
    GtkWidget* cb = bevelButton("Close", close);
    gtk_box_pack_end(GTK_BOX(status), cb, FALSE, FALSE, 4);
    std::string t = gs(target, "type");
    if (t == "text" || t == "box" || t == "window")
        gtk_box_pack_end(GTK_BOX(status), bevelButton("Fit box to text", [this, box] {
                             std::string tt = gs(box->target, "type");
                             if (tt == "text" || tt == "box" || tt == "window") {
                                 fitTextBox(box->target);
                                 hint("The box on your page is now just tall enough for the text.");
                             }
                         }, "Make the box on your page exactly as tall as the writing"),
                         FALSE, FALSE, 0);
    auto* closeFn = new std::function<void()>(close);
    g_object_set_data_full(G_OBJECT(win), "close", closeFn, [](gpointer d) { delete (std::function<void()>*)d; });
    g_signal_connect(win, "delete-event", WMCB(+[](GtkWidget* w, GdkEvent*, gpointer) -> gboolean {
                         auto f = *(std::function<void()>*)g_object_get_data(G_OBJECT(w), "close");
                         f();
                         return TRUE;
                     }),
                     nullptr);
    g_signal_connect(win, "key-press-event", WMCB(+[](GtkWidget* w, GdkEventKey* e, gpointer d) -> gboolean {
                         if (e->keyval == GDK_KEY_Escape) {
                             auto f = *(std::function<void()>*)g_object_get_data(G_OBJECT(w), "close");
                             f();
                             return TRUE;
                         }
                         return ((App*)d)->onKey(e);
                     }),
                     this);
    gtk_widget_show_all(win);
    gtk_widget_grab_focus(box->view());
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(box->buffer(), &end);
    gtk_text_buffer_place_cursor(box->buffer(), &end);
    gtk_text_view_scroll_mark_onscreen(GTK_TEXT_VIEW(box->view()), gtk_text_buffer_get_insert(box->buffer()));
}

// After undo / open, point each pop-out at the element with its id, or close it.
void App::rebindPopouts() {
    std::map<std::string, Json> found;
    for (auto& p : project.get("pages").arr())
        for (auto& el : p.get("elements").arr()) found[gs(el, "id")] = el;
    for (auto it = popouts.begin(); it != popouts.end();) {
        auto f = found.find(it->first);
        if (f == found.end()) {
            GtkWidget* w = it->second.first;
            it = popouts.erase(it);
            gtk_widget_destroy(w);
        } else {
            RichBox* box = it->second.second;
            if (!f->second.same(box->target)) {
                box->target = f->second;
                box->load();
            }
            ++it;
        }
    }
}

// Set a text / box / window's height to fit its writing.
void App::fitTextBox(Json el, bool growOnly) {
    std::string t = gs(el, "type");
    long long w = el.i("w");
    cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 4, 4);
    cairo_t* cr = cairo_create(s);
    double need;
    if (t == "text") {
        int pad = el.get("bg").truthy() ? 4 : 0;
        need = drawRich(cr, el, 0, 0, w - pad * 2, el, "", gs(el, "align"), true) + pad * 2 + 4;
    } else if (t == "box") {
        long long bw = gs(el, "border") != "none" ? el.i("border_width") : 0;
        need = drawRich(cr, el, 0, 0, w - 2 * bw - 16, el, "", "left", true) + 2 * bw + 20;
    } else {
        need = drawRich(cr, el, 0, 0, w - 24, el, "", "left", true) + 50;
    }
    cairo_destroy(cr);
    cairo_surface_destroy(s);
    long long n = std::max<long long>(20, (long long)need);
    if (n == el.i("h") || (growOnly && n < el.i("h"))) return;
    if (!growOnly) pushUndo();
    long long delta = n - el.i("h"), bottom = el.i("y") + el.i("h");
    el.set("h", n);
    Json pg;
    for (auto& p : project.get("pages").arr())
        for (auto& e : p.get("elements").arr())
            if (e.same(el)) pg = p;
    if (!pg.isNull() && delta > 0) {  // like a word processor: whatever sits below moves down to make room
        for (auto& o : pg.get("elements").arr())
            if (!o.same(el) && o.i("y") >= bottom - 4 && o.i("x") < el.i("x") + el.i("w") && o.i("x") + o.i("w") > el.i("x"))
                o.set("y", o.i("y") + delta);
        long long low = LLONG_MIN;
        for (auto& e : pg.get("elements").arr()) low = std::max(low, e.i("y") + e.i("h"));
        if (low + 20 > pg.i("height")) pg.set("height", low + 40);
    }
    markDirty();
    if (pg.same(page())) {
        redraw();
        syncGeometry(el);
    }
}

}  // namespace wm::gui
