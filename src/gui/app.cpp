// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// The editor window: settings, the Win98 look, menus, toolbar, panels and status bar.
#include "gui/app.h"

#include <glib/gstdio.h>

#include "gui/richbox.h"
#include "site/art.h"
#include "site/model.h"

namespace wm::gui {

using model::gs;

static const char* CSS = R"(
* { font-family: "DejaVu Sans"; font-size: 9pt; }
window, dialog, .background, notebook, notebook > stack, scrolledwindow, viewport, menubar, menu, grid, box {
  background-color: #c0c0c0; color: #000000;
}
menubar { padding: 0; border: none; box-shadow: none; }
menubar > menuitem { padding: 2px 8px; }
menu, .menu, .context-menu { border: 2px solid; border-color: #ffffff #404040 #404040 #ffffff; padding: 1px; }
menu menuitem { padding: 3px 18px 3px 10px; }
menu menuitem:hover, menubar > menuitem:hover { background-color: #000080; color: #ffffff; }
menu menuitem:hover label, menubar > menuitem:hover label { color: #ffffff; }
menu menuitem:disabled label { color: #808080; }
.accel { color: #404040; }
menu menuitem:hover .accel { color: #ffffff; }

button, button.bevel, .choice {
  background-image: none; background-color: #c0c0c0; color: #000000; border-radius: 0; box-shadow: none;
  border-style: solid; border-width: 2px; border-color: #ffffff #404040 #404040 #ffffff;
  padding: 1px 6px; min-height: 0; min-width: 0; text-shadow: none; -gtk-icon-shadow: none; outline-width: 0;
}
button:hover, .choice:hover { background-color: #d4d0c8; }
button:active, button:checked, .choice.on { border-color: #404040 #ffffff #ffffff #404040; }
button:disabled label { color: #808080; }
.choice { padding: 1px; }
.choice.on, .choice.on:hover { background-color: #000080; }
.choice.on label { color: #ffffff; }

.tile { background-color: #c0c0c0; border-style: solid; border-width: 2px; border-color: #ffffff #404040 #404040 #ffffff; }
.tile:hover { background-color: #d4d0c8; }
.tile.pressed { border-color: #404040 #ffffff #ffffff #404040; }
.webtile { background-color: #ffffff; border-style: solid; border-width: 2px; border-color: #ffffff #404040 #404040 #ffffff; }
.ghost { background-color: #ffffe1; border: 1px solid #000000; padding: 2px 4px; }
.tiny { font-size: 8pt; }
.small { font-size: 8pt; color: #606060; }
.hint-small { font-size: 8pt; color: #404040; }
.hint { color: #404040; }
.dim { color: #606060; }
.grey { color: #808080; }
.bold { font-weight: bold; }
.navybar, .navybar box { background-color: #000080; }
.navyhead { background-color: #000080; color: #ffffff; font-weight: bold; padding: 1px 0; }
.weblink { color: #0000ee; font-size: 8pt; text-decoration-line: underline; }

entry, spinbutton, spinbutton entry, textview, textview text, .field, list, .listbox, treeview, treeview.view {
  background-color: #ffffff; color: #000000;
}
entry, spinbutton, .field {
  border-radius: 0; border-style: solid; border-width: 2px; border-color: #808080 #ffffff #ffffff #808080;
  box-shadow: none; min-height: 0; padding: 1px 3px; background-image: none;
}
spinbutton entry { border: none; padding: 1px 2px; }
spinbutton button { padding: 0 2px; border-width: 1px; }
.field { padding: 2px 3px; }
entry.cell { font-size: 8pt; border-width: 1px; padding: 0 2px; }
entry.headcell { background-color: #ffffcc; font-weight: bold; }
combobox button { padding: 1px 4px; }
combobox box, combobox entry { background-color: #ffffff; }
scrolledwindow.frame, scrolledwindow { border-radius: 0; }
frame > border, scrolledwindow > undershoot { border-radius: 0; }
textview text selection, entry selection, treeview:selected, list row:selected, .listbox row:selected {
  background-color: #000080; color: #ffffff;
}
textview.richsmall { font-size: 10pt; }
textview.richbig { font-size: 12pt; }
textview.helptext, textview.helptext text { background-color: #ffffe1; font-size: 10pt; }
.white, .white box { background-color: #ffffff; }
.layer, .layer box { background-color: #ffffff; }
.layer.selected-layer, .layer.selected-layer box { background-color: #000080; }
.layer.selected-layer label { color: #ffffff; }
.layer.drop-above { border-top: 2px solid #ff0000; }
.layer.drop-below { border-bottom: 2px solid #ff0000; }
notebook > header { background-color: #c0c0c0; border: none; }
notebook > header tab { background-color: #b0b0b0; padding: 3px 5px; border-radius: 0; border: 1px solid #808080; min-height: 0; }
notebook > header tab:checked { background-color: #c0c0c0; border-bottom-color: #c0c0c0; }
notebook > header tab label { color: #000000; }
.statusbar label.sunken, label.sunken {
  border-style: solid; border-width: 1px; border-color: #808080 #ffffff #ffffff #808080; padding: 2px 3px;
}
.zoomlabel { background-color: #ffffff; border-style: solid; border-width: 1px; border-color: #808080 #ffffff #ffffff #808080; padding: 1px 4px; }
.toolbar { border-style: solid; border-width: 1px; border-color: #ffffff #808080 #808080 #ffffff; padding: 2px; }
.groove { border-style: solid; border-width: 2px; border-color: #808080 #ffffff #ffffff #808080; }
.sunkenframe { border-style: solid; border-width: 2px; border-color: #808080 #ffffff #ffffff #808080; }
tooltip, tooltip.background { background-color: #ffffe1; border: 1px solid #000000; border-radius: 0; }
tooltip label { color: #000000; }
)";

void App::buildCss() {
    GtkCssProvider* p = gtk_css_provider_new();
    gtk_css_provider_load_from_data(p, CSS, -1, nullptr);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(p),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(p);
    GtkSettings* s = gtk_settings_get_default();
    g_object_set(s, "gtk-application-prefer-dark-theme", FALSE, nullptr);
}

App::App(const std::string& openPathArg) {
    project = model::newProject();
    recentDir = g_get_home_dir();
    t0_ = g_get_monotonic_time() / 1000.0;
    loadSettings();
    buildCss();
    thumbCv_ = new std::condition_variable();
    for (int i = 0; i < 2; i++) thumbThreads_.emplace_back([this] { thumbWorker(); });

    win_ = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win_), APP);
    gtk_window_set_default_size(GTK_WINDOW(win_), 1440, 880);
    gtk_widget_set_size_request(win_, 1000, 600);
    gtk_window_set_wmclass(GTK_WINDOW(win_), "webmaker98", "WebMaker98");
    GdkPixbuf* icon = toPixbuf(art::clipart("globe").frames.at(0));
    gtk_window_set_icon(GTK_WINDOW(win_), icon);
    gtk_window_set_default_icon(icon);
    g_object_unref(icon);
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(win_), box);
    buildMenu(box);
    buildToolbar(box);
    buildBody(box);
    buildStatus(box);
    g_signal_connect(win_, "key-press-event", WMCB(+[](GtkWidget*, GdkEventKey* e, gpointer d) -> gboolean {
                         return ((App*)d)->onKey(e);
                     }),
                     this);
    g_signal_connect(win_, "delete-event", WMCB(+[](GtkWidget*, GdkEvent*, gpointer d) -> gboolean {
                         ((App*)d)->quitApp();
                         return TRUE;
                     }),
                     this);
    g_signal_connect(win_, "destroy", WMCB(+[](GtkWidget*, gpointer) { gtk_main_quit(); }), nullptr);
    gtk_widget_show_all(win_);
    gtk_notebook_set_current_page(GTK_NOTEBOOK(notebook_), 0);
    if (!openPathArg.empty()) openPath(openPathArg);
    refreshAll();
    animTimer_ = g_timeout_add(50, [](gpointer d) -> gboolean { return ((App*)d)->tick(); }, this);
}

App::~App() {
    if (animTimer_) g_source_remove(animTimer_);
    {
        std::lock_guard<std::mutex> lock(thumbMutex_);
        quitting_ = true;
        for (auto& j : thumbJobs_) g_object_unref(j.image);
        thumbJobs_.clear();
    }
    thumbCv_->notify_all();
    for (auto& t : thumbThreads_) t.join();
    delete thumbCv_;
}

// ------------------------------------------------------------------ settings
void App::loadSettings() {
    library = Json::array();
    gchar* raw = nullptr;
    gsize len = 0;
    if (!g_file_get_contents((configDir() + "/settings.json").c_str(), &raw, &len, nullptr)) return;
    std::string text(raw, len);
    g_free(raw);
    try {
        Json s = Json::parse(text);
        if (!s.isObject()) return;
        if (s.has("recent_dir")) recentDir = S(s.get("recent_dir"));
        snap = s.get("snap", Json(true)).truthy();
        spellOn = s.get("spell", Json(true)).truthy();
        Json lib = s.get("library", Json::array());
        if (lib.isArray())
            for (auto& d : lib.arr())
                if (d.isObject() && d.get("path").truthy()) library.push(d);
    } catch (const std::exception&) {
    }
}

void App::saveSettings() {
    g_mkdir_with_parents(configDir().c_str(), 0755);
    Json s = Json::object({{"recent_dir", recentDir}, {"snap", snap}, {"library", library}, {"spell", spellOn}});
    std::string text = s.dump(1);
    g_file_set_contents((configDir() + "/settings.json").c_str(), text.data(), (gssize)text.size(), nullptr);
}

// ------------------------------------------------------------------ spelling
spell::Speller* App::speller() {  // the spell checker, or null when it's switched off or the computer has none
    if (!spellOn) return nullptr;
    if (!speller_) speller_ = std::make_unique<spell::Speller>(configDir());
    return speller_->available() ? speller_.get() : nullptr;
}

void App::toggleSpell() {
    spellOn = !spellOn;
    syncChecks();
    saveSettings();
    if (spellOn && !speller())
        showInfo(window(),
                 "WebMaker 98 couldn't find a spell checker on this computer.\n\nTo get one, install hunspell and a "
                 "dictionary, for example:\n    sudo apt install hunspell hunspell-en-us");
    recheckSpelling();
}

void App::recheckSpelling() {
    for (SpellCheck* box : std::vector<SpellCheck*>(spellBoxes.begin(), spellBoxes.end())) box->schedule(1);
}

// ------------------------------------------------------------------ small state changes
void App::hint(const std::string& text) {
    if (status_) gtk_label_set_text(GTK_LABEL(status_), (" " + text).c_str());
}

void App::markDirty(bool d) {
    dirty = d;
    std::string name = !path.empty() ? baseName(path) : "Untitled";
    gtk_window_set_title(GTK_WINDOW(win_), (std::string(APP) + " - " + name + (d ? " *" : "")).c_str());
}

void App::undo() {
    if (undo_.empty()) {
        hint("Nothing to undo.");
        return;
    }
    redo_.push_back(snapshot());
    Snap s = undo_.back();
    undo_.pop_back();
    restore(s);
    hint("Undone.");
}

void App::redo() {
    if (redo_.empty()) {
        hint("Nothing to redo.");
        return;
    }
    undo_.push_back(snapshot());
    Snap s = redo_.back();
    redo_.pop_back();
    restore(s);
    hint("Redone.");
}

void App::setSnap(bool on) {
    snap = on;
    syncChecks();
    saveSettings();
}

void App::setShowGrid(bool on) {
    showGrid = on;
    syncChecks();
    redraw();
}

// keep the menu and toolbar check boxes in step
void App::syncChecks() {
    if (syncingChecks_) return;
    syncingChecks_ = true;
    auto setItem = [](GtkWidget* item, bool on) {
        if (!item) return;
        g_object_set_data(G_OBJECT(item), "wm-quiet", GINT_TO_POINTER(1));
        gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(item), on);
        g_object_set_data(G_OBJECT(item), "wm-quiet", nullptr);
    };
    setItem(snapItem_, snap);
    setItem(gridItem_, showGrid);
    setItem(gridItem2_, showGrid);
    setItem(spellItem_, spellOn);
    if (snapCheck_) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(snapCheck_), snap);
    if (gridCheck_) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(gridCheck_), showGrid);
    syncingChecks_ = false;
}

// ------------------------------------------------------------------ menus
static GtkWidget* topMenu(GtkWidget* bar, const char* label) {
    GtkWidget* item = gtk_menu_item_new_with_mnemonic(label);
    GtkWidget* m = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(item), m);
    gtk_menu_shell_append(GTK_MENU_SHELL(bar), item);
    return m;
}

void App::buildMenu(GtkWidget* box) {
    GtkWidget* mb = gtk_menu_bar_new();
    gtk_box_pack_start(GTK_BOX(box), mb, FALSE, FALSE, 0);

    GtkWidget* m = topMenu(mb, "_File");
    menuItem(m, "New Site", [this] { newSite(); }, true, "Ctrl+N");
    menuItem(m, "New Site from Example", [this] { newSite(true); });
    menuItem(m, "Open...", [this] { openSite(); }, true, "Ctrl+O");
    menuSeparator(m);
    menuItem(m, "Save", [this] { save(); }, true, "Ctrl+S");
    menuItem(m, "Save As...", [this] { saveAs(); }, true, "Ctrl+Shift+S");
    menuSeparator(m);
    menuItem(m, "Search GifCities for GIFs...", [this] { openGallery("gif"); });
    menuItem(m, "Texture Station Backgrounds...", [this] { openGallery("tex"); });
    menuSeparator(m);
    menuItem(m, "Preview in Browser", [this] { preview(); }, true, "F5");
    menuItem(m, "Export Web Site...", [this] { exportSite(); }, true, "Ctrl+E");
    menuSeparator(m);
    menuItem(m, "Exit", [this] { quitApp(); }, true, "Ctrl+Q");

    m = topMenu(mb, "_Edit");
    menuItem(m, "Undo", [this] { undo(); }, true, "Ctrl+Z");
    menuItem(m, "Redo", [this] { redo(); }, true, "Ctrl+Y");
    menuSeparator(m);
    menuItem(m, "Cut", [this] { cut(); }, true, "Ctrl+X");
    menuItem(m, "Copy", [this] { copy(); }, true, "Ctrl+C");
    menuItem(m, "Paste", [this] { paste(); }, true, "Ctrl+V");
    menuItem(m, "Duplicate", [this] { duplicate(); }, true, "Ctrl+D");
    menuItem(m, "Delete", [this] { deleteSelected(); }, true, "Del");
    menuSeparator(m);
    menuItem(m, "Bring to Front", [this] { restack("front"); }, true, "PgUp");
    menuItem(m, "Send to Back", [this] { restack("back"); }, true, "PgDn");
    menuItem(m, "Center Horizontally", [this] { centerSelected(); });
    menuSeparator(m);
    snapItem_ = checkItem(m, "Snap to Grid", snap, [this](bool on) { setSnap(on); });
    gridItem_ = checkItem(m, "Show Grid", showGrid, [this](bool on) { setShowGrid(on); });
    menuSeparator(m);
    spellItem_ = checkItem(m, "Check Spelling as You Type", spellOn, [this](bool) { toggleSpell(); });

    m = topMenu(mb, "_Page");
    menuItem(m, "Add Page", [this] { addPage(); });
    menuItem(m, "Add Blog...", [this] { addBlog(); });
    menuItem(m, "Add Blog Post", [this] { addPost(); });
    menuItem(m, "Duplicate Page", [this] { duplicatePage(); });
    menuItem(m, "Rename Page", [this] { renamePage(); });
    menuItem(m, "Delete Page", [this] { deletePage(); });
    menuSeparator(m);
    menuItem(m, "Move Page Up", [this] { movePage(-1); });
    menuItem(m, "Move Page Down", [this] { movePage(1); });
    menuSeparator(m);
    menuItem(m, "Make Page Longer", [this] { pageLonger(); });
    menuItem(m, "Fit Page Length to Content", [this] { pageFit(); });
    menuSeparator(m);
    menuItem(m, "Page Settings", [this] { selectNone(); });

    GtkWidget* arrange = gtk_menu_item_new_with_mnemonic("_Arrange");
    GtkWidget* am = arrangeMenu();
    GtkWidget* all = gtk_menu_item_new();
    {
        GtkWidget* hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 24);
        GtkWidget* l = gtk_label_new("Select All");
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_box_pack_start(GTK_BOX(hb), l, TRUE, TRUE, 0);
        GtkWidget* a = gtk_label_new("Ctrl+A");
        gtk_style_context_add_class(gtk_widget_get_style_context(a), "accel");
        gtk_box_pack_end(GTK_BOX(hb), a, FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(all), hb);
    }
    g_signal_connect(all, "activate", WMCB(+[](GtkMenuItem*, gpointer d) { ((App*)d)->selectAll(); }), this);
    gtk_menu_shell_insert(GTK_MENU_SHELL(am), gtk_separator_menu_item_new(), 0);
    gtk_menu_shell_insert(GTK_MENU_SHELL(am), all, 0);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(arrange), am);
    gtk_menu_shell_append(GTK_MENU_SHELL(mb), arrange);

    m = topMenu(mb, "_Themes");
    for (auto& t : model::themes()) {
        std::string n = t.name;
        menuItem(m, n, [this, n] { setTheme(n); });
    }
    menuSeparator(m);
    menuItem(m, "Apply Current Theme to All Pages", [this] { themeAllPages(); });

    m = topMenu(mb, "_View");
    menuItem(m, "Zoom In", [this] { zoomStep(1); }, true, "Ctrl++");
    menuItem(m, "Zoom Out", [this] { zoomStep(-1); }, true, "Ctrl+-");
    menuItem(m, "Actual Size (100%)", [this] { setZoom(1.0); }, true, "Ctrl+0");
    menuItem(m, "Fit Page Width", [this] { zoomFit(); });
    menuSeparator(m);
    gridItem2_ = checkItem(m, "Show Grid", showGrid, [this](bool on) { setShowGrid(on); });

    GtkWidget* libItem = gtk_menu_item_new_with_mnemonic("_Library");
    libraryMenu_ = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(libItem), libraryMenu_);
    gtk_menu_shell_append(GTK_MENU_SHELL(mb), libItem);
    g_signal_connect(libItem, "activate", WMCB(+[](GtkMenuItem*, gpointer d) { ((App*)d)->fillLibraryMenu(); }), this);
    fillLibraryMenu();

    m = topMenu(mb, "_Help");
    menuItem(m, "How to Use", [this] { showHelp(); }, true, "F1");
    menuItem(m, "About WebMaker 98", [this] { showAbout(); });
}

// ------------------------------------------------------------------ toolbar
void App::buildToolbar(GtkWidget* box) {
    GtkWidget* tb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 1);
    gtk_style_context_add_class(gtk_widget_get_style_context(tb), "toolbar");
    gtk_box_pack_start(GTK_BOX(box), tb, FALSE, FALSE, 0);
    struct B {
        const char* text;
        std::function<void()> cmd;
        const char* tip;
    };
    std::vector<std::optional<B>> buttons = {
        B{"New", [this] { newSite(); }, "Start a new web site"},
        B{"Open", [this] { openSite(); }, "Open a saved site"},
        B{"Save", [this] { save(); }, "Save your site"},
        std::nullopt,
        B{"Undo", [this] { undo(); }, "Undo (Ctrl+Z)"},
        B{"Redo", [this] { redo(); }, "Redo (Ctrl+Y)"},
        std::nullopt,
        B{"Duplicate", [this] { duplicate(); }, "Copy the selected item (Ctrl+D)"},
        B{"Delete", [this] { deleteSelected(); }, "Delete the selected item (Del)"},
        B{"To Front", [this] { restack("front"); }, "Bring to front"},
        B{"To Back", [this] { restack("back"); }, "Send to back"},
        std::nullopt,
        B{"Find GIFs", [this] { openGallery("gif"); }, "Search millions of old GeoCities GIFs (GifCities)"},
        B{"Textures", [this] { openGallery("tex"); }, "Classic tiling backgrounds from Texture Station"},
        std::nullopt,
        B{"Preview", [this] { preview(); }, "See your site in a real web browser (F5)"},
        B{"Export Site", [this] { exportSite(); }, "Save your finished site as web pages you can upload (Ctrl+E)"},
    };
    for (auto& b : buttons) {
        if (!b) {
            GtkWidget* s = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
            gtk_widget_set_margin_start(s, 4);
            gtk_widget_set_margin_end(s, 4);
            gtk_widget_set_margin_top(s, 3);
            gtk_widget_set_margin_bottom(s, 3);
            gtk_box_pack_start(GTK_BOX(tb), s, FALSE, FALSE, 0);
            continue;
        }
        GtkWidget* w = bevelButton(b->text, b->cmd, b->tip);
        gtk_widget_set_margin_top(w, 3);
        gtk_widget_set_margin_bottom(w, 3);
        gtk_box_pack_start(GTK_BOX(tb), w, FALSE, FALSE, 0);
    }
    snapCheck_ = gtk_check_button_new_with_label("Snap to grid");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(snapCheck_), snap);
    gtk_widget_set_margin_start(snapCheck_, 12);
    g_signal_connect(snapCheck_, "toggled", WMCB(+[](GtkToggleButton* t, gpointer d) {
                         App* a = (App*)d;
                         if (!a->syncingChecks_) a->setSnap(gtk_toggle_button_get_active(t));
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(tb), snapCheck_, FALSE, FALSE, 0);
    gridCheck_ = gtk_check_button_new_with_label("Show grid");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(gridCheck_), showGrid);
    g_signal_connect(gridCheck_, "toggled", WMCB(+[](GtkToggleButton* t, gpointer d) {
                         App* a = (App*)d;
                         if (!a->syncingChecks_) a->setShowGrid(gtk_toggle_button_get_active(t));
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(tb), gridCheck_, FALSE, FALSE, 0);
    GtkWidget* zl = gtk_label_new("Zoom:");
    gtk_widget_set_margin_start(zl, 12);
    gtk_widget_set_margin_end(zl, 2);
    gtk_box_pack_start(GTK_BOX(tb), zl, FALSE, FALSE, 0);
    GtkWidget* minus = bevelButton("-", [this] { zoomStep(-1); }, "Zoom out (Ctrl+-, or Ctrl+mouse wheel)");
    gtk_widget_set_margin_top(minus, 3);
    gtk_widget_set_margin_bottom(minus, 3);
    gtk_box_pack_start(GTK_BOX(tb), minus, FALSE, FALSE, 0);
    GtkWidget* zev = gtk_event_box_new();
    zoomLabel_ = gtk_label_new("100%");
    gtk_label_set_width_chars(GTK_LABEL(zoomLabel_), 5);
    gtk_style_context_add_class(gtk_widget_get_style_context(zoomLabel_), "zoomlabel");
    gtk_container_add(GTK_CONTAINER(zev), zoomLabel_);
    gtk_widget_set_tooltip_text(zev, "Click for 100%");
    gtk_widget_set_valign(zev, GTK_ALIGN_CENTER);
    g_signal_connect(zev, "button-press-event", WMCB(+[](GtkWidget*, GdkEvent*, gpointer d) -> gboolean {
                         ((App*)d)->setZoom(1.0);
                         return TRUE;
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(tb), zev, FALSE, FALSE, 1);
    GtkWidget* plus = bevelButton("+", [this] { zoomStep(1); }, "Zoom in (Ctrl++, or Ctrl+mouse wheel)");
    gtk_widget_set_margin_top(plus, 3);
    gtk_widget_set_margin_bottom(plus, 3);
    gtk_box_pack_start(GTK_BOX(tb), plus, FALSE, FALSE, 0);
    GtkWidget* tl = gtk_label_new("Theme:");
    gtk_widget_set_margin_start(tl, 16);
    gtk_widget_set_margin_end(tl, 2);
    gtk_box_pack_start(GTK_BOX(tb), tl, FALSE, FALSE, 0);
    themeCombo_ = gtk_combo_box_text_new_with_entry();
    for (auto& t : model::themes()) gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(themeCombo_), t.name.c_str(), t.name.c_str());
    gtk_combo_box_set_id_column(GTK_COMBO_BOX(themeCombo_), 1);
    GtkWidget* te = gtk_bin_get_child(GTK_BIN(themeCombo_));
    gtk_editable_set_editable(GTK_EDITABLE(te), FALSE);
    gtk_widget_set_can_focus(te, FALSE);
    gtk_entry_set_width_chars(GTK_ENTRY(te), 18);
    gtk_widget_set_valign(themeCombo_, GTK_ALIGN_CENTER);
    g_signal_connect(themeCombo_, "changed", WMCB(+[](GtkComboBox* c, gpointer d) {
                         App* a = (App*)d;
                         if (a->settingTheme_ || gtk_combo_box_get_active(c) < 0) return;
                         const char* id = gtk_combo_box_get_active_id(c);
                         if (id) a->setTheme(id);
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(tb), themeCombo_, FALSE, FALSE, 0);
}

// ------------------------------------------------------------------ the three panels
void App::buildBody(GtkWidget* box) {
    GtkWidget* body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(box), body, TRUE, TRUE, 0);

    // ---- left: toolbox + pages
    GtkWidget* left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(left), "groove");
    gtk_widget_set_size_request(left, 250, -1);
    gtk_widget_set_hexpand(left, FALSE);
    gtk_widget_set_margin_start(left, 3);
    gtk_widget_set_margin_top(left, 3);
    gtk_widget_set_margin_bottom(left, 3);
    gtk_box_pack_start(GTK_BOX(body), left, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(left), titleBar("Toolbox  -  drag onto your page"), FALSE, FALSE, 0);
    notebook_ = gtk_notebook_new();
    gtk_widget_set_margin_top(notebook_, 2);
    gtk_box_pack_start(GTK_BOX(left), notebook_, TRUE, TRUE, 0);
    buildToolboxElements();
    buildToolboxClipart();
    buildToolboxBackgrounds();

    GtkWidget* pages = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_end(GTK_BOX(left), pages, FALSE, FALSE, 0);
    GtkWidget* pt = titleBar("Pages");
    gtk_widget_set_margin_top(pt, 4);
    gtk_box_pack_start(GTK_BOX(pages), pt, FALSE, FALSE, 0);
    GtkListStore* store = gtk_list_store_new(1, G_TYPE_STRING);
    pageList_ = gtk_tree_view_new_with_model(GTK_TREE_MODEL(store));
    g_object_unref(store);
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(pageList_), FALSE);
    GtkCellRenderer* r = gtk_cell_renderer_text_new();
    g_object_set(r, "ypad", 0, "ellipsize", PANGO_ELLIPSIZE_END, nullptr);
    gtk_tree_view_append_column(GTK_TREE_VIEW(pageList_), gtk_tree_view_column_new_with_attributes("", r, "text", 0, nullptr));
    GtkWidget* psw = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(psw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(psw), GTK_SHADOW_IN);
    gtk_widget_set_size_request(psw, -1, 8 * 17 + 6);
    gtk_container_add(GTK_CONTAINER(psw), pageList_);
    gtk_widget_set_margin_start(psw, 2);
    gtk_widget_set_margin_end(psw, 2);
    gtk_widget_set_margin_top(psw, 2);
    gtk_widget_set_margin_bottom(psw, 2);
    gtk_box_pack_start(GTK_BOX(pages), psw, FALSE, FALSE, 0);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(pageList_)), "changed",
                     WMCB(+[](GtkTreeSelection* s, gpointer d) {
                         App* a = (App*)d;
                         GtkTreeModel* m;
                         GtkTreeIter it;
                         if (a->refreshingPages_ || !gtk_tree_selection_get_selected(s, &m, &it)) return;
                         GtkTreePath* p = gtk_tree_model_get_path(m, &it);
                         int idx = gtk_tree_path_get_indices(p)[0];
                         gtk_tree_path_free(p);
                         a->onPagePick(idx);
                     }),
                     this);
    g_signal_connect(pageList_, "row-activated", WMCB(+[](GtkTreeView*, GtkTreePath*, GtkTreeViewColumn*, gpointer d) {
                         ((App*)d)->renamePage();
                     }),
                     this);
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 1);
    gtk_widget_set_margin_start(row, 2);
    gtk_widget_set_margin_bottom(row, 3);
    GtkWidget* add = bevelButton("+ Add", [] {}, "Add a page, a blog, or a blog post");
    g_signal_connect(add, "clicked", WMCB(+[](GtkWidget* w, gpointer d) { ((App*)d)->addMenu(w); }), this);
    gtk_box_pack_start(GTK_BOX(row), add, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), bevelButton("Rename", [this] { renamePage(); }, "Rename this page"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), bevelButton("Delete", [this] { deletePage(); }, "Delete this page"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), bevelButton("▲", [this] { movePage(-1); }, "Move up"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), bevelButton("▼", [this] { movePage(1); }, "Move down"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pages), row, FALSE, FALSE, 0);

    // ---- right: layers + properties
    GtkWidget* right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(right), "groove");
    gtk_widget_set_size_request(right, 312, -1);
    gtk_widget_set_hexpand(right, FALSE);
    gtk_widget_set_margin_end(right, 3);
    gtk_widget_set_margin_top(right, 3);
    gtk_widget_set_margin_bottom(right, 3);
    gtk_box_pack_end(GTK_BOX(body), right, FALSE, FALSE, 0);
    buildLayers(right);
    GtkWidget* titleEv = titleBar("Properties");
    propsTitle_ = gtk_bin_get_child(GTK_BIN(titleEv));
    gtk_box_pack_start(GTK_BOX(right), titleEv, FALSE, FALSE, 0);
    props_ = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(props_), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_box_pack_start(GTK_BOX(right), props_, TRUE, TRUE, 0);

    // ---- centre: the page canvas
    GtkWidget* mid = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(mid), "sunkenframe");
    gtk_widget_set_margin_start(mid, 3);
    gtk_widget_set_margin_end(mid, 3);
    gtk_widget_set_margin_top(mid, 3);
    gtk_widget_set_margin_bottom(mid, 3);
    gtk_widget_set_hexpand(mid, TRUE);
    gtk_box_pack_start(GTK_BOX(body), mid, TRUE, TRUE, 0);
    scroller_ = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller_), GTK_POLICY_ALWAYS, GTK_POLICY_ALWAYS);
    gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(scroller_), FALSE);
    gtk_box_pack_start(GTK_BOX(mid), scroller_, TRUE, TRUE, 0);
    canvas_ = gtk_drawing_area_new();
    gtk_widget_set_can_focus(canvas_, TRUE);
    gtk_widget_add_events(canvas_, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK |
                                       GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK | GDK_KEY_PRESS_MASK);
    gtk_container_add(GTK_CONTAINER(scroller_), canvas_);
    GtkWidget* vp = gtk_bin_get_child(GTK_BIN(scroller_));
    if (GTK_IS_VIEWPORT(vp)) gtk_viewport_set_shadow_type(GTK_VIEWPORT(vp), GTK_SHADOW_NONE);
    g_signal_connect(canvas_, "draw", WMCB(+[](GtkWidget*, cairo_t* cr, gpointer d) -> gboolean {
                         ((App*)d)->canvasDraw(cr);
                         return TRUE;
                     }),
                     this);
    g_signal_connect(canvas_, "button-press-event", WMCB(+[](GtkWidget*, GdkEventButton* e, gpointer d) -> gboolean {
                         return ((App*)d)->onPress(e);
                     }),
                     this);
    g_signal_connect(canvas_, "button-release-event", WMCB(+[](GtkWidget*, GdkEventButton* e, gpointer d) -> gboolean {
                         return ((App*)d)->onRelease(e);
                     }),
                     this);
    g_signal_connect(canvas_, "motion-notify-event", WMCB(+[](GtkWidget*, GdkEventMotion* e, gpointer d) -> gboolean {
                         return ((App*)d)->onMotion(e);
                     }),
                     this);
    g_signal_connect(canvas_, "scroll-event", WMCB(+[](GtkWidget*, GdkEventScroll* e, gpointer d) -> gboolean {
                         return ((App*)d)->onScroll(e);
                     }),
                     this);
    g_signal_connect(scroller_, "size-allocate", WMCB(+[](GtkWidget*, GdkRectangle*, gpointer d) {
                         ((App*)d)->updateScrollRegion();
                     }),
                     this);
    setupCanvasDrop();
}

void App::buildStatus(GtkWidget* box) {
    GtkWidget* sb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_style_context_add_class(gtk_widget_get_style_context(sb), "statusbar");
    gtk_container_set_border_width(GTK_CONTAINER(sb), 2);
    gtk_box_pack_end(GTK_BOX(box), sb, FALSE, FALSE, 0);
    status_ = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(status_), 0);
    gtk_label_set_ellipsize(GTK_LABEL(status_), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(status_), "sunken");
    gtk_box_pack_start(GTK_BOX(sb), status_, TRUE, TRUE, 0);
    coords_ = gtk_label_new("");
    gtk_label_set_width_chars(GTK_LABEL(coords_), 22);
    gtk_style_context_add_class(gtk_widget_get_style_context(coords_), "sunken");
    gtk_box_pack_end(GTK_BOX(sb), coords_, FALSE, FALSE, 0);
    hint("Drag things from the Toolbox onto your page. Click an item to change it.");
}

// ------------------------------------------------------------------ running it
int runApp(int argc, char** argv) {
    g_set_prgname("webmaker98");
    g_set_application_name(APP);
    gtk_init(&argc, &argv);
    std::string path = argc > 1 ? argv[1] : "";
    {
        App app(path);
        gtk_main();
    }
    return 0;
}

}  // namespace wm::gui
