// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// New / Open / Save, Preview, Export, Exit, and the Help windows.
#include <glib/gstdio.h>

#include <fstream>
#include <sstream>

#include "gui/app.h"
#include "gui/help_text.h"
#include "site/exporter.h"
#include "site/model.h"
#include "version.h"

namespace wm::gui {

using model::gs;

static std::string dirName(const std::string& p) {
    gchar* d = g_path_get_dirname(p.c_str());
    std::string s = d;
    g_free(d);
    return s;
}

static void removeTree(const std::string& path) {
    if (g_file_test(path.c_str(), G_FILE_TEST_IS_DIR) && !g_file_test(path.c_str(), G_FILE_TEST_IS_SYMLINK)) {
        GDir* d = g_dir_open(path.c_str(), 0, nullptr);
        if (d) {
            while (const char* n = g_dir_read_name(d)) removeTree(path + "/" + n);
            g_dir_close(d);
        }
        g_rmdir(path.c_str());
    } else {
        g_unlink(path.c_str());
    }
}

bool App::confirmDiscard() {
    if (!dirty) return true;
    int r = askYesNoCancel(window(), "Save changes to your site first?");
    if (r < 0) return false;
    if (r == 1) return save();
    return true;
}

void App::newSite(bool sample) {
    if (!confirmDiscard()) return;
    project = model::newProject(sample);
    pageIdx = 0;
    select("");
    path.clear();
    undo_.clear();
    redo_.clear();
    markDirty(false);
    refreshAll();
}

void App::openSite() {
    if (!confirmDiscard()) return;
    std::string p = askOpen(window(), "Open a WebMaker site", "WebMaker sites", {std::string("*") + EXT}, recentDir);
    if (!p.empty()) openPath(p);
}

void App::openPath(const std::string& p) {
    try {
        gchar* raw = nullptr;
        gsize len = 0;
        GError* err = nullptr;
        if (!g_file_get_contents(p.c_str(), &raw, &len, &err)) {
            std::string msg = err ? err->message : "can't read the file";
            if (err) g_error_free(err);
            throw std::runtime_error(msg);
        }
        std::string text(raw, len);
        g_free(raw);
        Json proj = Json::parse(text);
        if (!proj.isObject() || !proj.get("pages").truthy()) throw std::runtime_error("no pages");
        project = model::ensureDefaults(proj);
    } catch (const std::exception& ex) {
        showError(window(), std::string("Couldn't open that file:\n") + ex.what());
        return;
    }
    gchar* abs = g_canonicalize_filename(p.c_str(), nullptr);
    path = abs;
    g_free(abs);
    recentDir = dirName(path);
    saveSettings();
    pageIdx = 0;
    select("");
    undo_.clear();
    redo_.clear();
    markDirty(false);
    refreshAll();
    hint("Opened " + baseName(p));
}

bool App::save() {
    if (path.empty()) return saveAs();
    std::string tmp = path + ".tmp";
    GError* err = nullptr;
    std::string text = project.dump(1);
    if (!g_file_set_contents(tmp.c_str(), text.data(), (gssize)text.size(), &err) || g_rename(tmp.c_str(), path.c_str()) != 0) {
        std::string msg = err ? err->message : g_strerror(errno);
        if (err) g_error_free(err);
        showError(window(), "Couldn't save:\n" + msg);
        return false;
    }
    markDirty(false);
    hint("Saved " + path);
    return true;
}

bool App::saveAs() {
    std::string def = model::slug(gs(project.get("pages").at(0), "title")) + EXT;
    std::string p = askSave(window(), "Save your site", def, EXT, recentDir);
    if (p.empty()) return false;
    path = p;
    recentDir = dirName(p);
    saveSettings();
    return save();
}

void App::preview() {
    std::string out = cacheDir() + "/preview";
    ExportResult r;
    try {
        if (g_file_test(out.c_str(), G_FILE_TEST_IS_DIR)) removeTree(out);
        r = ::wm::exportSite(project, out, true);
    } catch (const std::exception& ex) {
        showError(window(), std::string("Preview failed:\n") + ex.what());
        return;
    }
    std::string target = out + "/" + r.files[gs(page(), "id")];
    if (model::framesOn(project)) target = out + "/index.html";  // show the pages inside their frames
    openBrowser(target);
    hint(std::string("Opened a preview in your web browser.") + (r.warnings.empty() ? "" : " (some files were missing)"));
}

void App::openBrowser(const std::string& file) {
    std::string url = "file://" + file;
    gchar* xdg = g_find_program_in_path("xdg-open");
    if (xdg) {
        const gchar* argv[] = {xdg, url.c_str(), nullptr};
        g_spawn_async(nullptr, (gchar**)argv, nullptr,
                      (GSpawnFlags)(G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL), nullptr, nullptr, nullptr,
                      nullptr);
        g_free(xdg);
    } else {
        gtk_show_uri_on_window(window(), url.c_str(), GDK_CURRENT_TIME, nullptr);
    }
}

void App::exportSite() {
    std::string base = askDir(window(), "Choose a folder to put your web site in", recentDir);
    if (base.empty()) return;
    std::string name = model::slug(gs(project.get("pages").at(0), "title")) + "-site";
    std::string out = base;
    GDir* d = g_dir_open(base.c_str(), 0, nullptr);
    bool notEmpty = d && g_dir_read_name(d);
    if (d) g_dir_close(d);
    if (notEmpty) {
        out = base + "/" + name;
        if (g_file_test(out.c_str(), G_FILE_TEST_EXISTS) &&
            !askYesNo(window(), "The folder\n" + out + "\nalready exists. Replace the web pages in it?"))
            return;
    }
    ExportResult r;
    try {
        r = ::wm::exportSite(project, out);
    } catch (const std::exception& ex) {
        showError(window(), std::string("Export failed:\n") + ex.what());
        return;
    }
    recentDir = base;
    saveSettings();
    std::string msg = "Your web site is ready!\n\n" + out + "\n\n" + std::to_string(r.files.size()) +
                      " page(s) made. Upload everything in that folder to any web host (Neocities, a free host, your "
                      "ISP's space...).";
    if (!r.warnings.empty()) {
        msg += "\n\nWarnings:";
        for (size_t i = 0; i < r.warnings.size() && i < 8; i++) msg += "\n" + r.warnings[i];
    }
    msg += "\n\nOpen it in your web browser now?";
    if (askYesNo(window(), msg)) openBrowser(r.index);
    hint("Exported to " + out);
}

void App::quitApp() {
    if (confirmDiscard()) {
        saveSettings();
        gtk_widget_destroy(win_);
    }
}

// ------------------------------------------------------------------ help
void App::showHelp() {
    GtkWidget* win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), "How to use WebMaker 98");
    gtk_window_set_default_size(GTK_WINDOW(win), 560, 520);
    gtk_window_set_transient_for(GTK_WINDOW(win), window());
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(win), box);
    gtk_box_pack_start(GTK_BOX(box), titleBar("How to use WebMaker 98"), FALSE, FALSE, 0);
    GtkWidget* sw = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(sw), GTK_SHADOW_IN);
    gtk_container_set_border_width(GTK_CONTAINER(sw), 6);
    GtkWidget* tv = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(tv), GTK_WRAP_WORD);
    gtk_text_view_set_editable(GTK_TEXT_VIEW(tv), FALSE);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(tv), 10);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(tv), 10);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(tv), 8);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(tv), 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(tv), "helptext");
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv)), HELP_TEXT, -1);
    gtk_container_add(GTK_CONTAINER(sw), tv);
    gtk_box_pack_start(GTK_BOX(box), sw, TRUE, TRUE, 0);
    GtkWidget* ok = bevelButton("OK", [win] { gtk_widget_destroy(win); });
    gtk_widget_set_size_request(ok, 90, -1);
    gtk_widget_set_halign(ok, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_bottom(ok, 8);
    gtk_box_pack_start(GTK_BOX(box), ok, FALSE, FALSE, 0);
    gtk_widget_show_all(win);
}

void App::showAbout() {
    GtkWidget* d = gtk_message_dialog_new(window(), GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_OK, "%s",
                                          (std::string("WebMaker 98  (version ") + WM_VERSION +
                                           ")\n\nBuild a totally radical 90s home page\nwithout writing a single <TAG>.\n\n"
                                           "Best viewed at 800x600.\n\nCopyright (C) 2026 Libre Life\n"
                                           "Free software under the GNU GPL v3 or later.\n"
                                           "https://github.com/Squeeb-Software/webmaker98")
                                              .c_str());
    gtk_window_set_title(GTK_WINDOW(d), "About");
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
}

}  // namespace wm::gui
