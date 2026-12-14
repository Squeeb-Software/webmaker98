// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
#include "raster.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <map>

#include "fonts.h"
#include "pyrandom.h"

namespace wm {

// ------------------------------------------------------------------ colours
static const std::map<std::string, uint32_t>& colorNames() {
    static const std::map<std::string, uint32_t> m = {
        {"aliceblue", 0xf0f8ff}, {"antiquewhite", 0xfaebd7}, {"aqua", 0x00ffff}, {"aquamarine", 0x7fffd4},
        {"azure", 0xf0ffff}, {"beige", 0xf5f5dc}, {"bisque", 0xffe4c4}, {"black", 0x000000},
        {"blanchedalmond", 0xffebcd}, {"blue", 0x0000ff}, {"blueviolet", 0x8a2be2}, {"brown", 0xa52a2a},
        {"burlywood", 0xdeb887}, {"cadetblue", 0x5f9ea0}, {"chartreuse", 0x7fff00}, {"chocolate", 0xd2691e},
        {"coral", 0xff7f50}, {"cornflowerblue", 0x6495ed}, {"cornsilk", 0xfff8dc}, {"crimson", 0xdc143c},
        {"cyan", 0x00ffff}, {"darkblue", 0x00008b}, {"darkcyan", 0x008b8b}, {"darkgoldenrod", 0xb8860b},
        {"darkgray", 0xa9a9a9}, {"darkgrey", 0xa9a9a9}, {"darkgreen", 0x006400}, {"darkkhaki", 0xbdb76b},
        {"darkmagenta", 0x8b008b}, {"darkolivegreen", 0x556b2f}, {"darkorange", 0xff8c00},
        {"darkorchid", 0x9932cc}, {"darkred", 0x8b0000}, {"darksalmon", 0xe9967a}, {"darkseagreen", 0x8fbc8f},
        {"darkslateblue", 0x483d8b}, {"darkslategray", 0x2f4f4f}, {"darkslategrey", 0x2f4f4f},
        {"darkturquoise", 0x00ced1}, {"darkviolet", 0x9400d3}, {"deeppink", 0xff1493},
        {"deepskyblue", 0x00bfff}, {"dimgray", 0x696969}, {"dimgrey", 0x696969}, {"dodgerblue", 0x1e90ff},
        {"firebrick", 0xb22222}, {"floralwhite", 0xfffaf0}, {"forestgreen", 0x228b22}, {"fuchsia", 0xff00ff},
        {"gainsboro", 0xdcdcdc}, {"ghostwhite", 0xf8f8ff}, {"gold", 0xffd700}, {"goldenrod", 0xdaa520},
        {"gray", 0x808080}, {"grey", 0x808080}, {"green", 0x008000}, {"greenyellow", 0xadff2f},
        {"honeydew", 0xf0fff0}, {"hotpink", 0xff69b4}, {"indianred", 0xcd5c5c}, {"indigo", 0x4b0082},
        {"ivory", 0xfffff0}, {"khaki", 0xf0e68c}, {"lavender", 0xe6e6fa}, {"lavenderblush", 0xfff0f5},
        {"lawngreen", 0x7cfc00}, {"lemonchiffon", 0xfffacd}, {"lightblue", 0xadd8e6}, {"lightcoral", 0xf08080},
        {"lightcyan", 0xe0ffff}, {"lightgoldenrodyellow", 0xfafad2}, {"lightgreen", 0x90ee90},
        {"lightgray", 0xd3d3d3}, {"lightgrey", 0xd3d3d3}, {"lightpink", 0xffb6c1}, {"lightsalmon", 0xffa07a},
        {"lightseagreen", 0x20b2aa}, {"lightskyblue", 0x87cefa}, {"lightslategray", 0x778899},
        {"lightslategrey", 0x778899}, {"lightsteelblue", 0xb0c4de}, {"lightyellow", 0xffffe0},
        {"lime", 0x00ff00}, {"limegreen", 0x32cd32}, {"linen", 0xfaf0e6}, {"magenta", 0xff00ff},
        {"maroon", 0x800000}, {"mediumaquamarine", 0x66cdaa}, {"mediumblue", 0x0000cd},
        {"mediumorchid", 0xba55d3}, {"mediumpurple", 0x9370db}, {"mediumseagreen", 0x3cb371},
        {"mediumslateblue", 0x7b68ee}, {"mediumspringgreen", 0x00fa9a}, {"mediumturquoise", 0x48d1cc},
        {"mediumvioletred", 0xc71585}, {"midnightblue", 0x191970}, {"mintcream", 0xf5fffa},
        {"mistyrose", 0xffe4e1}, {"moccasin", 0xffe4b5}, {"navajowhite", 0xffdead}, {"navy", 0x000080},
        {"oldlace", 0xfdf5e6}, {"olive", 0x808000}, {"olivedrab", 0x6b8e23}, {"orange", 0xffa500},
        {"orangered", 0xff4500}, {"orchid", 0xda70d6}, {"palegoldenrod", 0xeee8aa}, {"palegreen", 0x98fb98},
        {"paleturquoise", 0xafeeee}, {"palevioletred", 0xdb7093}, {"papayawhip", 0xffefd5},
        {"peachpuff", 0xffdab9}, {"peru", 0xcd853f}, {"pink", 0xffc0cb}, {"plum", 0xdda0dd},
        {"powderblue", 0xb0e0e6}, {"purple", 0x800080}, {"rebeccapurple", 0x663399}, {"red", 0xff0000},
        {"rosybrown", 0xbc8f8f}, {"royalblue", 0x4169e1}, {"saddlebrown", 0x8b4513}, {"salmon", 0xfa8072},
        {"sandybrown", 0xf4a460}, {"seagreen", 0x2e8b57}, {"seashell", 0xfff5ee}, {"sienna", 0xa0522d},
        {"silver", 0xc0c0c0}, {"skyblue", 0x87ceeb}, {"slateblue", 0x6a5acd}, {"slategray", 0x708090},
        {"slategrey", 0x708090}, {"snow", 0xfffafa}, {"springgreen", 0x00ff7f}, {"steelblue", 0x4682b4},
        {"tan", 0xd2b48c}, {"teal", 0x008080}, {"thistle", 0xd8bfd8}, {"tomato", 0xff6347},
        {"turquoise", 0x40e0d0}, {"violet", 0xee82ee}, {"wheat", 0xf5deb3}, {"white", 0xffffff},
        {"whitesmoke", 0xf5f5f5}, {"yellow", 0xffff00}, {"yellowgreen", 0x9acd32}};
    return m;
}

static int hexv(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool parseColor(const std::string& in, RGBA& out) {
    std::string s;
    for (char c : in)
        if (!isspace((unsigned char)c)) s += (char)tolower((unsigned char)c);
    if (s.empty()) return false;
    if (s[0] == '#') {
        std::string h = s.substr(1);
        for (char c : h)
            if (hexv(c) < 0) return false;
        if (h.size() == 3 || h.size() == 4) {
            out = rgb(hexv(h[0]) * 17, hexv(h[1]) * 17, hexv(h[2]) * 17, h.size() == 4 ? hexv(h[3]) * 17 : 255);
            return true;
        }
        if (h.size() == 6 || h.size() == 8) {
            auto v = [&](int i) { return hexv(h[i]) * 16 + hexv(h[i + 1]); };
            out = rgb(v(0), v(2), v(4), h.size() == 8 ? v(6) : 255);
            return true;
        }
        return false;
    }
    if (s.rfind("rgb(", 0) == 0 && s.back() == ')') {
        int r, g, b;
        if (sscanf(s.c_str(), "rgb(%d,%d,%d)", &r, &g, &b) == 3) {
            out = rgb(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));
            return true;
        }
        return false;
    }
    auto& m = colorNames();
    auto it = m.find(s);
    if (it == m.end()) return false;
    out = rgb((it->second >> 16) & 255, (it->second >> 8) & 255, it->second & 255);
    return true;
}

RGBA colorOr(const std::string& s, RGBA def) {
    RGBA c;
    return parseColor(s, c) ? c : def;
}

std::string hexColor(RGBA c) {
    char b[8];
    snprintf(b, sizeof b, "#%02x%02x%02x", c.r, c.g, c.b);
    return b;
}

// ------------------------------------------------------------------ Image basics
Image::Image(Mode m, int w_, int h_, RGBA fill) : w(std::max(0, w_)), h(std::max(0, h_)), mode(m) {
    if (m == Mode::L) {
        px.assign((size_t)w * h, fill.r);
    } else {
        if (m == Mode::RGB) fill.a = 255;
        px.resize((size_t)w * h * 4);
        for (size_t i = 0; i < (size_t)w * h; i++) {
            px[i * 4] = fill.r;
            px[i * 4 + 1] = fill.g;
            px[i * 4 + 2] = fill.b;
            px[i * 4 + 3] = fill.a;
        }
    }
}

RGBA Image::get(int x, int y) const {
    const uint8_t* q = p(x, y);
    if (mode == Mode::L) return grayv(q[0]);
    return RGBA{q[0], q[1], q[2], q[3]};
}

void Image::put(int x, int y, RGBA c) {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    uint8_t* q = p(x, y);
    if (mode == Mode::L) {
        q[0] = c.r;
        return;
    }
    q[0] = c.r;
    q[1] = c.g;
    q[2] = c.b;
    q[3] = mode == Mode::RGB ? 255 : c.a;
}

static inline uint8_t luma(const uint8_t* q) { return (uint8_t)((q[0] * 19595 + q[1] * 38470 + q[2] * 7471 + 0x8000) >> 16); }

Image Image::convert(Mode m) const {
    if (m == mode) return *this;
    Image out(m, w, h);
    size_t n = (size_t)w * h;
    if (mode == Mode::L) {
        for (size_t i = 0; i < n; i++) {
            out.px[i * 4] = out.px[i * 4 + 1] = out.px[i * 4 + 2] = px[i];
            out.px[i * 4 + 3] = 255;
        }
    } else if (m == Mode::L) {
        for (size_t i = 0; i < n; i++) out.px[i] = luma(&px[i * 4]);
    } else {
        out.px = px;
        if (m == Mode::RGB)
            for (size_t i = 0; i < n; i++) out.px[i * 4 + 3] = 255;
    }
    return out;
}

Image Image::crop(int x0, int y0, int x1, int y1) const {
    Image out(mode, std::max(0, x1 - x0), std::max(0, y1 - y0), RGBA{0, 0, 0, 0});
    if (mode == Mode::RGB) std::fill(out.px.begin(), out.px.end(), 0);
    for (int y = 0; y < out.h; y++) {
        int sy = y + y0;
        if (sy < 0 || sy >= h) continue;
        for (int x = 0; x < out.w; x++) {
            int sx = x + x0;
            if (sx < 0 || sx >= w) continue;
            memcpy(out.p(x, y), p(sx, sy), ch());
        }
    }
    if (mode == Mode::RGB)  // Pillow's black outside, opaque
        for (size_t i = 0; i < (size_t)out.w * out.h; i++) out.px[i * 4 + 3] = 255;
    return out;
}

void Image::paste(const Image& src0, int x, int y) {
    const Image& src = src0.mode == mode ? src0 : src0.convert(mode);
    for (int sy = 0; sy < src.h; sy++) {
        int dy = y + sy;
        if (dy < 0 || dy >= h) continue;
        int sx0 = std::max(0, -x), sx1 = std::min(src.w, w - x);
        if (sx1 <= sx0) continue;
        memcpy(p(x + sx0, dy), src.p(sx0, sy), (size_t)(sx1 - sx0) * ch());
    }
}

// Pillow's BLEND(): DIV255(in1 * (255 - m) + in2 * m)
static inline uint8_t blend8(int in1, int in2, int m) {
    int tmp = in1 * (255 - m) + in2 * m + 128;
    return (uint8_t)(((tmp >> 8) + tmp) >> 8);
}

void Image::paste(const Image& src0, int x, int y, const Image& mask0) {
    const Image& src = src0.mode == mode ? src0 : src0.convert(mode);
    Image maskL;
    const Image* mask = &mask0;
    if (mask0.mode != Mode::L) {
        maskL = mask0.alpha();
        mask = &maskL;
    }
    int c = ch();
    for (int sy = 0; sy < src.h && sy < mask->h; sy++) {
        int dy = y + sy;
        if (dy < 0 || dy >= h) continue;
        for (int sx = 0; sx < src.w && sx < mask->w; sx++) {
            int dx = x + sx;
            if (dx < 0 || dx >= w) continue;
            int m = mask->px[(size_t)sy * mask->w + sx];
            if (!m) continue;
            uint8_t* d = p(dx, dy);
            const uint8_t* s = src.p(sx, sy);
            if (m == 255) {
                memcpy(d, s, c);
            } else {
                for (int k = 0; k < c; k++) d[k] = blend8(d[k], s[k], m);
            }
        }
    }
}

void Image::pasteColor(RGBA col, int x0, int y0, int x1, int y1) {
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    x1 = std::min(w, x1);
    y1 = std::min(h, y1);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) put(x, y, col);
}

void Image::pasteColor(RGBA col, int x, int y, const Image& mask0) {
    Image maskL;
    const Image* mask = &mask0;
    if (mask0.mode != Mode::L) {
        maskL = mask0.alpha();
        mask = &maskL;
    }
    if (mode == Mode::RGB) col.a = 255;
    uint8_t cc[4] = {col.r, col.g, col.b, col.a};
    int c = ch();
    for (int sy = 0; sy < mask->h; sy++) {
        int dy = y + sy;
        if (dy < 0 || dy >= h) continue;
        for (int sx = 0; sx < mask->w; sx++) {
            int dx = x + sx;
            if (dx < 0 || dx >= w) continue;
            int m = mask->px[(size_t)sy * mask->w + sx];
            if (!m) continue;
            uint8_t* d = p(dx, dy);
            if (mode == Mode::RGBA) {
                // like Pillow: colour channels on a fully transparent pixel take the ink outright
                int cm = d[3] == 0 ? 255 : m;
                for (int k = 0; k < 3; k++) d[k] = cm == 255 ? cc[k] : blend8(d[k], cc[k], cm);
                d[3] = m == 255 ? cc[3] : blend8(d[3], cc[3], m);
                continue;
            }
            for (int k = 0; k < c; k++) d[k] = m == 255 ? cc[k] : blend8(d[k], cc[k], m);
        }
    }
}

void Image::alphaComposite(const Image& src0, int x, int y) {
    // Pillow's ImagingAlphaComposite (integer maths, 7 extra bits)
    const Image& src = src0.mode == Mode::RGBA ? src0 : src0.convert(Mode::RGBA);
    auto shiftdiv255 = [](uint32_t a) { return ((a >> 8) + a) >> 8; };
    for (int sy = 0; sy < src.h; sy++) {
        int dy = y + sy;
        if (dy < 0 || dy >= h) continue;
        for (int sx = 0; sx < src.w; sx++) {
            int dx = x + sx;
            if (dx < 0 || dx >= w) continue;
            const uint8_t* s = src.p(sx, sy);
            if (s[3] == 0) continue;
            uint8_t* d = p(dx, dy);
            if (mode == Mode::L) {
                d[0] = blend8(d[0], luma(s), s[3]);
                continue;
            }
            uint32_t da = mode == Mode::RGB ? 255 : d[3];
            uint32_t blend = da * (255 - s[3]);
            uint32_t outa255 = s[3] * 255 + blend;
            uint32_t coef1 = s[3] * 255 * 255 * (1u << 7) / outa255;
            uint32_t coef2 = 255 * (1u << 7) - coef1;
            for (int k = 0; k < 3; k++) {
                uint32_t t = s[k] * coef1 + d[k] * coef2;
                d[k] = (uint8_t)(shiftdiv255(t + (0x80u << 7)) >> 7);
            }
            d[3] = mode == Mode::RGB ? 255 : (uint8_t)shiftdiv255(outa255 + 0x80);
        }
    }
}

Image Image::filled(RGBA c) const { return Image(mode, w, h, c); }

Image Image::channel(int c) const {
    Image out = Image::gray(w, h);
    if (mode == Mode::L) {
        out.px = px;
        return out;
    }
    for (size_t i = 0; i < (size_t)w * h; i++) out.px[i] = px[i * 4 + c];
    return out;
}

void Image::putalpha(const Image& a) {
    if (mode != Mode::RGBA) *this = convert(Mode::RGBA);
    for (int y = 0; y < h && y < a.h; y++)
        for (int x = 0; x < w && x < a.w; x++) p(x, y)[3] = a.px[(size_t)y * a.w + x];
}

Image Image::merge(const Image& r, const Image& g, const Image& b) {
    Image out(Mode::RGB, r.w, r.h);
    for (size_t i = 0; i < (size_t)r.w * r.h; i++) {
        out.px[i * 4] = r.px[i];
        out.px[i * 4 + 1] = g.px[i];
        out.px[i * 4 + 2] = b.px[i];
    }
    return out;
}

Image Image::point(const std::function<int(int)>& fn) const {
    uint8_t lut[256];
    for (int i = 0; i < 256; i++) lut[i] = (uint8_t)std::clamp(fn(i), 0, 255);
    Image out = *this;
    size_t n = (size_t)w * h;
    if (mode == Mode::L) {
        for (size_t i = 0; i < n; i++) out.px[i] = lut[px[i]];
    } else {
        for (size_t i = 0; i < n; i++)
            for (int k = 0; k < 3; k++) out.px[i * 4 + k] = lut[px[i * 4 + k]];
    }
    return out;
}

bool Image::getbbox(int& x0, int& y0, int& x1, int& y1) const {
    x0 = w;
    y0 = h;
    x1 = -1;
    y1 = -1;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int v = mode == Mode::L ? px[(size_t)y * w + x] : (mode == Mode::RGBA ? p(x, y)[3] : (p(x, y)[0] | p(x, y)[1] | p(x, y)[2]));
            if (v) {
                x0 = std::min(x0, x);
                y0 = std::min(y0, y);
                x1 = std::max(x1, x);
                y1 = std::max(y1, y);
            }
        }
    if (x1 < 0) return false;
    x1++;
    y1++;
    return true;
}

Image Image::mirror() const {
    Image out(mode, w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) memcpy(out.p(w - 1 - x, y), p(x, y), ch());
    return out;
}

Image Image::flip() const {
    Image out(mode, w, h);
    for (int y = 0; y < h; y++) memcpy(out.p(0, h - 1 - y), p(0, y), (size_t)w * ch());
    return out;
}

Image Image::offset(int dx, int dy) const {
    Image out(mode, w, h);
    if (!w || !h) return out;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int sx = ((x - dx) % w + w) % w, sy = ((y - dy) % h + h) % h;
            memcpy(out.p(x, y), p(sx, sy), ch());
        }
    return out;
}

// ------------------------------------------------------------------ resampling (Pillow's algorithm)
namespace {
struct Kernel {
    double support;
    double (*fn)(double);
};
double boxF(double x) { return (x > -0.5 && x <= 0.5) ? 1.0 : 0.0; }
double bilinearF(double x) {
    if (x < 0) x = -x;
    return x < 1 ? 1 - x : 0;
}
double bicubicF(double x) {
    const double a = -0.5;
    if (x < 0) x = -x;
    if (x < 1) return ((a + 2) * x - (a + 3)) * x * x + 1;
    if (x < 2) return (((x - 5) * x + 8) * x - 4) * a;
    return 0;
}
double sinc(double x) {
    if (x == 0) return 1;
    x *= M_PI;
    return sin(x) / x;
}
double lanczosF(double x) { return (-3 <= x && x < 3) ? sinc(x) * sinc(x / 3) : 0; }
Kernel kernelFor(Filter f) {
    switch (f) {
        case Filter::Box: return {0.5, boxF};
        case Filter::Bilinear: return {1.0, bilinearF};
        case Filter::Bicubic: return {2.0, bicubicF};
        default: return {3.0, lanczosF};
    }
}

struct Coeffs {
    std::vector<int> bounds;  // xmin, count pairs
    std::vector<double> k;
    int ksize = 0;
};

Coeffs precompute(int inSize, double in0, double in1, int outSize, Kernel ker) {
    Coeffs c;
    double scale = (in1 - in0) / outSize, filterscale = std::max(1.0, scale);
    double support = ker.support * filterscale;
    c.ksize = (int)ceil(support) * 2 + 1;
    c.bounds.resize(outSize * 2);
    c.k.assign((size_t)outSize * c.ksize, 0.0);
    for (int xx = 0; xx < outSize; xx++) {
        double center = in0 + (xx + 0.5) * scale, ww = 0, ss = 1.0 / filterscale;
        int xmin = (int)(center - support + 0.5);
        if (xmin < 0) xmin = 0;
        int xmax = (int)(center + support + 0.5);
        if (xmax > inSize) xmax = inSize;
        xmax -= xmin;
        double* k = &c.k[(size_t)xx * c.ksize];
        for (int x = 0; x < xmax && x < c.ksize; x++) {
            double wv = ker.fn((x + xmin - center + 0.5) * ss);
            k[x] = wv;
            ww += wv;
        }
        for (int x = 0; x < xmax && x < c.ksize; x++)
            if (ww != 0) k[x] /= ww;
        c.bounds[xx * 2] = xmin;
        c.bounds[xx * 2 + 1] = std::min(xmax, c.ksize);
    }
    return c;
}
}  // namespace

Image Image::resize(int nw, int nh, Filter f) const { return resize(nw, nh, f, 0, 0, w, h); }

// Pillow's Resample.c: separable passes with 22-bit fixed-point weights, 8-bit in between,
// RGBA done premultiplied.
static const int PRECISION_BITS = 32 - 8 - 2;

static inline uint8_t clip8fp(long long in) {
    if (in >= ((long long)1 << PRECISION_BITS) << 8) return 255;
    if (in <= 0) return 0;
    return (uint8_t)(in >> PRECISION_BITS);
}

static std::vector<int32_t> fixedCoeffs(const Coeffs& c) {
    std::vector<int32_t> kk(c.k.size());
    for (size_t i = 0; i < c.k.size(); i++)
        kk[i] = c.k[i] < 0 ? (int32_t)(-0.5 + c.k[i] * (1 << PRECISION_BITS))
                           : (int32_t)(0.5 + c.k[i] * (1 << PRECISION_BITS));
    return kk;
}

static inline uint8_t muldiv255(int a, int b) {
    int t = a * b + 128;
    return (uint8_t)((t + (t >> 8)) >> 8);
}

Image Image::resize(int nw, int nh, Filter f, double bx0, double by0, double bx1, double by1) const {
    nw = std::max(1, nw);
    nh = std::max(1, nh);
    if (!valid()) return Image(mode, nw, nh);
    if (f == Filter::Nearest) {
        Image out(mode, nw, nh);
        double sx = (bx1 - bx0) / nw, sy = (by1 - by0) / nh;
        for (int y = 0; y < nh; y++) {
            int yy = std::clamp((int)floor(by0 + (y + 0.5) * sy), 0, h - 1);
            for (int x = 0; x < nw; x++) {
                int xx = std::clamp((int)floor(bx0 + (x + 0.5) * sx), 0, w - 1);
                memcpy(out.p(x, y), p(xx, yy), ch());
            }
        }
        return out;
    }
    if (nw == w && nh == h && bx0 == 0 && by0 == 0 && bx1 == w && by1 == h) return *this;
    Kernel ker = kernelFor(f);
    int c = ch();
    bool premul = mode == Mode::RGBA;
    Image src = *this;
    if (premul)
        for (size_t i = 0; i < (size_t)w * h; i++) {
            uint8_t* q = &src.px[i * 4];
            for (int k = 0; k < 3; k++) q[k] = muldiv255(q[k], q[3]);
        }
    int nb = mode == Mode::RGB ? 3 : c;
    // horizontal pass (only the rows the vertical pass needs)
    Coeffs cv = precompute(h, by0, by1, nh, ker);
    int ybox0 = cv.bounds[0], ybox1 = cv.bounds[(nh - 1) * 2] + cv.bounds[(nh - 1) * 2 + 1];
    Image mid(mode, nw, std::max(1, ybox1 - ybox0));
    {
        Coeffs chh = precompute(w, bx0, bx1, nw, ker);
        auto kk = fixedCoeffs(chh);
        for (int y = 0; y < mid.h; y++) {
            int sy = std::clamp(y + ybox0, 0, h - 1);
            for (int x = 0; x < nw; x++) {
                int xmin = chh.bounds[x * 2], cnt = chh.bounds[x * 2 + 1];
                const int32_t* k = &kk[(size_t)x * chh.ksize];
                uint8_t* d = mid.p(x, y);
                for (int q = 0; q < nb; q++) {
                    long long ss = 1LL << (PRECISION_BITS - 1);
                    for (int i = 0; i < cnt; i++) ss += (long long)src.p(xmin + i, sy)[q] * k[i];
                    d[q] = clip8fp(ss);
                }
            }
        }
    }
    Image out(mode, nw, nh);
    auto kk = fixedCoeffs(cv);
    for (int y = 0; y < nh; y++) {
        int ymin = cv.bounds[y * 2] - ybox0, cnt = cv.bounds[y * 2 + 1];
        const int32_t* k = &kk[(size_t)y * cv.ksize];
        for (int x = 0; x < nw; x++) {
            uint8_t* d = out.p(x, y);
            for (int q = 0; q < nb; q++) {
                long long ss = 1LL << (PRECISION_BITS - 1);
                for (int i = 0; i < cnt; i++) ss += (long long)mid.p(x, ymin + i)[q] * k[i];
                d[q] = clip8fp(ss);
            }
            if (premul) {
                int a = d[3];
                if (a != 0 && a != 255)
                    for (int q = 0; q < 3; q++) d[q] = (uint8_t)std::min(255, 255 * d[q] / a);
            }
        }
    }
    return out;
}

void Image::thumbnail(int mw, int mh, Filter f) {
    if (!valid()) return;
    int x = mw, y = mh;
    if (x >= w && y >= h) return;
    double aspect = (double)w / h;
    auto roundAspect = [](double number, auto key) {
        double a = floor(number), b = ceil(number);
        double r = key(a) <= key(b) ? a : b;
        return std::max(1, (int)r);
    };
    if ((double)x / y >= aspect)
        x = roundAspect(y * aspect, [&](double n) { return fabs(aspect - n / y); });
    else
        y = roundAspect(x / aspect, [&](double n) { return n == 0 ? 0 : fabs(aspect - x / n); });
    *this = resize(x, y, f);
}

// rotation: exact for right angles, affine with bicubic otherwise
static Image transpose(const Image& im, int kind) {  // 90 = ccw, 180, 270 = cw
    if (kind == 180) {
        Image out(im.mode, im.w, im.h);
        for (int y = 0; y < im.h; y++)
            for (int x = 0; x < im.w; x++) memcpy(out.p(im.w - 1 - x, im.h - 1 - y), im.p(x, y), im.ch());
        return out;
    }
    Image out(im.mode, im.h, im.w);
    for (int y = 0; y < out.h; y++)
        for (int x = 0; x < out.w; x++) {
            int sx, sy;
            if (kind == 90) {
                sx = im.w - 1 - y;
                sy = x;
            } else {
                sx = y;
                sy = im.h - 1 - x;
            }
            memcpy(out.p(x, y), im.p(sx, sy), im.ch());
        }
    return out;
}

Image Image::rotate(double deg, Filter f, bool expand) const {
    double angle = fmod(deg, 360.0);
    if (angle < 0) angle += 360;
    if (angle == 0) return *this;
    if (angle == 180) return transpose(*this, 180);
    if ((angle == 90 || angle == 270) && (expand || w == h)) return transpose(*this, (int)angle);
    double cx = w / 2.0, cy = h / 2.0;
    double a = -angle * M_PI / 180.0;
    auto r15 = [](double v) { return round(v * 1e15) / 1e15; };
    double m[6] = {r15(cos(a)), r15(sin(a)), 0, r15(-sin(a)), r15(cos(a)), 0};
    auto tf = [&](double x, double y, double& ox, double& oy) {
        ox = m[0] * x + m[1] * y + m[2];
        oy = m[3] * x + m[4] * y + m[5];
    };
    tf(-cx, -cy, m[2], m[5]);
    m[2] += cx;
    m[5] += cy;
    int nw = w, nh = h;
    if (expand) {
        double xs[4], ys[4];
        double pts[4][2] = {{0, 0}, {(double)w, 0}, {(double)w, (double)h}, {0, (double)h}};
        for (int i = 0; i < 4; i++) tf(pts[i][0], pts[i][1], xs[i], ys[i]);
        nw = (int)(ceil(*std::max_element(xs, xs + 4)) - floor(*std::min_element(xs, xs + 4)));
        nh = (int)(ceil(*std::max_element(ys, ys + 4)) - floor(*std::min_element(ys, ys + 4)));
        tf(-(nw - w) / 2.0, -(nh - h) / 2.0, m[2], m[5]);
    }
    Image out(mode, nw, nh);
    int c = ch();
    for (int y = 0; y < nh; y++)
        for (int x = 0; x < nw; x++) {
            double sx = m[0] * (x + 0.5) + m[1] * (y + 0.5) + m[2];
            double sy = m[3] * (x + 0.5) + m[4] * (y + 0.5) + m[5];
            if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
            uint8_t* d = out.p(x, y);
            if (f == Filter::Nearest) {
                memcpy(d, p((int)sx, (int)sy), c);
                continue;
            }
            // Pillow's affine BICUBIC: four neighbours each way, edges clamped
            double fx = sx - 0.5, fy = sy - 0.5;
            int ix = (int)floor(fx), iy = (int)floor(fy);
            double dx = fx - ix, dy = fy - iy;
            auto cubic = [](double v1, double v2, double v3, double v4, double t) {
                double p1 = v2, p2 = -v1 + v3, p3 = 2 * (v1 - v2) + v3 - v4, p4 = -v1 + v2 - v3 + v4;
                return p1 + t * (p2 + t * (p3 + t * p4));
            };
            for (int q = 0; q < c; q++) {
                double rows[4];
                for (int j = 0; j < 4; j++) {
                    int yy = std::clamp(iy + j - 1, 0, h - 1);
                    double v[4];
                    for (int i = 0; i < 4; i++) v[i] = p(std::clamp(ix + i - 1, 0, w - 1), yy)[q];
                    rows[j] = cubic(v[0], v[1], v[2], v[3], dx);
                }
                double v = cubic(rows[0], rows[1], rows[2], rows[3], dy);
                d[q] = v <= 0 ? 0 : v >= 255 ? 255 : (uint8_t)v;
            }
        }
    return out;
}

// ------------------------------------------------------------------ blur (Pillow's extended box blur)
static void boxBlurLine(const uint8_t* in, uint8_t* out, int n, int stride, double radius) {
    int ri = (int)radius;
    double rf = radius - ri, div = 2 * radius + 1;
    auto at = [&](int i) { return (double)in[(size_t)std::clamp(i, 0, n - 1) * stride]; };
    for (int x = 0; x < n; x++) {
        double s = 0;
        for (int k = -ri; k <= ri; k++) s += at(x + k);
        s += rf * (at(x - ri - 1) + at(x + ri + 1));
        out[(size_t)x * stride] = (uint8_t)std::clamp((int)std::lround(s / div), 0, 255);
    }
}

Image Image::gaussianBlur(double radius) const {
    if (radius <= 0 || !valid()) return *this;
    const int passes = 3;
    double sigma2 = radius * radius / passes;
    double L = sqrt(12.0 * sigma2 + 1.0);
    double l = floor((L - 1.0) / 2.0);
    double a = (2 * l + 1) * (l * (l + 1) - 3 * sigma2);
    a /= 6 * (sigma2 - (l + 1) * (l + 1));
    double br = l + a;
    Image cur = *this, tmp = *this;
    int c = ch();
    int nc = mode == Mode::RGB ? 3 : c;
    for (int pass = 0; pass < passes; pass++) {
        for (int y = 0; y < h; y++)
            for (int q = 0; q < nc; q++) boxBlurLine(cur.p(0, y) + q, tmp.p(0, y) + q, w, c, br);
        std::swap(cur, tmp);
    }
    for (int pass = 0; pass < passes; pass++) {
        for (int x = 0; x < w; x++)
            for (int q = 0; q < nc; q++) boxBlurLine(cur.p(x, 0) + q, tmp.p(x, 0) + q, h, w * c, br);
        std::swap(cur, tmp);
    }
    return cur;
}

// ------------------------------------------------------------------ Pillow helper functions
Image effectNoise(int w, int h, double sigma, unsigned seed) {
    // Pillow's ImagingEffectNoise, which draws from the C library's rand() (glibc's generator)
    struct random_data rd;
    memset(&rd, 0, sizeof rd);
    char state[128];
    initstate_r(seed, state, sizeof state, &rd);
    auto crand = [&] {
        int32_t r;
        random_r(&rd, &r);
        return (double)r;
    };
    Image out = Image::gray(w, h);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        double v1, v2, radius;
        do {
            v1 = crand() * (2.0 / RAND_MAX) - 1.0;
            v2 = crand() * (2.0 / RAND_MAX) - 1.0;
            radius = v1 * v1 + v2 * v2;
        } while (radius >= 1.0 || radius == 0);
        double factor = sqrt(-2.0 * log(radius) / radius);
        double v = 128 + sigma * (factor * v1);
        out.px[i] = v <= 0 ? 0 : v >= 255 ? 255 : (uint8_t)v;
    }
    return out;
}

Image blend(const Image& a, const Image& b0, double alpha) {
    Image b = b0.mode == a.mode ? b0 : b0.convert(a.mode);
    Image out = a;
    for (size_t i = 0; i < out.px.size(); i++)
        out.px[i] = (uint8_t)std::clamp((int)(a.px[i] + alpha * ((int)b.px[i] - (int)a.px[i])), 0, 255);
    return out;
}

Image composite(const Image& a, const Image& b, const Image& mask) {
    Image out = b;
    out.paste(a, 0, 0, mask);
    return out;
}

Image chopsAdd(const Image& a, const Image& b0, double scale, double offset) {
    Image b = b0.mode == a.mode ? b0 : b0.convert(a.mode);
    Image out = a;
    int c = a.ch(), nc = a.mode == Mode::L ? 1 : 3;
    for (size_t i = 0; i < (size_t)a.w * a.h; i++)
        for (int k = 0; k < nc; k++) {
            int v = (int)((a.px[i * c + k] + b.px[i * c + k]) / scale + offset);
            out.px[i * c + k] = (uint8_t)std::clamp(v, 0, 255);
        }
    return out;
}

Image chopsMultiply(const Image& a, const Image& b0) {
    Image b = b0.mode == a.mode ? b0 : b0.convert(a.mode);
    Image out = a;
    for (size_t i = 0; i < out.px.size(); i++) out.px[i] = (uint8_t)(a.px[i] * b.px[i] / 255);
    return out;
}

Image autocontrast(const Image& im, double cutoff) {
    int bands = im.mode == Mode::L ? 1 : 3, c = im.ch();
    Image out = im;
    for (int band = 0; band < bands; band++) {
        long long hist[256] = {0};
        size_t n = (size_t)im.w * im.h;
        for (size_t i = 0; i < n; i++) hist[im.px[i * c + band]]++;
        if (cutoff > 0) {
            long long total = 0;
            for (int i = 0; i < 256; i++) total += hist[i];
            long long cut = (long long)(total * cutoff / 100.0);
            for (int lo = 0; lo < 256; lo++) {
                if (cut > hist[lo]) {
                    cut -= hist[lo];
                    hist[lo] = 0;
                } else {
                    hist[lo] -= cut;
                    cut = 0;
                }
                if (cut <= 0) break;
            }
            cut = (long long)(total * cutoff / 100.0);
            for (int hi = 255; hi >= 0; hi--) {
                if (cut > hist[hi]) {
                    cut -= hist[hi];
                    hist[hi] = 0;
                } else {
                    hist[hi] -= cut;
                    cut = 0;
                }
                if (cut <= 0) break;
            }
        }
        int lo = 0, hi = 255;
        while (lo < 256 && !hist[lo]) lo++;
        while (hi >= 0 && !hist[hi]) hi--;
        uint8_t lut[256];
        if (hi <= lo) {
            for (int i = 0; i < 256; i++) lut[i] = (uint8_t)i;
        } else {
            double scale = 255.0 / (hi - lo), off = -lo * scale;
            for (int i = 0; i < 256; i++) lut[i] = (uint8_t)std::clamp((int)(i * scale + off), 0, 255);
        }
        for (size_t i = 0; i < n; i++) out.px[i * c + band] = lut[im.px[i * c + band]];
    }
    return out;
}

static int floordiv(int a, int b) {
    int q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
    return q;
}

Image colorize(const Image& gray, RGBA black, RGBA white) {
    Image g = gray.mode == Mode::L ? gray : gray.convert(Mode::L);
    uint8_t lr[256], lg[256], lb[256];
    for (int i = 0; i < 255; i++) {
        lr[i] = (uint8_t)(black.r + floordiv(i * (white.r - black.r), 255));
        lg[i] = (uint8_t)(black.g + floordiv(i * (white.g - black.g), 255));
        lb[i] = (uint8_t)(black.b + floordiv(i * (white.b - black.b), 255));
    }
    lr[255] = white.r;
    lg[255] = white.g;
    lb[255] = white.b;
    Image out(Mode::RGB, g.w, g.h);
    for (size_t i = 0; i < (size_t)g.w * g.h; i++) {
        out.px[i * 4] = lr[g.px[i]];
        out.px[i * 4 + 1] = lg[g.px[i]];
        out.px[i * 4 + 2] = lb[g.px[i]];
    }
    return out;
}

Image posterize(const Image& im, int bits) {
    int mask = ~((1 << (8 - bits)) - 1) & 0xff;
    return im.point([&](int v) { return v & mask; });
}

Image fit(const Image& im, int w, int h, Filter f) {
    w = std::max(1, w);
    h = std::max(1, h);
    double liveR = (double)im.w / im.h, outR = (double)w / h;
    double cw, chh;
    if (liveR == outR) {
        cw = im.w;
        chh = im.h;
    } else if (liveR >= outR) {
        cw = outR * im.h;
        chh = im.h;
    } else {
        cw = im.w;
        chh = im.w / outR;
    }
    double left = (im.w - cw) * 0.5, top = (im.h - chh) * 0.5;
    return im.resize(w, h, f, left, top, left + cw, top + chh);
}

Image quantizeTo(const Image& im, const std::vector<RGBA>& pal, bool dither) {
    Image src = im.mode == Mode::RGB ? im : im.convert(Mode::RGB);
    Image out(Mode::RGB, src.w, src.h);
    std::vector<int16_t> cache(64 * 64 * 64, -1);
    auto nearest = [&](int r, int g, int b) {
        int key = (r >> 2) + (g >> 2) * 64 + (b >> 2) * 4096;
        if (cache[key] >= 0) return (int)cache[key];
        // like Pillow's palette cache: one answer per 4x4x4 cell, measured from its low corner
        int cr = r & ~3, cg = g & ~3, cb = b & ~3;
        int best = 0;
        long bd = -1;
        for (size_t i = 0; i < pal.size(); i++) {
            long dr = cr - pal[i].r, dg = cg - pal[i].g, db = cb - pal[i].b;
            long d = dr * dr + dg * dg + db * db;
            if (bd < 0 || d < bd) {
                bd = d;
                best = (int)i;
            }
        }
        cache[key] = (int16_t)best;
        return best;
    };
    if (!dither) {
        for (size_t i = 0; i < (size_t)src.w * src.h; i++) {
            const RGBA& c = pal[nearest(src.px[i * 4], src.px[i * 4 + 1], src.px[i * 4 + 2])];
            out.px[i * 4] = c.r;
            out.px[i * 4 + 1] = c.g;
            out.px[i * 4 + 2] = c.b;
        }
        return out;
    }
    std::vector<int> errors((size_t)(src.w + 1) * 3, 0);
    auto clip8 = [](int v) { return v <= 0 ? 0 : v >= 255 ? 255 : v; };
    for (int y = 0; y < src.h; y++) {
        int r = 0, r0 = 0, r1 = 0, g = 0, g0 = 0, g1 = 0, b = 0, b0 = 0, b1 = 0;
        int* e = errors.data();
        for (int x = 0; x < src.w; x++, e += 3) {
            const uint8_t* in = src.p(x, y);
            r = clip8(in[0] + (r + e[3]) / 16);
            g = clip8(in[1] + (g + e[4]) / 16);
            b = clip8(in[2] + (b + e[5]) / 16);
            int idx = nearest(r, g, b);
            const RGBA& c = pal[idx];
            uint8_t* o = out.p(x, y);
            o[0] = c.r;
            o[1] = c.g;
            o[2] = c.b;
            r -= c.r;
            g -= c.g;
            b -= c.b;
            int r2 = r, d2 = r + r;
            r += d2;
            e[0] = r + r0;
            r += d2;
            r0 = r + r1;
            r1 = r2;
            r += d2;
            int g2 = g;
            d2 = g + g;
            g += d2;
            e[1] = g + g0;
            g += d2;
            g0 = g + g1;
            g1 = g2;
            g += d2;
            int b2 = b;
            d2 = b + b;
            b += d2;
            e[2] = b + b0;
            b += d2;
            b0 = b + b1;
            b1 = b2;
            b += d2;
        }
        e[0] = r0;
        e[1] = g0;
        e[2] = b0;
    }
    return out;
}

Image toBilevel(const Image& gray, bool dither) {
    Image g = gray.mode == Mode::L ? gray : gray.convert(Mode::L);
    Image out = Image::gray(g.w, g.h);
    if (!dither) {
        for (size_t i = 0; i < g.px.size(); i++) out.px[i] = g.px[i] >= 128 ? 255 : 0;
        return out;
    }
    std::vector<int> errors(g.w + 1, 0);
    for (int y = 0; y < g.h; y++) {
        int l = 0, l0 = 0, l1 = 0, x;
        for (x = 0; x < g.w; x++) {
            int v = g.px[(size_t)y * g.w + x] + (l + errors[x + 1]) / 16;
            l = v <= 0 ? 0 : v >= 255 ? 255 : v;
            int o = l > 128 ? 255 : 0;
            out.px[(size_t)y * g.w + x] = (uint8_t)o;
            l -= o;
            int l2 = l, d2 = l + l;
            l += d2;
            errors[x] = l + l0;
            l += d2;
            l0 = l + l1;
            l1 = l2;
            l += d2;
        }
        errors[x] = l0;
    }
    return out;
}

void hsvToRgb(double h, double s, double v, double& r, double& g, double& b) {
    if (s == 0) {
        r = g = b = v;
        return;
    }
    int i = (int)(h * 6.0);
    double f = h * 6.0 - i;
    double p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    i %= 6;
    switch (i) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
}

// ------------------------------------------------------------------ ImageDraw
static inline int roundUp(double f) { return (int)(f >= 0 ? floor(f + 0.5) : -floor(fabs(f) + 0.5)); }
static inline int roundDown(double f) { return (int)(f >= 0 ? ceil(f - 0.5) : -ceil(fabs(f) - 0.5)); }

void Draw::hline(int x0, int x1, int y, RGBA c) {
    if (y < 0 || y >= im_.h) return;
    if (x0 > x1) std::swap(x0, x1);
    x0 = std::max(0, x0);
    x1 = std::min(im_.w - 1, x1);
    for (int x = x0; x <= x1; x++) im_.put(x, y, c);
}

void Draw::point(double x, double y, RGBA c) { im_.put((int)x, (int)y, c); }

void Draw::line1(int x0, int y0, int x1, int y1, RGBA c) {
    int dx = abs(x1 - x0), dy = abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    if (dy == 0) {
        hline(x0, x1, y0, c);
        return;
    }
    if (dx == 0) {
        for (int y = std::min(y0, y1); y <= std::max(y0, y1); y++) im_.put(x0, y, c);
        return;
    }
    if (dx > dy) {
        int e = dy * 2 - dx;
        for (int i = 0; i <= dx; i++) {
            im_.put(x0, y0, c);
            if (e >= 0) {
                y0 += sy;
                e -= dx * 2;
            }
            e += dy * 2;
            x0 += sx;
        }
    } else {
        int e = dx * 2 - dy;
        for (int i = 0; i <= dy; i++) {
            im_.put(x0, y0, c);
            if (e >= 0) {
                x0 += sx;
                e -= dy * 2;
            }
            e += dx * 2;
            y0 += sy;
        }
    }
}

// Pillow's polygon filler (integer vertices): rows from top to bottom, spans rounded inwards,
// horizontal edges drawn as they are.
void Draw::fillPolygonInt(const std::vector<std::pair<int, int>>& v, RGBA c) {
    struct Edge {
        int x0, y0, x1, y1, xmin, xmax, ymin, ymax;
        double dx;
    };
    std::vector<Edge> edges;
    size_t n = v.size();
    if (!n) return;
    auto add = [&](int x0, int y0, int x1, int y1) {
        Edge e;
        e.xmin = std::min(x0, x1);
        e.xmax = std::max(x0, x1);
        e.ymin = std::min(y0, y1);
        e.ymax = std::max(y0, y1);
        if (y0 > y1) {
            std::swap(x0, x1);
            std::swap(y0, y1);
        }
        e.x0 = x0;
        e.y0 = y0;
        e.x1 = x1;
        e.y1 = y1;
        e.dx = (y0 == y1) ? 0 : (double)(x1 - x0) / (y1 - y0);
        edges.push_back(e);
    };
    for (size_t i = 0; i + 1 < n; i++) add(v[i].first, v[i].second, v[i + 1].first, v[i + 1].second);
    if (v[n - 1] != v[0]) add(v[n - 1].first, v[n - 1].second, v[0].first, v[0].second);
    int ymin = INT32_MAX, ymax = INT32_MIN;
    std::vector<Edge*> table;
    for (auto& e : edges) {
        if (e.ymin == e.ymax) {
            hline(e.xmin, e.xmax, e.ymin, c);
            continue;
        }
        ymin = std::min(ymin, e.ymin);
        ymax = std::max(ymax, e.ymax);
        table.push_back(&e);
    }
    if (table.empty()) return;
    ymin = std::max(ymin, 0);
    ymax = std::min(ymax, im_.h - 1);
    std::vector<double> xx;
    for (int y = ymin; y <= ymax; y++) {
        xx.clear();
        for (Edge* e : table) {
            if (y >= e->ymin && y <= e->ymax) {
                xx.push_back((y - e->y0) * e->dx + e->x0);
                if (y == e->ymax && y < ymax) xx.push_back(xx.back());
            }
        }
        std::sort(xx.begin(), xx.end());
        for (size_t i = 1; i < xx.size(); i += 2) {
            int xs = roundUp(xx[i - 1]), xe = roundDown(xx[i]);
            if (xe < xs) continue;
            hline(xs, xe, y, c);
        }
    }
}

void Draw::wideLine(int x0, int y0, int x1, int y1, RGBA c, int width) {
    int dx = x1 - x0, dy = y1 - y0;
    if (dx == 0 && dy == 0) {
        im_.put(x0, y0, c);
        return;
    }
    double big = hypot(dx, dy), small = (width - 1) / 2.0;
    double rmax = roundUp(small) / big, rmin = roundDown(small) / big;
    int dxmin = roundDown(rmin * dy), dxmax = roundDown(rmax * dy);
    int dymin = roundDown(rmin * dx), dymax = roundDown(rmax * dx);
    fillPolygonInt({{x0 - dxmin, y0 + dymax}, {x1 - dxmin, y1 + dymax}, {x1 + dxmax, y1 - dymin}, {x0 + dxmax, y0 - dymin}},
                   c);
}

void Draw::line(const std::vector<Pt>& pts, RGBA c, int width, bool curveJoints) {
    for (size_t i = 0; i + 1 < pts.size(); i++) {
        int x0 = (int)pts[i].x, y0 = (int)pts[i].y, x1 = (int)pts[i + 1].x, y1 = (int)pts[i + 1].y;
        if (width <= 1)
            line1(x0, y0, x1, y1, c);
        else
            wideLine(x0, y0, x1, y1, c, width);
    }
    if (curveJoints && width > 4) {
        for (size_t i = 1; i + 1 < pts.size(); i++) {
            double r = width / 2.0 - 1;
            ellipse(pts[i].x - r, pts[i].y - r, pts[i].x + r, pts[i].y + r, c);
        }
    }
}

void Draw::rectangle(double fx0, double fy0, double fx1, double fy1, std::optional<RGBA> fill, std::optional<RGBA> outline,
                     int width) {
    int x0 = (int)fx0, y0 = (int)fy0, x1 = (int)fx1, y1 = (int)fy1;
    if (x1 < x0) std::swap(x0, x1);
    if (y1 < y0) std::swap(y0, y1);
    if (fill)
        for (int y = y0; y <= y1; y++) hline(x0, x1, y, *fill);
    if (outline && (!fill || *outline != *fill) && width > 0) {
        for (int i = 0; i < width; i++) {
            if (x0 + i > x1 - i || y0 + i > y1 - i) break;
            hline(x0 + i, x1 - i, y0 + i, *outline);
            hline(x0 + i, x1 - i, y1 - i, *outline);
            for (int y = y0 + i; y <= y1 - i; y++) {
                im_.put(x0 + i, y, *outline);
                im_.put(x1 - i, y, *outline);
            }
        }
    }
}

// Pixels whose centres are inside the box's ellipse (and outside the one `width` smaller, for rings).
void Draw::ring(double fx0, double fy0, double fx1, double fy1, int width, RGBA c, bool useAngles, double a0, double a1,
                bool fill) {
    int x0 = (int)fx0, y0 = (int)fy0, x1 = (int)fx1, y1 = (int)fy1;
    if (x1 < x0 || y1 < y0) return;
    double cx = (x0 + x1) / 2.0, cy = (y0 + y1) / 2.0;
    double ra = (x1 - x0) / 2.0 + 0.5, rb = (y1 - y0) / 2.0 + 0.5;
    double ia = ra - width, ib = rb - width;
    for (int y = std::max(0, y0); y <= std::min(im_.h - 1, y1); y++) {
        for (int x = std::max(0, x0); x <= std::min(im_.w - 1, x1); x++) {
            double nx = (x - cx) / ra, ny = (y - cy) / rb;
            if (nx * nx + ny * ny > 1.0 + 1e-9) continue;
            if (!fill) {
                if (ia > 0 && ib > 0) {
                    double mx = (x - cx) / ia, my = (y - cy) / ib;
                    if (mx * mx + my * my < 1.0 - 1e-9) continue;
                }
            }
            if (useAngles) {
                double ang = atan2((y - cy) / rb, (x - cx) / ra) * 180 / M_PI;
                if (ang < 0) ang += 360;
                bool in;
                if (a0 <= a1)
                    in = ang >= a0 - 1e-6 && ang <= a1 + 1e-6;
                else
                    in = ang >= a0 - 1e-6 || ang <= a1 + 1e-6;
                if (!in) continue;
            }
            im_.put(x, y, c);
        }
    }
}

void Draw::ellipse(double x0, double y0, double x1, double y1, std::optional<RGBA> fill, std::optional<RGBA> outline,
                   int width) {
    if (fill) ring(x0, y0, x1, y1, 0, *fill, false, 0, 0, true);
    if (outline && (!fill || *outline != *fill) && width > 0) ring(x0, y0, x1, y1, width, *outline, false, 0, 0, false);
}

void Draw::arc(double x0, double y0, double x1, double y1, double start, double end, RGBA c, int width) {
    if (end - start >= 360) {
        ring(x0, y0, x1, y1, width, c, false, 0, 0, false);
        return;
    }
    double a0 = fmod(start, 360), a1 = fmod(end, 360);
    if (a0 < 0) a0 += 360;
    if (a1 < 0) a1 += 360;
    if (a0 == a1) return;
    ring(x0, y0, x1, y1, width, c, true, a0, a1, false);
}

void Draw::polygon(const std::vector<Pt>& pts, std::optional<RGBA> fill, std::optional<RGBA> outline) {
    std::vector<std::pair<int, int>> v;
    for (auto& p : pts) v.emplace_back((int)p.x, (int)p.y);
    if (fill) fillPolygonInt(v, *fill);
    if (outline && (!fill || *outline != *fill)) {
        for (size_t i = 0; i < v.size(); i++) {
            auto& a = v[i];
            auto& b = v[(i + 1) % v.size()];
            line1(a.first, a.second, b.first, b.second, *outline);
        }
    }
}

void Draw::text(double x, double y, const std::string& s, const Font& f, RGBA fill, int stroke,
                std::optional<RGBA> strokeFill) {
    int ix = (int)x, iy = (int)y;
    double fx = x - ix, fy = y - iy;
    if (stroke > 0) {
        int ox, oy;
        Image m = f.mask(s, stroke, fx, fy, ox, oy);
        im_.pasteColor(strokeFill ? *strokeFill : fill, ix + ox, iy + oy, m);
    }
    int ox, oy;
    Image m = f.mask(s, 0, fx, fy, ox, oy);
    im_.pasteColor(fill, ix + ox, iy + oy, m);
}

}  // namespace wm
