// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// The Layers panel: everything on the page, front first; show/hide, lock, rename and drag to restack.
#include <algorithm>
#include <cmath>

#include "gui/app.h"
#include "site/art.h"
#include "site/model.h"

namespace wm::gui {

using model::gs;

void App::buildLayers(GtkWidget* parent) {
    GtkWidget* f = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(f, -1, 250);
    gtk_box_pack_end(GTK_BOX(parent), f, FALSE, FALSE, 0);
    GtkWidget* t = titleBar("Layers  -  top of the list is in front");
    gtk_widget_set_margin_top(t, 4);
    gtk_box_pack_start(GTK_BOX(f), t, FALSE, FALSE, 0);
    layersScroll_ = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(layersScroll_), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(layersScroll_), GTK_SHADOW_IN);
    gtk_style_context_add_class(gtk_widget_get_style_context(layersScroll_), "white");
    gtk_widget_set_margin_start(layersScroll_, 2);
    gtk_widget_set_margin_end(layersScroll_, 2);
    layersBox_ = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(layersBox_), "white");
    gtk_container_add(GTK_CONTAINER(layersScroll_), layersBox_);
    gtk_box_pack_start(GTK_BOX(f), layersScroll_, TRUE, TRUE, 0);
    GtkWidget* bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 1);
    gtk_widget_set_margin_top(bar, 2);
    gtk_widget_set_margin_bottom(bar, 2);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("▲", [this] { restack("up"); }, "Bring forward"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("▼", [this] { restack("down"); }, "Send backward"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("Show/Hide", [this] { toggleLayer("hidden"); },
                                                 "Hidden items aren't drawn and are left out of the web site"),
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("Lock", [this] { toggleLayer("locked"); },
                                                 "Locked items can't be clicked or moved on the page"),
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("Rename", [this] { renameLayer(); }, "Give this layer a name"), FALSE,
                       FALSE, 0);
    gtk_box_pack_end(GTK_BOX(f), bar, FALSE, FALSE, 0);
}

std::string App::layerName(const Json& el) {
    if (el.get("name").truthy()) return S(el.get("name"));
    std::string type = gs(el, "type");
    const model::ElementSpec* sp = model::spec(type);
    std::string label = sp ? sp->label : type;
    std::string detail;
    if (type == "heading" || type == "text" || type == "link" || type == "marquee" || type == "blink" || type == "box" ||
        type == "construction" || type == "email" || type == "wordart") {
        detail = gs(el, "text", "");
    } else if (type == "clipart") {
        const art::ClipInfo* ci = art::clipInfo(gs(el, "art"));
        detail = ci ? ci->label : "";
    } else if (type == "image") {
        detail = baseName(gs(el, "src", ""));
        if (detail.empty()) detail = "(empty)";
    } else if (type == "badge") {
        std::string top, big;
        for (auto& b : art::badges())
            if (b.key == gs(el, "preset")) {
                top = b.top;
                big = b.big;
            }
        detail = top + " " + big;
        bool prev = false;
        for (auto& ch : detail) {  // str.title()
            bool letter = g_ascii_isalpha(ch);
            if (letter) ch = prev ? g_ascii_tolower(ch) : g_ascii_toupper(ch);
            prev = letter;
        }
    } else if (type == "window") {
        detail = gs(el, "title", "");
    } else if (type == "table") {
        auto rows = model::tableRows(el);
        for (size_t i = 0; i < rows[0].size(); i++) detail += (i ? " | " : "") + rows[0][i];
    } else if (type == "list") {
        auto items = model::listItems(el);
        detail = items.empty() ? "" : items[0];
    } else if (type == "countdown") {
        detail = gs(el, "after", "");
    } else if (type == "gallery") {
        size_t n = el.get("pictures").truthy() ? el.get("pictures").size() : 0;
        detail = std::to_string(n) + " picture" + (n != 1 ? "s" : "");
    } else if (type == "bloglist") {
        Json blog = el.get("blog").truthy() ? model::findPage(project, gs(el, "blog")) : Json();
        if (blog.isNull()) {
            auto bl = model::blogs(project);
            if (!bl.empty()) blog = bl[0];
        }
        detail = blog.isNull() ? "" : gs(blog, "title");
    }
    auto words = model::pySplit(detail);
    detail.clear();
    for (size_t i = 0; i < words.size(); i++) detail += (i ? " " : "") + words[i];
    if (g_utf8_strlen(detail.c_str(), -1) > 26) {
        gchar* cut = g_utf8_substring(detail.c_str(), 0, 25);
        detail = std::string(cut) + "…";
        g_free(cut);
    }
    return detail.empty() ? label : label + ": " + detail;
}

static GtkWidget* iconImage(const Image& img) {
    GdkPixbuf* pb = toPixbuf(img);
    GtkWidget* w = gtk_image_new_from_pixbuf(pb);
    g_object_unref(pb);
    return w;
}

struct LayerCtx {
    App* app;
    std::string id;
};

void App::refreshLayers() {
    if (!layersBox_) return;
    GList* kids = gtk_container_get_children(GTK_CONTAINER(layersBox_));
    for (GList* k = kids; k; k = k->next) gtk_widget_destroy(GTK_WIDGET(k->data));
    g_list_free(kids);
    layerRows_.clear();
    Json els = page().get("elements");
    if (els.size() == 0) {
        GtkWidget* l = gtk_label_new("Nothing on this page yet.");
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_widget_set_margin_start(l, 4);
        gtk_style_context_add_class(gtk_widget_get_style_context(l), "grey");
        gtk_box_pack_start(GTK_BOX(layersBox_), l, FALSE, FALSE, 0);
    }
    auto& arr = els.arr();
    for (auto it = arr.rbegin(); it != arr.rend(); ++it) {
        Json el = *it;
        std::string id = gs(el, "id");
        GtkWidget* row = gtk_event_box_new();
        gtk_style_context_add_class(gtk_widget_get_style_context(row), "layer");
        GtkWidget* h = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_container_add(GTK_CONTAINER(row), h);
        auto clickIcon = [&](const char* icon, const char* key) {
            GtkWidget* ev = gtk_event_box_new();
            gtk_event_box_set_visible_window(GTK_EVENT_BOX(ev), FALSE);
            gtk_container_add(GTK_CONTAINER(ev), iconImage(art::layerIcon(icon)));
            auto* ctx = new LayerCtx{this, id};
            g_object_set_data_full(G_OBJECT(ev), "key", g_strdup(key), g_free);
            g_signal_connect_data(ev, "button-press-event", WMCB(+[](GtkWidget* w, GdkEventButton* e, gpointer d) -> gboolean {
                                      if (e->button != 1 || e->type != GDK_BUTTON_PRESS) return TRUE;
                                      auto* c = (LayerCtx*)d;
                                      std::string k = (const char*)g_object_get_data(G_OBJECT(w), "key");
                                      App* a = c->app;
                                      std::string eid = c->id;
                                      // the row is rebuilt by it, so after this click is done
                                      g_idle_add(
                                          [](gpointer q) -> gboolean {
                                              auto* p = (std::tuple<App*, std::string, std::string>*)q;
                                              App* ap = std::get<0>(*p);
                                              for (auto& x : ap->page().get("elements").arr())
                                                  if (gs(x, "id") == std::get<1>(*p)) ap->toggleLayer(std::get<2>(*p), x);
                                              delete p;
                                              return G_SOURCE_REMOVE;
                                          },
                                          new std::tuple<App*, std::string, std::string>(a, eid, k));
                                      return TRUE;
                                  }),
                                  ctx, [](gpointer d, GClosure*) { delete (LayerCtx*)d; }, (GConnectFlags)0);
            return ev;
        };
        GtkWidget* eye = clickIcon(el.get("hidden").truthy() ? "eye_off" : "eye", "hidden");
        gtk_widget_set_margin_start(eye, 2);
        gtk_box_pack_start(GTK_BOX(h), eye, FALSE, FALSE, 0);
        GtkWidget* lock = clickIcon(el.get("locked").truthy() ? "lock" : "unlock", "locked");
        gtk_widget_set_margin_start(lock, 2);
        gtk_widget_set_margin_end(lock, 2);
        gtk_box_pack_start(GTK_BOX(h), lock, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(h), iconImage(art::toolIcon(gs(el, "type")).resize(16, 16, Filter::Bicubic)), FALSE, FALSE, 0);
        GtkWidget* name = gtk_label_new(layerName(el).c_str());
        gtk_label_set_xalign(GTK_LABEL(name), 0);
        gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
        gtk_widget_set_margin_start(name, 2);
        gtk_box_pack_start(GTK_BOX(h), name, TRUE, TRUE, 0);
        if (el.get("hidden").truthy()) gtk_style_context_add_class(gtk_widget_get_style_context(name), "grey");
        auto* ctx = new LayerCtx{this, id};
        g_signal_connect_data(row, "button-press-event", WMCB(+[](GtkWidget*, GdkEventButton* e, gpointer d) -> gboolean {
                                  auto* c = (LayerCtx*)d;
                                  if (e->button != 1) return FALSE;
                                  if (e->type == GDK_2BUTTON_PRESS) {
                                      c->app->layerDrag_.reset();
                                      Json found;
                                      for (auto& x : c->app->page().get("elements").arr())
                                          if (gs(x, "id") == c->id) found = x;
                                      if (!found.isNull()) c->app->renameLayer(found);
                                      return TRUE;
                                  }
                                  if (e->type == GDK_BUTTON_PRESS) c->app->layerPress(e, c->id);
                                  return TRUE;
                              }),
                              ctx, [](gpointer d, GClosure*) { delete (LayerCtx*)d; }, (GConnectFlags)0);
        g_signal_connect(row, "motion-notify-event", WMCB(+[](GtkWidget*, GdkEventMotion* e, gpointer d) -> gboolean {
                             ((App*)d)->layerMotion(e);
                             return TRUE;
                         }),
                         this);
        g_signal_connect(row, "button-release-event", WMCB(+[](GtkWidget*, GdkEventButton* e, gpointer d) -> gboolean {
                             if (e->button == 1) ((App*)d)->layerRelease();
                             return TRUE;
                         }),
                         this);
        gtk_widget_add_events(row, GDK_BUTTON_MOTION_MASK);
        gtk_box_pack_start(GTK_BOX(layersBox_), row, FALSE, FALSE, 0);
        layerRows_.push_back({id, row, name});
    }
    gtk_widget_show_all(layersBox_);
    highlightLayers();
}

void App::highlightLayers() {
    std::set<std::string> chosen(extra_.begin(), extra_.end());
    chosen.insert(sel_);
    for (auto& r : layerRows_) {
        bool sel = chosen.count(r.id) > 0;
        GtkStyleContext* sc = gtk_widget_get_style_context(r.row);
        if (sel)
            gtk_style_context_add_class(sc, "selected-layer");
        else
            gtk_style_context_remove_class(sc, "selected-layer");
    }
}

void App::updateLayerName(const Json& el) {
    for (auto& r : layerRows_)
        if (r.id == gs(el, "id")) gtk_label_set_text(GTK_LABEL(r.name), layerName(el).c_str());
}

void App::layerPress(GdkEventButton* e, const std::string& id) {
    Json el;
    for (auto& x : page().get("elements").arr())
        if (gs(x, "id") == id) el = x;
    if (el.isNull()) return;
    if (e->state & GDK_SHIFT_MASK) {  // Shift+click adds to / takes from the selection
        toggleSel(el);
        layerDrag_.reset();
        return;
    }
    select(id);
    drawSelection();
    showProps();
    layerDrag_ = LayerDrag{id, e->y_root, false, -1};
}

// Index (in list order, 0 = top) of the gap the pointer is nearest to.
int App::layerTarget(double yRoot) {
    for (size_t i = 0; i < layerRows_.size(); i++) {
        GdkWindow* w = gtk_widget_get_window(layerRows_[i].row);
        if (!w) continue;
        int ox, oy;
        gdk_window_get_origin(w, &ox, &oy);
        GtkAllocation a;
        gtk_widget_get_allocation(layerRows_[i].row, &a);
        if (!gtk_widget_get_has_window(layerRows_[i].row)) oy += a.y;
        double mid = oy + a.height / 2.0;
        if (yRoot < mid) return (int)i;
    }
    return (int)layerRows_.size();
}


void App::layerMotion(GdkEventMotion* e) {
    if (!layerDrag_) return;
    LayerDrag& d = *layerDrag_;
    if (!d.moved && std::fabs(e->y_root - d.y) < 4) return;
    d.moved = true;
    int i = layerTarget(e->y_root);
    d.target = i;
    if (layerRows_.empty()) return;
    for (size_t k = 0; k < layerRows_.size(); k++) {
        GtkStyleContext* sc = gtk_widget_get_style_context(layerRows_[k].row);
        gtk_style_context_remove_class(sc, "drop-above");
        gtk_style_context_remove_class(sc, "drop-below");
    }
    if (i < (int)layerRows_.size())
        gtk_style_context_add_class(gtk_widget_get_style_context(layerRows_[i].row), "drop-above");
    else
        gtk_style_context_add_class(gtk_widget_get_style_context(layerRows_.back().row), "drop-below");
    hint("Drop to move this layer here (top = in front).");
}

void App::layerRelease() {
    std::optional<LayerDrag> d = layerDrag_;
    layerDrag_.reset();
    for (auto& r : layerRows_) {
        GtkStyleContext* sc = gtk_widget_get_style_context(r.row);
        gtk_style_context_remove_class(sc, "drop-above");
        gtk_style_context_remove_class(sc, "drop-below");
    }
    if (!d || !d->moved || d->target < 0) return;
    std::vector<std::string> order;  // top first
    for (auto& r : layerRows_) order.push_back(r.id);
    int src = (int)(std::find(order.begin(), order.end(), d->id) - order.begin());
    int dst = d->target;
    if (src >= (int)order.size() || dst == src || dst == src + 1) return;
    order.erase(order.begin() + src);
    order.insert(order.begin() + (dst > src ? dst - 1 : dst), d->id);
    std::map<std::string, Json> byId;
    for (auto& el : page().get("elements").arr()) byId[gs(el, "id")] = el;
    pushUndo();
    std::vector<Json> now;
    for (auto it = order.rbegin(); it != order.rend(); ++it) now.push_back(byId[*it]);
    page().get("elements").arr() = now;
    markDirty();
    redraw();
    hint("Layer moved.");
}

void App::toggleLayer(const std::string& key, Json el) {
    if (el.isNull()) el = selEl();
    if (el.isNull()) {
        hint("Pick a layer first.");
        return;
    }
    pushUndo();
    el.set(key, !el.get(key).truthy());
    markDirty();
    redraw();
    if (key == "hidden")
        hint(el.get(key).truthy() ? "Hidden - it won't appear on the page or in your web site." : "Shown again.");
    else
        hint(el.get(key).truthy() ? "Locked - it can't be clicked or moved on the page (select it here in Layers)."
                                  : "Unlocked.");
}

void App::renameLayer(Json el) {
    if (el.isNull()) el = selEl();
    if (el.isNull()) return;
    auto name = askString(window(), "Name for this layer (leave empty for automatic):", gs(el, "name", ""));
    if (!name) return;
    pushUndo();
    el.set("name", model::pyStrip(*name));
    markDirty();
    updateLayerName(el);
}

}  // namespace wm::gui
