// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// The Web Gallery window: search GifCities and browse Texture Station, then drag results straight
// onto the page.
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

#include "core/imageio.h"
#include "gui/app.h"
#include "site/model.h"
#include "site/online.h"

namespace wm::gui {

static constexpr int THUMB = 72;
static constexpr int COLS = 8;
// The texture grid shares its tab with the colour list, so it gets one column fewer to keep the
// window at its 760-pixel width with every tile in view.
static constexpr int TEX_COLS = 7;
static const char* const QUICK[] = {"under construction", "welcome", "new", "email", "flames", "star",
                                    "dancing", "cat", "dragon", "computer", "music", "rainbow",
                                    "alien", "skull", "counter", "button"};

// Shared with the worker threads, which may outlive the window.
struct GalleryState {
    std::mutex m;
    std::condition_variable cv;
    std::deque<std::function<void()>> jobs;
    std::atomic<bool> closed{false};
};

struct Thumb {
    std::vector<Image> frames;
    int duration = 100;
    int w = 0, h = 0;
};

static Thumb loadThumb(const std::string& url, bool texture) {
    std::string path = online::cached(url);
    Frames fr;
    std::string err;
    if (!loadFrames(path, fr, &err, texture ? 1 : 41)) throw std::runtime_error(err.empty() ? "cannot identify image file" : err);
    Thumb t;
    t.duration = std::max(30, fr.duration ? fr.duration : 100);
    t.w = fr.w;
    t.h = fr.h;
    for (auto& f : fr.frames) {
        Image im = f.convert(Mode::RGBA);
        if (texture)
            im = im.resize(THUMB, THUMB, Filter::Lanczos);
        else
            im.thumbnail(THUMB, THUMB, Filter::Lanczos);
        t.frames.push_back(im);
    }
    return t;
}

class WebGallery {
public:
    WebGallery(App* app, const std::string& tab);
    void show(const std::string& tab);
    GtkWidget* win;

private:
    App* app_;
    std::shared_ptr<GalleryState> st_;
    GtkWidget *nb_, *entry_, *gifGrid_, *gifScroll_, *gifStatus_, *moreBtn_, *catList_, *texGrid_, *texScroll_, *texStatus_;
    std::map<std::string, int> gen_{{"gif", 0}, {"tex", 0}}, count_{{"gif", 0}, {"tex", 0}};
    struct Anim {
        GtkWidget* image;
        std::vector<GdkPixbuf*> frames;
        int duration;
    };
    std::vector<Anim> anim_;
    int gifOffset_ = 0;
    std::optional<std::vector<std::pair<std::string, std::string>>> categories_;
    bool loadingCats_ = false;
    guint animTimer_ = 0;

    template <class R>
    void runBg(std::function<R()> fn, std::function<void(R*, const std::string&)> cb);
    void clear(GtkWidget* grid, GtkWidget* scroll, const std::string& kind);
    void addTile(GtkWidget* grid, const std::string& kind, const std::string& url, const Payload& p, const std::string& tip);
    void search(const std::string& word = "", bool more = false);
    void tabChanged(int page);
    void pickCategory();
    void close();
    bool animate();
};

static WebGallery* theGallery = nullptr;

template <class R>
void WebGallery::runBg(std::function<R()> fn, std::function<void(R*, const std::string&)> cb) {
    auto st = st_;
    std::lock_guard<std::mutex> lock(st->m);
    st->jobs.push_back([st, fn, cb] {
        auto* res = new std::optional<R>();
        std::string err;
        try {
            *res = fn();
        } catch (const std::exception& ex) {  // network trouble etc.
            err = ex.what();
            if (err.empty()) err = "error";
        }
        auto* done = new std::tuple<std::shared_ptr<GalleryState>, std::function<void(R*, const std::string&)>, std::optional<R>*, std::string>(
            st, cb, res, err);
        g_idle_add(
            [](gpointer d) -> gboolean {
                auto* q = (std::tuple<std::shared_ptr<GalleryState>, std::function<void(R*, const std::string&)>, std::optional<R>*, std::string>*)d;
                auto& [s, f, r, e] = *q;
                if (!s->closed) f(r->has_value() ? &**r : nullptr, e);
                delete r;
                delete q;
                return G_SOURCE_REMOVE;
            },
            done);
    });
    st->cv.notify_one();
}

static GtkWidget* gridIn(GtkWidget** scrollOut) {
    GtkWidget* sw = gtk_scrolled_window_new(nullptr, nullptr);
    // scrolling sideways if ever needed, rather than letting the grid widen the window
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(sw), GTK_SHADOW_IN);
    GtkWidget* g = gtk_grid_new();
    // keep the grid at the top left, inside a box that fills the whole scroll area so all of it gets painted
    GtkWidget* fill = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(row), g, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(fill), row, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(sw), fill);
    *scrollOut = sw;
    return g;
}

WebGallery::WebGallery(App* app, const std::string& tab) : app_(app), st_(std::make_shared<GalleryState>()) {
    for (int i = 0; i < 6; i++) {
        std::thread([st = st_] {
            while (true) {
                std::function<void()> job;
                {
                    std::unique_lock<std::mutex> lock(st->m);
                    st->cv.wait(lock, [&] { return st->closed || !st->jobs.empty(); });
                    if (st->closed) return;
                    job = std::move(st->jobs.front());
                    st->jobs.pop_front();
                }
                job();
            }
        }).detach();
    }
    win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), "Web Gallery - WebMaker 98");
    gtk_window_set_default_size(GTK_WINDOW(win), 760, 640);
    gtk_window_set_transient_for(GTK_WINDOW(win), app->window());
    gtk_window_set_icon(GTK_WINDOW(win), gtk_window_get_icon(app->window()));
    GtkWidget* outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(win), outer);
    gtk_box_pack_start(GTK_BOX(outer), titleBar("Web Gallery  -  drag anything onto your page"), FALSE, FALSE, 0);
    nb_ = gtk_notebook_new();
    gtk_container_set_border_width(GTK_CONTAINER(nb_), 3);
    gtk_box_pack_start(GTK_BOX(outer), nb_, TRUE, TRUE, 0);

    // ---- GifCities
    GtkWidget* f = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_notebook_append_page(GTK_NOTEBOOK(nb_), f, gtk_label_new("  GifCities - GeoCities GIF search  "));
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_container_set_border_width(GTK_CONTAINER(row), 4);
    GtkWidget* l = gtk_label_new("Search for GIFs:");
    gtk_style_context_add_class(gtk_widget_get_style_context(l), "bold");
    gtk_box_pack_start(GTK_BOX(row), l, FALSE, FALSE, 0);
    entry_ = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(entry_), 34);
    gtk_box_pack_start(GTK_BOX(row), entry_, FALSE, FALSE, 0);
    g_signal_connect(entry_, "activate", WMCB(+[](GtkEntry*, gpointer d) { ((WebGallery*)d)->search(); }), this);
    gtk_box_pack_start(GTK_BOX(row), bevelButton("Search", [this] { search(); }), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(f), row, FALSE, FALSE, 0);
    GtkWidget* quick = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(quick), GTK_SELECTION_NONE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(quick), 40);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(quick), 2);
    gtk_widget_set_margin_start(quick, 4);
    gtk_widget_set_margin_end(quick, 4);
    gtk_container_add(GTK_CONTAINER(quick), gtk_label_new("Try:"));
    for (const char* word : QUICK) {
        GtkWidget* ev = gtk_event_box_new();
        GtkWidget* lab = gtk_label_new(word);
        gtk_style_context_add_class(gtk_widget_get_style_context(lab), "weblink");
        gtk_container_add(GTK_CONTAINER(ev), lab);
        g_object_set_data(G_OBJECT(ev), "word", (gpointer)word);
        g_signal_connect(ev, "button-press-event", WMCB(+[](GtkWidget* w, GdkEvent*, gpointer d) -> gboolean {
                             ((WebGallery*)d)->search((const char*)g_object_get_data(G_OBJECT(w), "word"));
                             return TRUE;
                         }),
                         this);
        g_signal_connect(ev, "realize", WMCB(+[](GtkWidget* w, gpointer) {
                             GdkCursor* c = gdk_cursor_new_from_name(gtk_widget_get_display(w), "pointer");
                             gdk_window_set_cursor(gtk_widget_get_window(w), c);
                             if (c) g_object_unref(c);
                         }),
                         nullptr);
        gtk_container_add(GTK_CONTAINER(quick), ev);
    }
    gtk_box_pack_start(GTK_BOX(f), quick, FALSE, FALSE, 0);
    gifGrid_ = gridIn(&gifScroll_);
    gtk_container_set_border_width(GTK_CONTAINER(gifScroll_), 4);
    gtk_box_pack_start(GTK_BOX(f), gifScroll_, TRUE, TRUE, 0);
    GtkWidget* bottom = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_margin_start(bottom, 4);
    gtk_widget_set_margin_end(bottom, 4);
    gtk_widget_set_margin_bottom(bottom, 4);
    gifStatus_ = gtk_label_new(
        "Type something and press Search. Millions of GIFs rescued from GeoCities by the Internet Archive.");
    gtk_label_set_xalign(GTK_LABEL(gifStatus_), 0);
    gtk_label_set_ellipsize(GTK_LABEL(gifStatus_), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(bottom), gifStatus_, TRUE, TRUE, 0);
    moreBtn_ = bevelButton("More results >>", [this] { search("", true); });
    gtk_widget_set_sensitive(moreBtn_, FALSE);
    gtk_box_pack_end(GTK_BOX(bottom), moreBtn_, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(f), bottom, FALSE, FALSE, 0);

    // ---- Texture Station
    GtkWidget* t = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_container_set_border_width(GTK_CONTAINER(t), 4);
    gtk_notebook_append_page(GTK_NOTEBOOK(nb_), t, gtk_label_new("  Texture Station - tiling backgrounds  "));
    GtkWidget* left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget* cl = gtk_label_new("Colours:");
    gtk_label_set_xalign(GTK_LABEL(cl), 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(cl), "bold");
    gtk_box_pack_start(GTK_BOX(left), cl, FALSE, FALSE, 0);
    GtkWidget* csw = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(csw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(csw), GTK_SHADOW_IN);
    gtk_widget_set_size_request(csw, 150, -1);
    catList_ = gtk_list_box_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(catList_), "listbox");
    gtk_container_add(GTK_CONTAINER(csw), catList_);
    gtk_box_pack_start(GTK_BOX(left), csw, TRUE, TRUE, 0);
    g_signal_connect(catList_, "row-selected", WMCB(+[](GtkListBox*, GtkListBoxRow*, gpointer d) {
                         ((WebGallery*)d)->pickCategory();
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(t), left, FALSE, FALSE, 0);
    GtkWidget* right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    texGrid_ = gridIn(&texScroll_);
    gtk_box_pack_start(GTK_BOX(right), texScroll_, TRUE, TRUE, 0);
    texStatus_ = gtk_label_new("Loading Texture Station...");
    gtk_label_set_xalign(GTK_LABEL(texStatus_), 0);
    gtk_label_set_ellipsize(GTK_LABEL(texStatus_), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(right), texStatus_, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(t), right, TRUE, TRUE, 0);

    GtkWidget* note = gtk_label_new(
        "Drag a GIF onto the page (drop it on a Picture to swap it). Drag a texture onto the page to make it the "
        "background. Double-click also works.");
    gtk_label_set_xalign(GTK_LABEL(note), 0);
    gtk_label_set_line_wrap(GTK_LABEL(note), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(note), "hint");
    gtk_widget_set_margin_start(note, 6);
    gtk_widget_set_margin_end(note, 6);
    gtk_widget_set_margin_bottom(note, 4);
    gtk_box_pack_start(GTK_BOX(outer), note, FALSE, FALSE, 0);
    g_signal_connect(nb_, "switch-page", WMCB(+[](GtkNotebook*, GtkWidget*, guint page, gpointer d) {
                         ((WebGallery*)d)->tabChanged((int)page);
                     }),
                     this);
    g_signal_connect(win, "delete-event", WMCB(+[](GtkWidget*, GdkEvent*, gpointer d) -> gboolean {
                         ((WebGallery*)d)->close();
                         return TRUE;
                     }),
                     this);
    animTimer_ = g_timeout_add(90, [](gpointer d) -> gboolean { return ((WebGallery*)d)->animate(); }, this);
    gtk_widget_show_all(win);
    show(tab);
}

void WebGallery::show(const std::string& tab) {
    gtk_notebook_set_current_page(GTK_NOTEBOOK(nb_), tab == "gif" ? 0 : 1);
    gtk_window_present(GTK_WINDOW(win));
    if (tab == "gif") gtk_widget_grab_focus(entry_);
}

void WebGallery::close() {
    st_->closed = true;
    st_->cv.notify_all();
    if (animTimer_) g_source_remove(animTimer_);
    animTimer_ = 0;
    for (auto& a : anim_) {
        for (auto* pb : a.frames) g_object_unref(pb);
        g_object_unref(a.image);
    }
    anim_.clear();
    theGallery = nullptr;
    gtk_widget_destroy(win);
    delete this;
}

bool WebGallery::animate() {
    double t = g_get_real_time() / 1000.0;
    std::vector<Anim> alive;
    for (auto& a : anim_) {
        if (gtk_widget_get_parent(a.image)) {
            gtk_image_set_from_pixbuf(GTK_IMAGE(a.image), a.frames[(size_t)((long long)(t / a.duration) % (long long)a.frames.size())]);
            alive.push_back(a);
        } else {
            for (auto* pb : a.frames) g_object_unref(pb);
            g_object_unref(a.image);
        }
    }
    anim_ = alive;
    return G_SOURCE_CONTINUE;
}

void WebGallery::clear(GtkWidget* grid, GtkWidget* scroll, const std::string& kind) {
    GList* kids = gtk_container_get_children(GTK_CONTAINER(grid));
    for (GList* k = kids; k; k = k->next) gtk_widget_destroy(GTK_WIDGET(k->data));
    g_list_free(kids);
    count_[kind] = 0;
    gen_[kind]++;
    gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll)), 0);
}

void WebGallery::addTile(GtkWidget* grid, const std::string& kind, const std::string& url, const Payload& p,
                         const std::string& tip) {
    int n = count_[kind]++;
    GtkWidget* ev = gtk_event_box_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(ev), "webtile");
    gtk_widget_set_size_request(ev, THUMB + 6, THUMB + 6);
    GtkWidget* image = gtk_image_new();
    gtk_widget_set_size_request(image, THUMB, THUMB);
    gtk_container_add(GTK_CONTAINER(ev), image);
    gtk_widget_set_tooltip_text(ev, tip.c_str());
    gtk_widget_set_margin_start(ev, 2);
    gtk_widget_set_margin_end(ev, 2);
    gtk_widget_set_margin_top(ev, 2);
    gtk_widget_set_margin_bottom(ev, 2);
    app_->attachDrag(ev, p, image, "", false);
    int cols = kind == "tex" ? TEX_COLS : COLS;
    gtk_grid_attach(GTK_GRID(grid), ev, n % cols, n / cols, 1, 1);
    gtk_widget_show_all(ev);
    int gen = gen_[kind];
    g_object_ref(ev);
    bool texture = kind == "tex";
    std::string k = kind;
    runBg<Thumb>([url, texture] { return loadThumb(url, texture); },
                 [this, ev, image, gen, k, tip](Thumb* res, const std::string& err) {
                     bool alive = gtk_widget_get_parent(ev) != nullptr;
                     if (gen == gen_[k] && alive) {
                         if (!err.empty() || !res || res->frames.empty()) {
                             GtkWidget* x = gtk_label_new("x");
                             gtk_container_remove(GTK_CONTAINER(ev), image);
                             gtk_container_add(GTK_CONTAINER(ev), x);
                             gtk_widget_show(x);
                             gtk_widget_set_tooltip_text(ev, ("Couldn't load this one: " + err).c_str());
                         } else {
                             std::vector<GdkPixbuf*> frames;
                             for (auto& f : res->frames) frames.push_back(toPixbuf(f));
                             gtk_image_set_from_pixbuf(GTK_IMAGE(image), frames[0]);
                             gtk_widget_set_tooltip_text(
                                 ev, (tip + "\n" + std::to_string(res->w) + " x " + std::to_string(res->h) + " pixels").c_str());
                             if (frames.size() > 1) {
                                 g_object_ref(image);
                                 anim_.push_back({image, frames, res->duration});
                             } else {
                                 for (auto* pb : frames) g_object_unref(pb);
                             }
                         }
                     }
                     g_object_unref(ev);
                 });
}

void WebGallery::search(const std::string& word, bool more) {
    if (!word.empty()) gtk_entry_set_text(GTK_ENTRY(entry_), word.c_str());
    std::string query = model::pyStrip(gtk_entry_get_text(GTK_ENTRY(entry_)));
    if (query.empty()) return;
    if (!more) {
        clear(gifGrid_, gifScroll_, "gif");
        gifOffset_ = 0;
    }
    gtk_widget_set_sensitive(moreBtn_, FALSE);
    gtk_label_set_text(GTK_LABEL(gifStatus_), ("Searching GifCities for '" + query + "'...").c_str());
    int gen = gen_["gif"], off = gifOffset_;
    using Res = std::pair<std::vector<online::GifResult>, bool>;
    runBg<Res>(
        [query, off] {
            bool hasMore = false;
            auto items = online::gifcitiesSearch(query, off, 60, hasMore);
            return Res{items, hasMore};
        },
        [this, gen, query](Res* res, const std::string& err) {
            if (gen != gen_["gif"]) return;
            if (!err.empty() || !res) {
                gtk_label_set_text(GTK_LABEL(gifStatus_), ("Couldn't reach GifCities (" + err + "). Are you online?").c_str());
                return;
            }
            for (auto& it : res->first) {
                std::string tip = "Drag onto your page";
                if (!it.page.empty()) {
                    gchar* cut = g_utf8_substring(it.page.c_str(), 0, 90);
                    tip += std::string("\nFound on: ") + cut;
                    g_free(cut);
                }
                addTile(gifGrid_, "gif", it.url, {"webimg", it.url}, tip);
            }
            gifOffset_ += (int)res->first.size();
            gtk_widget_set_sensitive(moreBtn_, res->second);
            if (!count_["gif"])
                gtk_label_set_text(GTK_LABEL(gifStatus_), ("No GIFs found for '" + query + "'. Try another word!").c_str());
            else
                gtk_label_set_text(GTK_LABEL(gifStatus_), (std::to_string(count_["gif"]) + " GIFs for '" + query +
                                                           "'. Drag one onto your page.")
                                                              .c_str());
        });
}

void WebGallery::tabChanged(int page) {
    if (page == 1 && !categories_ && !loadingCats_) {
        loadingCats_ = true;
        using Res = std::vector<std::pair<std::string, std::string>>;
        runBg<Res>([] { return online::textureCategories(); },
                   [this](Res* res, const std::string& err) {
                       loadingCats_ = false;
                       if (!err.empty() || !res) {
                           gtk_label_set_text(GTK_LABEL(texStatus_), ("Couldn't reach Texture Station (" + err + ").").c_str());
                           return;
                       }
                       categories_ = *res;
                       for (auto& [label, url] : *res) {
                           GtkWidget* l = gtk_label_new((" " + label).c_str());
                           gtk_label_set_xalign(GTK_LABEL(l), 0);
                           gtk_list_box_insert(GTK_LIST_BOX(catList_), l, -1);
                       }
                       gtk_widget_show_all(catList_);
                       if (!res->empty())
                           gtk_list_box_select_row(GTK_LIST_BOX(catList_), gtk_list_box_get_row_at_index(GTK_LIST_BOX(catList_), 0));
                   });
    }
}

void WebGallery::pickCategory() {
    GtkListBoxRow* r = gtk_list_box_get_selected_row(GTK_LIST_BOX(catList_));
    if (!r || !categories_ || categories_->empty()) return;
    auto [label, url] = (*categories_)[gtk_list_box_row_get_index(r)];
    clear(texGrid_, texScroll_, "tex");
    gtk_label_set_text(GTK_LABEL(texStatus_), ("Loading '" + label + "' textures...").c_str());
    int gen = gen_["tex"];
    std::string lbl = label, u = url;
    runBg<std::vector<std::string>>([u] { return online::textureList(u); },
                                    [this, gen, lbl](std::vector<std::string>* res, const std::string& err) {
                                        if (gen != gen_["tex"]) return;
                                        if (!err.empty() || !res) {
                                            gtk_label_set_text(GTK_LABEL(texStatus_), ("Couldn't load textures (" + err + ").").c_str());
                                            return;
                                        }
                                        for (auto& x : *res)
                                            addTile(texGrid_, "tex", x, {"webbg", x}, "Drag onto the page to make it the background");
                                        gtk_label_set_text(GTK_LABEL(texStatus_),
                                                           (std::to_string(res->size()) + " '" + lbl +
                                                            "' textures from Texture Station (1996). Drag one onto your page.")
                                                               .c_str());
                                    });
}

void openWebGallery(App* app, const std::string& tab) {
    if (theGallery) {
        theGallery->show(tab);
        return;
    }
    theGallery = new WebGallery(app, tab);
}

}  // namespace wm::gui
