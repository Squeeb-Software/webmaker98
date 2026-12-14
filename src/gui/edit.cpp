// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Selection, undo, keyboard and the edit / arrange commands.
#include <gdk/gdkkeysyms.h>

#include <algorithm>
#include <cmath>

#include "gui/app.h"
#include "site/art.h"
#include "site/imagefx.h"
#include "site/model.h"

namespace wm::gui {

using model::gs;

Json App::page() const { return project.get("pages").at(pageIdx); }

// ------------------------------------------------------------------ selection
std::vector<Json> App::selEls() const {
    std::vector<std::string> ids;
    if (!sel_.empty()) ids.push_back(sel_);
    for (auto& i : extra_)
        if (i != sel_) ids.push_back(i);
    std::vector<Json> out;
    auto& els = page().get("elements").arr();
    for (auto& id : ids)
        for (auto& e : els)
            if (gs(e, "id") == id) {
                out.push_back(e);
                break;
            }
    return out;
}

Json App::selEl() const {
    if (sel_.empty()) return Json();
    for (auto& el : page().get("elements").arr())
        if (gs(el, "id") == sel_) return el;
    return Json();
}

void App::setSelection(std::vector<std::string> ids) {
    std::vector<std::string> uniq;
    for (auto& i : ids)
        if (std::find(uniq.begin(), uniq.end(), i) == uniq.end()) uniq.push_back(i);
    sel_ = uniq.empty() ? "" : uniq[0];
    extra_.assign(uniq.size() > 1 ? uniq.begin() + 1 : uniq.end(), uniq.end());
    drawSelection();
    showProps();
    if (uniq.size() > 1)
        hint(std::to_string(uniq.size()) +
             " items selected. Drag one to move them all, or use the Arrange menu to line them up.");
}

void App::toggleSel(const Json& el) {
    std::vector<std::string> ids;
    for (auto& x : selEls()) ids.push_back(gs(x, "id"));
    auto it = std::find(ids.begin(), ids.end(), gs(el, "id"));
    if (it != ids.end())
        ids.erase(it);
    else
        ids.push_back(gs(el, "id"));
    setSelection(ids);
}

void App::selectAll() {
    std::vector<std::string> ids;
    for (auto& e : page().get("elements").arr())
        if (!e.get("hidden").truthy() && !e.get("locked").truthy()) ids.push_back(gs(e, "id"));
    setSelection(ids);
}

void App::selectNone() {
    select("");
    drawSelection();
    showProps();
}

// ------------------------------------------------------------------ undo
App::Snap App::snapshot() const { return {project.dump(), pageIdx, sel_}; }

void App::pushUndo(const std::string& key) {
    double now = g_get_monotonic_time() / 1e6;
    if (!key.empty() && key == undoKey_ && now - undoTime_ < 1.5) {
        undoTime_ = now;
        return;
    }
    undoKey_ = key;
    undoTime_ = now;
    undo_.push_back(snapshot());
    while (undo_.size() > 200) undo_.pop_front();
    redo_.clear();
}

void App::restore(const Snap& s) {
    project = Json::parse(s.proj);
    pageIdx = std::min<int>(s.page, (int)project.get("pages").size() - 1);
    select(s.sel);
    undoKey_.clear();
    markDirty();
    refreshAll();
}

// ------------------------------------------------------------------ keys
bool App::typingFocus() const {
    GtkWidget* w = gtk_window_get_focus(GTK_WINDOW(win_));
    return w && (GTK_IS_ENTRY(w) || GTK_IS_TEXT_VIEW(w) || GTK_IS_SPIN_BUTTON(w) || GTK_IS_COMBO_BOX(w));
}

bool App::onKey(GdkEventKey* e) {
    guint k = gdk_keyval_to_lower(e->keyval);
    bool ctrl = e->state & GDK_CONTROL_MASK, shift = e->state & GDK_SHIFT_MASK;
    if (ctrl) {
        switch (k) {
            case GDK_KEY_n: newSite(); return true;
            case GDK_KEY_o: openSite(); return true;
            case GDK_KEY_s:
                if (shift)
                    saveAs();
                else
                    save();
                return true;
            case GDK_KEY_e: exportSite(); return true;
            case GDK_KEY_q: quitApp(); return true;
            case GDK_KEY_plus:
            case GDK_KEY_equal:
            case GDK_KEY_KP_Add: zoomStep(1); return true;
            case GDK_KEY_minus:
            case GDK_KEY_KP_Subtract: zoomStep(-1); return true;
            case GDK_KEY_0:
            case GDK_KEY_KP_0: setZoom(1.0); return true;
            default: break;
        }
    }
    if (e->keyval == GDK_KEY_F5) {
        preview();
        return true;
    }
    if (e->keyval == GDK_KEY_F1) {
        showHelp();
        return true;
    }
    if (typingFocus()) return false;  // let the text box have it
    if (ctrl) {
        switch (k) {
            case GDK_KEY_z:
                if (shift)
                    redo();
                else
                    undo();
                return true;
            case GDK_KEY_y: redo(); return true;
            case GDK_KEY_c: copy(); return true;
            case GDK_KEY_x: cut(); return true;
            case GDK_KEY_v: paste(); return true;
            case GDK_KEY_d: duplicate(); return true;
            case GDK_KEY_a: selectAll(); return true;
            default: return false;
        }
    }
    switch (e->keyval) {
        case GDK_KEY_Delete:
        case GDK_KEY_KP_Delete:
        case GDK_KEY_BackSpace: deleteSelected(); return true;
        case GDK_KEY_Escape: selectNone(); return true;
        case GDK_KEY_Page_Up:
        case GDK_KEY_KP_Page_Up: restack("front"); return true;
        case GDK_KEY_Page_Down:
        case GDK_KEY_KP_Page_Down: restack("back"); return true;
        case GDK_KEY_Left:
        case GDK_KEY_KP_Left: nudge(shift ? -GRID * 2 : -1, 0); return true;
        case GDK_KEY_Right:
        case GDK_KEY_KP_Right: nudge(shift ? GRID * 2 : 1, 0); return true;
        case GDK_KEY_Up:
        case GDK_KEY_KP_Up: nudge(0, shift ? -GRID * 2 : -1); return true;
        case GDK_KEY_Down:
        case GDK_KEY_KP_Down: nudge(0, shift ? GRID * 2 : 1); return true;
        default: return false;
    }
}

// ------------------------------------------------------------------ edit commands
void App::nudge(int dx, int dy) {
    std::vector<Json> group;
    for (auto& g : selEls())
        if (!g.get("locked").truthy()) group.push_back(g);
    if (group.empty()) return;
    std::string key = "nudge";
    for (auto& g : group) key += "|" + gs(g, "id");
    pushUndo(key);
    for (auto& g : group) {
        g.set("x", g.i("x") + dx);
        g.set("y", g.i("y") + dy);
        growPage(g);
        redrawElement(g);
    }
    markDirty();
    syncGeometry(group[0]);
}

static void removeEl(Json els, const Json& el) {
    long i = els.indexOf(el);
    if (i >= 0) els.eraseAt((size_t)i);
}

void App::deleteSelected() {
    auto group = selEls();
    if (group.empty()) return;
    pushUndo();
    for (auto& el : group) removeEl(page().get("elements"), el);
    select("");
    markDirty();
    redraw();
    showProps();
    hint("Deleted. (Ctrl+Z brings it back)");
}

static std::vector<Json> inPageOrder(const Json& page, std::vector<Json> group) {
    auto& els = page.get("elements").arr();
    std::stable_sort(group.begin(), group.end(), [&](const Json& a, const Json& b) {
        long ia = -1, ib = -1;
        for (size_t i = 0; i < els.size(); i++) {
            if (gs(els[i], "id") == gs(a, "id")) ia = (long)i;
            if (gs(els[i], "id") == gs(b, "id")) ib = (long)i;
        }
        return ia < ib;
    });
    return group;
}

void App::copy() {
    auto group = selEls();
    if (group.empty()) return;
    Json arr = Json::array();
    for (auto& g : inPageOrder(page(), group)) arr.push(g.deepcopy());
    clipboard = arr;
    hint("Copied. Paste with Ctrl+V - even on another page!");
}

void App::cut() {
    if (!selEl().isNull()) {
        copy();
        deleteSelected();
    }
}

void App::paste(std::optional<std::pair<double, double>> at) {
    if (!clipboard || clipboard->size() == 0) return;
    Json els = clipboard->deepcopy();
    for (auto& el : els.arr()) model::renew(el);
    long long bx0 = LLONG_MAX, by0 = LLONG_MAX, bx1 = LLONG_MIN, by1 = LLONG_MIN;
    for (auto& e : els.arr()) {
        bx0 = std::min(bx0, e.i("x"));
        by0 = std::min(by0, e.i("y"));
        bx1 = std::max(bx1, e.i("x") + e.i("w"));
        by1 = std::max(by1, e.i("y") + e.i("h"));
    }
    long long dx = 0, dy = 0;
    if (at) {
        dx = snapv(at->first - (bx1 - bx0) / 2.0) - bx0;
        dy = snapv(at->second - (by1 - by0) / 2.0) - by0;
    } else {
        Json first = els.at(0);
        for (auto& e : page().get("elements").arr())
            if (e.get("x") == first.get("x") && e.get("y") == first.get("y")) {
                dx = dy = GRID * 2;
                break;
            }
    }
    for (auto& el : els.arr()) {
        el.set("x", el.i("x") + dx);
        el.set("y", el.i("y") + dy);
    }
    clipboard = els.deepcopy();
    pushUndo();
    std::vector<std::string> ids;
    for (auto& el : els.arr()) {
        page().get("elements").push(el);
        growPage(el);
        ids.push_back(gs(el, "id"));
    }
    markDirty();
    redraw();
    setSelection(ids);
}

void App::duplicate() {
    auto group = selEls();
    if (group.empty()) return;
    pushUndo();
    std::vector<std::string> ids;
    for (auto& el : inPageOrder(page(), group)) {
        Json n = el.deepcopy();
        model::renew(n);
        n.set("x", n.i("x") + GRID * 2);
        n.set("y", n.i("y") + GRID * 2);
        page().get("elements").push(n);
        growPage(n);
        ids.push_back(gs(n, "id"));
    }
    markDirty();
    redraw();
    setSelection(ids);
}

void App::copyToPage(int idx) {
    auto group = selEls();
    if (group.empty()) return;
    pushUndo();
    Json target = project.get("pages").at(idx);
    for (auto& el : group) {
        Json n = el.deepcopy();
        model::renew(n);
        target.get("elements").push(n);
    }
    markDirty();
    hint("Copied to page '" + gs(target, "title") + "'.");
}

void App::restack(const std::string& where) {
    Json el = selEl();
    if (el.isNull()) return;
    Json els = page().get("elements");
    auto group = selEls();
    auto inGroup = [&](const Json& e) {
        for (auto& g : group)
            if (g.same(e)) return true;
        return false;
    };
    if (group.size() > 1 && (where == "front" || where == "back")) {
        pushUndo();
        std::vector<Json> keep, rest;
        for (auto& e : els.arr()) (inGroup(e) ? keep : rest).push_back(e);
        std::vector<Json> order = where == "front" ? rest : keep;
        auto& second = where == "front" ? keep : rest;
        order.insert(order.end(), second.begin(), second.end());
        els.arr() = order;
        markDirty();
        redraw();
        return;
    }
    long i = els.indexOf(el);
    pushUndo();
    els.eraseAt((size_t)i);
    long n = (long)els.size();
    if (where == "front")
        els.push(el);
    else if (where == "back")
        els.insert(0, el);
    else if (where == "up")
        els.insert((size_t)std::min(n, i + 1), el);
    else
        els.insert((size_t)std::max(0L, i - 1), el);
    markDirty();
    redraw();
}

void App::align(const std::string& kind) {
    std::vector<Json> group;
    for (auto& g : selEls())
        if (!g.get("locked").truthy()) group.push_back(g);
    if (group.empty()) {
        hint("Select some items first (Shift+click, or drag a box around them).");
        return;
    }
    Json first = selEls()[0];
    long long pw = page().i("width");
    auto bounds = [](const std::vector<Json>& g, long long& x0, long long& y0, long long& x1, long long& y1) {
        x0 = y0 = LLONG_MAX;
        x1 = y1 = LLONG_MIN;
        for (auto& e : g) {
            x0 = std::min(x0, e.i("x"));
            y0 = std::min(y0, e.i("y"));
            x1 = std::max(x1, e.i("x") + e.i("w"));
            y1 = std::max(y1, e.i("y") + e.i("h"));
        }
    };
    long long rx0, ry0, rx1, ry1;
    if (group.size() == 1 || kind == "center_page") {
        rx0 = ry0 = 0;
        rx1 = pw;
        ry1 = page().i("height");
    } else {
        bounds(group, rx0, ry0, rx1, ry1);
    }
    if ((kind == "dist_h" || kind == "dist_v") && group.size() < 3) {
        hint("Spacing needs 3 or more items selected.");
        return;
    }
    pushUndo();
    if (kind == "left") {
        for (auto& g : group) g.set("x", rx0);
    } else if (kind == "right") {
        for (auto& g : group) g.set("x", rx1 - g.i("w"));
    } else if (kind == "hcenter") {
        for (auto& g : group) g.set("x", (long long)std::nearbyint((rx0 + rx1 - g.i("w")) / 2.0));
    } else if (kind == "top") {
        for (auto& g : group) g.set("y", ry0);
    } else if (kind == "bottom") {
        for (auto& g : group) g.set("y", ry1 - g.i("h"));
    } else if (kind == "vmiddle") {
        for (auto& g : group) g.set("y", (long long)std::nearbyint((ry0 + ry1 - g.i("h")) / 2.0));
    } else if (kind == "center_page") {
        long long bx0, by0, bx1, by1;
        bounds(group, bx0, by0, bx1, by1);
        long long dx = (long long)std::nearbyint((pw - (bx1 - bx0)) / 2.0) - bx0;
        for (auto& g : group) g.set("x", g.i("x") + dx);
    } else if (kind == "dist_h" || kind == "dist_v") {
        std::string pos = kind == "dist_h" ? "x" : "y", size = kind == "dist_h" ? "w" : "h";
        double lo = kind == "dist_h" ? rx0 : ry0, hi = kind == "dist_h" ? rx1 : ry1;
        auto order = group;
        std::stable_sort(order.begin(), order.end(), [&](const Json& a, const Json& b) {
            return a.i(pos) + a.i(size) / 2.0 < b.i(pos) + b.i(size) / 2.0;
        });
        double sum = 0;
        for (auto& g : order) sum += g.i(size);
        double gap = (hi - lo - sum) / (order.size() - 1);
        double at = lo;
        for (auto& g : order) {
            g.set(pos, (long long)std::nearbyint(at));
            at += g.i(size) + gap;
        }
    } else if (kind == "same_w" || kind == "same_h" || kind == "same_size") {
        for (auto& g : group) {
            if (kind == "same_w" || kind == "same_size") g.set("w", first.get("w"));
            if (kind == "same_h" || kind == "same_size") g.set("h", first.get("h"));
        }
    }
    for (auto& g : group) growPage(g);
    markDirty();
    redraw();
    if (!selEl().isNull()) syncGeometry(selEl());
    std::string label;
    for (auto& t : art::alignTools())
        if (t.key == kind) label = t.label;
    hint(label + ": done." +
         (group.size() == 1 && kind != "center_page"
              ? "  (Lined up with the page; select more items to line them up with each other.)"
              : ""));
}

GtkWidget* App::arrangeMenu() {
    static const std::map<std::string, std::string> names = {
        {"left", "Align Left Edges"},     {"hcenter", "Align Centres"},       {"right", "Align Right Edges"},
        {"top", "Align Tops"},            {"vmiddle", "Align Middles"},       {"bottom", "Align Bottoms"},
        {"dist_h", "Space Evenly Across"}, {"dist_v", "Space Evenly Down"},   {"center_page", "Centre on Page"},
        {"same_w", "Same Width"},          {"same_h", "Same Height"},          {"same_size", "Same Size"}};
    GtkWidget* m = gtk_menu_new();
    int i = 0;
    for (auto& t : art::alignTools()) {
        if (i == 6 || i == 8 || i == 9) menuSeparator(m);
        std::string k = t.key;
        GtkWidget* item = gtk_menu_item_new();
        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GdkPixbuf* pb = toPixbuf(art::alignIcon(k));
        gtk_box_pack_start(GTK_BOX(box), gtk_image_new_from_pixbuf(pb), FALSE, FALSE, 0);
        g_object_unref(pb);
        gtk_box_pack_start(GTK_BOX(box), gtk_label_new(names.at(k).c_str()), FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(item), box);
        auto* cb = new std::function<void()>([this, k] { align(k); });
        g_signal_connect_data(item, "activate", WMCB(+[](GtkMenuItem*, gpointer d) { (*(std::function<void()>*)d)(); }),
                              cb, [](gpointer d, GClosure*) { delete (std::function<void()>*)d; }, (GConnectFlags)0);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), item);
        i++;
    }
    gtk_widget_show_all(m);
    return m;
}

GtkWidget* App::alignButtons(const std::vector<std::string>& kinds, int cols) {
    GtkWidget* grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 2);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 2);
    std::map<std::string, std::pair<std::string, std::string>> tips;
    for (auto& t : art::alignTools()) tips[t.key] = {t.label, t.tip};
    int i = 0;
    for (auto& k : kinds) {
        GtkWidget* b = gtk_button_new();
        gtk_style_context_add_class(gtk_widget_get_style_context(b), "bevel");
        GdkPixbuf* pb = toPixbuf(art::alignIcon(k));
        gtk_button_set_image(GTK_BUTTON(b), gtk_image_new_from_pixbuf(pb));
        g_object_unref(pb);
        gtk_widget_set_tooltip_text(b, (tips[k].first + ": " + tips[k].second).c_str());
        std::string kk = k;
        connectClick(b, [this, kk] { align(kk); });
        gtk_grid_attach(GTK_GRID(grid), b, i % cols, i / cols, 1, 1);
        i++;
    }
    return grid;
}

void App::centerSelected() {
    if (selEls().size() > 1) {
        align("center_page");
        return;
    }
    Json el = selEl();
    if (el.isNull()) return;
    pushUndo();
    long long v = page().i("width") - el.i("w");
    el.set("x", v >= 0 ? v / 2 : -((-v + 1) / 2));
    markDirty();
    redrawElement(el);
    syncGeometry(el);
}

void App::naturalSize() {
    Json el = selEl();
    if (el.isNull()) return;
    std::string t = gs(el, "type");
    int w = 0, h = 0;
    if (t == "clipart") {
        const art::ClipInfo* ci = art::clipInfo(gs(el, "art"));
        if (!ci) return;
        w = ci->w;
        h = ci->h;
    } else if (t == "badge") {
        w = 88;
        h = 31;
    } else {
        if (!imagefx::sourceSize(el, w, h)) return;  // after any crop or turn
        if (gs(el, "frame", "none") != "none") {
            int l, tp, r, b;
            imagefx::insets(gs(el, "frame"), (int)el.i("frame_size", 10), w, h, l, tp, r, b);
            w += l + r;
            h += tp + b;
        }
        long long mw = page().i("width");
        if (w > mw) {
            h = (int)(h * mw / (double)w);
            w = (int)mw;
        }
    }
    pushUndo();
    el.set("w", w);
    el.set("h", h);
    growPage(el);
    markDirty();
    redraw();
    syncGeometry(el);
}

}  // namespace wm::gui
