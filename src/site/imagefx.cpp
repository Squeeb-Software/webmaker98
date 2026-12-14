// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
#include "site/imagefx.h"

#include <glib.h>

#include <cmath>
#include <map>
#include <mutex>
#include <stdexcept>

#include "core/imageio.h"
#include "core/pyrandom.h"

namespace wm::imagefx {

const char* const EDIT_KEYS[8] = {"crop", "rotate", "flip_h", "flip_v", "filter", "frame", "frame_size", "frame_color"};

const std::vector<Filter>& filters() {
    static const std::vector<Filter> v = {
        {"none", "None", "The picture as it is"},
        {"web216", "Web-safe", "The 216 'web-safe' colours of 1996, dithered"},
        {"vga16", "16 colours", "The 16 colours of a Windows 3.1 / VGA screen, dithered"},
        {"bayer", "Crosshatch", "16 colours with the cross-hatch pattern of old dithering"},
        {"cga", "CGA", "Black, cyan, magenta and white, like a 1980s PC"},
        {"gameboy", "Game Boy", "Four shades of green"},
        {"bw", "1-bit", "Black and white dots, like an early Mac"},
        {"gray", "Greyscale", "Shades of grey"},
        {"sepia", "Sepia", "Old brown photo"},
        {"pixelate", "Pixelate", "Big chunky pixels"},
        {"posterize", "Posterize", "Few, flat colours"},
        {"jpeg", "Crunchy", "Badly compressed JPEG, like a dial-up download"},
        {"crt", "CRT", "Monitor scanlines"}};
    return v;
}

const std::vector<Frame>& frames() {
    static const std::vector<Frame> v = {
        {"none", "None", "#000000", "No frame"},
        {"raised", "3D", "#c0c0c0", "Raised grey bevel, like a Windows 95 button"},
        {"sunken", "Sunken", "#c0c0c0", "Pressed-in bevel"},
        {"ridge", "Ridge", "#8080ff", "Classic table border in any colour"},
        {"solid", "Line", "#000000", "A plain line in any colour"},
        {"double", "Double", "#000080", "Two thin lines"},
        {"dotted", "Dotted", "#ff00ff", "A row of dots"},
        {"gold", "Gold", "#d4af37", "Fancy gold picture frame"},
        {"wood", "Wood", "#8b5a2b", "Wooden picture frame"},
        {"polaroid", "Polaroid", "#ffffff", "Instant photo with a wide bottom edge"},
        {"film", "Film", "#101010", "Strip of camera film"},
        {"stamp", "Stamp", "#ffffff", "Postage stamp with a holey edge"},
        {"neon", "Neon", "#00ffff", "Glowing neon tube"},
        {"rainbow", "Rainbow", "#ff0000", "Stripes of the rainbow"},
        {"shadow", "Shadow", "#000000", "A hard drop shadow"}};
    return v;
}

std::string frameColor(const std::string& style) {
    for (auto& f : frames())
        if (f.key == style) return f.color;
    return "#000000";
}

bool frameWithoutColor(const std::string& style) {
    return style == "none" || style == "gold" || style == "wood" || style == "film" || style == "rainbow";
}

bool isEdited(const Json& el) {
    Json crop = el.get("crop");
    Json identity = Json::array({0, 0, 1, 1});
    bool cropped = crop.truthy() && !(crop.isArray() && crop == identity);
    std::string filter = el.has("filter") ? el.get("filter").toStr() : "none";
    std::string frame = el.has("frame") ? el.get("frame").toStr() : "none";
    if (el.has("filter") && el.get("filter").isString()) filter = el.get("filter").asString();
    if (el.has("frame") && el.get("frame").isString()) frame = el.get("frame").asString();
    return cropped || el.get("rotate").truthy() || el.get("flip_h").truthy() || el.get("flip_v").truthy() ||
           filter != "none" || frame != "none";
}

std::vector<std::string> editKey(const Json& el) {
    std::vector<std::string> out;
    for (const char* k : EDIT_KEYS) out.push_back(pyRepr(el.get(k)));
    return out;
}

std::string editKeyRepr(const Json& el) {
    std::string s = "(";
    auto parts = editKey(el);
    for (size_t i = 0; i < parts.size(); i++) {
        if (i) s += ", ";
        s += pyReprStr(parts[i]);
    }
    return s + ")";
}

// ------------------------------------------------------------------ loading
art::Anim load(const std::string& src) {
    std::string err;
    auto f = cachedFrames(src, &err);
    if (!f) throw std::runtime_error(err.empty() ? "cannot identify image file" : err);
    art::Anim a;
    a.frames = f->frames;
    a.duration = f->duration;
    return a;
}

static double pyround(double v) { return std::nearbyint(v); }

Image geometry(const Image& img0, const Json& el) {
    Image img = img0;
    Json crop = el.get("crop");
    if (crop.truthy() && crop.isArray() && crop.size() == 4 && crop != Json::array({0, 0, 1, 1})) {
        int w = img.w, h = img.h;
        double x0 = crop.at(0).asDouble(), y0 = crop.at(1).asDouble(), x1 = crop.at(2).asDouble(),
               y1 = crop.at(3).asDouble();
        int b0 = (int)pyround(x0 * w), b1 = (int)pyround(y0 * h), b2 = (int)pyround(x1 * w), b3 = (int)pyround(y1 * h);
        if (b2 - b0 >= 1 && b3 - b1 >= 1) img = img.crop(b0, b1, b2, b3);
    }
    Json rv = el.get("rotate");
    long long rot = rv.truthy() ? rv.asInt() : 0;
    rot = ((rot % 360) + 360) % 360;
    if (rot) img = img.rotate((double)-rot, wm::Filter::Nearest, true);
    if (el.get("flip_h").truthy()) img = img.mirror();
    if (el.get("flip_v").truthy()) img = img.flip();
    return img;
}

bool sourceSize(const Json& el, int& w, int& h) {
    try {
        art::Anim a = load(el.get("src").asString());
        Image g = geometry(a.frames[0], el);
        w = g.w;
        h = g.h;
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

// ------------------------------------------------------------------ filters
namespace {
std::vector<RGBA> hexList(std::initializer_list<const char*> l) {
    std::vector<RGBA> out;
    for (const char* s : l) out.push_back(art::hexOr(s, rgb(0, 0, 0)));
    return out;
}

const std::vector<RGBA>& palette(const std::string& name) {
    static std::map<std::string, std::vector<RGBA>> pals = [] {
        std::map<std::string, std::vector<RGBA>> m;
        std::vector<RGBA> web;
        for (int r = 0; r < 256; r += 51)
            for (int g = 0; g < 256; g += 51)
                for (int b = 0; b < 256; b += 51) web.push_back(rgb(r, g, b));
        m["web216"] = web;
        auto vga = hexList({"#000000", "#800000", "#008000", "#808000", "#000080", "#800080", "#008080", "#c0c0c0",
                            "#808080", "#ff0000", "#00ff00", "#ffff00", "#0000ff", "#ff00ff", "#00ffff", "#ffffff"});
        m["vga16"] = vga;
        m["bayer"] = vga;
        m["cga"] = hexList({"#000000", "#55ffff", "#ff55ff", "#ffffff"});
        m["gameboy"] = hexList({"#0f380f", "#306230", "#8bac0f", "#9bbc0f"});
        return m;
    }();
    return pals[name];
}

const int BAYER4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

Image bayer(int w, int h, int spread) {
    Image out = Image::gray(w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            out.px[(size_t)y * w + x] = (uint8_t)(int)((BAYER4[y % 4][x % 4] + 0.5) / 16 * 2 * spread);
    return out;
}

Image flatten(const Image& img) {
    Image base(Mode::RGB, img.w, img.h, rgb(255, 255, 255));
    base.paste(img, 0, 0, img.alpha());
    return base;
}
}  // namespace

Image applyFilter(const Image& img0, const std::string& name) {
    if (name.empty() || name == "none") return img0;
    Image img = img0.mode == Mode::RGBA ? img0 : img0.convert(Mode::RGBA);
    Image alpha = img.alpha();
    Image rgbImg = flatten(img);
    Image hardAlpha = alpha.point([](int a) { return a >= 128 ? 255 : 0; });
    Image out;
    if (name == "web216" || name == "vga16" || name == "cga" || name == "gameboy") {
        out = quantizeTo(rgbImg, palette(name), true);
        alpha = hardAlpha;
    } else if (name == "bayer") {
        int spread = 48;
        Image pat = bayer(rgbImg.w, rgbImg.h, spread);
        Image shifted = chopsAdd(rgbImg, Image::merge(pat, pat, pat), 1.0, -spread);
        out = quantizeTo(shifted, palette("bayer"), false);
        alpha = hardAlpha;
    } else if (name == "bw") {
        out = toBilevel(rgbImg.convert(Mode::L), true).convert(Mode::RGB);
        alpha = hardAlpha;
    } else if (name == "gray") {
        out = rgbImg.convert(Mode::L).convert(Mode::RGB);
    } else if (name == "sepia") {
        out = colorize(autocontrast(rgbImg.convert(Mode::L)), art::hexOr("#2b1a08"), art::hexOr("#fff0c8"));
    } else if (name == "pixelate") {
        int block = std::max(3, (int)pyround(std::min(rgbImg.w, rgbImg.h) / 40.0));
        int sw = std::max(1, rgbImg.w / block), sh = std::max(1, rgbImg.h / block);
        Image small = rgbImg.resize(sw, sh, wm::Filter::Box);
        out = small.resize(rgbImg.w, rgbImg.h, wm::Filter::Nearest);
        Image aSmall = alpha.resize(sw, sh, wm::Filter::Box);
        alpha = aSmall.resize(rgbImg.w, rgbImg.h, wm::Filter::Nearest);
    } else if (name == "posterize") {
        out = posterize(autocontrast(rgbImg), 2);
    } else if (name == "jpeg") {
        out = jpegRoundTrip(rgbImg, 6);
    } else if (name == "crt") {
        Image lines = Image::gray(rgbImg.w, rgbImg.h, 255);
        Draw d(lines);
        for (int y = 1; y < rgbImg.h; y += 3) d.line(0, y, rgbImg.w, y, grayv(110));
        Image glow = rgbImg.gaussianBlur(0.6);
        out = chopsMultiply(autocontrast(glow, 1), Image::merge(lines, lines, lines));
    } else {
        return img0;
    }
    out = out.convert(Mode::RGBA);
    out.putalpha(alpha);
    return out;
}

// ------------------------------------------------------------------ frames
namespace {
RGBA fxHex(const std::string& c0, const std::string& def) {
    std::string c = c0.empty() ? def : c0;
    size_t a = 0, b = c.size();
    while (a < b && g_ascii_isspace(c[a])) a++;
    while (b > a && g_ascii_isspace(c[b - 1])) b--;
    c = c.substr(a, b - a);
    int v[3];
    for (int k = 0; k < 3; k++) {
        size_t i = 1 + (size_t)k * 2;
        std::string piece = i < c.size() ? c.substr(i, 2) : "";
        bool ok = !piece.empty();
        for (char ch : piece)
            if (!g_ascii_isxdigit(ch)) ok = false;
        if (!ok) return fxHex(def, "#000000");
        v[k] = (int)strtol(piece.c_str(), nullptr, 16);
    }
    return rgb(v[0], v[1], v[2]);
}

RGBA mix(RGBA a, RGBA b, double t) {
    return rgb((int)pyround(a.r + (b.r - a.r) * t), (int)pyround(a.g + (b.g - a.g) * t), (int)pyround(a.b + (b.b - a.b) * t));
}

RGBA shade(RGBA c, double k) { return k > 0 ? mix(c, rgb(255, 255, 255), k) : mix(c, rgb(0, 0, 0), -k); }

void ring(Draw& d, int w, int h, int i, RGBA tl, RGBA br) {
    d.line(i, i, w - 1 - i, i, tl);
    d.line(i, i, i, h - 1 - i, tl);
    d.line(i, h - 1 - i, w - 1 - i, h - 1 - i, br);
    d.line(w - 1 - i, i, w - 1 - i, h - 1 - i, br);
}
}  // namespace

void insets(const std::string& style, int f, int w, int h, int& l, int& t, int& r, int& b) {
    if (style == "polaroid") {
        l = t = r = f;
        b = std::max(f * 3, f + 12);
    } else if (style == "film") {
        int band = std::max(f, 10);
        l = r = std::max(2, f / 3);
        t = b = band;
    } else if (style == "shadow") {
        l = t = 0;
        r = b = f;
    } else {
        l = t = r = b = f;
    }
}

Built buildFrame(const std::string& style, int f, const std::string& color, int w, int h) {
    f = std::max(1, f);
    RGBA col = fxHex(color, frameColor(style));
    int l, t, r, b;
    insets(style, f, w, h, l, t, r, b);
    l = std::min(l, (w - 1) / 2);
    r = std::min(r, (w - 1) / 2);
    t = std::min(t, (h - 1) / 2);
    b = std::min(b, (h - 1) / 2);
    Built out;
    out.box[0] = l;
    out.box[1] = t;
    out.box[2] = w - r;
    out.box[3] = h - b;
    out.under = Image(Mode::RGBA, w, h, rgb(0, 0, 0, 0));
    out.over = Image(Mode::RGBA, w, h, rgb(0, 0, 0, 0));
    Image hole = Image::gray(w, h, 255);
    Draw(hole).rectangle(out.box[0], out.box[1], out.box[2] - 1, out.box[3] - 1, grayv(0));
    Draw d(out.over);
    if (style == "raised" || style == "sunken") {
        RGBA light = shade(col, .9), lighter = shade(col, .45), dark = shade(col, -.35), darker = shade(col, -.8);
        d.rectangle(0, 0, w - 1, h - 1, col);
        bool raised = style == "raised";
        for (int i = 0; i < f; i++) {
            RGBA tl, br;
            if (i == 0) {
                tl = raised ? lighter : dark;
                br = raised ? darker : light;
            } else if (i == f - 1 && f > 2) {
                tl = raised ? dark : darker;
                br = raised ? light : lighter;
            } else if (i == 1) {
                tl = raised ? light : darker;
                br = raised ? dark : lighter;
            } else {
                continue;
            }
            ring(d, w, h, i, tl, br);
        }
    } else if (style == "ridge") {
        RGBA hi = shade(col, .55), lo = shade(col, -.5);
        for (int i = 0; i < f; i++) {
            bool outer = i < f / 2.0;
            ring(d, w, h, i, outer ? hi : lo, outer ? lo : hi);
        }
    } else if (style == "solid") {
        d.rectangle(0, 0, w - 1, h - 1, col);
    } else if (style == "double") {
        int line = std::max(1, f / 3);
        for (int i = 0; i < line; i++) {
            ring(d, w, h, i, col, col);
            ring(d, w, h, f - 1 - i, col, col);
        }
    } else if (style == "dotted") {
        int dot = std::max(2, f);
        int step = dot + std::max(2, dot / 2);
        for (int x = 0; x < w - dot + 1; x += step) {
            d.ellipse(x, 0, x + dot - 1, dot - 1, col);
            d.ellipse(x, h - dot, x + dot - 1, h - 1, col);
        }
        for (int y = 0; y < h - dot + 1; y += step) {
            d.ellipse(0, y, dot - 1, y + dot - 1, col);
            d.ellipse(w - dot, y, w - 1, y + dot - 1, col);
        }
    } else if (style == "gold") {
        RGBA stops[5] = {rgb(122, 90, 18), rgb(249, 226, 122), rgb(184, 134, 11), rgb(255, 242, 168), rgb(139, 101, 8)};
        for (int i = 0; i < f; i++) {
            double p = (double)i / std::max(1, f - 1) * 4;
            int k = std::min(3, (int)p);
            RGBA c = mix(stops[k], stops[k + 1], p - k);
            ring(d, w, h, i, shade(c, .15), shade(c, -.25));
        }
        if (f >= 6) {
            int rr = std::max(2, f / 4);
            int cs[4][2] = {{f / 2, f / 2}, {w - 1 - f / 2, f / 2}, {f / 2, h - 1 - f / 2}, {w - 1 - f / 2, h - 1 - f / 2}};
            for (auto& c : cs) d.ellipse(c[0] - rr, c[1] - rr, c[0] + rr, c[1] + rr, rgb(255, 246, 190), rgb(122, 90, 18));
        }
    } else if (style == "wood") {
        PyRandom rnd(7);
        RGBA base = col;
        Image horiz(Mode::RGB, w, h, base), vert(Mode::RGB, w, h, base);
        Draw hd(horiz), vd(vert);
        for (int y = 0; y < h; y++) {
            double k = rnd.uniform(-.25, .15);
            hd.line(0, y, w, y, shade(base, k));
        }
        for (int x = 0; x < w; x++) {
            double k = rnd.uniform(-.25, .15);
            vd.line(x, 0, x, h, shade(base, k));
        }
        Image sides = Image::gray(w, h, 0);
        Draw(sides).polygon({{0, 0}, {(double)f, (double)f}, {(double)f, (double)(h - f)}, {0, (double)h}}, grayv(255));
        Draw(sides).polygon(
            {{(double)w, 0}, {(double)(w - f), (double)f}, {(double)(w - f), (double)(h - f)}, {(double)w, (double)h}},
            grayv(255));
        Image wood = horiz;
        wood.paste(vert, 0, 0, sides);
        out.over.paste(wood.convert(Mode::RGBA), 0, 0);
        ring(d, w, h, 0, shade(base, .3), shade(base, -.6));
        ring(d, w, h, f - 1, shade(base, -.6), shade(base, .3));
    } else if (style == "polaroid") {
        d.rectangle(0, 0, w - 1, h - 1, col, shade(col, -.25));
    } else if (style == "film") {
        d.rectangle(0, 0, w - 1, h - 1, col);
        int band = t;
        int hw = std::max(3, band / 2), hh = std::max(3, band / 2);
        int gap = std::max(4, hw);
        int yTop = (band - hh) / 2, yBot = h - band + (band - hh) / 2;
        for (int x = gap / 2; x < w - hw; x += hw + gap)
            for (int y : {yTop, yBot}) d.rectangle(x, y, x + hw - 1, y + hh - 1, rgb(240, 235, 220));
    } else if (style == "stamp") {
        d.rectangle(0, 0, w - 1, h - 1, col);
        int rr = std::max(2, f / 3);
        int step = rr * 3;
        RGBA clear = rgb(0, 0, 0, 0);
        for (int x = 0; x < w + step; x += step) {
            d.ellipse(x - rr, -rr, x + rr, rr, clear);
            d.ellipse(x - rr, h - 1 - rr, x + rr, h - 1 + rr, clear);
        }
        for (int y = 0; y < h + step; y += step) {
            d.ellipse(-rr, y - rr, rr, y + rr, clear);
            d.ellipse(w - 1 - rr, y - rr, w - 1 + rr, y + rr, clear);
        }
        ring(d, w, h, f - 1, shade(col, -.3), shade(col, -.3));
    } else if (style == "neon") {
        d.rectangle(0, 0, w - 1, h - 1, rgb(12, 8, 24));
        for (int i = 0; i < f; i++) {
            double k = fabs(i - (f - 1) / 2.0) / std::max(1.0, (f - 1) / 2.0);
            RGBA c = mix(mix(col, rgb(12, 8, 24), pow(k, 1.2)), rgb(255, 255, 255), std::max(0.0, .6 - k * 1.5));
            ring(d, w, h, i, c, c);
        }
    } else if (style == "rainbow") {
        RGBA bands[7] = {rgb(255, 0, 0), rgb(255, 128, 0), rgb(255, 255, 0), rgb(0, 200, 0),
                         rgb(0, 128, 255), rgb(75, 0, 200), rgb(160, 0, 220)};
        for (int i = 0; i < f; i++) {
            RGBA c = bands[(int)((double)i / f * 7)];
            ring(d, w, h, i, c, c);
        }
    } else if (style == "shadow") {
        Image sh(Mode::RGBA, w, h, rgb(0, 0, 0, 0));
        RGBA c = col;
        c.a = 255;
        Draw(sh).rectangle(f, f, w - 1, h - 1, c);
        out.under = sh;
    }
    if (style != "shadow") out.over.putalpha(chopsMultiply(out.over.alpha(), hole));
    return out;
}

art::Anim render(const Json& el, int w, int h) {
    art::Anim src = load(el.get("src").asString());
    w = std::max(1, w);
    h = std::max(1, h);
    std::string style = el.has("frame") ? el.get("frame").toStr() : "none";
    if (el.get("frame").isString()) style = el.get("frame").asString();
    Built built;
    int box[4] = {0, 0, w, h};
    bool framed = style != "none";
    if (framed) {
        Json fs = el.get("frame_size", Json(8));
        built = buildFrame(style, (int)fs.asInt(8), el.get("frame_color").isString() ? el.get("frame_color").asString() : "",
                           w, h);
        for (int i = 0; i < 4; i++) box[i] = built.box[i];
    }
    int iw = std::max(1, box[2] - box[0]), ih = std::max(1, box[3] - box[1]);
    std::string filter = el.get("filter").isString() ? el.get("filter").asString() : "none";
    art::Anim out;
    out.duration = src.duration;
    for (auto& fr : src.frames) {
        Image img = geometry(fr, el).resize(iw, ih, wm::Filter::Lanczos);
        img = applyFilter(img, filter);
        if (!framed) {
            out.frames.push_back(img);
            continue;
        }
        Image c = built.under;
        c.alphaComposite(img, box[0], box[1]);
        c.alphaComposite(built.over);
        out.frames.push_back(c);
    }
    return out;
}

// ------------------------------------------------------------------ previews
Image samplePicture(int w, int h) {
    Image img(Mode::RGBA, w, h, rgb(0, 0, 0, 0));
    Draw d(img);
    for (int y = 0; y < h; y++) d.line(0, y, w, y, mix(rgb(40, 60, 200), rgb(255, 170, 80), (double)y / h));
    d.ellipse(w * .55, h * .2, w * .85, h * .6, rgb(255, 240, 120));
    d.polygon({{0, (double)h}, {0, h * .7}, {w * .3, h * .5}, {w * .6, h * .75}, {(double)w, h * .55}, {(double)w, (double)h}},
              rgb(40, 140, 60));
    return img;
}

std::vector<Preview> filterPreviews(const Json& el, int w, int h) {
    Image base;
    bool have = false;
    std::string src = el.get("src").isString() ? el.get("src").asString() : "";
    if (!src.empty() && g_file_test(src.c_str(), G_FILE_TEST_IS_REGULAR)) {
        try {
            art::Anim a = load(src);
            base = fit(geometry(a.frames[0], el), w, h, wm::Filter::Lanczos);
            have = true;
        } catch (const std::exception&) {
        }
    }
    if (!have) base = samplePicture(w, h);
    std::vector<Preview> out;
    for (auto& f : filters()) out.push_back({f.key, applyFilter(base, f.key), f.label + ": " + f.tip});
    return out;
}

std::vector<Preview> framePreviews(const Json& el, int w, int h) {
    Image pic = samplePicture(w, h);
    std::vector<Preview> out;
    for (auto& fr : frames()) {
        Image img;
        if (fr.key == "none") {
            img = pic;
        } else {
            std::string col = fr.color;
            if (el.get("frame").isString() && el.get("frame").asString() == fr.key)
                col = el.get("frame_color").isString() ? el.get("frame_color").asString() : "";
            Built b = buildFrame(fr.key, 5, col, w, h);
            img = b.under;
            img.alphaComposite(pic.resize(b.box[2] - b.box[0], b.box[3] - b.box[1]), b.box[0], b.box[1]);
            img.alphaComposite(b.over);
        }
        Image bg(Mode::RGBA, w, h, rgb(192, 192, 192, 255));
        bg.alphaComposite(img);
        out.push_back({fr.key, bg, fr.label + ": " + fr.tip});
    }
    return out;
}

}  // namespace wm::imagefx
