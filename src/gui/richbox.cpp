// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Spell checking text views, typing undo and the formatted-text box.
#include "gui/richbox.h"

#include <gdk/gdkkeysyms.h>

#include "gui/app.h"
#include "site/model.h"
#include "site/spell.h"

namespace wm::gui {

using model::gs;

static std::string idKey(const Json& j, const char* what) {
    char b[64];
    snprintf(b, sizeof b, "%p|%s", j.id(), what);
    return b;
}

// ------------------------------------------------------------------ typing undo
void TextUndo::reset(const State& s) {
    done_.clear();
    undone_.clear();
    cur_ = s;
    have_ = false;
}

void TextUndo::changed(const State& s, bool typing) {
    if (s.text == cur_.text && s.runs == cur_.runs) {
        cur_.cursor = s.cursor;
        return;
    }
    double now = g_get_monotonic_time() / 1e6;
    if (!(typing && have_ && now - last_ < 1.0)) done_.push_back(cur_);
    if (done_.size() > 500) done_.erase(done_.begin());
    cur_ = s;
    undone_.clear();
    last_ = now;
    have_ = typing;
}

bool TextUndo::undo(State& out) {
    if (done_.empty()) return false;
    undone_.push_back(cur_);
    cur_ = done_.back();
    done_.pop_back();
    out = cur_;
    have_ = false;
    return true;
}

bool TextUndo::redo(State& out) {
    if (undone_.empty()) return false;
    done_.push_back(cur_);
    cur_ = undone_.back();
    undone_.pop_back();
    out = cur_;
    have_ = false;
    return true;
}

// ------------------------------------------------------------------ spell check
static GtkTextTag* misspeltTag(GtkTextBuffer* buf) {
    GtkTextTagTable* table = gtk_text_buffer_get_tag_table(buf);
    GtkTextTag* t = gtk_text_tag_table_lookup(table, "misspelt");
    if (!t) {
        GdkRGBA red{1, 0, 0, 1};
        t = gtk_text_buffer_create_tag(buf, "misspelt", "underline", PANGO_UNDERLINE_ERROR, "underline-rgba", &red,
                                       nullptr);
    }
    return t;
}

SpellCheck::SpellCheck(App* app, GtkWidget* tv, std::function<void()> onChange)
    : app_(app), view_(tv), onChange_(std::move(onChange)) {
    GtkTextBuffer* buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv));
    misspeltTag(buf);
    g_signal_connect(buf, "changed", WMCB(+[](GtkTextBuffer*, gpointer d) { ((SpellCheck*)d)->schedule(); }), this);
    g_signal_connect(tv, "focus-out-event", WMCB(+[](GtkWidget*, GdkEvent*, gpointer d) -> gboolean {
                         ((SpellCheck*)d)->schedule(10);
                         return FALSE;
                     }),
                     this);
    g_signal_connect(tv, "button-press-event", WMCB(+[](GtkWidget*, GdkEventButton* e, gpointer d) -> gboolean {
                         if (e->button == 3 && e->type == GDK_BUTTON_PRESS) return ((SpellCheck*)d)->menu(e);
                         return FALSE;
                     }),
                     this);
    g_signal_connect(tv, "destroy", WMCB(+[](GtkWidget*, gpointer d) { delete (SpellCheck*)d; }), this);
    app_->spellBoxes.insert(this);
    schedule(30);
}

SpellCheck::~SpellCheck() {
    if (job_) g_source_remove(job_);
    app_->spellBoxes.erase(this);
    if (view_) {
        GtkTextBuffer* buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view_));
        g_signal_handlers_disconnect_by_data(buf, this);
    }
    view_ = nullptr;
}

void SpellCheck::schedule(int delay) {
    if (!view_) return;
    if (job_) g_source_remove(job_);
    job_ = g_timeout_add(delay, [](gpointer d) -> gboolean {
        auto* s = (SpellCheck*)d;
        s->job_ = 0;
        s->check();
        return G_SOURCE_REMOVE;
    }, this);
}

void SpellCheck::check() {
    if (!view_) return;
    GtkTextBuffer* buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view_));
    GtkTextIter a, b;
    gtk_text_buffer_get_bounds(buf, &a, &b);
    GtkTextTag* tag = misspeltTag(buf);
    gtk_text_buffer_remove_tag(buf, tag, &a, &b);
    spell::Speller* sp = app_->speller();
    if (!sp) return;
    char* raw = gtk_text_buffer_get_text(buf, &a, &b, TRUE);
    std::string text = raw;
    g_free(raw);
    auto found = spell::wordsIn(text);
    std::vector<std::string> words;
    for (auto& w : found) words.push_back(w.word);
    auto bad = sp->misspelled(words);
    if (bad.empty()) return;
    bool typing = gtk_widget_has_focus(view_);
    GtkTextIter ins;
    gtk_text_buffer_get_iter_at_mark(buf, &ins, gtk_text_buffer_get_insert(buf));
    long cur = gtk_text_iter_get_offset(&ins);
    for (auto& w : found) {
        if (bad.count(w.word) && !(typing && w.end == cur)) {  // leave the word being typed alone
            GtkTextIter s, e;
            gtk_text_buffer_get_iter_at_offset(buf, &s, (int)w.start);
            gtk_text_buffer_get_iter_at_offset(buf, &e, (int)w.end);
            gtk_text_buffer_apply_tag(buf, tag, &s, &e);
        }
    }
}

bool SpellCheck::menu(GdkEventButton* e) {
    GtkTextView* tv = GTK_TEXT_VIEW(view_);
    GtkTextBuffer* buf = gtk_text_view_get_buffer(tv);
    int bx, by;
    gtk_text_view_window_to_buffer_coords(tv, GTK_TEXT_WINDOW_WIDGET, (int)e->x, (int)e->y, &bx, &by);
    GtkTextIter at;
    gtk_text_view_get_iter_at_location(tv, &at, bx, by);
    GtkWidget* m = gtk_menu_new();
    spell::Speller* sp = app_->speller();
    GtkTextTag* tag = misspeltTag(buf);
    if (sp && gtk_text_iter_has_tag(&at, tag)) {
        GtkTextIter s = at, en = at;
        if (!gtk_text_iter_starts_tag(&s, tag)) gtk_text_iter_backward_to_tag_toggle(&s, tag);
        gtk_text_iter_forward_to_tag_toggle(&en, tag);
        char* raw = gtk_text_buffer_get_text(buf, &s, &en, TRUE);
        std::string word = raw;
        g_free(raw);
        int a = gtk_text_iter_get_offset(&s), b = gtk_text_iter_get_offset(&en);
        auto sugg = sp->suggest(word);
        for (auto& sg : sugg) {
            GtkWidget* item = menuItem(m, sg, [this, a, b, sg] { replace(a, b, sg); });
            GtkWidget* lbl = gtk_bin_get_child(GTK_BIN(item));
            if (GTK_IS_LABEL(lbl)) {
                char* mk = g_markup_printf_escaped("<b>%s</b>", sg.c_str());
                gtk_label_set_markup(GTK_LABEL(lbl), mk);
                g_free(mk);
            }
        }
        if (sugg.empty()) menuItem(m, "(no suggestions)", [] {}, false);
        menuSeparator(m);
        App* app = app_;
        menuItem(m, "Add \"" + word + "\" to Dictionary", [app, sp, word] {
            sp->add(word);
            app->recheckSpelling();
        });
        menuItem(m, "Ignore This Word", [app, sp, word] {
            sp->ignore(word);
            app->recheckSpelling();
        });
        menuSeparator(m);
    } else {
        gtk_text_buffer_place_cursor(buf, &at);
    }
    GtkWidget* v = view_;
    menuItem(m, "Cut", [v] { g_signal_emit_by_name(v, "cut-clipboard"); });
    menuItem(m, "Copy", [v] { g_signal_emit_by_name(v, "copy-clipboard"); });
    menuItem(m, "Paste", [v] { g_signal_emit_by_name(v, "paste-clipboard"); });
    menuSeparator(m);
    App* app = app_;
    checkItem(m, "Check Spelling", app->spellOn, [app](bool) { app->toggleSpell(); });
    gtk_widget_show_all(m);
    popupMenu(m, (GdkEvent*)e);
    return true;
}

void SpellCheck::replace(int a, int b, const std::string& word) {
    GtkTextBuffer* buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view_));
    GtkTextIter s, e;
    gtk_text_buffer_get_iter_at_offset(buf, &s, a);
    GSList* tags = gtk_text_iter_get_tags(&s);
    gtk_text_buffer_get_iter_at_offset(buf, &e, b);
    gtk_text_buffer_delete(buf, &s, &e);
    gtk_text_buffer_get_iter_at_offset(buf, &s, a);
    gtk_text_buffer_insert(buf, &s, word.c_str(), -1);
    GtkTextIter s2, e2;
    gtk_text_buffer_get_iter_at_offset(buf, &s2, a);
    gtk_text_buffer_get_iter_at_offset(buf, &e2, a + (int)g_utf8_strlen(word.c_str(), -1));
    GtkTextTag* mis = misspeltTag(buf);
    for (GSList* l = tags; l; l = l->next)
        if ((GtkTextTag*)l->data != mis) gtk_text_buffer_apply_tag(buf, (GtkTextTag*)l->data, &s2, &e2);
    g_slist_free(tags);
    if (onChange_) onChange_();
    schedule(10);
}

// ------------------------------------------------------------------ the formatted-text box
static GtkWidget* fmtButton(const char* markup, const char* tip, std::function<void()> cb) {
    GtkWidget* b = gtk_button_new();
    GtkWidget* l = gtk_label_new(nullptr);
    gtk_label_set_markup(GTK_LABEL(l), markup);
    gtk_container_add(GTK_CONTAINER(b), l);
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "bevel");
    gtk_widget_set_tooltip_text(b, tip);
    connectClick(b, std::move(cb));
    return b;
}

RichBox::RichBox(App* app, GtkWidget* parent, Json tgt, bool bigMode) : target(std::move(tgt)), big(bigMode), app_(app) {
    GtkWidget* bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    gtk_box_pack_start(GTK_BOX(parent), bar, FALSE, FALSE, 0);
    gtk_widget_set_margin_bottom(bar, 2);
    view_ = gtk_text_view_new();
    buf_ = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view_));
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view_), GTK_WRAP_WORD_CHAR);
    gtk_style_context_add_class(gtk_widget_get_style_context(view_), big ? "richbig" : "richsmall");
    if (big) {
        gtk_text_view_set_left_margin(GTK_TEXT_VIEW(view_), 8);
        gtk_text_view_set_right_margin(GTK_TEXT_VIEW(view_), 8);
        gtk_text_view_set_top_margin(GTK_TEXT_VIEW(view_), 6);
        gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(view_), 6);
        gtk_text_view_set_pixels_inside_wrap(GTK_TEXT_VIEW(view_), 2);
    } else {
        gtk_text_view_set_left_margin(GTK_TEXT_VIEW(view_), 2);
    }
    gtk_text_buffer_create_tag(buf_, "b", "weight", PANGO_WEIGHT_BOLD, nullptr);
    gtk_text_buffer_create_tag(buf_, "i", "style", PANGO_STYLE_ITALIC, nullptr);
    gtk_text_buffer_create_tag(buf_, "u", "underline", PANGO_UNDERLINE_SINGLE, nullptr);
    GtkWidget* sw = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(sw), GTK_SHADOW_IN);
    gtk_style_context_add_class(gtk_widget_get_style_context(sw), "sunken");
    gtk_container_add(GTK_CONTAINER(sw), view_);
    if (big) {
        gtk_box_pack_start(GTK_BOX(parent), sw, TRUE, TRUE, 0);
    } else {
        gtk_widget_set_size_request(sw, -1, 7 * 17 + 6);
        gtk_box_pack_start(GTK_BOX(parent), sw, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(bar), fmtButton("<span font_family='DejaVu Serif' weight='bold'>B</span>", "Bold (Ctrl+B)", [this] { toggle("b"); }), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), fmtButton("<span font_family='DejaVu Serif' style='italic'>I</span>", "Italic (Ctrl+I)", [this] { toggle("i"); }), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), fmtButton("<span font_family='DejaVu Serif' underline='single'>U</span>", "Underline (Ctrl+U)", [this] { toggle("u"); }), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("Link...", [this] { link(); }, "Make the highlighted words a link (Ctrl+K)"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("Plain", [this] { plain(); }, "Remove formatting from the highlighted words"), FALSE, FALSE, 0);
    if (big) {
        gtk_box_pack_start(GTK_BOX(bar), gtk_separator_new(GTK_ORIENTATION_VERTICAL), FALSE, FALSE, 6);
        gtk_box_pack_start(GTK_BOX(bar), bevelButton("Undo", [this] { undoRedo(false); }, "Undo typing (Ctrl+Z)"), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(bar), bevelButton("Redo", [this] { undoRedo(true); }, "Redo typing (Ctrl+Y)"), FALSE, FALSE, 0);
    }
    g_signal_connect(view_, "key-press-event", WMCB(+[](GtkWidget*, GdkEventKey* e, gpointer d) -> gboolean {
                         return ((RichBox*)d)->onKey(e);
                     }),
                     this);
    g_signal_connect(buf_, "changed", WMCB(+[](GtkTextBuffer*, gpointer d) {
                         auto* r = (RichBox*)d;
                         if (!r->quiet_) r->changed(true);
                     }),
                     this);
    g_signal_connect(view_, "destroy", WMCB(+[](GtkWidget*, gpointer d) { delete (RichBox*)d; }), this);
    load();
    spell_ = new SpellCheck(app, view_);
    app->richBoxes.insert(this);
}

RichBox::~RichBox() {
    app_->richBoxes.erase(this);
    if (buf_) g_signal_handlers_disconnect_by_data(buf_, this);
    view_ = nullptr;
}

bool RichBox::onKey(GdkEventKey* e) {
    if (!(e->state & GDK_CONTROL_MASK)) return false;
    bool shift = e->state & GDK_SHIFT_MASK;
    switch (gdk_keyval_to_lower(e->keyval)) {
        case GDK_KEY_b: toggle("b"); return true;
        case GDK_KEY_i: toggle("i"); return true;
        case GDK_KEY_u: toggle("u"); return true;
        case GDK_KEY_k: link(); return true;
        case GDK_KEY_z: undoRedo(shift); return true;
        case GDK_KEY_y: undoRedo(true); return true;
        default: return false;
    }
}

GtkTextTag* RichBox::linkTag(const std::string& url) {
    std::string u = url;
    for (size_t p; (p = u.find(' ')) != std::string::npos;) u.replace(p, 1, "%20");
    std::string name = "L:" + u;
    GtkTextTagTable* table = gtk_text_buffer_get_tag_table(buf_);
    GtkTextTag* t = gtk_text_tag_table_lookup(table, name.c_str());
    if (!t) t = gtk_text_buffer_create_tag(buf_, name.c_str(), "foreground", "#0000ee", "underline", PANGO_UNDERLINE_SINGLE, nullptr);
    return t;
}

std::string RichBox::plainText() const {
    GtkTextIter a, b;
    gtk_text_buffer_get_bounds(buf_, &a, &b);
    char* raw = gtk_text_buffer_get_text(buf_, &a, &b, TRUE);
    std::string s = raw;
    g_free(raw);
    return s;
}

// (Re)fill the box from the element, keeping the cursor and scroll position.
void RichBox::load() {
    quiet_ = true;
    GtkTextIter ins;
    gtk_text_buffer_get_iter_at_mark(buf_, &ins, gtk_text_buffer_get_insert(buf_));
    int cursor = gtk_text_iter_get_offset(&ins);
    GtkAdjustment* va = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view_));
    double top = va ? gtk_adjustment_get_value(va) : 0;
    gtk_text_buffer_set_text(buf_, "", 0);
    Json rr = model::richRuns(target);
    for (auto& run : rr.arr()) {
        std::string text = S(run.at(0));
        Json st = run.size() > 1 && run.at(1).isObject() ? run.at(1) : Json::object();
        GtkTextIter end;
        gtk_text_buffer_get_end_iter(buf_, &end);
        int startOff = gtk_text_iter_get_offset(&end);
        gtk_text_buffer_insert(buf_, &end, text.c_str(), (int)text.size());
        GtkTextIter s, e;
        gtk_text_buffer_get_iter_at_offset(buf_, &s, startOff);
        gtk_text_buffer_get_end_iter(buf_, &e);
        for (const char* k : {"b", "i", "u"})
            if (st.get(k).truthy()) gtk_text_buffer_apply_tag_by_name(buf_, k, &s, &e);
        if (st.get("link").truthy()) gtk_text_buffer_apply_tag(buf_, linkTag(S(st.get("link"))), &s, &e);
    }
    gtk_text_buffer_get_iter_at_offset(buf_, &ins, cursor);
    gtk_text_buffer_place_cursor(buf_, &ins);
    if (va) gtk_adjustment_set_value(va, top);
    quiet_ = false;
    undo_.reset(state());
    if (spell_) spell_->schedule(30);
    if (onEdit) onEdit();
}

Json RichBox::runs() const {
    Json out = Json::array();
    GtkTextIter it, end;
    gtk_text_buffer_get_start_iter(buf_, &it);
    gtk_text_buffer_get_end_iter(buf_, &end);
    while (gtk_text_iter_compare(&it, &end) < 0) {
        GtkTextIter next = it;
        gtk_text_iter_forward_to_tag_toggle(&next, nullptr);
        if (gtk_text_iter_compare(&next, &it) <= 0) next = end;
        char* raw = gtk_text_buffer_get_text(buf_, &it, &next, TRUE);
        std::string value = raw;
        g_free(raw);
        Json st = Json::object();
        GSList* tags = gtk_text_iter_get_tags(&it);
        bool b = false, i = false, u = false;
        std::string linkUrl;
        for (GSList* l = tags; l; l = l->next) {
            gchar* name = nullptr;
            g_object_get(l->data, "name", &name, nullptr);
            std::string n = name ? name : "";
            g_free(name);
            if (n == "b") b = true;
            else if (n == "i") i = true;
            else if (n == "u") u = true;
            else if (n.rfind("L:", 0) == 0) linkUrl = n.substr(2);
        }
        g_slist_free(tags);
        if (b) st.set("b", 1);
        if (i) st.set("i", 1);
        if (u) st.set("u", 1);
        if (!linkUrl.empty()) st.set("link", linkUrl);
        if (!value.empty()) {
            if (out.size() && out.at(out.size() - 1).at(1) == st) {
                Json last = out.at(out.size() - 1);
                last.arr()[0] = Json(S(last.at(0)) + value);
            } else {
                out.push(Json::array({Json(value), st}));
            }
        }
        it = next;
    }
    return out;
}

void RichBox::refresh() {}

void RichBox::changed(bool typing) {
    refresh();
    commit();
    undo_.changed(state(), typing);
    if (onEdit) onEdit();
}

void RichBox::commit() {
    if (app_->loading) return;
    std::string plain = plainText();
    Json r = runs();
    bool any = false;
    for (auto& run : r.arr())
        if (run.at(1).size()) any = true;
    Json rich = any ? r : Json::array();
    Json cur = target.get("rich");
    if (!cur.truthy()) cur = Json::array();
    if (target.get("text") == Json(plain) && cur == rich) return;
    app_->pushUndo(idKey(target, "rich"));
    target.set("text", plain);
    target.set("rich", rich);
    app_->markDirty();
    app_->redrawElement(target);
    app_->updateLayerName(target);
    app_->richChanged(target, this);
}

TextUndo::State RichBox::state() const {
    GtkTextIter ins;
    gtk_text_buffer_get_iter_at_mark(buf_, &ins, gtk_text_buffer_get_insert(buf_));
    return {plainText(), runs().dump(), gtk_text_iter_get_offset(&ins)};
}

void RichBox::apply(const TextUndo::State& s) {
    quiet_ = true;
    gtk_text_buffer_set_text(buf_, "", 0);
    Json rr = Json::parse(s.runs);
    for (auto& run : rr.arr()) {
        std::string text = S(run.at(0));
        Json st = run.at(1);
        GtkTextIter end;
        gtk_text_buffer_get_end_iter(buf_, &end);
        int startOff = gtk_text_iter_get_offset(&end);
        gtk_text_buffer_insert(buf_, &end, text.c_str(), (int)text.size());
        GtkTextIter a, e;
        gtk_text_buffer_get_iter_at_offset(buf_, &a, startOff);
        gtk_text_buffer_get_end_iter(buf_, &e);
        for (const char* k : {"b", "i", "u"})
            if (st.get(k).truthy()) gtk_text_buffer_apply_tag_by_name(buf_, k, &a, &e);
        if (st.get("link").truthy()) gtk_text_buffer_apply_tag(buf_, linkTag(S(st.get("link"))), &a, &e);
    }
    GtkTextIter ins;
    gtk_text_buffer_get_iter_at_offset(buf_, &ins, s.cursor);
    gtk_text_buffer_place_cursor(buf_, &ins);
    quiet_ = false;
    gtk_text_view_scroll_mark_onscreen(GTK_TEXT_VIEW(view_), gtk_text_buffer_get_insert(buf_));
}

void RichBox::undoRedo(bool redo) {
    TextUndo::State s;
    if (redo ? undo_.redo(s) : undo_.undo(s)) {
        apply(s);
        commit();
        if (spell_) spell_->schedule(30);
        if (onEdit) onEdit();
    }
}

bool RichBox::selection(GtkTextIter& s, GtkTextIter& e) {
    if (!gtk_text_buffer_get_selection_bounds(buf_, &s, &e)) {
        app_->hint("First highlight some words in the text box, then press B, I, U or Link.");
        return false;
    }
    return true;
}

void RichBox::toggle(const char* tag) {
    GtkTextIter s, e;
    if (!selection(s, e)) return;
    GtkTextTag* t = gtk_text_tag_table_lookup(gtk_text_buffer_get_tag_table(buf_), tag);
    bool has = true;
    for (GtkTextIter it = s; gtk_text_iter_compare(&it, &e) < 0; gtk_text_iter_forward_char(&it))
        if (!gtk_text_iter_has_tag(&it, t)) {
            has = false;
            break;
        }
    if (has)
        gtk_text_buffer_remove_tag(buf_, t, &s, &e);
    else
        gtk_text_buffer_apply_tag(buf_, t, &s, &e);
    changed();
}

static std::vector<GtkTextTag*> linkTags(GtkTextBuffer* buf) {
    std::vector<GtkTextTag*> out;
    gtk_text_tag_table_foreach(
        gtk_text_buffer_get_tag_table(buf),
        [](GtkTextTag* t, gpointer d) {
            gchar* name = nullptr;
            g_object_get(t, "name", &name, nullptr);
            if (name && g_str_has_prefix(name, "L:")) ((std::vector<GtkTextTag*>*)d)->push_back(t);
            g_free(name);
        },
        &out);
    return out;
}

void RichBox::link() {
    GtkTextIter s, e;
    if (!selection(s, e)) return;
    int a = gtk_text_iter_get_offset(&s), b = gtk_text_iter_get_offset(&e);
    std::string current;
    GSList* tags = gtk_text_iter_get_tags(&s);
    for (GSList* l = tags; l; l = l->next) {
        gchar* name = nullptr;
        g_object_get(l->data, "name", &name, nullptr);
        if (name && g_str_has_prefix(name, "L:")) current = name + 2;
        g_free(name);
    }
    g_slist_free(tags);
    auto res = app_->askLink(current, GTK_WINDOW(gtk_widget_get_toplevel(view_)));
    if (!res || !view_) return;
    gtk_text_buffer_get_iter_at_offset(buf_, &s, a);
    gtk_text_buffer_get_iter_at_offset(buf_, &e, b);
    for (auto* t : linkTags(buf_)) gtk_text_buffer_remove_tag(buf_, t, &s, &e);
    if (!res->empty()) gtk_text_buffer_apply_tag(buf_, linkTag(*res), &s, &e);
    changed();
}

void RichBox::plain() {
    GtkTextIter s, e;
    if (!selection(s, e)) return;
    for (const char* k : {"b", "i", "u"}) gtk_text_buffer_remove_tag_by_name(buf_, k, &s, &e);
    for (auto* t : linkTags(buf_)) gtk_text_buffer_remove_tag(buf_, t, &s, &e);
    changed();
}

}  // namespace wm::gui
