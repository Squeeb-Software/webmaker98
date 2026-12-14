// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// A small raster library that behaves like the parts of Pillow (PIL) WebMaker 98 1.x used:
// images in L / RGB / RGBA, paste with masks, alpha compositing, resampling filters, blurs,
// palettes with dithering, and ImageDraw's crisp (not anti-aliased) shapes.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace wm {

struct RGBA {
    uint8_t r = 0, g = 0, b = 0, a = 255;
    bool operator==(const RGBA& o) const { return r == o.r && g == o.g && b == o.b && a == o.a; }
    bool operator!=(const RGBA& o) const { return !(*this == o); }
};
inline RGBA rgb(int r, int g, int b, int a = 255) { return RGBA{(uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a}; }
inline RGBA grayv(int v) { return RGBA{(uint8_t)v, (uint8_t)v, (uint8_t)v, 255}; }

// "#rgb", "#rrggbb", "#rrggbbaa", "rgb(r,g,b)" and CSS colour names. False if it isn't a colour.
bool parseColor(const std::string& s, RGBA& out);
RGBA colorOr(const std::string& s, RGBA def);
std::string hexColor(RGBA c);

enum class Mode { L, RGB, RGBA };
enum class Filter { Nearest, Box, Bilinear, Bicubic, Lanczos };

struct Image {
    int w = 0, h = 0;
    Mode mode = Mode::RGBA;
    std::vector<uint8_t> px;  // L: 1 byte per pixel; RGB and RGBA: 4 (RGB keeps alpha at 255)

    Image() = default;
    Image(Mode m, int w, int h, RGBA fill = RGBA{0, 0, 0, 0});
    static Image gray(int w, int h, int v = 0) { return Image(Mode::L, w, h, grayv(v)); }

    int ch() const { return mode == Mode::L ? 1 : 4; }
    bool valid() const { return w > 0 && h > 0; }
    uint8_t* p(int x, int y) { return &px[((size_t)y * w + x) * ch()]; }
    const uint8_t* p(int x, int y) const { return &px[((size_t)y * w + x) * ch()]; }
    RGBA get(int x, int y) const;
    void put(int x, int y, RGBA c);  // replaces the pixel (no blending), like ImageDraw on RGBA

    Image copy() const { return *this; }
    Image convert(Mode m) const;
    Image crop(int x0, int y0, int x1, int y1) const;               // outside areas are zero
    void paste(const Image& src, int x, int y);                      // copies every channel
    void paste(const Image& src, int x, int y, const Image& mask);   // mask L, or an RGBA's alpha
    void pasteColor(RGBA c, int x0, int y0, int x1, int y1);        // x1/y1 exclusive
    void pasteColor(RGBA c, int x, int y, const Image& mask);
    void alphaComposite(const Image& src, int x = 0, int y = 0);
    Image resize(int nw, int nh, Filter f = Filter::Bicubic) const;
    Image resize(int nw, int nh, Filter f, double bx0, double by0, double bx1, double by1) const;
    void thumbnail(int mw, int mh, Filter f = Filter::Bicubic);
    Image channel(int c) const;           // 0..3 -> L
    Image alpha() const { return channel(3); }
    void putalpha(const Image& a);        // becomes RGBA
    static Image merge(const Image& r, const Image& g, const Image& b);
    Image point(const std::function<int(int)>& fn) const;  // every channel (not alpha) through fn
    bool getbbox(int& x0, int& y0, int& x1, int& y1) const;  // L: non-zero; RGBA: alpha
    Image mirror() const;
    Image flip() const;
    Image rotate(double deg, Filter f, bool expand) const;  // counter-clockwise, like Pillow
    Image gaussianBlur(double radius) const;
    Image offset(int dx, int dy) const;  // ImageChops.offset: wraps round
    Image filled(RGBA c) const;          // same size and mode, one colour
};

// Pillow helpers
Image effectNoise(int w, int h, double sigma, unsigned seed);
Image blend(const Image& a, const Image& b, double alpha);
Image composite(const Image& a, const Image& b, const Image& mask);
Image chopsAdd(const Image& a, const Image& b, double scale, double offset);
Image chopsMultiply(const Image& a, const Image& b);
Image autocontrast(const Image& im, double cutoff = 0);
Image colorize(const Image& gray, RGBA black, RGBA white);
Image posterize(const Image& im, int bits);
Image fit(const Image& im, int w, int h, Filter f);
// Map to the palette (nearest colour), with or without Floyd-Steinberg dithering. Result is RGB.
Image quantizeTo(const Image& rgb, const std::vector<RGBA>& palette, bool dither);
Image toBilevel(const Image& gray, bool dither);  // L -> black and white L
void hsvToRgb(double h, double s, double v, double& r, double& g, double& b);

struct Pt {
    double x, y;
};

class Font;

// ImageDraw: crisp shapes, coordinates like Pillow (ends included).
class Draw {
public:
    explicit Draw(Image& im) : im_(im) {}
    void point(double x, double y, RGBA c);
    void line(const std::vector<Pt>& pts, RGBA c, int width = 1, bool curveJoints = false);
    void line(double x0, double y0, double x1, double y1, RGBA c, int width = 1) {
        line({{x0, y0}, {x1, y1}}, c, width);
    }
    void rectangle(double x0, double y0, double x1, double y1, std::optional<RGBA> fill,
                   std::optional<RGBA> outline = std::nullopt, int width = 1);
    void ellipse(double x0, double y0, double x1, double y1, std::optional<RGBA> fill,
                 std::optional<RGBA> outline = std::nullopt, int width = 1);
    void arc(double x0, double y0, double x1, double y1, double start, double end, RGBA c, int width = 1);
    void polygon(const std::vector<Pt>& pts, std::optional<RGBA> fill, std::optional<RGBA> outline = std::nullopt);
    void text(double x, double y, const std::string& s, const Font& f, RGBA fill, int stroke = 0,
              std::optional<RGBA> strokeFill = std::nullopt);
    void hline(int x0, int x1, int y, RGBA c);
    void bitmap(int x, int y, const Image& mask, RGBA c) { im_.pasteColor(c, x, y, mask); }

private:
    Image& im_;
    void ring(double x0, double y0, double x1, double y1, int width, RGBA c, bool useAngles, double a0, double a1,
              bool fill);
    void line1(int x0, int y0, int x1, int y1, RGBA c);
    void wideLine(int x0, int y0, int x1, int y1, RGBA c, int width);
    void fillPolygonInt(const std::vector<std::pair<int, int>>& v, RGBA c);
};

}  // namespace wm
