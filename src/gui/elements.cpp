// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Drawing each kind of element on the canvas.
#include <cmath>
#include <ctime>

#include "core/imageio.h"
#include "gui/app.h"
#include "site/art.h"
#include "site/imagefx.h"
#include "site/model.h"
#include "site/wordart.h"

namespace wm::gui {

using model::gs;

static const char* const RAINBOW[8] = {"#ff0000", "#ff8000", "#ffff00", "#00ff00",
                                       "#00ffff", "#0080ff", "#8000ff", "#ff00ff"};

static App::FontArgs fargsOf(const Json& e) {
    return {gs(e, "font", ""), e.d("size", 16), e.get("bold").truthy(), e.get("italic").truthy(), false};
}

static std::string num(double v) {
    char b[32];
    snprintf(b, sizeof b, "%g", v);
    return b;
}

static PicsPtr picsFromAnim(const std::vector<Image>& frames, int duration) {
    auto p = std::make_shared<Pics>();
    p->duration = duration;
    for (auto& f : frames) {
        p->frames.push_back(toSurface(f));
        p->w = f.w;
        p->h = f.h;
    }
    return p;
}

static void fillRect(cairo_t* cr, double x0, double y0, double x1, double y1, const std::string& color) {
    setRgb(cr, color);
    cairo_rectangle(cr, x0, y0, x1 - x0, y1 - y0);
    cairo_fill(cr);
}

static void strokeRect(cairo_t* cr, double x0, double y0, double x1, double y1, const std::string& color, double width = 1,
                       std::vector<double> dash = {}) {
    setRgb(cr, color);
    cairo_set_line_width(cr, width);
    if (!dash.empty()) cairo_set_dash(cr, dash.data(), (int)dash.size(), 0);
    double o = std::fmod(width, 2) == 1 ? 0.5 : 0;
    cairo_rectangle(cr, std::floor(x0) + o, std::floor(y0) + o, std::floor(x1) - std::floor(x0), std::floor(y1) - std::floor(y0));
    cairo_stroke(cr);
    cairo_set_dash(cr, nullptr, 0, 0);
}

void App::linkWidget(cairo_t* cr, double x0, double y0, double x1, double y1, const std::string& s,
                     const std::string& style, const Json& fargsJ, const std::string& color) {
    FontArgs f = fargsOf(fargsJ);
    Json pg = page();
    if (style == "button") {
        bevel(cr, x0, y0, x1, y1);
        centerText(cr, x0, y0, x1, y1, s, f, color.empty() ? "#000000" : color);
    } else if (style == "3D button") {
        bevel(cr, x0, y0, x1, y1, true, 3, "#4466cc", "#99bbff", "#1a2a66");
        centerText(cr, x0, y0, x1, y1, s, f, color.empty() ? "#ffffff" : color, "center", "#000000");
    } else if (style == "neon") {
        std::string col = color.empty() ? gs(pg, "link_color") : color;
        fillRect(cr, x0, y0, x1, y1, "#000000");
        strokeRect(cr, x0, y0, x1, y1, col, 2);
        centerText(cr, x0, y0, x1, y1, s, f, col);
    } else {
        f.underline = true;
        centerText(cr, x0, y0, x1, y1, s, f, color.empty() ? gs(pg, "link_color") : color);
    }
}

void App::drawElement(cairo_t* cr, const Json& real, double t) {
    Json pg = page();
    if (real.get("hidden").truthy()) return;
    auto [x0, y0] = toCanvas(real.d("x"), real.d("y"));
    double zz = zoom;
    Json el = real;
    if (zz != 1) {  // draw a scaled copy; the real element keeps its page-pixel sizes
        el = real.shallow();
        for (const char* k : {"w", "h", "size", "border", "border_width"}) {
            Json v = el.get(k);
            if (v.isInt() || v.isDouble()) {
                double d = v.asDouble();
                el.set(k, d != 0 ? (long long)std::max(1.0, std::nearbyint(d * zz)) : 0LL);
            }
        }
    }
    double W = el.d("w"), H = el.d("h");
    double x1 = x0 + W, y1 = y0 + H;
    std::string type = gs(el, "type");
    FontArgs fa = fargsOf(el);
    std::string textColor = gs(pg, "text_color");

    if (type == "heading") {
        std::string color = el.str("color", gs(pg, "heading_color"));
        std::string eff = gs(el, "effect"), align = gs(el, "align"), txt = gs(el, "text");
        if (eff == "rainbow") {
            auto lines = wrapLines(cr, txt, fa, W);
            double lh = linespace(cr, fa);
            double y = (y0 + y1) / 2 - lh * lines.size() / 2;
            int k = 0;
            for (auto& line : lines) {
                double lw = measure(cr, line, fa);
                double x = align == "left" ? x0 : align == "right" ? x1 - lw : (x0 + x1 - lw) / 2;
                for (const char* p = line.c_str(); *p; p = g_utf8_next_char(p)) {
                    std::string ch(p, g_utf8_next_char(p) - p);
                    gunichar u = g_utf8_get_char(p);
                    if (!g_unichar_isspace(u)) {
                        text(cr, x + 2, y + 2, ch, fa, "#000000", "nw");
                        text(cr, x, y, ch, fa, RAINBOW[k % 8], "nw");
                        k++;
                    }
                    x += measure(cr, ch, fa);
                }
                y += lh;
            }
            return;
        }
        std::vector<std::tuple<int, int, std::string>> offsets;
        if (eff == "shadow") offsets = {{3, 3, "#000000"}};
        if (eff == "outline" || eff == "glow")
            for (int dx : {-2, 0, 2})
                for (int dy : {-2, 0, 2})
                    if (dx || dy) offsets.push_back({dx, dy, eff == "outline" ? "#000000" : "#ffffff"});
        if (eff == "3D") offsets = {{5, 5, "#333333"}, {4, 4, "#555555"}, {3, 3, "#666666"}, {2, 2, "#777777"}, {1, 1, "#888888"}};
        for (auto& [dx, dy, col] : offsets) centerText(cr, x0 + dx, y0 + dy, x1 + dx, y1 + dy, txt, fa, col, align);
        centerText(cr, x0, y0, x1, y1, txt, fa, color, align);

    } else if (type == "text") {
        if (el.get("bg").truthy()) fillRect(cr, x0, y0, x1, y1, gs(el, "bg"));
        double pad = el.get("bg").truthy() ? 4 : 0;
        drawRich(cr, el, x0 + pad, y0 + pad, W - pad * 2, el, el.str("color", textColor), gs(el, "align"));

    } else if (type == "image") {
        std::string src = el.get("src").truthy() ? gs(el, "src") : "";
        bool ok = false;
        bool exists = !src.empty() && g_file_test(src.c_str(), G_FILE_TEST_IS_REGULAR);
        if (exists && imagefx::isEdited(real)) {
            try {  // edited: the same picture the exporter writes, scaled crisply for the zoom
                int rw = (int)real.i("w"), rh = (int)real.i("h"), w = (int)el.i("w"), h = (int)el.i("h");
                std::string key = "imgfx|" + src + "|" + num(fileMtime(src)) + "|" + std::to_string(rw) + "|" +
                                  std::to_string(rh) + "|" + std::to_string(w) + "|" + std::to_string(h) + "|" +
                                  imagefx::editKeyRepr(real);
                Json r = real.deepcopy();
                auto p = photo(key, [&] {
                    art::Anim a = imagefx::render(r, rw, rh);
                    std::vector<Image> fr;
                    for (auto& f : a.frames)
                        fr.push_back(f.resize(std::max(1, w), std::max(1, h), w >= rw ? Filter::Nearest : Filter::Lanczos));
                    return picsFromAnim(fr, a.duration);
                });
                paintPics(cr, p, x0, y0, t);
                ok = true;
            } catch (const std::exception&) {
                ok = false;
            }
        } else if (exists) {
            int w = (int)el.i("w"), h = (int)el.i("h");
            std::string key = "img|" + src + "|" + num(fileMtime(src)) + "|" + std::to_string(w) + "|" + std::to_string(h);
            auto p = photo(key, [&]() -> PicsPtr {
                auto fr = cachedFrames(src);
                if (!fr || fr->frames.empty()) return nullptr;
                std::vector<Image> out;
                for (auto& f : fr->frames) out.push_back(f.convert(Mode::RGBA).resize(std::max(1, w), std::max(1, h), Filter::Lanczos));
                return picsFromAnim(out, fr->duration ? fr->duration : 100);
            });
            if (p) {
                paintPics(cr, p, x0, y0, t);
                ok = true;
            }
        }
        if (!ok) {
            fillRect(cr, x0, y0, x1, y1, "#e0e0e0");
            strokeRect(cr, x0, y0, x1, y1, "#808080", 1, {4, 2});
            centerText(cr, x0, y0, x1, y1, "Double-click\nto choose a picture", {"Arial", 12, false, false, false}, "#404040");
        }
        if (el.get("border").truthy()) {
            double b = (double)el.i("border");
            setRgb(cr, el.get("link").truthy() ? gs(pg, "link_color") : "#000000");
            cairo_set_line_width(cr, b);
            cairo_rectangle(cr, x0 + b / 2, y0 + b / 2, W - b, H - b);
            cairo_stroke(cr);
        }

    } else if (type == "clipart" || type == "badge" || type == "construction" || type == "hr" || type == "counter") {
        int w = (int)el.i("w"), h = (int)el.i("h");
        PicsPtr p;
        if (type == "clipart") {
            const art::Anim& a = art::clipart(gs(el, "art"));
            p = framesPhotos("clip|" + gs(el, "art") + "|" + std::to_string(w) + "|" + std::to_string(h), a.frames, w, h, false,
                             a.duration);
        } else if (type == "badge") {
            p = framesPhotos("badge|" + gs(el, "preset") + "|" + std::to_string(w) + "|" + std::to_string(h),
                             {art::badgeImage(gs(el, "preset"))}, w, h, false, 0);
        } else if (type == "construction") {
            std::string key = "uc|" + gs(el, "text") + "|" + std::to_string(w) + "|" + std::to_string(h);
            p = photo(key, [&] {
                art::Anim a = art::constructionFrames(w, h, gs(el, "text"));
                auto q = std::make_shared<Pics>();
                q->duration = a.duration;
                q->w = std::max(1, w);
                q->h = std::max(1, h);
                for (auto& f : a.frames) q->frames.push_back(toSurface(f.convert(Mode::RGBA).resize(q->w, q->h, Filter::Lanczos)));
                return q;
            });
        } else if (type == "hr") {
            if (gs(el, "style") == "groove") {
                double my = (y0 + y1) / 2;
                double hh = std::max<long long>(1, el.i("h") / 4);
                fillRect(cr, x0, my - hh, x1, my + hh, gs(el, "color"));
                setRgb(cr, "#404040");
                cairo_rectangle(cr, x0, std::floor(my - hh), W, 1);
                cairo_fill(cr);
                setRgb(cr, "#ffffff");
                cairo_rectangle(cr, x0, std::floor(my + hh), W, 1);
                cairo_fill(cr);
                return;
            }
            std::string key = "hr|" + gs(el, "style") + "|" + std::to_string(w) + "|" + std::to_string(h) + "|" + gs(el, "color");
            p = photo(key, [&] {
                return picsFromAnim({art::hrImage(gs(el, "style"), std::max(1, w), std::max(1, h), gs(el, "color"))}, 0);
            });
        } else {  // counter
            int hh = std::max(6, (int)std::min(el.d("h") - 6 * zz, 60 * zz));
            std::string key = "ctr|" + S(el.get("number")) + "|" + S(el.get("digits")) + "|" + gs(el, "style") + "|" + std::to_string(hh);
            auto img = photo(key, [&] {
                return picsFromAnim({art::counterImage(el.i("number"), (int)el.i("digits", 6), gs(el, "style"), hh)}, 0);
            });
            std::string label = gs(el, "label");
            double tw = measure(cr, label, fa);
            double total = tw + 8 + img->w;
            double sx = x0 + (W - total) / 2;
            text(cr, sx, (y0 + y1) / 2, label, fa, el.str("color", textColor), "w");
            paintPics(cr, img, sx + tw + 8, (y0 + y1) / 2 - img->h / 2.0, 0);
            return;
        }
        paintPics(cr, p, x0, y0, t);

    } else if (type == "link") {
        linkWidget(cr, x0, y0, x1, y1, gs(el, "text"), gs(el, "style"), el, el.str("color"));

    } else if (type == "marquee") {
        if (el.get("bg").truthy()) fillRect(cr, x0, y0, x1, y1, gs(el, "bg"));
        std::string col = el.str("color", textColor), txt = gs(el, "text");
        double tw = measure(cr, txt, fa), ym = (y0 + y1) / 2;
        int spd = std::max(1, (int)el.i("speed"));
        if (gs(el, "direction") == "bounce" && tw < W) {
            double span = W - tw;
            double p = std::fmod(t * spd * 0.03, span != 0 ? 2 * span : 1);
            p = p <= span ? p : 2 * span - p;
            text(cr, x0 + p, ym, txt, fa, col, "w");
        } else {
            double space = measure(cr, " ", fa);
            if (space <= 0) space = 4;
            int gapN = tw < W ? std::max(4, (int)((W - tw) / space) + 4) : 6;
            std::u32string loop;
            for (const char* p = txt.c_str(); *p; p = g_utf8_next_char(p)) loop += (char32_t)g_utf8_get_char(p);
            loop += std::u32string(gapN, U' ');
            long long n = (long long)loop.size();
            int stepMs = std::max(25, 260 - spd * 12);
            long long k = (long long)(t / stepMs) % n;
            long long start = gs(el, "direction") == "right" ? (n - k) % n : k;
            std::string key = "mq|" + gs(el, "id") + "|" + txt + "|" + std::to_string((int)W) + "|" + num(fa.px) +
                              "|" + fa.fam + (fa.bold ? "b" : "") + (fa.italic ? "i" : "") + "|" + std::to_string(start);
            // the longest piece that fits the box
            std::u32string tripled = loop + loop + loop;
            std::u32string s = tripled.substr(start, n * 2);
            auto utf8 = [](const std::u32string& u, size_t len) {
                std::string o;
                char b[8];
                for (size_t i = 0; i < len && i < u.size(); i++) o.append(b, g_unichar_to_utf8((gunichar)u[i], b));
                return o;
            };
            size_t lo = 0, hi = s.size();
            while (lo < hi) {
                size_t mid = (lo + hi + 1) / 2;
                if (measure(cr, utf8(s, mid), fa) <= W)
                    lo = mid;
                else
                    hi = mid - 1;
            }
            (void)key;
            text(cr, x0, ym, utf8(s, lo), fa, col, "w");
        }

    } else if (type == "blink") {
        if ((long long)(t / 500) % 2) return;
        centerText(cr, x0, y0, x1, y1, gs(el, "text"), fa, el.str("color", textColor), gs(el, "align"));

    } else if (type == "navbar") {
        auto pages = model::contentPages(project);
        int n = std::max<int>(1, (int)pages.size());
        bool horiz = gs(el, "orientation") == "horizontal";
        double gap = 4;
        for (int i = 0; i < (int)pages.size(); i++) {
            double bx0, by0, bx1, by1;
            if (horiz) {
                double cw = (W - gap * (n - 1)) / n;
                bx0 = x0 + i * (cw + gap);
                by0 = y0;
                bx1 = bx0 + cw;
                by1 = y1;
            } else {
                double ch = (H - gap * (n - 1)) / n;
                bx0 = x0;
                by0 = y0 + i * (ch + gap);
                bx1 = x1;
                by1 = by0 + ch;
            }
            linkWidget(cr, bx0, by0, bx1, by1, gs(pages[i], "title"), gs(el, "style"), el, el.str("color"));
        }

    } else if (type == "email") {
        const art::Anim& a = art::clipart("mail");
        int ih = std::max(16, (int)el.i("h") - 4);
        int iw = (int)((double)a.frames[0].w * ih / a.frames[0].h);
        double tw = measure(cr, gs(el, "text"), fa);
        double sx = x0 + (W - (iw + 6 + tw)) / 2;
        auto p = framesPhotos("clip|email|" + std::to_string(iw) + "|" + std::to_string(ih), a.frames, iw, ih, false, a.duration);
        paintPics(cr, p, sx, (y0 + y1) / 2 - ih / 2.0, t);
        FontArgs u = fa;
        u.underline = true;
        text(cr, sx + iw + 6, (y0 + y1) / 2, gs(el, "text"), u, el.str("color", gs(pg, "link_color")), "w");

    } else if (type == "music") {
        bevel(cr, x0, y0, x1, y1);
        bevel(cr, x0 + 4, y0 + 4, x1 - 4, y1 - 4, false, 1, "#000000");
        double my = (y0 + y1) / 2;
        setRgb(cr, "#00ff00");
        cairo_move_to(cr, x0 + 12, my - 7);
        cairo_line_to(cr, x0 + 12, my + 7);
        cairo_line_to(cr, x0 + 24, my);
        cairo_close_path(cr);
        cairo_fill(cr);
        std::string name = el.get("src").truthy() ? baseName(gs(el, "src")) : "(double-click to choose music)";
        text(cr, x0 + 32, my, "♫ " + name, {"DejaVu Sans Mono", 12, false, false, false}, "#00ff00", "w",
             std::max(1.0, W - 40));

    } else if (type == "box") {
        int bw = gs(el, "border") != "none" ? (int)el.i("border_width") : 0;
        if (el.get("bg").truthy()) fillRect(cr, x0, y0, x1, y1, gs(el, "bg"));
        std::string bc = el.str("border_color", GRAY);
        if (bw) {
            std::string light = shade(bc, 1.6), dark = shade(bc, 0.4), b = gs(el, "border");
            if (b == "outset" || b == "inset") {
                bevel(cr, x0, y0, x1 - 1, y1 - 1, b == "outset", bw, nullptr, light, dark);
            } else if (b == "ridge" || b == "groove") {
                int h = std::max(1, bw / 2);
                bevel(cr, x0, y0, x1 - 1, y1 - 1, b == "ridge", h, nullptr, light, dark);
                bevel(cr, x0 + h, y0 + h, x1 - 1 - h, y1 - 1 - h, b != "ridge", std::max(1, bw - h), nullptr, light, dark);
            } else if (b == "double" && bw >= 3) {
                double t3 = std::max(1, bw / 3);
                setRgb(cr, bc);
                cairo_set_line_width(cr, t3);
                cairo_rectangle(cr, x0 + t3 / 2, y0 + t3 / 2, W - t3, H - t3);
                cairo_stroke(cr);
                double o = bw - t3 / 2;
                cairo_rectangle(cr, x0 + o, y0 + o, W - 2 * o, H - 2 * o);
                cairo_stroke(cr);
            } else {
                setRgb(cr, bc);
                cairo_set_line_width(cr, bw);
                if (b == "dashed") {
                    double d[] = {8, 4};
                    cairo_set_dash(cr, d, 2, 0);
                } else if (b == "dotted") {
                    double d[] = {2, 3};
                    cairo_set_dash(cr, d, 2, 0);
                }
                cairo_rectangle(cr, x0 + bw / 2.0, y0 + bw / 2.0, W - bw, H - bw);
                cairo_stroke(cr);
                cairo_set_dash(cr, nullptr, 0, 0);
            }
        }
        if (el.get("text").truthy())
            drawRich(cr, el, x0 + bw + 8, y0 + bw + 8, W - 2 * bw - 16, el, el.str("color", textColor), "left");

    } else if (type == "wordart") {
        int w = (int)el.i("w"), h = (int)el.i("h");
        std::string key = "wordart|" + std::to_string(w) + "|" + std::to_string(h);
        for (auto& kv : model::spec("wordart")->props.items())
            if (kv.first != "link") key += "|" + pyRepr(real.get(kv.first));
        Json r = real.deepcopy();
        auto p = photo(key, [&] { return picsFromAnim({wordart::render(r, std::max(1, w), std::max(1, h))}, 0); });
        paintPics(cr, p, x0, y0, 0);

    } else if (type == "window") {
        drawWindow(cr, el, real, x0, y0, x1, y1, zz, el);
    } else if (type == "table") {
        drawTable(cr, el, real, x0, y0, x1, y1, zz);
    } else if (type == "list") {
        drawList(cr, el, real, x0, y0, x1, y1, zz, el, t);
    } else if (type == "countdown") {
        drawCountdown(cr, el, real, x0, y0, x1, y1, zz, el);
    } else if (type == "gallery") {
        drawGallery(cr, el, real, x0, y0, x1, y1, zz);
    } else if (type == "bloglist") {
        drawBloglist(cr, el, real, x0, y0, x1, y1, zz, el, t);
    } else if (type == "webring") {
        fillRect(cr, x0, y0, x1, y1, gs(el, "bg"));
        bevel(cr, x0, y0, x1 - 1, y1 - 1, true, 2, nullptr);
        bevel(cr, x0 + 2, y0 + 2, x1 - 3, y1 - 3, false, 2, nullptr);
        FontArgs f{gs(pg, "font"), 13 * zz, false, false, false}, fb{gs(pg, "font"), 13 * zz, true, false, false};
        double my = (y0 + y1) / 2;
        text(cr, (x0 + x1) / 2, my - 11 * zz, "This site is a proud member of the " + gs(el, "name") + " webring!", f,
             gs(el, "color"), "center", std::max(1.0, W - 12), "center");
        text(cr, (x0 + x1) / 2, my + 13 * zz, "[ << Prev | Ring Home | Next >> ]", fb, gs(el, "color"), "center");
    }
}

// ------------------------------------------------------------------ the newer elements
static void gradientBar(cairo_t* cr, double x0, double y0, double x1, double y1, const std::string& c1, const std::string& c2) {
    RGBA a = art::hexOr(c1), b = art::hexOr(c2);
    int n = std::max(8, (int)((x1 - x0) / 4));
    for (int i = 0; i < n; i++) {
        double f = i / (double)std::max(1, n - 1);
        cairo_set_source_rgb(cr, (int)(a.r + (b.r - a.r) * f) / 255.0, (int)(a.g + (b.g - a.g) * f) / 255.0,
                             (int)(a.b + (b.b - a.b) * f) / 255.0);
        double xa = x0 + (x1 - x0) * i / n, xb = x0 + (x1 - x0) * (i + 1) / n;
        cairo_rectangle(cr, xa, y0, xb - xa + 0.5, y1 - y0);
        cairo_fill(cr);
    }
}

void App::drawWindow(cairo_t* cr, const Json& el, const Json& real, double x0, double y0, double x1, double y1, double z,
                     const Json& fargs) {
    int b2 = std::max(1, pyRound(2 * z));
    bevel(cr, x0, y0, x1 - 1, y1 - 1, true, b2, GRAY, "#dfdfdf", "#000000");
    double tx0 = x0 + 4 * z, ty0 = y0 + 4 * z, tx1 = x1 - 4 * z, ty1 = ty0 + 18 * z;
    std::string tc = el.str("title_color", NAVY);
    gradientBar(cr, tx0, ty0, tx1, ty1, tc, shade(tc, 1.45));
    double bx = tx1;
    if (el.get("buttons").truthy()) {
        for (const char* glyph : {"X", "□", "_"}) {
            double bx0 = bx - 18 * z, bx1 = bx - 2 * z;
            bevel(cr, bx0, ty0 + 2 * z, bx1, ty1 - 2 * z, true, 1, GRAY, WHITE, "#000000");
            text(cr, (bx0 + bx1) / 2, (ty0 + ty1) / 2, glyph, {"Verdana", 10 * z, true, false, false}, "#000000", "center");
            bx = bx0;
        }
    }
    text(cr, tx0 + 4 * z, (ty0 + ty1) / 2, gs(el, "title"), {"Verdana", 12 * z, true, false, false}, "#ffffff", "w",
         std::max(1.0, bx - tx0 - 8 * z));
    double by0 = ty1 + 2 * z, bx0 = x0 + 4 * z, bx1 = x1 - 4 * z, by1 = y1 - 4 * z;
    std::string body = el.str("body_bg", WHITE);
    bevel(cr, bx0, by0, bx1, by1, false, b2, body.c_str(), WHITE, DARK);
    if (el.get("text").truthy())
        drawRich(cr, el, bx0 + 8 * z, by0 + 8 * z, bx1 - bx0 - 16 * z, fargs, el.str("color", gs(page(), "text_color")), "left");
}

void App::drawTable(cairo_t* cr, const Json& el, const Json& real, double x0, double y0, double x1, double y1, double z) {
    auto rows = model::tableRows(real);
    int nr = (int)rows.size(), nc = (int)rows[0].size();
    std::string style = gs(el, "border", "3D");
    std::string bc = el.str("border_color", GRAY);
    int bw = style == "3D" ? (int)el.i("border_width") : style == "thin" ? 1 : 0;
    int sp = style == "3D" ? std::max(1, pyRound(2 * z)) : 0;
    if (style == "3D") bevel(cr, x0, y0, x1 - 1, y1 - 1, true, bw, nullptr, shade(bc, 1.6), shade(bc, 0.4));
    double cw = std::max(2.0, ((x1 - x0) - 2 * bw - sp * (nc + 1)) / nc);
    double ch = std::max(2.0, ((y1 - y0) - 2 * bw - sp * (nr + 1)) / nr);
    std::string align = gs(el, "align", "left");
    std::string anchor = align == "left" ? "w" : align == "right" ? "e" : "center";
    bool header = el.get("header").truthy();
    for (int i = 0; i < nr; i++) {
        bool head = i == 0 && header;
        bool odd = ((i - (header ? 1 : 0)) % 2 + 2) % 2 == 1;
        std::string fill = head ? el.str("header_bg", NAVY)
                                : ((odd && el.get("stripe").truthy()) ? gs(el, "stripe") : el.str("bg", ""));
        std::string color = head ? el.str("header_color", WHITE) : el.str("color", gs(page(), "text_color"));
        FontArgs f{gs(el, "font", ""), el.d("size", 14), el.get("bold").truthy() || head, el.get("italic").truthy(), false};
        for (int j = 0; j < nc; j++) {
            double cx0 = x0 + bw + sp + j * (cw + sp), cy0 = y0 + bw + sp + i * (ch + sp);
            double cx1 = cx0 + cw, cy1 = cy0 + ch;
            if (!fill.empty()) fillRect(cr, cx0, cy0, cx1, cy1, fill);
            if (style == "3D")
                bevel(cr, cx0, cy0, cx1, cy1, false, 1, nullptr, shade(bc, 1.6), shade(bc, 0.4));
            else if (style == "thin")
                strokeRect(cr, cx0, cy0, cx1, cy1, bc);
            const std::string& s = rows[i][j];
            if (!s.empty()) {
                double tx = anchor == "w" ? cx0 + 4 * z : anchor == "e" ? cx1 - 4 * z : (cx0 + cx1) / 2;
                text(cr, tx, (cy0 + cy1) / 2, s, f, color, anchor, std::max(1.0, cw - 8 * z), align);
            }
        }
    }
}

void App::drawList(cairo_t* cr, const Json& el, const Json& real, double x0, double y0, double x1, double y1, double z,
                   const Json& fargs, double t) {
    std::string kind = gs(el, "bullet", "star");
    int realB = std::max(8, pyRound(real.i("size", 16) * 0.95));
    int bsize = std::max(4, pyRound(realB * z));
    FontArgs fa = fargsOf(fargs);
    std::string color = el.str("color", gs(page(), "text_color"));
    double lh = std::max(linespace(cr, fa), (double)bsize);
    double gap = real.i("spacing", 6) * z;
    PicsPtr photos;
    if (kind != "number") {
        const art::Anim& a = art::bulletFrames(kind, realB);
        photos = framesPhotos("bullet|" + kind + "|" + std::to_string(realB) + "|" + std::to_string(bsize), a.frames, bsize,
                              bsize, true, a.duration);
    }
    double y = y0;
    int i = 0;
    for (auto& item : model::listItems(real)) {
        double cy = y + lh / 2;
        if (photos)
            paintPics(cr, photos, x0, cy - bsize / 2.0, t);
        else
            text(cr, x0, cy, std::to_string(i + 1) + ".", {fa.fam, fa.px, true, fa.italic, false}, color, "w");
        text(cr, x0 + bsize + 8 * z, cy, item, fa, color, "w", std::max(1.0, x1 - x0 - bsize - 8 * z));
        y += lh + gap;
        i++;
    }
}

void App::drawBloglist(cairo_t* cr, const Json& el, Json real, double x0, double y0, double x1, double y1, double z,
                       const Json& fargs, double t) {
    Json pg = page();
    auto entries = model::blogEntries(project, real);
    std::string color = el.str("color", gs(pg, "text_color"));
    FontArgs fa = fargsOf(fargs);
    if (!entries || entries->empty()) {
        strokeRect(cr, x0, y0, x1, y1, DARK, 1, {4, 3});
        std::string msg = !entries ? "Blog Posts\n(no blog yet - make one with Pages > + Add > New Blog)"
                                   : "Blog Posts\n(no posts yet - add one with Pages > + Add > New Blog Post)";
        centerText(cr, x0, y0, x1, y1, msg, {fa.fam, (double)std::max(6, pyRound(12 * z)), false, true, false}, color);
        return;
    }
    std::string kind = gs(el, "bullet", "arrow");
    int realB = std::max(8, pyRound(real.i("size", 18) * 0.95));
    int bsize = std::max(4, pyRound(realB * z));
    PicsPtr photos;
    if (kind != "number") {
        const art::Anim& a = art::bulletFrames(kind, realB);
        photos = framesPhotos("bullet|" + kind + "|" + std::to_string(realB) + "|" + std::to_string(bsize), a.frames, bsize,
                              bsize, true, a.duration);
    }
    double px = fa.px;
    FontArgs tfont{fa.fam, px, fa.bold, fa.italic, true};
    FontArgs dfont{fa.fam, (double)std::max(4, pyRound(px * 0.8)), false, false, false};
    FontArgs xfont{fa.fam, (double)std::max(4, pyRound(px * 0.85)), false, false, false};
    FontArgs ufont{fa.fam, (double)std::max(4, pyRound(px * 0.85)), false, false, true};
    std::string link = gs(pg, "link_color");
    double tx = x0 + bsize + 8 * z;
    double width = std::max(10.0, x1 - tx);
    double gap = real.i("spacing", 12) * z;
    double y = y0;
    int i = 0;
    for (auto& e : *entries) {
        double lh = linespace(cr, tfont);
        if (photos)
            paintPics(cr, photos, x0, y + lh / 2 - bsize / 2.0, t);
        else
            text(cr, x0, y, std::to_string(i + 1) + ".", {fa.fam, px, true, fa.italic, false}, color, "nw");
        auto lines = wrapLines(cr, e.title, tfont, width);
        if (lines.empty()) lines = {""};
        for (auto& line : lines) {
            text(cr, tx, y, line, tfont, link, "nw");
            y += lh;
        }
        if (!e.date.empty()) {
            std::string dtext = "- " + e.date;
            double lw = measure(cr, lines.back(), tfont) + measure(cr, " ", dfont);
            if (lw + measure(cr, dtext, dfont) <= width) {
                text(cr, tx + lw, y - lh / 2, dtext, dfont, color, "w");
            } else {
                text(cr, tx, y, dtext, dfont, color, "nw");
                y += linespace(cr, dfont);
            }
        }
        if (!e.excerpt.empty()) {
            y += 2 * z;
            double xl = linespace(cr, xfont);
            auto xlines = wrapLines(cr, e.excerpt, xfont, width);
            if (xlines.empty()) xlines = {""};
            for (auto& line : xlines) {
                text(cr, tx, y, line, xfont, color, "nw");
                y += xl;
            }
            std::string more = "Read more";
            double lw = measure(cr, xlines.back() + " ", xfont);
            if (lw + measure(cr, more, ufont) <= width) {
                text(cr, tx + lw, y - xl, more, ufont, link, "nw");
            } else {
                text(cr, tx, y, more, ufont, link, "nw");
                y += xl;
            }
        }
        y += gap;
        i++;
    }
    long long need = (long long)((y - gap - y0) / z) + 4;
    if (need > real.i("h")) {  // more posts than room: grow, so nothing gets cut off on the web page
        real.set("h", need);
        markDirty();
        bloglistGrow_.push_back(real);
    }
}

static std::tuple<std::string, std::string, std::string, std::optional<long>> countdownNow(const Json& real) {
    auto n = model::daysUntil(gs(real, "date", ""));
    auto w = model::countdownWords(real, n);
    std::string numS = w.number, after = w.after;
    if (n && *n > 0 && gs(real, "show") == "days + time") {
        auto d = model::parseIsoDate(model::pyStrip(gs(real, "date")));
        if (d) {
            GDateTime* target = g_date_time_new_local(d->y, d->m, d->d, 0, 0, 0);
            GDateTime* now = g_date_time_new_now_local();
            long long secs = std::max<long long>(0, g_date_time_difference(target, now) / G_USEC_PER_SEC);
            g_date_time_unref(target);
            g_date_time_unref(now);
            char b[64];
            snprintf(b, sizeof b, "%lldd %02lldh %02lldm %02llds", secs / 86400, secs / 3600 % 24, secs / 60 % 60, secs % 60);
            numS = b;
        }
        after = model::countdownAfterTime(real);
    }
    return {w.before, numS, after, n};
}

void App::drawCountdown(cairo_t* cr, const Json& el, const Json& real, double x0, double y0, double x1, double y1,
                        double z, const Json& fargs) {
    FontArgs fa = fargsOf(fargs);
    std::string color = el.str("color", gs(page(), "text_color"));
    auto [before, numS, after, n] = countdownNow(real);
    double gap = 8 * z;
    std::string style = gs(real, "style", "text");
    bool digits = style != "text" && n && *n > 0 && gs(real, "show") != "days + time";
    struct Part {
        std::string kind, val;
        PicsPtr img;
        double w;
    };
    std::vector<Part> parts;
    if (!before.empty()) parts.push_back({"text", before, nullptr, measure(cr, before, fa)});
    if (digits) {
        int hh = std::max(12, (int)std::min(real.i("h") - 8, real.i("size", 22) + 8));
        Image img = art::counterImage(std::stoll(numS), (int)numS.size(), style, hh);
        int w = std::max(1, pyRound(img.w * z)), h = std::max(1, pyRound(img.h * z));
        auto p = photo("cdimg|" + numS + "|" + style + "|" + std::to_string(hh) + "|" + std::to_string(w),
                       [&] { return picsFromAnim({img.resize(w, h, Filter::Nearest)}, 0); });
        parts.push_back({"img", "", p, (double)w});
    } else if (!numS.empty()) {
        parts.push_back({"num", numS, nullptr, measure(cr, numS, fa)});
    }
    if (!after.empty()) parts.push_back({"text", after, nullptr, measure(cr, after, fa)});
    double total = gap * std::max(0, (int)parts.size() - 1);
    for (auto& p : parts) total += p.w;
    std::string align = gs(el, "align", "center");
    double x = align == "left" ? x0 : align == "right" ? x1 - total : (x0 + x1 - total) / 2;
    double cy = (y0 + y1) / 2;
    for (auto& p : parts) {
        if (p.kind == "img")
            paintPics(cr, p.img, x, cy - p.img->h / 2.0, 0);
        else
            text(cr, x, cy, p.val, fa, color, "w");
        x += p.w + gap;
    }
}

void App::drawGallery(cairo_t* cr, const Json& el, const Json& real, double x0, double y0, double x1, double y1, double z) {
    Json pics = real.get("pictures");
    if (el.get("bg").truthy()) fillRect(cr, x0, y0, x1, y1, gs(el, "bg"));
    if (!pics.truthy() || !pics.isArray()) {
        fillRect(cr, x0, y0, x1, y1, "#e0e0e0");
        strokeRect(cr, x0, y0, x1, y1, "#808080", 1, {4, 2});
        centerText(cr, x0, y0, x1, y1, "Double-click to add pictures\n(or drop them here)", {"Arial", 12, false, false, false},
                   "#404040");
        return;
    }
    auto g = model::galleryLayout(real);
    std::string frame = gs(real, "frame", "3D");
    int bw = model::galleryFrameWidth(frame);
    std::string fc = real.str("frame_color", GRAY);
    for (size_t i = 0; i < pics.size() && i < g.pos.size(); i++) {
        std::string path = S(pics.at(i));
        double cx0 = x0 + g.pos[i].first * z, cy0 = y0 + g.pos[i].second * z;
        double cx1 = cx0 + g.cw * z, cy1 = cy0 + g.ch * z;
        int b = bw ? std::max(1, pyRound(bw * z)) : 0;
        if (frame == "3D" || frame == "sunken")
            bevel(cr, cx0, cy0, cx1 - 1, cy1 - 1, frame == "3D", b, fc.c_str(), shade(fc, 1.6), shade(fc, 0.4));
        else if (frame == "solid")
            fillRect(cr, cx0, cy0, cx1 - 1, cy1 - 1, fc);
        int tw = std::max(1, (int)(cx1 - cx0 - 2 * b)), th = std::max(1, (int)(cy1 - cy0 - 2 * b));
        PicsPtr p;
        if (!path.empty() && g_file_test(path.c_str(), G_FILE_TEST_IS_REGULAR)) {
            try {
                std::string key = "gthumb|" + path + "|" + num(fileMtime(path)) + "|" + std::to_string(tw) + "|" + std::to_string(th);
                p = photo(key, [&] {
                    art::Anim a = imagefx::load(path);
                    return picsFromAnim({fit(a.frames.at(0).convert(Mode::RGB), tw, th, Filter::Lanczos)}, 0);
                });
            } catch (const std::exception&) {
                p = nullptr;
            }
        }
        if (p) {
            paintPics(cr, p, cx0 + b, cy0 + b, 0);
        } else {
            fillRect(cr, cx0 + b, cy0 + b, cx1 - b, cy1 - b, "#e0e0e0");
            centerText(cr, cx0, cy0, cx1, cy1, "missing", {"Arial", 10, false, false, false}, "#800000");
        }
    }
}

// Lay out formatted text (bold/italic/underline/links) word by word.
// With measure=true nothing is drawn; it just returns how tall the text is.
double App::drawRich(cairo_t* cr, const Json& el, double x0, double y0, double width, const Json& fargs,
                     const std::string& color, const std::string& align, bool measureOnly) {
    FontArgs base = fargsOf(fargs);
    width = std::max(8.0, width);
    auto fnt = [&](const Json& st) {
        return FontArgs{base.fam, base.px, base.bold || st.get("b").truthy(), base.italic || st.get("i").truthy(),
                        st.get("u").truthy() || st.get("link").truthy()};
    };
    struct Tok {
        std::string s;
        Json st;
        FontArgs f;
        double w;
    };
    std::vector<std::vector<Tok>> lines(1);
    double lw = 0;
    bool wrapped = false;
    Json runs = model::richRuns(el);
    for (auto& run : runs.arr()) {
        Json st = run.size() > 1 && run.at(1).isObject() ? run.at(1) : Json::object();
        FontArgs f = fnt(st);
        std::string s = S(run.at(0));
        size_t i = 0;
        while (i < s.size()) {
            size_t j = s.find_first_of("\n ", i);
            std::vector<std::string> toks;
            if (j == std::string::npos) {
                toks.push_back(s.substr(i));
                i = s.size();
            } else {
                if (j > i) toks.push_back(s.substr(i, j - i));
                toks.push_back(s.substr(j, 1));
                i = j + 1;
            }
            for (auto& tok : toks) {
                if (tok == "\n") {
                    lines.emplace_back();
                    lw = 0;
                    wrapped = false;
                    continue;
                }
                double w = measure(cr, tok, f);
                if (tok == " " && lines.back().empty() && wrapped) continue;
                if (tok != " " && !lines.back().empty() && lw + w > width) {
                    lines.emplace_back();
                    lw = 0;
                    wrapped = true;
                }
                lines.back().push_back({tok, st, f, w});
                lw += w;
            }
        }
    }
    double baseLh = linespace(cr, fnt(Json::object()));
    double y = y0;
    std::string link = gs(page(), "link_color");
    for (auto line : lines) {
        while (!line.empty() && line.back().s == " ") line.pop_back();
        double total = 0;
        for (auto& tk : line) total += tk.w;
        double x = align == "left" ? x0 : align == "right" ? x0 + width - total : x0 + (width - total) / 2;
        if (!measureOnly) {
            for (auto& tk : line) {
                if (tk.s != " " || tk.st.get("u").truthy() || tk.st.get("link").truthy())
                    text(cr, x, y, tk.s, tk.f, tk.st.get("link").truthy() ? link : color, "nw");
                x += tk.w;
            }
        }
        double lh = baseLh;
        if (!line.empty()) {
            lh = 0;
            for (auto& tk : line) lh = std::max(lh, linespace(cr, tk.f));
        }
        y += measureOnly ? std::max(lh, base.px * 1.3) : lh;  // web pages space lines at 1.3 x the size
    }
    return y - y0;
}

}  // namespace wm::gui
