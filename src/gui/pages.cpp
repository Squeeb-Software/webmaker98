// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// The Pages list and the page, blog, layout, frames and theme commands.
#include <algorithm>

#include "gui/app.h"
#include "site/model.h"

namespace wm::gui {

using model::gs;

void App::refreshAll() {
    rebindPopouts();
    refreshPages();
    redraw();
    showProps();
}

void App::refreshPages() {
    refreshingPages_ = true;
    GtkListStore* store = GTK_LIST_STORE(gtk_tree_view_get_model(GTK_TREE_VIEW(pageList_)));
    gtk_list_store_clear(store);
    auto files = model::pageFilenames(project);
    for (auto& p : project.get("pages").arr()) {
        std::string line;
        if (p.get("blog").truthy()) {
            auto d = model::postDate(p);
            std::string when = d ? model::MONTHS[d->m - 1].substr(0, 3) + " " + std::to_string(d->d) : "no date";
            line = "    ↳ " + gs(p, "title") + "   (" + when + ")";
        } else {
            std::string role = gs(p, "role");
            std::string tag = role == "menu" ? " [Menu frame]" : role == "blog" ? " [Blog]" : "";
            line = " " + gs(p, "title") + tag + "   (" + files[gs(p, "id")] + ")";
        }
        GtkTreeIter it;
        gtk_list_store_append(store, &it);
        gtk_list_store_set(store, &it, 0, line.c_str(), -1);
    }
    GtkTreePath* tp = gtk_tree_path_new_from_indices(pageIdx, -1);
    gtk_tree_selection_select_path(gtk_tree_view_get_selection(GTK_TREE_VIEW(pageList_)), tp);
    gtk_tree_view_scroll_to_cell(GTK_TREE_VIEW(pageList_), tp, nullptr, FALSE, 0, 0);
    gtk_tree_path_free(tp);
    refreshingPages_ = false;
    settingTheme_ = true;
    std::string theme = gs(page(), "theme");
    if (!gtk_combo_box_set_active_id(GTK_COMBO_BOX(themeCombo_), theme.c_str()))
        gtk_entry_set_text(GTK_ENTRY(gtk_bin_get_child(GTK_BIN(themeCombo_))), theme.c_str());
    settingTheme_ = false;
}

void App::onPagePick(int idx) {
    if (refreshingPages_ || idx < 0 || idx == pageIdx || idx >= (int)project.get("pages").size()) return;
    pageIdx = idx;
    select("");
    settingTheme_ = true;
    std::string theme = gs(page(), "theme");
    if (!gtk_combo_box_set_active_id(GTK_COMBO_BOX(themeCombo_), theme.c_str()))
        gtk_entry_set_text(GTK_ENTRY(gtk_bin_get_child(GTK_BIN(themeCombo_))), theme.c_str());
    settingTheme_ = false;
    redraw();
    showProps();
    gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller_)), 0);
}

void App::addPage() {
    auto name = askString(window(), "Name of the new page:", "Page " + std::to_string(project.get("pages").size() + 1));
    if (!name || name->empty()) return;
    pushUndo();
    std::string t = model::pyStrip(*name);
    Json pg = newPageLike(page(), t.empty() ? "Page" : t);
    project.get("pages").push(pg);
    pageIdx = (int)project.get("pages").size() - 1;
    select("");
    markDirty();
    refreshAll();
    hint("Added page '" + *name + "'. Nav Bars link to every page automatically.");
}

static Json firstBlogFor(const Json& proj, const Json& page) {
    Json blog = model::blogOf(proj, page);
    if (blog.isNull()) {
        auto bl = model::blogs(proj);
        if (!bl.empty()) blog = bl[0];
    }
    return blog;
}

void App::addMenu(GtkWidget* anchor) {
    GtkWidget* m = gtk_menu_new();
    menuItem(m, "New Page", [this] { addPage(); });
    menuSeparator(m);
    menuItem(m, "New Blog...", [this] { addBlog(); });
    Json blog = firstBlogFor(project, page());
    menuItem(m, !blog.isNull() ? "New Blog Post in '" + gs(blog, "title") + "'" : "New Blog Post", [this] { addPost(); },
             !blog.isNull());
    gtk_widget_show_all(m);
    gtk_menu_popup_at_widget(GTK_MENU(m), anchor ? anchor : pageList_, GDK_GRAVITY_SOUTH_WEST, GDK_GRAVITY_NORTH_WEST,
                             nullptr);
}

Json App::newPageLike(const Json& cur, const std::string& title) {
    Json pg = model::newPage(title);
    for (const char* k : {"theme", "bg_pattern", "bg_image", "bg_mode", "bg_fixed", "bg_color", "text_color", "link_color",
                          "vlink_color", "heading_color", "font", "effect", "width", "layout", "side_size", "top_size",
                          "side_color", "side_pattern", "side_edge"})
        pg.set(k, cur.get(k));
    if (gs(cur, "role") == "menu") {  // a new ordinary page shouldn't be menu-sized
        pg.set("width", model::contentPages(project)[0].get("width"));
        return pg;
    }
    for (auto& el : cur.get("elements").arr()) {
        if (gs(el, "type") == "navbar") {
            Json n = el.deepcopy();
            model::renew(n);
            pg.get("elements").push(n);
        }
    }
    return pg;
}

// (x0, y0, x1) of the main writing column: beside any sidebar, below any banner and nav bars.
static void freeArea(const Json& pg, long long& x0, long long& y0, long long& x1) {
    long long W = pg.i("width");
    x0 = 24;
    y0 = 24;
    x1 = W - 24;
    for (auto& b : model::layoutBoxes(pg)) {
        if (b.name == "top")
            y0 = std::max<long long>(y0, b.y1 + 20);
        else if (b.x0 == 0)
            x0 = std::max<long long>(x0, b.x1 + 20);
        else
            x1 = std::min<long long>(x1, b.x0 - 20);
    }
    for (auto& el : pg.get("elements").arr())
        if (el.i("x") < x1 && el.i("x") + el.i("w") > x0 && el.i("y") + el.i("h") + 16 > y0) y0 = el.i("y") + el.i("h") + 16;
}

void App::addBlog() {
    auto name = askString(window(), "Name of your blog:", "My Blog");
    if (!name || model::pyStrip(*name).empty()) return;
    std::string n = model::pyStrip(*name);
    pushUndo();
    Json blog = newPageLike(page(), n);
    blog.set("role", "blog");
    long long x0, y0, x1;
    freeArea(blog, x0, y0, x1);
    Json h = model::newElement("heading", (int)x0, (int)y0);
    h.set("w", x1 - x0);
    h.set("text", n);
    h.set("post_role", "title");
    blog.get("elements").push(h);
    Json lst = model::newElement("bloglist", (int)x0, (int)(y0 + h.i("h") + 20));
    lst.set("w", x1 - x0);
    lst.set("blog", blog.get("id"));
    blog.get("elements").push(lst);
    blog.set("height", std::max(blog.i("height"), lst.i("y") + 400));
    project.get("pages").push(blog);
    makePost(blog, "My first post!",
             "Welcome to my brand new blog! This is where I'll write about what I'm up to. To write a new post, press "
             "+ Add under Pages and pick New Blog Post. Posts are listed on the blog page by themselves, newest first.");
    pageIdx = (int)project.get("pages").indexOf(blog);
    select("");
    markDirty();
    refreshAll();
    hint("Made the blog '" + n + "' with a first post. Nav Bars link to the blog; the blog page lists its posts by itself.");
}

void App::addPost() {
    Json blog = firstBlogFor(project, page());
    if (blog.isNull()) {
        if (askYesNo(window(), "You don't have a blog yet. Make one now?")) addBlog();
        return;
    }
    auto title = askString(window(), "Title of your new post in '" + gs(blog, "title") + "':", "");
    if (!title || model::pyStrip(*title).empty()) return;
    std::string t = model::pyStrip(*title);
    pushUndo();
    Json post = makePost(blog, t,
                         "Write your post here! Tip: press \"Write in a big window\" on the right to have lots of room.");
    pageIdx = (int)project.get("pages").indexOf(post);
    for (auto& el : post.get("elements").arr())
        if (gs(el, "type") == "text" && !el.get("post_role").truthy()) {
            select(gs(el, "id"));
            break;
        }
    markDirty();
    refreshAll();
    hint("Added the post '" + t + "'. It's listed on '" + gs(blog, "title") + "' by itself.");
}

Json App::makePost(const Json& blog, const std::string& title, const std::string& txt) {
    Json post = newPageLike(blog, title);
    model::Date today = model::today();
    post.set("blog", blog.get("id"));
    post.set("date", today.iso());
    long long x0, y0, x1;
    freeArea(post, x0, y0, x1);
    long long w = x1 - x0;
    Json els = post.get("elements");
    Json h = model::newElement("heading", (int)x0, (int)y0);
    h.set("w", w);
    h.set("h", 52);
    h.set("size", 30);
    h.set("align", "left");
    h.set("text", title);
    h.set("post_role", "title");
    els.push(h);
    Json d = model::newElement("text", (int)x0, (int)(y0 + 56));
    d.set("w", w);
    d.set("h", 26);
    d.set("size", 13);
    d.set("italic", true);
    d.set("text", "Posted on " + model::formatDate(today));
    d.set("post_role", "date");
    els.push(d);
    Json body = model::newElement("text", (int)x0, (int)(y0 + 96));
    body.set("w", w);
    body.set("h", 260);
    body.set("text", txt);
    els.push(body);
    Json back = model::newElement("link", (int)x0, (int)(y0 + 372));
    back.set("w", 240);
    back.set("h", 30);
    back.set("style", "text");
    back.set("bold", false);
    back.set("text", "<< Back to " + gs(blog, "title"));
    back.set("target", "page:" + gs(blog, "id"));
    back.set("post_role", "back");
    els.push(back);
    post.set("height", std::max<long long>(600, y0 + 440));
    Json pages = project.get("pages");
    long last = pages.indexOf(blog);
    for (size_t i = 0; i < pages.size(); i++)
        if (pages.at(i).get("blog") == blog.get("id")) last = std::max(last, (long)i);
    pages.insert((size_t)last + 1, post);
    return post;
}

void App::postDateChanged(Json pg, std::optional<model::Date> old) {
    auto nw = model::postDate(pg);
    if (!nw) return;
    for (auto& el : pg.get("elements").arr()) {
        if (gs(el, "post_role") == "date" && el.get("text") == Json("Posted on " + model::formatDate(old))) {
            el.set("text", "Posted on " + model::formatDate(nw));
            el.set("rich", Json::array());
        }
    }
    refreshPages();
    redraw();
}

void App::duplicatePage() {
    pushUndo();
    Json pg = page().deepcopy();
    pg.set("id", model::uid());
    pg.set("title", gs(pg, "title") + " (copy)");
    pg.erase("role");  // only one Menu frame per site
    for (auto& el : pg.get("elements").arr()) model::renew(el);
    project.get("pages").insert(pageIdx + 1, pg);
    pageIdx++;
    select("");
    markDirty();
    refreshAll();
}

void App::renamePage() {
    auto name = askString(window(), "New page name:", gs(page(), "title"));
    if (name && !model::pyStrip(*name).empty()) {
        pushUndo();
        retitle(page(), model::pyStrip(*name));
        markDirty();
        refreshAll();
    }
}

void App::retitle(Json pg, const std::string& title) {
    std::string old = gs(pg, "title");
    pg.set("title", title);
    for (auto& el : pg.get("elements").arr())
        if (gs(el, "post_role") == "title" && el.get("text") == Json(old)) el.set("text", title);
    for (auto& p : project.get("pages").arr())  // "<< Back to My Blog" links
        for (auto& el : p.get("elements").arr())
            if (gs(el, "post_role") == "back" && el.get("target") == Json("page:" + gs(pg, "id")) &&
                el.get("text") == Json("<< Back to " + old))
                el.set("text", "<< Back to " + title);
}

void App::deletePage() {
    Json pg = page();
    auto content = model::contentPages(project);
    bool isContent = false;
    for (auto& c : content)
        if (c.same(pg)) isContent = true;
    if (content.size() == 1 && isContent) {
        showInfo(window(), "A web site needs at least one page!");
        return;
    }
    std::vector<Json> kids;
    if (gs(pg, "role") == "blog") kids = model::posts(project, pg);
    int ans = 0;
    if (!kids.empty()) {
        size_t n = kids.size();
        ans = askYesNoCancel(window(), "Delete the blog '" + gs(pg, "title") + "'?\n\nIt has " + std::to_string(n) +
                                           " post" + (n != 1 ? "s" : "") + ". Delete " + (n != 1 ? "them" : "it") +
                                           " too?\n\nYes: delete the posts as well\nNo: keep the posts as ordinary pages");
        if (ans < 0) return;
    } else if (!askYesNo(window(), "Delete the page '" + gs(pg, "title") + "'?")) {
        return;
    }
    pushUndo();
    if (gs(pg, "role") == "menu") project.set("frames", "off");
    Json pages = project.get("pages");
    for (auto& k : kids) {
        if (ans == 1) {
            long i = pages.indexOf(k);
            if (i >= 0) pages.eraseAt((size_t)i);
        } else {
            k.erase("blog");
        }
    }
    pageIdx = (int)pages.indexOf(pg);
    pages.eraseAt((size_t)pageIdx);
    pageIdx = std::max(0, pageIdx - 1);
    select("");
    markDirty();
    refreshAll();
}

void App::movePage(int d) {
    int i = pageIdx, j = pageIdx + d;
    Json pages = project.get("pages");
    if (0 <= j && j < (int)pages.size()) {
        pushUndo();
        std::swap(pages.arr()[i], pages.arr()[j]);
        pageIdx = j;
        markDirty();
        refreshAll();
        if (j == 0 || i == 0) hint("Note: the first page in the list is your home page (index.html).");
    }
}

void App::setTheme(const std::string& name) {
    if (!model::theme(name)) return;
    pushUndo();
    model::applyTheme(page(), name);
    markDirty();
    settingTheme_ = true;
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(themeCombo_), name.c_str());
    settingTheme_ = false;
    redraw();
    showProps();
    hint("Theme '" + name + "' applied to this page. (Themes > Apply to All Pages to match the rest)");
}

// ------------------------------------------------------------------ layouts and frames
void App::setLayout(const std::string& kind) {
    if (gs(page(), "layout", "none") == kind) return;
    pushUndo();
    page().set("layout", kind);
    markDirty();
    redraw();
    g_idle_add(
        [](gpointer d) -> gboolean {
            ((App*)d)->showProps();
            return G_SOURCE_REMOVE;
        },
        this);
    std::string label;
    for (auto& l : model::PAGE_LAYOUTS)
        if (l.key == kind) label = l.label;
    hint("Page layout: " + label + ". Change its colour, pattern and size below. Drop things on the sidebar like anywhere else.");
}

void App::navbarToSidebar() {
    model::Box side{};
    bool have = false;
    for (auto& b : model::layoutBoxes(page()))
        if (b.name == "side") {
            side = b;
            have = true;
        }
    if (!have) return;
    Json nav;
    for (auto& e : page().get("elements").arr())
        if (gs(e, "type") == "navbar") {
            nav = e;
            break;
        }
    pushUndo();
    if (nav.isNull()) {
        nav = model::newElement("navbar");
        page().get("elements").push(nav);
    }
    long long n = std::max<long long>(1, (long long)model::contentPages(project).size());
    nav.set("orientation", "vertical");
    nav.set("x", side.x0 + 12);
    nav.set("y", side.y0 + 20);
    nav.set("w", std::max(40, side.x1 - side.x0 - 24));
    nav.set("h", std::min<long long>(n * 44, side.y1 - side.y0 - 40));
    markDirty();
    redraw();
    select(gs(nav, "id"));
    drawSelection();
    showProps();
    hint("Nav Bar moved into the sidebar and turned to run downwards.");
}

void App::goToMenuPage() {
    Json menu = model::menuPage(project);
    if (!menu.isNull()) {
        pageIdx = (int)project.get("pages").indexOf(menu);
        select("");
        refreshAll();
    }
}

void App::setFrames(const std::string& mode) {
    Json proj = project;
    Json menu = model::menuPage(proj);
    std::string cur = !menu.isNull() ? gs(proj, "frames", "off") : "off";
    if (mode == cur) return;
    if (mode == "off") {
        if (!menu.isNull()) {
            int r = askYesNoCancel(window(),
                                   "Turn frames off.\n\nDelete the Menu page too?\n\nYes = delete it.  No = keep it as an "
                                   "ordinary page.");
            if (r < 0) return;
            pushUndo();
            if (r == 1) {
                proj.get("pages").eraseAt((size_t)proj.get("pages").indexOf(menu));
            } else {
                menu.erase("role");
                menu.set("width", !page().same(menu) ? page().get("width") : Json("800"));
            }
        } else {
            pushUndo();
        }
        proj.set("frames", "off");
        pageIdx = std::min(pageIdx, (int)proj.get("pages").size() - 1);
        select("");
        markDirty();
        refreshAll();
        hint("Frames are off. Each page stands on its own again.");
        return;
    }
    pushUndo();
    proj.set("frames", mode);
    Json home = model::contentPages(proj)[0];
    bool created = menu.isNull();
    if (created) {
        menu = model::newPage("Menu");
        for (const char* k : {"theme", "bg_pattern", "bg_image", "bg_mode", "bg_color", "text_color", "link_color",
                              "vlink_color", "heading_color", "font"})
            menu.set(k, home.get(k));
        menu.set("role", "menu");
        Json heading = model::newElement("heading", 0, 12);
        heading.set("text", "Menu");
        heading.set("size", 24);
        heading.set("effect", "shadow");
        menu.get("elements").push(heading);
        menu.get("elements").push(model::newElement("navbar"));
        proj.get("pages").push(menu);
    }
    long long n = std::max<long long>(1, (long long)model::contentPages(proj).size());
    Json heading, nav;
    for (auto& e : menu.get("elements").arr()) {
        if (heading.isNull() && gs(e, "type") == "heading") heading = e;
        if (nav.isNull() && gs(e, "type") == "navbar") nav = e;
    }
    if (mode == "left") {
        menu.set("width", "180");
        menu.set("height", std::max<long long>(600, n * 44 + 100));
        if (!heading.isNull()) {
            heading.set("x", 10);
            heading.set("y", 12);
            heading.set("w", 160);
            heading.set("h", 40);
        }
        if (!nav.isNull()) {
            nav.set("orientation", "vertical");
            nav.set("x", 15);
            nav.set("y", 70);
            nav.set("w", 150);
            nav.set("h", n * 44);
        }
    } else {
        menu.set("width", S(home.get("width")));
        menu.set("height", 110);
        if (!heading.isNull()) {
            heading.set("x", 20);
            heading.set("y", 8);
            heading.set("w", home.i("width") - 40);
            heading.set("h", 40);
        }
        if (!nav.isNull()) {
            nav.set("orientation", "horizontal");
            nav.set("x", 20);
            nav.set("y", 60);
            nav.set("w", home.i("width") - 40);
            nav.set("h", 40);
        }
    }
    markDirty();
    refreshAll();
    std::string label;
    for (auto& f : model::FRAME_MODES)
        if (f.key == mode) label = f.label;
    hint("Frames: " + label + ". " +
         (created ? "A 'Menu' page was added - it's the frame that stays put. Edit it in the Pages list." : ""));
}

void App::themeAllPages() {
    Json cur = page();
    size_t others = project.get("pages").size() - 1;
    if (!others) {
        hint("There's only one page, so it already has this look.");
        return;
    }
    std::string theme = cur.get("theme").truthy() ? gs(cur, "theme") : "(custom)";
    if (!askYesNo(window(), "Are you sure?\n\nThis gives " +
                                (others == 1 ? std::string("the other page") : "all " + std::to_string(others) + " other pages") +
                                " this page's theme (" + theme +
                                "): its background, colours, font and mouse effect.\n\n(You can undo it with Ctrl+Z.)"))
        return;
    pushUndo();
    for (auto& p : project.get("pages").arr())
        for (const char* k : {"theme", "bg_pattern", "bg_image", "bg_mode", "bg_fixed", "bg_color", "text_color",
                              "link_color", "vlink_color", "heading_color", "font", "effect"})
            p.set(k, cur.get(k));
    markDirty();
    hint("All pages now share this page's look.");
}

}  // namespace wm::gui
