// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
#include "site/wordart.h"

#include <glib.h>

#include <algorithm>
#include <cmath>
#include <map>

#include "site/art.h"

namespace wm::wordart {

const char* const DEPTHS[3] = {"none", "3D", "shadow"};

const std::vector<Shape>& shapes() {
    static const std::vector<Shape> v = {{"straight", "Straight", "Plain and straight"},
                                         {"arch", "Arch", "Curves up like a rainbow"},
                                         {"valley", "Valley", "Dips down in the middle"},
                                         {"wave", "Wave", "Wavy, like a flag"},
                                         {"slant-up", "Slant up", "Climbs from left to right"},
                                         {"slant-down", "Slant down", "Falls from left to right"},
                                         {"bulge", "Bulge", "Big in the middle, small at the ends"},
                                         {"grow", "Zoom", "Starts small and gets bigger"},
                                         {"shrink", "Fade away", "Starts big and gets smaller"}};
    return v;
}

const std::vector<Fill>& fills() {
    static const std::vector<Fill> v = {
        {"rainbow", "Rainbow", {}, true, rgb(60, 0, 90)},
        {"gold", "Gold", {rgb(255, 245, 170), rgb(230, 175, 40), rgb(255, 225, 110), rgb(150, 95, 10)}, true, rgb(90, 55, 0)},
        {"fire", "Fire", {rgb(255, 255, 140), rgb(255, 170, 0), rgb(230, 30, 0)}, true, rgb(100, 10, 0)},
        {"ocean", "Ocean", {rgb(190, 255, 255), rgb(0, 150, 255), rgb(0, 20, 140)}, true, rgb(0, 0, 70)},
        {"chrome", "Chrome", {rgb(255, 255, 255), rgb(170, 175, 195), rgb(55, 60, 80), rgb(230, 235, 250)}, true,
         rgb(40, 40, 60)},
        {"sunset", "Sunset", {rgb(255, 240, 100), rgb(255, 100, 150), rgb(120, 40, 200)}, true, rgb(50, 0, 80)},
        {"toxic", "Toxic", {rgb(230, 255, 80), rgb(60, 220, 0), rgb(0, 110, 0)}, true, rgb(0, 60, 0)},
        {"candy", "Candy", {rgb(255, 220, 245), rgb(255, 90, 200), rgb(160, 0, 140)}, true, rgb(90, 0, 70)},
        {"custom", "Custom", {}, false, RGBA{}}};
    return v;
}

std::vector<std::string> shapeKeys() {
    std::vector<std::string> out;
    for (auto& s : shapes()) out.push_back(s.key);
    return out;
}

std::vector<std::string> fillKeys() {
    std::vector<std::string> out;
    for (auto& f : fills()) out.push_back(f.key);
    return out;
}

namespace {
// wordart._hex: "#rrggbb" only
RGBA hex6(const Json& v, RGBA def) {
    if (!v.isString()) return def;
    std::string c = v.asString();
    size_t a = 0, b = c.size();
    while (a < b && g_ascii_isspace(c[a])) a++;
    while (b > a && g_ascii_isspace(c[b - 1])) b--;
    c = c.substr(a, b - a);
    int out[3];
    for (int k = 0; k < 3; k++) {
        size_t i = 1 + (size_t)k * 2;
        if (i >= c.size()) return def;
        std::string piece = c.substr(i, 2);
        for (char ch : piece)
            if (!g_ascii_isxdigit(ch)) return def;
        out[k] = (int)strtol(piece.c_str(), nullptr, 16);
    }
    return rgb(out[0], out[1], out[2]);
}

struct ShapeAt {
    double dy, slope, size;
};

ShapeAt shapeAt(const std::string& name, double t) {
    if (name == "arch") return {-sin(M_PI * t), -M_PI * cos(M_PI * t), 1};
    if (name == "valley") return {sin(M_PI * t), M_PI * cos(M_PI * t), 1};
    if (name == "wave") return {sin(2 * M_PI * t), 2 * M_PI * cos(2 * M_PI * t), 1};
    if (name == "slant-up") return {1 - 2 * t, -2, 1};
    if (name == "slant-down") return {2 * t - 1, 2, 1};
    if (name == "bulge") return {0, 0, 0.55 + 0.6 * sin(M_PI * t)};
    if (name == "grow") return {0, 0, 0.45 + 0.7 * t};
    if (name == "shrink") return {0, 0, 1.15 - 0.7 * t};
    return {0, 0, 1};
}

Image gradient(const std::string& kind, int w0, int h0, RGBA c1, RGBA c2) {
    int w = std::max(1, w0), h = std::max(1, h0);
    Image img(Mode::RGB, w, h, rgb(0, 0, 0));
    Draw d(img);
    if (kind == "rainbow") {
        for (int x = 0; x < w; x++) {
            double r, g, b;
            hsvToRgb((double)x / w * 0.85, 1, 1, r, g, b);
            d.line(x, 0, x, h, rgb((int)(r * 255), (int)(g * 255), (int)(b * 255)));
        }
        Image shine = Image::gray(w, h, 0);
        Draw sd(shine);
        for (int y = 0; y < h; y++)
            sd.line(0, y, w, y, grayv((int)(110 * std::max(0.0, 1 - fabs((double)y / h - 0.25) * 4))));
        return composite(Image(Mode::RGB, w, h, rgb(255, 255, 255)), img, shine);
    }
    std::vector<RGBA> stops;
    if (kind == "solid") {
        stops = {c1, c1};
    } else {
        for (auto& f : fills())
            if (f.key == kind && !f.stops.empty()) stops = f.stops;
        if (stops.empty()) stops = {c1, c2};  // custom
    }
    int n = (int)stops.size() - 1;
    for (int y = 0; y < h; y++) {
        double p = (double)y / std::max(1, h - 1) * n;
        int k = std::min(n - 1, (int)p);
        RGBA a = stops[k], b = stops[k + 1];
        double f = p - k;
        d.line(0, y, w, y,
               rgb((int)(a.r + (b.r - a.r) * f), (int)(a.g + (b.g - a.g) * f), (int)(a.b + (b.b - a.b) * f)));
    }
    return img;
}

std::vector<std::string> chars(const std::string& s) {
    std::vector<std::string> out;
    const char* p = s.c_str();
    while (*p) {
        const char* n = g_utf8_next_char(p);
        out.emplace_back(p, n - p);
        p = n;
    }
    return out;
}

double pyround(double v) { return std::nearbyint(v); }  // round half to even, like Python
}  // namespace

Image render(const Json& el, int w, int h) {
    w = std::max(8, w);
    h = std::max(8, h);
    std::string text = el.get("text").truthy() && el.get("text").isString() ? el.get("text").asString() : " ";
    for (auto& c : text)
        if (c == '\n') c = ' ';
    std::string shape = el.has("shape") ? el.get("shape").toStr() : "arch";
    static const std::map<std::string, std::string> fonts = {
        {"Chunky", "impact"}, {"Bold", "bold"}, {"Plain", "regular"}, {"Typewriter", "mono"}};
    auto fk = fonts.find(el.get("wa_font").isString() ? el.get("wa_font").asString() : "");
    std::string kind = fk != fonts.end() ? fk->second : "impact";
    Json ov = el.get("outline", Json(2));
    int outline = ov.truthy() ? (int)ov.asInt() : 0;
    std::string depthStyle = el.has("depth") ? el.get("depth").toStr() : "3D";
    bool curvy = shape == "arch" || shape == "valley" || shape == "wave" || shape == "slant-up" || shape == "slant-down";

    auto letters = chars(text);
    double freeShare = curvy ? 0.34 : 0.0;
    int size = (int)(h * (1 - freeShare) * 0.78);
    std::vector<double> scales;
    for (int it = 0; it < 6; it++) {
        const Font& f = art::font(size, kind);
        std::vector<double> widths;
        for (auto& ch : letters) widths.push_back(std::max(1.0, f.length(ch)));
        double total = 0;
        for (double wd : widths) total += wd;
        scales.clear();
        double before = 0;
        for (size_t i = 0; i < letters.size(); i++) {
            scales.push_back(shapeAt(shape, (before + widths[i] / 2) / total).size);
            before += widths[i];
        }
        double real = 0, maxScale = 0;
        for (size_t i = 0; i < widths.size(); i++) {
            real += widths[i] * scales[i];
            maxScale = std::max(maxScale, scales[i]);
        }
        double room = w * 0.94 - 2 * outline - (depthStyle != "none" ? size * 0.12 : 0);
        double tall = size * maxScale;
        double k = std::min({room / std::max(1.0, real), h * (1 - freeShare) * 0.85 / std::max(1.0, tall), 1.0});
        if (k >= 0.99) break;
        size = std::max(6, (int)(size * k));
    }
    const Font& f = art::font(size, kind);
    std::vector<double> widths;
    double total = 0;
    for (size_t i = 0; i < letters.size(); i++) {
        widths.push_back(std::max(1.0, f.length(letters[i])) * scales[i]);
        total += widths.back();
    }
    double amp = h * freeShare / 2;
    double left = (w - total) / 2;

    Image fillMask = Image::gray(w, h, 0), edgeMask = Image::gray(w, h, 0);
    double x = left;
    int pad = outline + 4;
    for (size_t i = 0; i < letters.size(); i++) {
        const std::string& ch = letters[i];
        double cw = widths[i], s = scales[i];
        double t = (x + cw / 2 - left) / std::max(1.0, total);
        ShapeAt sa = shapeAt(shape, t);
        double xc = x + cw / 2, yc = h / 2.0 + sa.dy * amp;
        x += cw;
        if (ch == " ") continue;
        const Font& cf = art::font(std::max(6, (int)(size * s)), kind);
        int l, tp, r, b;
        cf.bbox(ch, l, tp, r, b, outline);
        int gw = r - l + 2 * pad, gh = b - tp + 2 * pad;
        Image glyph = Image::gray(gw, gh, 0), edge = Image::gray(gw, gh, 0);
        Draw(glyph).text(pad - l, pad - tp, ch, cf, grayv(255));
        Draw(edge).text(pad - l, pad - tp, ch, cf, grayv(255), outline, grayv(255));
        double angle = curvy ? -atan(sa.slope * amp / std::max(1.0, total)) * 180 / M_PI : 0;
        bool turned = fabs(angle) > 0.5;
        if (turned) {
            glyph = glyph.rotate(angle, Filter::Bicubic, true);
            edge = edge.rotate(angle, Filter::Bicubic, true);
        }
        int ml, mt, mr, mb;
        cf.bbox("H", ml, mt, mr, mb);
        double cyFont = (mt + mb) / 2.0 - tp + pad;
        int ox = (int)pyround(xc - glyph.w / 2.0);
        int oy = (int)pyround(yc - glyph.h / 2.0 + (glyph.h / 2.0 - cyFont) * (turned ? 0 : 1));
        fillMask.pasteColor(grayv(255), ox, oy, glyph);
        edgeMask.pasteColor(grayv(255), ox, oy, edge);
    }

    Image out(Mode::RGBA, w, h, rgb(0, 0, 0, 0));
    int bx0, by0, bx1, by1;
    if (!edgeMask.getbbox(bx0, by0, bx1, by1)) return out;
    std::string fillKind = el.has("fill") ? el.get("fill").toStr() : "rainbow";
    RGBA c1 = hex6(el.get("color1"), rgb(255, 0, 255));
    RGBA c2 = hex6(el.get("color2"), rgb(0, 255, 255));
    RGBA side = rgb((int)(c2.r * 0.35), (int)(c2.g * 0.35), (int)(c2.b * 0.35));
    for (auto& fl : fills())
        if (fl.key == fillKind && fl.hasSide) side = fl.side;
    if (depthStyle == "3D") {
        int depth = std::max(2, size / 9);
        for (int k = depth; k > 0; k--) {
            double m = 0.6 + 0.4 * (1 - (double)k / depth);
            RGBA shade = rgb((int)(side.r * m), (int)(side.g * m), (int)(side.b * m), 255);
            out.paste(Image(Mode::RGBA, w, h, shade), 0, 0, edgeMask.offset(k, k));
        }
    } else if (depthStyle == "shadow") {
        int off = std::max(2, size / 12);
        Image sh = edgeMask.offset(off, off).gaussianBlur(std::max(1.0, size / 40.0));
        out.paste(Image(Mode::RGBA, w, h, rgb(0, 0, 0, 255)), 0, 0,
                  sh.point([](int v) { return (int)pyround(v * 0.6); }));
    }
    if (outline) {
        RGBA oc = hex6(el.get("outline_color"), rgb(0, 0, 0));
        oc.a = 255;
        out.paste(Image(Mode::RGBA, w, h, oc), 0, 0, edgeMask);
    }
    Image grad(Mode::RGB, w, h, rgb(0, 0, 0));
    grad.paste(gradient(fillKind, bx1 - bx0, by1 - by0, c1, c2), bx0, by0);
    out.paste(grad.convert(Mode::RGBA), 0, 0, fillMask);
    return out;
}

Image shapeIcon(const std::string& kind) {
    Json el = Json::object({{"text", "ABCDE"}, {"shape", kind}, {"wa_font", "Chunky"}, {"fill", "ocean"},
                            {"outline", 1}, {"depth", "none"}});
    Image img(Mode::RGBA, 40, 24, rgb(255, 255, 255, 255));
    img.alphaComposite(render(el, 40, 24));
    return img;
}

Image fillIcon(const std::string& kind, const std::string& c1, const std::string& c2) {
    Json el = Json::object({{"text", "Aa"}, {"shape", "straight"}, {"wa_font", "Chunky"}, {"fill", kind},
                            {"color1", c1}, {"color2", c2}, {"outline", 1}, {"depth", "3D"}});
    Image img(Mode::RGBA, 40, 24, rgb(255, 255, 255, 255));
    img.alphaComposite(render(el, 40, 24));
    return img;
}

}  // namespace wm::wordart
