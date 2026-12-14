// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// The page canvas: zoom, page background and layout, selection, mouse and the drawing helpers.
#include <cmath>
#include <sys/stat.h>

#include "core/imageio.h"
#include "gui/app.h"
#include "site/art.h"
#include "site/model.h"

namespace wm::gui {

using model::gs;

// ------------------------------------------------------------------ fonts and text
static const std::map<std::string, std::vector<std::string>> FONT_FALLBACK = {
    {"Comic Sans MS", {"Comic Sans MS", "Comic Neue", "Comic Relief", "Purisa", "DejaVu Sans"}},
    {"Times New Roman", {"Times New Roman", "Liberation Serif", "DejaVu Serif", "Times"}},
    {"Arial", {"Arial", "Liberation Sans", "DejaVu Sans", "Helvetica"}},
    {"Arial Black", {"Arial Black", "Liberation Sans", "DejaVu Sans"}},
    {"Courier New", {"Courier New", "Liberation Mono", "DejaVu Sans Mono", "Courier"}},
    {"Impact", {"Impact", "Anton", "DejaVu Sans Condensed", "DejaVu Sans"}},
    {"Verdana", {"Verdana", "DejaVu Sans", "Liberation Sans"}},
    {"Georgia", {"Georgia", "DejaVu Serif", "Liberation Serif"}},
    {"Trebuchet MS", {"Trebuchet MS", "DejaVu Sans", "Liberation Sans"}},
};

static const std::set<std::string>& installedFamilies() {
    static std::set<std::string> fams = [] {
        std::set<std::string> out;
        PangoFontMap* map = pango_cairo_font_map_get_default();
        PangoFontFamily** list = nullptr;
        int n = 0;
        pango_font_map_list_families(map, &list, &n);
        for (int i = 0; i < n; i++) out.insert(pango_font_family_get_name(list[i]));
        g_free(list);
        return out;
    }();
    return fams;
}

std::string App::fontFamily(const std::string& famIn) const {
    std::string fam = famIn.empty() ? gs(page(), "font") : famIn;
    auto it = FONT_FALLBACK.find(fam);
    const auto& fams = installedFamilies();
    if (it != FONT_FALLBACK.end()) {
        for (auto& c : it->second)
            if (fams.count(c)) return c;
    } else if (fams.count(fam)) {
        return fam;
    }
    return fam.empty() ? "DejaVu Sans" : fam;
}

static PangoLayout* makeLayout(cairo_t* cr, const std::string& text, const App::FontArgs& f, const std::string& family) {
    PangoLayout* l = pango_cairo_create_layout(cr);
    PangoFontDescription* d = pango_font_description_new();
    pango_font_description_set_family(d, family.c_str());
    pango_font_description_set_absolute_size(d, std::max(4.0, std::floor(f.px)) * PANGO_SCALE);
    pango_font_description_set_weight(d, f.bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
    pango_font_description_set_style(d, f.italic ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL);
    pango_layout_set_font_description(l, d);
    pango_font_description_free(d);
    if (f.underline) {
        PangoAttrList* attrs = pango_attr_list_new();
        pango_attr_list_insert(attrs, pango_attr_underline_new(PANGO_UNDERLINE_SINGLE));
        pango_layout_set_attributes(l, attrs);
        pango_attr_list_unref(attrs);
    }
    pango_layout_set_text(l, text.c_str(), (int)text.size());
    return l;
}

double App::measure(cairo_t* cr, const std::string& t, const FontArgs& f) {
    if (t.empty()) return 0;
    PangoLayout* l = makeLayout(cr, t, f, fontFamily(f.fam));
    PangoRectangle log;
    pango_layout_get_pixel_extents(l, nullptr, &log);
    g_object_unref(l);
    return log.width;
}

double App::linespace(cairo_t* cr, const FontArgs& f) {
    PangoLayout* l = makeLayout(cr, "Ag", f, fontFamily(f.fam));
    PangoRectangle log;
    pango_layout_get_pixel_extents(l, nullptr, &log);
    g_object_unref(l);
    return log.height;
}

// Like a Tk canvas text item: the block of (wrapped) text placed by its anchor point.
void App::text(cairo_t* cr, double x, double y, const std::string& s, const FontArgs& f, const std::string& color,
               const std::string& anchor, double width, const std::string& justify) {
    if (s.empty()) return;
    PangoLayout* l = makeLayout(cr, s, f, fontFamily(f.fam));
    if (width > 0) {
        pango_layout_set_width(l, (int)(std::max(1.0, width) * PANGO_SCALE));
        pango_layout_set_wrap(l, PANGO_WRAP_WORD_CHAR);
    }
    pango_layout_set_alignment(l, justify == "center"  ? PANGO_ALIGN_CENTER
                                  : justify == "right" ? PANGO_ALIGN_RIGHT
                                                       : PANGO_ALIGN_LEFT);
    PangoRectangle log;
    pango_layout_get_pixel_extents(l, nullptr, &log);
    double w = log.width, h = log.height;
    double ax = x, ay = y;
    const std::string a = anchor == "center" ? "" : anchor;  // n, ne, e, se, s, sw, w, nw or the middle
    if (a.find('w') != std::string::npos)
        ax = x;
    else if (a.find('e') != std::string::npos)
        ax = x - w;
    else
        ax = x - w / 2;
    if (a.find('n') != std::string::npos)
        ay = y;
    else if (a.find('s') != std::string::npos)
        ay = y - h;
    else
        ay = y - h / 2;
    setRgb(cr, color);
    cairo_move_to(cr, std::round(ax - log.x), std::round(ay - log.y));
    pango_cairo_show_layout(cr, l);
    g_object_unref(l);
}

void App::centerText(cairo_t* cr, double x0, double y0, double x1, double y1, const std::string& s, const FontArgs& f,
                     const std::string& fill, const std::string& align, const std::string& shadow) {
    std::string anchor = align == "left" ? "w" : align == "right" ? "e" : "center";
    double x = align == "left" ? x0 + 2 : align == "right" ? x1 - 2 : (x0 + x1) / 2;
    double y = (y0 + y1) / 2;
    if (!shadow.empty()) text(cr, x + 1, y + 1, s, f, shadow, anchor, std::max(1.0, x1 - x0), align);
    text(cr, x, y, s, f, fill, anchor, std::max(1.0, x1 - x0), align);
}

std::vector<std::string> App::wrapLines(cairo_t* cr, const std::string& s, const FontArgs& f, double width) {
    std::vector<std::string> lines;
    size_t a = 0;
    while (true) {
        size_t b = s.find('\n', a);
        std::string para = s.substr(a, b == std::string::npos ? std::string::npos : b - a);
        std::string cur;
        bool have = false;
        size_t p = 0;
        while (true) {
            size_t q = para.find(' ', p);
            std::string w = para.substr(p, q == std::string::npos ? std::string::npos : q - p);
            std::string trial = have ? cur + " " + w : w;
            if (measure(cr, trial, f) <= width || !have) {
                cur = trial;
            } else {
                lines.push_back(cur);
                cur = w;
            }
            have = true;
            if (q == std::string::npos) break;
            p = q + 1;
        }
        lines.push_back(cur);
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return lines;
}

static void hline(cairo_t* cr, double x0, double x1, double y) {
    double a = std::floor(std::min(x0, x1)), b = std::floor(std::max(x0, x1));
    cairo_rectangle(cr, a, std::floor(y), b - a + 1, 1);
}
static void vline(cairo_t* cr, double x, double y0, double y1) {
    double a = std::floor(std::min(y0, y1)), b = std::floor(std::max(y0, y1));
    cairo_rectangle(cr, std::floor(x), a, 1, b - a + 1);
}

void App::bevel(cairo_t* cr, double x0, double y0, double x1, double y1, bool raised, int width, const char* fill,
                const std::string& light, const std::string& dark) {
    if (fill) {
        setRgb(cr, fill);
        cairo_rectangle(cr, x0, y0, x1 - x0, y1 - y0);
        cairo_fill(cr);
    }
    const std::string& tl = raised ? light : dark;
    const std::string& br = raised ? dark : light;
    for (int i = 0; i < width; i++) {
        setRgb(cr, tl);
        vline(cr, x0 + i, y1 - i, y0 + i);
        hline(cr, x0 + i, x1 - i, y0 + i);
        cairo_fill(cr);
        setRgb(cr, br);
        hline(cr, x0 + i, x1 - i, y1 - i);
        vline(cr, x1 - i, y1 - i, y0 + i);
        cairo_fill(cr);
    }
}

void App::paintPics(cairo_t* cr, const PicsPtr& p, double x, double y, double t, double w, double h) {
    if (!p || p->frames.empty()) return;
    size_t i = p->frames.size() < 2 ? 0 : (size_t)((long long)(t / std::max(20, p->duration)) % (long long)p->frames.size());
    cairo_save(cr);
    if (w > 0 && h > 0 && (w != p->w || h != p->h)) {
        cairo_translate(cr, x, y);
        cairo_scale(cr, w / std::max(1, p->w), h / std::max(1, p->h));
        cairo_set_source_surface(cr, p->frames[i], 0, 0);
    } else {
        cairo_set_source_surface(cr, p->frames[i], std::round(x), std::round(y));
    }
    cairo_paint(cr);
    cairo_restore(cr);
}

Pics::~Pics() {
    for (auto* s : frames) cairo_surface_destroy(s);
}

PicsPtr App::photo(const std::string& key, const std::function<PicsPtr()>& make) {
    auto it = photos_.find(key);
    if (it != photos_.end()) return it->second;
    if (photos_.size() > 400) photos_.clear();
    PicsPtr p = make();
    photos_[key] = p;
    return p;
}

PicsPtr App::framesPhotos(const std::string& key, const std::vector<Image>& frames, int w, int h, bool smooth,
                          int duration) {
    return photo(key, [&] {
        auto p = std::make_shared<Pics>();
        p->w = std::max(1, w);
        p->h = std::max(1, h);
        p->duration = duration;
        for (auto& f : frames)
            p->frames.push_back(toSurface(f.convert(Mode::RGBA).resize(p->w, p->h, smooth ? Filter::Lanczos : Filter::Nearest)));
        return p;
    });
}

// ------------------------------------------------------------------ geometry
std::pair<double, double> App::pageOrigin() const {
    int cw = gtk_widget_get_allocated_width(scroller_);
    int W = (int)(page().i("width") * zoom);
    return {(double)std::max(PAD, (int)std::floor((cw - W) / 2.0)), (double)PAD};
}

std::pair<double, double> App::toCanvas(double x, double y) const {
    auto [ox, oy] = pageOrigin();
    return {ox + x * zoom, oy + y * zoom};
}

std::pair<double, double> App::toPage(double cx, double cy) const {
    auto [ox, oy] = pageOrigin();
    return {(cx - ox) / zoom, (cy - oy) / zoom};
}

void App::updateScrollRegion(int forHeight) {
    int w = (int)(page().i("width") * zoom) + 2 * PAD;
    long long ph = std::max<long long>(forHeight, page().i("height"));
    int h = (int)(ph * zoom) + 2 * PAD;
    int vw = gtk_widget_get_allocated_width(scroller_), vh = gtk_widget_get_allocated_height(scroller_);
    int cw = std::max(w, vw - 2), ch = std::max(h, vh - 2);
    int curW, curH;
    gtk_widget_get_size_request(canvas_, &curW, &curH);
    if (curW != w || curH != h) gtk_widget_set_size_request(canvas_, w, h);
    (void)cw;
    (void)ch;
}

long long App::snapv(double v) const {
    long long r = (long long)std::nearbyint(v);
    return snap ? (long long)std::nearbyint(r / (double)GRID) * GRID : r;
}

void App::growPage(Json el) {
    Json p = page();
    long long bottom = el.i("y") + el.i("h") + 40;
    if (bottom > p.i("height")) p.set("height", (bottom + 99) / 100 * 100);
}
void App::grow(const Json& el) { growPage(el); }

static constexpr int MIN_PAGE_H = 200, MAX_PAGE_H = 20000;

long long App::contentBottom() {
    long long m = MIN_PAGE_H;
    for (auto& el : page().get("elements").arr()) m = std::max(m, el.i("y") + el.i("h") + 40);
    return m;
}

void App::setPageHeight(long long h, const std::string& msg) {
    h = std::max<long long>(MIN_PAGE_H, std::min<long long>(MAX_PAGE_H, h));
    if (h == page().i("height")) return;
    pushUndo();
    page().set("height", h);
    markDirty();
    redraw();
    if (selEl().isNull()) showProps();
    hint(!msg.empty() ? msg : "Page is now " + std::to_string(h) + " pixels long.");
}

void App::pageLonger() {
    long long next = std::min<long long>(MAX_PAGE_H, page().i("height") + 500);
    setPageHeight(page().i("height") + 500, "Added 500 pixels. The page is now " + std::to_string(next) +
                                                " pixels long. (You can also drag the handle under the page.)");
}

void App::pageFit() {
    long long h = (contentBottom() + 99) / 100 * 100;
    if (h == page().i("height")) hint("The page is already just long enough for what's on it.");
    setPageHeight(h, "Page fitted to its content: " + std::to_string(h) + " pixels long.");
}

bool App::pageGripHit(double cx, double cy) {
    auto [ox, oy] = pageOrigin();
    double bottom = oy + page().i("height") * zoom;
    return ox <= cx && cx <= ox + page().i("width") * zoom && bottom - 3 <= cy && cy <= bottom + 16;
}

// ------------------------------------------------------------------ zoom
void App::setZoom(double z, double ex, double ey) {
    z = std::max(ZOOMS.front(), std::min(ZOOMS.back(), z));
    gtk_label_set_text(GTK_LABEL(zoomLabel_), (std::to_string(pyRound(z * 100)) + "%").c_str());
    if (std::fabs(z - zoom) < 1e-6) return;
    GtkAdjustment* ha = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(scroller_));
    GtkAdjustment* va = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller_));
    if (ex < 0) {
        ex = gtk_widget_get_allocated_width(scroller_) / 2.0;
        ey = gtk_widget_get_allocated_height(scroller_) / 2.0;
    }
    auto [px, py] = toPage(ex + gtk_adjustment_get_value(ha), ey + gtk_adjustment_get_value(va));
    zoom = z;
    redraw();
    auto [cx, cy] = toCanvas(px, py);
    int w = (int)(page().i("width") * zoom) + 2 * PAD, h = (int)(page().i("height") * zoom) + 2 * PAD;
    gtk_adjustment_set_upper(ha, std::max<double>(w, gtk_adjustment_get_page_size(ha)));
    gtk_adjustment_set_upper(va, std::max<double>(h, gtk_adjustment_get_page_size(va)));
    gtk_adjustment_set_value(ha, std::max(0.0, cx - ex));
    gtk_adjustment_set_value(va, std::max(0.0, cy - ey));
    hint("Zoom " + std::to_string(pyRound(z * 100)) + "%  (Ctrl+mouse wheel to zoom, Ctrl+0 for 100%)");
}

void App::zoomStep(int d, double ex, double ey) {
    double cur = zoom, nxt = d > 0 ? ZOOMS.back() : ZOOMS.front();
    if (d > 0) {
        for (double z : ZOOMS)
            if (z > cur + 1e-6) {
                nxt = z;
                break;
            }
    } else {
        for (auto it = ZOOMS.rbegin(); it != ZOOMS.rend(); ++it)
            if (*it < cur - 1e-6) {
                nxt = *it;
                break;
            }
    }
    setZoom(nxt, ex, ey);
}

void App::zoomFit() {
    double avail = gtk_widget_get_allocated_width(scroller_) - 2 * PAD;
    setZoom(std::max(ZOOMS.front(), std::min(ZOOMS.back(), avail / std::max<long long>(1, page().i("width")))));
}

// ------------------------------------------------------------------ redraw
void App::redraw() {
    updateScrollRegion();
    gtk_widget_queue_draw(canvas_);
    drawSelection();
    refreshLayers();
}

void App::redrawElement(const Json& el) {
    bool on = false;
    for (auto& e : page().get("elements").arr())
        if (e.same(el)) on = true;
    if (!on) return;  // e.g. edited in a pop-out window while another page is showing
    gtk_widget_queue_draw(canvas_);
    drawSelection();
}

void App::drawSelection() {
    gtk_widget_queue_draw(canvas_);
    highlightLayers();
}

bool App::animates(const Json& el) const {
    if (el.get("hidden").truthy()) return false;
    std::string t = gs(el, "type");
    if (t == "marquee" || t == "blink" || t == "image" || t == "clipart" || t == "construction" || t == "email" ||
        t == "list" || t == "bloglist")
        return true;
    if (t == "countdown") return gs(el, "show") == "days + time";
    return false;
}

bool App::tick() {
    if (!canvas_) return G_SOURCE_CONTINUE;
    GtkAdjustment* ha = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(scroller_));
    GtkAdjustment* va = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller_));
    double vx = gtk_adjustment_get_value(ha), vy = gtk_adjustment_get_value(va);
    double vw = gtk_adjustment_get_page_size(ha), vh = gtk_adjustment_get_page_size(va);
    for (auto& el : page().get("elements").arr()) {
        if (!animates(el)) continue;
        auto [x0, y0] = toCanvas(el.d("x"), el.d("y"));
        double x1 = x0 + el.d("w") * zoom, y1 = y0 + el.d("h") * zoom;
        if (x1 < vx || x0 > vx + vw || y1 < vy || y0 > vy + vh) continue;
        // a little extra room for shadows and text that spills over the edges
        gtk_widget_queue_draw_area(canvas_, (int)x0 - 8, (int)y0 - 8, (int)(x1 - x0) + 16, (int)(y1 - y0) + 16);
    }
    return G_SOURCE_CONTINUE;
}

void App::canvasDraw(cairo_t* cr) {
    double t = (g_get_monotonic_time() / 1000.0) - t0_;
    Json pg = page();
    long long RW = pg.i("width"), RH = pg.i("height");
    double W = (int)(RW * zoom), H = (int)(RH * zoom);
    auto [ox, oy] = pageOrigin();
    setRgb(cr, "#008080");
    cairo_paint(cr);
    setRgb(cr, "#003030");
    cairo_rectangle(cr, ox + 6, oy + 6, W, H);
    cairo_fill(cr);
    drawPageBackground(cr, pg, ox, oy);
    drawLayout(cr, pg, ox, oy);
    setRgb(cr, "#000000");
    cairo_set_line_width(cr, 1);
    cairo_rectangle(cr, ox - 0.5, oy - 0.5, W + 1, H + 1);
    cairo_stroke(cr);
    if (showGrid) {
        double step = GRID * 4 * zoom;
        setRgb(cr, "#7f7f7f");
        double dash[] = {1, 3};
        cairo_set_dash(cr, dash, 2, 0);
        for (int n = 0; n * step < W; n++) {
            cairo_move_to(cr, std::floor(ox + n * step) + 0.5, oy);
            cairo_line_to(cr, std::floor(ox + n * step) + 0.5, oy + H);
        }
        for (int n = 0; n * step < H; n++) {
            cairo_move_to(cr, ox, std::floor(oy + n * step) + 0.5);
            cairo_line_to(cr, ox + W, std::floor(oy + n * step) + 0.5);
        }
        cairo_stroke(cr);
        cairo_set_dash(cr, nullptr, 0, 0);
    }
    double cx0, cy0, cx1, cy1;
    cairo_clip_extents(cr, &cx0, &cy0, &cx1, &cy1);
    for (auto& el : pg.get("elements").arr()) {
        auto [ex, ey] = toCanvas(el.d("x"), el.d("y"));
        double ew = el.d("w") * zoom, eh = el.d("h") * zoom;
        // skip what is well outside the area being repainted (text may spill over a little)
        double m = 40 + std::max(ew, eh) * 0.25;
        if (ex + ew + m < cx0 || ex - m > cx1 || ey + eh + m < cy0 || ey - m > cy1) continue;
        cairo_save(cr);
        drawElement(cr, el, t);
        cairo_restore(cr);
    }
    bool narrow = W < 420;  // not enough room beside the length handle: put the label under it
    FontArgs ui{"DejaVu Sans", 12, false, false, false};
    text(cr, narrow ? ox + W / 2 : ox + W - 4, oy + H + (narrow ? 18 : 4),
         model::pageFilenames(project)[gs(pg, "id")] + "  -  " + std::to_string(RW) + " x " + std::to_string(RH), ui,
         "#c0ffff", narrow ? "n" : "ne");
    // the length handle: drag it down to make the page longer
    double gx = ox + std::floor(W / 2);
    setRgb(cr, GRAY);
    cairo_rectangle(cr, gx - 46, oy + H + 3, 92, 11);
    cairo_fill_preserve(cr);
    setRgb(cr, "#000000");
    cairo_stroke(cr);
    setRgb(cr, "#808080");
    for (int d : {-3, 0, 3}) hline(cr, gx - 30, gx + 30, oy + H + 8 + d);
    cairo_fill(cr);
    if (W >= 520) text(cr, ox + 4, oy + H + 4, "drag the handle to change the page length", ui, "#c0ffff", "nw");
    drawSelectionMarks(cr);
    if (act_ && act_->mode == "length") {
        double y = oy + act_->newLen * zoom;
        setRgb(cr, "#ff0000");
        cairo_set_line_width(cr, 2);
        double dash[] = {6, 3};
        cairo_set_dash(cr, dash, 2, 0);
        cairo_move_to(cr, ox, y);
        cairo_line_to(cr, ox + RW * zoom, y);
        cairo_stroke(cr);
        cairo_set_dash(cr, nullptr, 0, 0);
        FontArgs b{"DejaVu Sans", 12, true, false, false};
        std::string label = " " + std::to_string(act_->newLen) + " px ";
        text(cr, ox + RW * zoom / 2, y - 4, label, b, "#ff0000", "s");
        text(cr, ox + RW * zoom / 2 + 1, y - 3, label, b, "#ffffff", "s");
    }
    if (act_ && act_->mode == "band" && act_->hasBox) {
        auto [x0, y0] = toCanvas(act_->box[0], act_->box[1]);
        auto [x1, y1] = toCanvas(act_->box[2], act_->box[3]);
        cairo_set_line_width(cr, 1);
        setRgb(cr, "#ffffff");
        cairo_rectangle(cr, std::floor(x0) + 0.5, std::floor(y0) + 0.5, std::floor(x1 - x0), std::floor(y1 - y0));
        cairo_stroke(cr);
        setRgb(cr, "#000080");
        double dash[] = {4, 3};
        cairo_set_dash(cr, dash, 2, 0);
        cairo_rectangle(cr, std::floor(x0) + 0.5, std::floor(y0) + 0.5, std::floor(x1 - x0), std::floor(y1 - y0));
        cairo_stroke(cr);
        cairo_set_dash(cr, nullptr, 0, 0);
    }
    if (!bloglistGrow_.empty() && !bloglistGrowQueued_) {
        // a Blog Posts list grew while being drawn: make room for it once drawing is done
        bloglistGrowQueued_ = true;
        g_idle_add(
            [](gpointer d) -> gboolean {
                App* a = (App*)d;
                a->bloglistGrowQueued_ = false;
                auto els = std::move(a->bloglistGrow_);
                a->bloglistGrow_.clear();
                for (auto& el : els) a->growPage(el);
                a->redraw();
                return G_SOURCE_REMOVE;
            },
            this);
    }
}

void App::drawPageBackground(cairo_t* cr, const Json& pg, double ox, double oy) {
    int W = (int)(pg.i("width") * zoom), H = (int)(pg.i("height") * zoom);
    std::string src = pg.get("bg_image").truthy() ? gs(pg, "bg_image") : gs(pg, "bg_pattern");
    std::string bgColor = gs(pg, "bg_color");
    PicsPtr bg;
    if (!src.empty() && src != "none") {
        std::string mode = gs(pg, "bg_mode", "tile");
        char zs[32];
        snprintf(zs, sizeof zs, "%g", zoom);
        std::string key = "bg|" + src + "|" + bgColor + "|" + std::to_string(W) + "|" + std::to_string(H) + "|" + zs + "|" + mode;
        bool own = pg.get("bg_image").truthy();
        std::string pattern = gs(pg, "bg_pattern");
        double z = zoom;
        bg = photo(key, [&]() -> PicsPtr {
            Image pic;
            if (own) {
                if (!loadImage(src, pic)) return nullptr;
                pic = pic.convert(Mode::RGB);
            } else {
                auto tile = art::background(pattern);
                if (!tile) return nullptr;
                pic = *tile;
            }
            Image img(Mode::RGB, std::max(1, W), std::max(1, H), colorOr(bgColor, rgb(255, 255, 255)));
            int pw = std::max(1, pic.w), ph = std::max(1, pic.h);
            if (mode == "stretch") {
                img = pic.resize(std::max(1, W), std::max(1, H), Filter::Lanczos);
            } else if (mode == "fill" || mode == "fit") {
                double k = mode == "fill" ? std::max(W / (double)pw, H / (double)ph) : std::min(W / (double)pw, H / (double)ph);
                Image big = pic.resize(std::max(1, pyRound(pw * k)), std::max(1, pyRound(ph * k)), Filter::Lanczos);
                img.paste(big, (int)std::floor((W - big.w) / 2.0), (int)std::floor((H - big.h) / 2.0));
            } else {  // tile / center / tile-x / tile-y use the picture at its real size
                if (z != 1)
                    pic = pic.resize(std::max(1, pyRound(pw * z)), std::max(1, pyRound(ph * z)),
                                     z > 1 ? Filter::Nearest : Filter::Lanczos);
                int tw = pic.w, th = pic.h;
                if (mode == "center") {
                    img.paste(pic, (int)std::floor((W - tw) / 2.0), (int)std::floor((H - th) / 2.0));
                } else {
                    bool tx = mode == "tile" || mode == "tile-x", ty = mode == "tile" || mode == "tile-y";
                    for (int x = 0; x < (tx ? W : 1); x += tw)
                        for (int y = 0; y < (ty ? H : 1); y += th) img.paste(pic, x, y);
                }
            }
            auto p = std::make_shared<Pics>();
            p->w = img.w;
            p->h = img.h;
            p->frames.push_back(toSurface(img));
            return p;
        });
    }
    if (bg) {
        paintPics(cr, bg, ox, oy, 0);
    } else {
        setRgb(cr, bgColor);
        cairo_rectangle(cr, ox, oy, W, H);
        cairo_fill(cr);
    }
}

void App::drawLayout(cairo_t* cr, const Json& pg, double ox, double oy) {
    if (gs(pg, "layout", "none") == "none") return;
    double z = zoom;
    std::string col = pg.str("side_color", "#000080");
    std::string edge = gs(pg, "side_edge", "ridge");
    int ew = model::edgeWidth(edge);
    int bw = ew ? std::max(1, pyRound(ew * z)) : 0;
    std::string pat = gs(pg, "side_pattern", "none");
    for (auto& b : model::layoutBoxes(pg)) {
        double X0 = ox + b.x0 * z, Y0 = oy + b.y0 * z, X1 = ox + b.x1 * z, Y1 = oy + b.y1 * z;
        setRgb(cr, col);
        cairo_rectangle(cr, X0, Y0, X1 - X0, Y1 - Y0);
        cairo_fill(cr);
        if (pat != "none") {
            int w = std::max(1, (int)(X1 - X0)), h = std::max(1, (int)(Y1 - Y0));
            char zs[32];
            snprintf(zs, sizeof zs, "%g", z);
            auto p = photo("sidepat|" + pat + "|" + col + "|" + std::to_string(w) + "|" + std::to_string(h) + "|" + zs, [&] {
                auto tile = art::background(pat);
                Image img(Mode::RGB, w, h, colorOr(col, rgb(0, 0, 128)));
                if (tile) {
                    Image t = *tile;
                    if (z != 1) t = t.resize(std::max(1, pyRound(t.w * z)), std::max(1, pyRound(t.h * z)), Filter::Nearest);
                    for (int x = 0; x < w; x += t.w)
                        for (int y = 0; y < h; y += t.h) img.paste(t, x, y);
                }
                auto p = std::make_shared<Pics>();
                p->w = w;
                p->h = h;
                p->frames.push_back(toSurface(img));
                return p;
            });
            paintPics(cr, p, X0, Y0, 0);
        }
        if (bw) {
            std::string light = shade(col, 1.55), dark = shade(col, 0.45);
            if (edge == "solid")
                light = dark = "#000000";
            else if (edge == "sunken")
                std::swap(light, dark);
            for (int i = 0; i < bw; i++) {
                bool flip = edge == "ridge" && i >= bw / 2.0;
                const std::string& lt = flip ? dark : light;
                const std::string& dk = flip ? light : dark;
                setRgb(cr, lt);
                vline(cr, X0 + i, Y1 - 1 - i, Y0 + i);
                hline(cr, X0 + i, X1 - 1 - i, Y0 + i);
                cairo_fill(cr);
                setRgb(cr, dk);
                vline(cr, X1 - 1 - i, Y0 + i, Y1 - 1 - i);
                hline(cr, X1 - 1 - i, X0 + i, Y1 - 1 - i);
                cairo_fill(cr);
            }
        }
    }
}

static void dashedRect(cairo_t* cr, double x0, double y0, double x1, double y1, const std::string& color,
                       std::vector<double> dash = {}) {
    cairo_set_line_width(cr, 1);
    setRgb(cr, color);
    if (!dash.empty()) cairo_set_dash(cr, dash.data(), (int)dash.size(), 0);
    cairo_rectangle(cr, std::floor(x0) + 0.5, std::floor(y0) + 0.5, std::floor(x1) - std::floor(x0),
                    std::floor(y1) - std::floor(y0));
    cairo_stroke(cr);
    cairo_set_dash(cr, nullptr, 0, 0);
}

void App::drawSelectionMarks(cairo_t* cr) {
    Json el = selEl();
    if (el.isNull()) return;
    auto group = selEls();
    if (group.size() > 1) {
        long long bx0 = LLONG_MAX, by0 = LLONG_MAX, bx1 = LLONG_MIN, by1 = LLONG_MIN;
        for (auto& g : group) {
            auto [x0, y0] = toCanvas(g.d("x"), g.d("y"));
            double x1 = x0 + g.d("w") * zoom, y1 = y0 + g.d("h") * zoom;
            dashedRect(cr, x0 - 1, y0 - 1, x1 + 1, y1 + 1, "#ffffff");
            dashedRect(cr, x0 - 1, y0 - 1, x1 + 1, y1 + 1,
                       g.get("locked").truthy() ? "#ff0000" : g.same(el) ? "#0000ff" : "#000000", {3, 3});
            bx0 = std::min(bx0, g.i("x"));
            by0 = std::min(by0, g.i("y"));
            bx1 = std::max(bx1, g.i("x") + g.i("w"));
            by1 = std::max(by1, g.i("y") + g.i("h"));
        }
        auto [x0, y0] = toCanvas(bx0, by0);
        auto [x1, y1] = toCanvas(bx1, by1);
        dashedRect(cr, x0 - 4, y0 - 4, x1 + 4, y1 + 4, "#ff00ff", {6, 3});
        return;
    }
    auto [x0, y0] = toCanvas(el.d("x"), el.d("y"));
    double x1 = x0 + el.d("w") * zoom, y1 = y0 + el.d("h") * zoom;
    dashedRect(cr, x0 - 1, y0 - 1, x1 + 1, y1 + 1, "#ffffff");
    dashedRect(cr, x0 - 1, y0 - 1, x1 + 1, y1 + 1, el.get("locked").truthy() ? "#ff0000" : "#000000", {3, 3});
    if (el.get("locked").truthy() || el.get("hidden").truthy()) return;
    for (auto& [name, pt] : handles(el)) {
        double hx = std::floor(pt.first), hy = std::floor(pt.second);
        setRgb(cr, NAVY);
        cairo_rectangle(cr, hx - HANDLE / 2.0, hy - HANDLE / 2.0, HANDLE, HANDLE);
        cairo_fill_preserve(cr);
        setRgb(cr, WHITE);
        cairo_set_line_width(cr, 1);
        cairo_stroke(cr);
    }
}

std::map<std::string, std::pair<double, double>> App::handles(const Json& el) const {
    auto [x0, y0] = toCanvas(el.d("x"), el.d("y"));
    double x1 = x0 + el.d("w") * zoom, y1 = y0 + el.d("h") * zoom;
    double xm = (x0 + x1) / 2, ym = (y0 + y1) / 2;
    return {{"nw", {x0, y0}}, {"n", {xm, y0}}, {"ne", {x1, y0}}, {"e", {x1, ym}},
            {"se", {x1, y1}}, {"s", {xm, y1}}, {"sw", {x0, y1}}, {"w", {x0, ym}}};
}

// ------------------------------------------------------------------ mouse
Json App::hit(double px, double py) {
    auto& els = page().get("elements").arr();
    for (auto it = els.rbegin(); it != els.rend(); ++it) {
        const Json& el = *it;
        if (el.get("hidden").truthy() || el.get("locked").truthy()) continue;
        double x = el.d("x"), y = el.d("y");
        if (x - 2 <= px && px <= x + el.d("w") + 2 && y - 2 <= py && py <= y + el.d("h") + 2) return el;
    }
    return Json();
}

std::string App::hitHandle(double cx, double cy) {
    Json el = selEl();
    if (el.isNull() || el.get("locked").truthy() || el.get("hidden").truthy()) return "";
    for (auto& [name, pt] : handles(el))
        if (std::fabs(cx - pt.first) <= HANDLE && std::fabs(cy - pt.second) <= HANDLE) return name;
    return "";
}

void App::setCursor(const char* name) {
    if (lastCursor_ == name) return;
    lastCursor_ = name;
    GdkWindow* w = gtk_widget_get_window(canvas_);
    if (!w) return;
    GdkCursor* c = gdk_cursor_new_from_name(gdk_window_get_display(w), name);
    gdk_window_set_cursor(w, c);
    if (c) g_object_unref(c);
}

static const char* handleCursor(const std::string& h) {
    if (h == "nw") return "nw-resize";
    if (h == "ne") return "ne-resize";
    if (h == "sw") return "sw-resize";
    if (h == "se") return "se-resize";
    if (h == "n") return "n-resize";
    if (h == "s") return "s-resize";
    if (h == "e") return "e-resize";
    return "w-resize";
}

bool App::onPress(GdkEventButton* e) {
    if (e->button == 3) {
        onContext(e);
        return true;
    }
    if (e->button != 1) return false;
    gtk_widget_grab_focus(canvas_);
    if (e->type == GDK_2BUTTON_PRESS) {
        auto [px, py] = toPage(e->x, e->y);
        onDouble(px, py);
        return true;
    }
    if (e->type != GDK_BUTTON_PRESS) return true;
    bool shift = e->state & GDK_SHIFT_MASK;
    std::string h = (shift || !extra_.empty()) ? "" : hitHandle(e->x, e->y);
    auto [px, py] = toPage(e->x, e->y);
    if (h.empty() && pageGripHit(e->x, e->y)) {
        Act a;
        a.mode = "length";
        a.start = a.newLen = (int)page().i("height");
        a.py = py;
        act_ = a;
        hint("Drag down to make the page longer, up to make it shorter.");
        return true;
    }
    Json el;
    if (!h.empty()) {
        el = selEl();
    } else {
        el = hit(px, py);
        if (el.isNull()) {  // empty spot: drag a box to select several things
            std::vector<std::string> base;
            if (shift)
                for (auto& x : selEls()) base.push_back(gs(x, "id"));
            if (!selected().empty() && !shift) selectNone();
            Act a;
            a.mode = "band";
            a.px = px;
            a.py = py;
            a.base = base;
            act_ = a;
            return true;
        }
        if (shift) {
            toggleSel(el);
            act_.reset();
            return true;
        }
        bool in = false;
        for (auto& x : selEls())
            if (gs(x, "id") == gs(el, "id")) in = true;
        if (!in) {
            select(gs(el, "id"));
            drawSelection();
            showProps();
        }
    }
    Act a;
    a.mode = h.empty() ? "move" : "resize";
    a.handle = h;
    a.el = el;
    a.px = px;
    a.py = py;
    if (!h.empty())
        a.group = {el};
    else
        for (auto& x : selEls())
            if (!x.get("locked").truthy()) a.group.push_back(x);
    for (auto& g : a.group) a.origs[gs(g, "id")] = {g.i("x"), g.i("y")};
    a.ox = el.i("x");
    a.oy = el.i("y");
    a.ow = el.i("w");
    a.oh = el.i("h");
    a.before = snapshot();
    act_ = a;
    return true;
}

bool App::onMotion(GdkEventMotion* e) {
    auto [px, py] = toPage(e->x, e->y);
    if (!act_) {
        gtk_label_set_text(GTK_LABEL(coords_),
                           ("x: " + std::to_string((long long)px) + "   y: " + std::to_string((long long)py)).c_str());
        std::string h = hitHandle(e->x, e->y);
        if (!h.empty())
            setCursor(handleCursor(h));
        else if (pageGripHit(e->x, e->y))
            setCursor("ns-resize");
        else if (!hit(px, py).isNull())
            setCursor("move");
        else
            setCursor("default");
        return false;
    }
    Act& a = *act_;
    if (a.mode == "length") {  // show where the new bottom will be; applied on release
        long long low = contentBottom();
        long long nw = (long long)std::max<double>({(double)low, (double)MIN_PAGE_H,
                                                    std::min<double>(MAX_PAGE_H, a.start + py - a.py)});
        nw = (nw + 9) / 10 * 10;
        a.newLen = (int)nw;
        a.changed = nw != a.start;
        std::string msg = "New page length: " + std::to_string(nw) + " pixels";
        if (nw == low && a.start + py - a.py < low) msg += "  (can't go shorter: items are in the way)";
        hint(msg);
        updateScrollRegion((int)nw);
        gtk_widget_queue_draw(canvas_);
        return true;
    }
    if (a.mode == "band") {
        a.box[0] = std::min(a.px, px);
        a.box[1] = std::min(a.py, py);
        a.box[2] = std::max(a.px, px);
        a.box[3] = std::max(a.py, py);
        a.hasBox = true;
        a.changed = true;
        gtk_widget_queue_draw(canvas_);
        return true;
    }
    double dx = px - a.px, dy = py - a.py;
    Json el = a.el;
    if (a.mode == "move") {
        long long nx = snapv(a.ox + dx), ny = snapv(a.oy + dy);
        if (nx == el.i("x") && ny == el.i("y")) return true;
        long long ddx = nx - a.ox, ddy = ny - a.oy;
        for (auto& g : a.group) {
            auto o = a.origs[gs(g, "id")];
            g.set("x", o.first + ddx);
            g.set("y", o.second + ddy);
        }
        if (el.get("locked").truthy()) {  // dragging a locked item in a group moves only the others
            el.set("x", a.ox);
            el.set("y", a.oy);
        }
        hint("Moving...  (tip: arrow keys nudge, Shift+arrows nudge further)");
    } else {
        const std::string& h = a.handle;
        double x0 = a.ox, y0 = a.oy, x1 = a.ox + a.ow, y1 = a.oy + a.oh;
        if (h.find('w') != std::string::npos) x0 = std::min<double>(snapv(a.ox + dx), x1 - 8);
        if (h.find('e') != std::string::npos) x1 = std::max<double>(snapv(a.ox + a.ow + dx), x0 + 8);
        if (h.find('n') != std::string::npos) y0 = std::min<double>(snapv(a.oy + dy), y1 - 8);
        if (h.find('s') != std::string::npos) y1 = std::max<double>(snapv(a.oy + a.oh + dy), y0 + 8);
        std::string type = gs(el, "type");
        bool keep = (e->state & GDK_SHIFT_MASK) || type == "clipart" || type == "badge";
        if (keep && h.size() == 2 && a.ow && a.oh) {  // corner + aspect lock
            double ratio = (double)a.ow / a.oh;
            double nw = x1 - x0, nh = y1 - y0;
            if (nw / std::max(1.0, nh) > ratio)
                nw = (long long)(nh * ratio);
            else
                nh = (long long)(nw / ratio);
            if (h.find('w') != std::string::npos)
                x0 = x1 - nw;
            else
                x1 = x0 + nw;
            if (h.find('n') != std::string::npos)
                y0 = y1 - nh;
            else
                y1 = y0 + nh;
        }
        long long nx = (long long)x0, ny = (long long)y0, nw = (long long)(x1 - x0), nh = (long long)(y1 - y0);
        if (nx == el.i("x") && ny == el.i("y") && nw == el.i("w") && nh == el.i("h")) return true;
        el.set("x", nx);
        el.set("y", ny);
        el.set("w", nw);
        el.set("h", nh);
        hint("Resizing...  (hold Shift on a corner to keep the shape)");
    }
    a.changed = true;
    redrawElement(el);
    syncGeometry(el);
    gtk_label_set_text(GTK_LABEL(coords_), ("x: " + std::to_string(el.i("x")) + "  y: " + std::to_string(el.i("y")) + "  " +
                                            std::to_string(el.i("w")) + "x" + std::to_string(el.i("h")))
                                               .c_str());
    return true;
}

bool App::onRelease(GdkEventButton* e) {
    if (e->button != 1) return false;
    std::optional<Act> ao = act_;
    act_.reset();
    if (ao && ao->mode == "length") {
        if (ao->changed)
            setPageHeight(ao->newLen);
        else
            updateScrollRegion();
        gtk_widget_queue_draw(canvas_);
        return true;
    }
    if (ao && ao->mode == "band") {
        gtk_widget_queue_draw(canvas_);
        if (ao->changed && ao->hasBox) {
            std::vector<std::string> ids = ao->base;
            for (auto& el : page().get("elements").arr()) {
                if (el.get("hidden").truthy() || el.get("locked").truthy()) continue;
                double x = el.d("x"), y = el.d("y"), w = el.d("w"), h = el.d("h");
                if (x < ao->box[2] && x + w > ao->box[0] && y < ao->box[3] && y + h > ao->box[1]) {
                    std::string id = gs(el, "id");
                    if (std::find(ao->base.begin(), ao->base.end(), id) == ao->base.end()) ids.push_back(id);
                }
            }
            setSelection(ids);
        }
        return true;
    }
    if (!ao || !ao->changed) return true;
    undo_.push_back(ao->before);
    while (undo_.size() > 200) undo_.pop_front();
    redo_.clear();
    undoKey_.clear();
    long long oldH = page().i("height");
    std::vector<Json> group = ao->group.empty() ? std::vector<Json>{ao->el} : ao->group;
    for (auto& g : group) {
        if (ao->mode == "resize" && gs(g, "type") == "gallery") {
            fitGallery(g);
            redrawElement(g);
        }
        growPage(g);
    }
    markDirty();
    if (page().i("height") != oldH) {
        redraw();
        if (selEl().isNull()) showProps();
    }
    hint("Click an item to select it. Double-click pictures to pick a file.");
    return true;
}

void App::onDouble(double px, double py) {
    Json el = hit(px, py);
    if (el.isNull()) return;
    act_.reset();
    std::string t = gs(el, "type");
    if (t == "image")
        chooseFile(el, "src", "image");
    else if (t == "gallery")
        addGalleryPictures(el);
    else if (t == "music")
        chooseFile(el, "src", "audio");
    else if (textWidget) {
        gtk_widget_grab_focus(textWidget);
        if (GTK_IS_ENTRY(textWidget)) gtk_editable_select_region(GTK_EDITABLE(textWidget), 0, -1);
    }
}

void App::onContext(GdkEventButton* e) {
    auto [px, py] = toPage(e->x, e->y);
    Json el = hit(px, py);
    GtkWidget* m = gtk_menu_new();
    if (!el.isNull()) {
        bool in = false;
        for (auto& x : selEls())
            if (gs(x, "id") == gs(el, "id")) in = true;
        if (!in) {
            select(gs(el, "id"));
            drawSelection();
            showProps();
        }
        menuItem(m, "Cut", [this] { cut(); });
        menuItem(m, "Copy", [this] { copy(); });
        menuItem(m, "Duplicate", [this] { duplicate(); });
        menuItem(m, "Delete", [this] { deleteSelected(); });
        menuSeparator(m);
        menuItem(m, "Bring to Front", [this] { restack("front"); });
        menuItem(m, "Bring Forward", [this] { restack("up"); });
        menuItem(m, "Send Backward", [this] { restack("down"); });
        menuItem(m, "Send to Back", [this] { restack("back"); });
        menuSeparator(m);
        menuItem(m, "Center Horizontally", [this] { centerSelected(); });
        GtkWidget* arr = gtk_menu_item_new_with_label("Arrange");
        gtk_menu_item_set_submenu(GTK_MENU_ITEM(arr), arrangeMenu());
        gtk_menu_shell_append(GTK_MENU_SHELL(m), arr);
        std::string t = gs(el, "type");
        if (t == "image" || t == "clipart" || t == "badge") menuItem(m, "Reset to Natural Size", [this] { naturalSize(); });
        if (project.get("pages").size() > 1) {
            GtkWidget* sub = subMenu(m, "Copy to Page");
            int i = 0;
            for (auto& pg : project.get("pages").arr()) {
                if (i != pageIdx) menuItem(sub, gs(pg, "title"), [this, i] { copyToPage(i); });
                i++;
            }
        }
    } else {
        selectNone();
        menuItem(m, "Paste", [this, px, py] { paste(std::make_pair(px, py)); }, clipboard.has_value());
        menuItem(m, "Page Settings", [this] { selectNone(); });
    }
    gtk_widget_show_all(m);
    popupMenu(m, (GdkEvent*)e);
}

bool App::onScroll(GdkEventScroll* e) {
    double dy = 0, dx = 0;
    if (e->direction == GDK_SCROLL_UP) dy = -1;
    else if (e->direction == GDK_SCROLL_DOWN) dy = 1;
    else if (e->direction == GDK_SCROLL_LEFT) dx = -1;
    else if (e->direction == GDK_SCROLL_RIGHT) dx = 1;
    else if (e->direction == GDK_SCROLL_SMOOTH) {
        dx = e->delta_x;
        dy = e->delta_y;
    }
    if (e->state & GDK_CONTROL_MASK) {
        if (dy == 0) return true;
        GtkAdjustment* ha = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(scroller_));
        GtkAdjustment* va = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller_));
        zoomStep(dy < 0 ? 1 : -1, e->x - gtk_adjustment_get_value(ha), e->y - gtk_adjustment_get_value(va));
        return true;
    }
    if (e->state & GDK_SHIFT_MASK) std::swap(dx, dy);
    GtkAdjustment* ha = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(scroller_));
    GtkAdjustment* va = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller_));
    if (dy) gtk_adjustment_set_value(va, gtk_adjustment_get_value(va) + dy * 40);
    if (dx) gtk_adjustment_set_value(ha, gtk_adjustment_get_value(ha) + dx * 40);
    return true;
}

}  // namespace wm::gui
