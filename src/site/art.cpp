// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
#include "site/art.h"

#include <glib.h>

#include <cmath>
#include <functional>
#include <map>
#include <mutex>

#include "site/wordart.h"

namespace wm::art {

namespace {
std::recursive_mutex& artLock() {
    static std::recursive_mutex m;
    return m;
}
const RGBA WHITE = rgb(255, 255, 255), BLACK = rgb(0, 0, 0);

Image canvas(int w, int h) { return Image(Mode::RGBA, w, h, rgb(0, 0, 0, 0)); }

std::vector<std::string> codepoints(const std::string& s) {
    std::vector<std::string> out;
    const char* p = s.c_str();
    while (*p) {
        const char* n = g_utf8_next_char(p);
        out.emplace_back(p, n - p);
        p = n;
    }
    return out;
}

// a seamless blur: blur a 3x3 tiling and keep the middle
Image wrapBlur(const Image& img, double radius) {
    int w = img.w, h = img.h;
    Image big(img.mode, w * 3, h * 3);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) big.paste(img, i * w, j * h);
    big = big.gaussianBlur(radius);
    return big.crop(w, h, 2 * w, 2 * h);
}

void wrapped(const std::function<void(double, double)>& fn, double w, double h) {
    for (double dx : {-w, 0.0, w})
        for (double dy : {-h, 0.0, h}) fn(dx, dy);
}

// art._colorize: an L image onto a two-colour gradient
Image colorizeHex(const Image& gray, const std::string& dark, const std::string& light) {
    RGBA d = hexOr(dark), l = hexOr(light);
    uint8_t lut[3][256];
    int dv[3] = {d.r, d.g, d.b}, lv[3] = {l.r, l.g, l.b};
    for (int c = 0; c < 3; c++)
        for (int i = 0; i < 256; i++) lut[c][i] = (uint8_t)(int)(dv[c] + (lv[c] - dv[c]) * i / 255.0);
    Image out(Mode::RGB, gray.w, gray.h);
    for (size_t i = 0; i < (size_t)gray.w * gray.h; i++) {
        uint8_t v = gray.px[i];
        out.px[i * 4] = lut[0][v];
        out.px[i * 4 + 1] = lut[1][v];
        out.px[i * 4 + 2] = lut[2][v];
    }
    return out;
}

void snowflake(Draw& d, double x, double y, double r, RGBA color) {
    for (int k = 0; k < 6; k++) {
        double a = M_PI / 3 * k;
        double ex = x + r * cos(a), ey = y + r * sin(a);
        d.line(x, y, ex, ey, color);
        for (int side : {-1, 1}) {
            double mx = x + r * 0.6 * cos(a), my = y + r * 0.6 * sin(a);
            double b = a + side * M_PI / 4;
            d.line(mx, my, mx + r * 0.35 * cos(b), my + r * 0.35 * sin(b), color);
        }
    }
}
}  // namespace

// ------------------------------------------------------------------ helpers
const Font& font(int size, const std::string& kind) { return Font::get(std::max(6, size), kind); }

static void textSize(const std::string& text, const Font& f, int& w, int& h, int& l, int& t) {
    int r, b;
    f.bbox(text, l, t, r, b);
    w = r - l;
    h = b - t;
}

const Font& fitFont(const std::string& text, double maxW, double maxH, const std::string& kind) {
    int size = std::max(6, (int)maxH);
    while (size > 6) {
        const Font& f = font(size, kind);
        int w, h, l, t;
        textSize(text, f, w, h, l, t);
        if (w <= maxW && h <= maxH) return f;
        size--;
    }
    return font(6, kind);
}

void centerText(Draw& d, double x0, double y0, double x1, double y1, const std::string& text, const Font& f, RGBA fill,
                std::optional<RGBA> shadow) {
    int w, h, l, t;
    textSize(text, f, w, h, l, t);
    double x = x0 + (x1 - x0 - w) / 2.0 - l;
    double y = y0 + (y1 - y0 - h) / 2.0 - t;
    if (shadow) d.text(x + 1, y + 1, text, f, *shadow);
    d.text(x, y, text, f, fill);
}

RGBA hexOr(const std::string& in, RGBA def) {
    size_t a = 0;
    while (a < in.size() && in[a] == '#') a++;
    std::string c = in.substr(a);
    if (c.size() == 3) c = std::string{c[0], c[0], c[1], c[1], c[2], c[2]};
    int v[3];
    for (int k = 0; k < 3; k++) {
        size_t i = (size_t)k * 2;
        if (i >= c.size()) return def;
        std::string piece = c.substr(i, 2);
        char* end = nullptr;
        for (char ch : piece)
            if (!g_ascii_isxdigit(ch)) return def;
        v[k] = (int)strtol(piece.c_str(), &end, 16);
    }
    return rgb(v[0], v[1], v[2]);
}

void sparkle(Draw& d, double x, double y, double r, RGBA color) {
    d.line(x - r, y, x + r, y, color);
    d.line(x, y - r, x, y + r, color);
    if (r > 2) {
        d.point(x - 1, y - 1, color);
        d.point(x + 1, y + 1, color);
        d.point(x - 1, y + 1, color);
        d.point(x + 1, y - 1, color);
    }
}

void heart(Draw& d, double cx, double cy, double s, RGBA fill, std::optional<RGBA> outline) {
    double r = s / 4;
    d.ellipse(cx - 2 * r, cy - r * 1.6, cx, cy + r * 0.4, fill, outline);
    d.ellipse(cx, cy - r * 1.6, cx + 2 * r, cy + r * 0.4, fill, outline);
    d.polygon({{cx - 2 * r + 0.5, cy - r * 0.35}, {cx + 2 * r - 0.5, cy - r * 0.35}, {cx, cy + 2 * r}}, fill);
}

std::vector<Pt> starPoints(double cx, double cy, double rOut, double rIn, int n, double rot) {
    std::vector<Pt> pts;
    for (int i = 0; i < n * 2; i++) {
        double r = i % 2 == 0 ? rOut : rIn;
        double a = rot + i * M_PI / n;
        pts.push_back({cx + r * cos(a), cy + r * sin(a)});
    }
    return pts;
}

void flameShape(Draw& d, double cx, double base, double h, double w, PyRandom& rng, const std::vector<RGBA>& cols) {
    for (size_t i = 0; i < cols.size(); i++) {
        double s = 1 - i * 0.28;
        double hh = h * s, ww = w * s;
        Pt tip{cx + rng.uniform(-ww * 0.3, ww * 0.3), base - hh};
        double u1 = rng.uniform(-2, 2);
        double u2 = rng.uniform(-2, 2);
        std::vector<Pt> pts = {{cx - ww / 2, base},
                               {cx - ww * 0.45, base - hh * 0.45},
                               {cx - ww * 0.15 + u1, base - hh * 0.75},
                               tip,
                               {cx + ww * 0.2 + u2, base - hh * 0.7},
                               {cx + ww * 0.45, base - hh * 0.4},
                               {cx + ww / 2, base}};
        d.polygon(pts, cols[i]);
    }
}

// ------------------------------------------------------------------ backgrounds
const std::vector<Named>& backgrounds() {
    static const std::vector<Named> v = {
        {"none", "Solid colour only"},  {"stars", "Starfield"},          {"nebula", "Space nebula"},
        {"clouds", "Blue sky clouds"},  {"hearts", "Pink hearts"},       {"checker", "Purple checkerboard"},
        {"matrix", "Hacker code rain"}, {"synthgrid", "Neon grid"},      {"stone", "Grey stone"},
        {"water", "Deep water"},        {"lava", "Lava"},                {"notebook", "Notebook paper"},
        {"sunset", "Sunset gradient"},  {"rainbow", "Rainbow stripes"},  {"flowers", "Flower power"},
        {"tiedye", "Tie-dye"},          {"xmas", "Christmas snowflakes and trees"},
        {"halloween", "Halloween pumpkins and bats"}};
    return v;
}

static Image bgStars() {
    PyRandom rng(7);
    int s = 160;
    Image img(Mode::RGB, s, s, BLACK);
    Draw d(img);
    for (int i = 0; i < 110; i++) {
        int v = (int)rng.randint(90, 255);
        std::vector<RGBA> opts = {rgb(v, v, v), rgb(v, v, 255), rgb(255, 255, v)};
        RGBA c = rng.choice(opts);
        long long x = rng.randrange(s);
        long long y = rng.randrange(s);
        d.point(x, y, c);
    }
    for (int i = 0; i < 5; i++) {
        long long x = rng.randrange(4, s - 4);
        long long y = rng.randrange(4, s - 4);
        std::vector<int> rs = {2, 3};
        int r = rng.choice(rs);
        sparkle(d, x, y, r, WHITE);
    }
    return img;
}

static Image bgNebula() {
    PyRandom rng(3);
    int s = 200;
    Image neb(Mode::RGB, s, s, rgb(5, 0, 20));
    {
        Draw d(neb);
        std::vector<RGBA> cols = {rgb(90, 0, 120), rgb(20, 40, 140), rgb(140, 0, 90), rgb(0, 70, 110)};
        for (int i = 0; i < 14; i++) {
            double x = rng.randrange(s), y = rng.randrange(s), r = rng.randrange(15, 45);
            RGBA col = rng.choice(cols);
            wrapped([&](double dx, double dy) { d.ellipse(x - r + dx, y - r + dy, x + r + dx, y + r + dy, col); }, s, s);
        }
    }
    neb = wrapBlur(neb, 14);
    Draw d(neb);
    for (int i = 0; i < 120; i++) {
        int v = (int)rng.randint(120, 255);
        long long x = rng.randrange(s);
        long long y = rng.randrange(s);
        d.point(x, y, rgb(v, v, v));
    }
    for (int i = 0; i < 4; i++) {
        long long x = rng.randrange(4, s - 4);
        long long y = rng.randrange(4, s - 4);
        sparkle(d, x, y, 3, WHITE);
    }
    return neb;
}

static Image bgClouds() {
    PyRandom rng(11);
    int s = 192;
    Image img(Mode::RGB, s, s, rgb(96, 160, 255));
    Draw d(img);
    for (int i = 0; i < 7; i++) {
        long long cx = rng.randrange(s);
        long long cy = rng.randrange(s);
        for (int j = 0; j < 6; j++) {
            double x = cx + rng.randint(-26, 26);
            double y = cy + rng.randint(-8, 8);
            double r = rng.randint(10, 20);
            wrapped([&](double dx, double dy) { d.ellipse(x - r + dx, y - r * 0.7 + dy, x + r + dx, y + r * 0.7 + dy, WHITE); },
                    s, s);
        }
    }
    return wrapBlur(img, 3);
}

static Image bgHearts() {
    int s = 48;
    Image img(Mode::RGB, s, s, rgb(255, 210, 232));
    Draw d(img);
    heart(d, 12, 12, 14, rgb(255, 90, 160));
    heart(d, 36, 36, 14, rgb(230, 40, 120));
    sparkle(d, 36, 12, 2, WHITE);
    sparkle(d, 12, 36, 2, WHITE);
    return img;
}

static Image bgXmas() {
    int s = 72;
    Image img(Mode::RGB, s, s, rgb(0, 70, 32));
    Draw d(img);
    snowflake(d, 18, 18, 9, WHITE);
    snowflake(d, 56, 50, 6, rgb(220, 240, 255));
    double tx = 52, ty = 8;
    d.polygon({{tx, ty + 4}, {tx - 10, ty + 20}, {tx + 10, ty + 20}}, rgb(30, 150, 60));
    d.polygon({{tx, ty + 10}, {tx - 13, ty + 28}, {tx + 13, ty + 28}}, rgb(30, 150, 60));
    d.rectangle(tx - 2, ty + 28, tx + 2, ty + 32, rgb(110, 60, 20));
    sparkle(d, tx, ty + 3, 3, rgb(255, 215, 0));
    struct B {
        double x, y;
        RGBA c;
    };
    for (B b : {B{tx - 4, ty + 17, rgb(230, 30, 30)}, B{tx + 5, ty + 24, rgb(255, 215, 0)},
                B{tx - 6, ty + 25, rgb(80, 160, 255)}})
        d.ellipse(b.x - 1, b.y - 1, b.x + 2, b.y + 2, b.c);
    double cx = 16, cy = 44;
    d.arc(cx, cy, cx + 10, cy + 10, 180, 360, WHITE, 3);
    d.line(cx + 9, cy + 5, cx + 9, cy + 22, WHITE, 3);
    for (double yy = cy + 7; yy < cy + 22; yy += 5) d.line(cx + 8, yy, cx + 10, yy + 2, rgb(220, 20, 20), 2);
    d.arc(cx, cy, cx + 10, cy + 10, 220, 260, rgb(220, 20, 20), 3);
    for (auto p : std::vector<Pt>{{36, 30}, {6, 66}, {66, 30}, {40, 64}, {30, 6}}) d.point(p.x, p.y, WHITE);
    return img;
}

static Image bgHalloween() {
    int s = 80;
    Image img(Mode::RGB, s, s, rgb(45, 12, 70));
    Draw d(img);
    double px = 22, py = 52;
    for (double dx : {-8.0, 8.0, 0.0})
        d.ellipse(px + dx - 9, py - 11, px + dx + 9, py + 11, rgb(255, 120, 0), rgb(190, 70, 0));
    d.rectangle(px - 1, py - 15, px + 2, py - 10, rgb(40, 120, 30));
    RGBA y = rgb(255, 230, 60);
    d.polygon({{px - 8, py - 2}, {px - 4, py - 7}, {px - 1, py - 2}}, y);
    d.polygon({{px + 2, py - 2}, {px + 5, py - 7}, {px + 9, py - 2}}, y);
    d.polygon({{px - 9, py + 3},
               {px - 5, py + 6},
               {px - 2, py + 3},
               {px + 1, py + 6},
               {px + 4, py + 3},
               {px + 7, py + 6},
               {px + 10, py + 3},
               {px + 6, py + 9},
               {px - 5, py + 9}},
              y);
    struct Bat {
        double x, y, k;
    };
    for (Bat b : {Bat{56, 16, 1.0}, Bat{62, 58, 0.7}}) {
        double bx = b.x, by = b.y, k = b.k;
        std::vector<Pt> wing = {{bx, by},
                                {bx - 6 * k, by - 5 * k},
                                {bx - 10 * k, by - 2 * k},
                                {bx - 14 * k, by - 6 * k},
                                {bx - 14 * k, by + 2 * k},
                                {bx - 9 * k, by + 1 * k},
                                {bx - 5 * k, by + 4 * k}};
        d.polygon(wing, BLACK);
        std::vector<Pt> other;
        for (auto& p : wing) other.push_back({2 * bx - p.x, p.y});
        d.polygon(other, BLACK);
        d.ellipse(bx - 2.5 * k, by - 3 * k, bx + 2.5 * k, by + 4 * k, BLACK);
        d.point(bx - 1, by - 1, rgb(255, 60, 0));
        d.point(bx + 1, by - 1, rgb(255, 60, 0));
    }
    d.ellipse(6, 4, 20, 18, rgb(255, 245, 190));
    d.ellipse(10, 2, 24, 16, rgb(45, 12, 70));
    for (auto p : std::vector<Pt>{{40, 40}, {72, 34}, {44, 74}, {30, 26}, {76, 76}}) d.point(p.x, p.y, rgb(200, 180, 255));
    return img;
}

static Image bgChecker() {
    Image img(Mode::RGB, 32, 32, rgb(255, 153, 255));
    Draw d(img);
    d.rectangle(0, 0, 15, 15, rgb(190, 110, 255));
    d.rectangle(16, 16, 31, 31, rgb(190, 110, 255));
    return img;
}

static Image bgMatrix() {
    PyRandom rng(5);
    int s = 120;
    Image img(Mode::RGB, s, s, BLACK);
    Draw d(img);
    const Font& f = font(10, "mono");
    std::vector<std::string> chars = codepoints("01アイウエオカキクケコ$#@%");
    std::vector<int> greens = {60, 100, 150, 220};
    for (int col = 0; col < 10; col++)
        for (int row = 0; row < 10; row++)
            if (rng.random() < 0.55) {
                int g = rng.choice(greens);
                const std::string& ch = rng.choice(chars);
                d.text(col * 12 + 1, row * 12, ch, f, rgb(0, g, 0));
            }
    return img;
}

static Image bgSynthgrid() {
    int s = 48;
    Image img(Mode::RGB, s, s, rgb(24, 0, 48));
    Draw d(img);
    d.line(0, 0, s, 0, rgb(255, 0, 200));
    d.line(0, 0, 0, s, rgb(255, 0, 200));
    d.line(0, 1, s, 1, rgb(110, 0, 120));
    d.line(1, 0, 1, s, rgb(110, 0, 120));
    return img;
}

static Image bgStone() {
    Image noise = effectNoise(128, 128, 60, 1);
    noise = wrapBlur(noise, 1.4);
    Image img = colorizeHex(noise, "#5a5a5a", "#c8c8c8");
    PyRandom rng(9);
    Draw d(img);
    std::vector<int> vs = {40, 220};
    for (int i = 0; i < 60; i++) {
        int v = rng.choice(vs);
        long long x = rng.randrange(128);
        long long y = rng.randrange(128);
        d.point(x, y, rgb(v, v, v));
    }
    return img;
}

static Image bgWater() {
    Image noise = wrapBlur(effectNoise(128, 128, 90, 2), 4);
    return colorizeHex(noise.point([](int v) { return std::max(0, std::min(255, (v - 100) * 3)); }), "#001860", "#3aa0ff");
}

static Image bgLava() {
    Image noise = wrapBlur(effectNoise(128, 128, 90, 3), 5);
    return colorizeHex(noise.point([](int v) { return std::max(0, std::min(255, (v - 100) * 3)); }), "#400000", "#ffb000");
}

static Image bgNotebook() {
    Image img(Mode::RGB, 32, 24, rgb(255, 255, 250));
    Draw(img).line(0, 23, 32, 23, rgb(150, 190, 255));
    return img;
}

static Image bgSunset() {
    int h = 1000;
    Image img(Mode::RGB, 8, h, BLACK);
    struct Stop {
        double t;
        int c[3];
    };
    Stop stops[4] = {{0, {20, 0, 60}}, {0.35, {120, 0, 120}}, {0.65, {255, 80, 60}}, {1.0, {255, 210, 60}}};
    Draw d(img);
    for (int y = 0; y < h; y++) {
        double t = (double)y / (h - 1);
        for (int i = 0; i < 3; i++) {
            const Stop &a = stops[i], &b = stops[i + 1];
            if (a.t <= t && t <= b.t) {
                double k = (t - a.t) / (b.t - a.t);
                RGBA c = rgb((int)(a.c[0] + (b.c[0] - a.c[0]) * k), (int)(a.c[1] + (b.c[1] - a.c[1]) * k),
                             (int)(a.c[2] + (b.c[2] - a.c[2]) * k));
                d.line(0, y, 8, y, c);
                break;
            }
        }
    }
    return img;
}

static Image bgRainbow() {
    std::vector<RGBA> cols = {rgb(255, 179, 186), rgb(255, 223, 186), rgb(255, 255, 186), rgb(186, 255, 201),
                              rgb(186, 225, 255), rgb(210, 190, 255), rgb(255, 190, 240)};
    Image img(Mode::RGB, 8, 14 * (int)cols.size(), BLACK);
    Draw d(img);
    for (size_t i = 0; i < cols.size(); i++) d.rectangle(0, i * 14, 8, i * 14 + 13, cols[i]);
    return img;
}

static Image bgFlowers() {
    int s = 64;
    Image img(Mode::RGB, s, s, rgb(180, 240, 140));
    Draw d(img);
    struct F {
        double x, y;
        RGBA c;
    };
    for (F f : {F{16, 16, rgb(255, 120, 200)}, F{48, 48, rgb(255, 230, 60)}, F{48, 14, rgb(140, 160, 255)},
                F{14, 48, rgb(255, 150, 60)}}) {
        for (int k = 0; k < 5; k++) {
            double a = k * 2 * M_PI / 5;
            double px = f.x + 6 * cos(a), py = f.y + 6 * sin(a);
            d.ellipse(px - 5, py - 5, px + 5, py + 5, f.c);
        }
        d.ellipse(f.x - 3, f.y - 3, f.x + 3, f.y + 3, WHITE);
    }
    return img;
}

static Image bgTiedye() {
    int s = 160;
    Image img(Mode::RGB, s, s, BLACK);
    for (int y = 0; y < s; y++)
        for (int x = 0; x < s; x++) {
            double dx = (x - s / 2.0) / s, dy = (y - s / 2.0) / s;
            double r = hypot(dx, dy);
            double a = atan2(dy, dx);
            double v = r * 18 + a * 2 + sin(a * 6) * 0.8;
            double w = sin(2 * M_PI * x / s) + sin(2 * M_PI * y / s);
            v += w;
            img.put(x, y, rgb((int)(128 + 127 * sin(v)), (int)(128 + 127 * sin(v + 2.1)), (int)(128 + 127 * sin(v + 4.2))));
        }
    return img;
}

std::shared_ptr<const Image> background(const std::string& name) {
    std::lock_guard<std::recursive_mutex> g(artLock());
    static std::map<std::string, std::shared_ptr<const Image>> cache;
    auto it = cache.find(name);
    if (it != cache.end()) return it->second;
    static const std::map<std::string, Image (*)()> makers = {
        {"stars", bgStars},     {"nebula", bgNebula},     {"clouds", bgClouds},       {"hearts", bgHearts},
        {"xmas", bgXmas},       {"halloween", bgHalloween}, {"checker", bgChecker},   {"matrix", bgMatrix},
        {"synthgrid", bgSynthgrid}, {"stone", bgStone},   {"water", bgWater},         {"lava", bgLava},
        {"notebook", bgNotebook}, {"sunset", bgSunset},   {"rainbow", bgRainbow},     {"flowers", bgFlowers},
        {"tiedye", bgTiedye}};
    auto m = makers.find(name);
    std::shared_ptr<const Image> img;
    if (m != makers.end()) img = std::make_shared<const Image>(m->second());
    cache[name] = img;
    return img;
}

// ------------------------------------------------------------------ clip art
const std::vector<ClipInfo>& cliparts() {
    static const std::vector<ClipInfo> v = {
        {"new", "NEW! starburst", 64, 40},  {"hot", "HOT! flames", 64, 40},     {"cool", "COOL! badge", 64, 40},
        {"star", "Twinkling star", 48, 48}, {"globe", "Spinning globe", 64, 64}, {"fire", "Flickering fire", 48, 64},
        {"heart", "Beating heart", 48, 48}, {"smiley", "Winking smiley", 48, 48}, {"mail", "Bouncing mail", 64, 48},
        {"arrow", "Pointing arrow", 64, 32}, {"book", "Open book", 64, 48},     {"computer", "Computer", 64, 64},
        {"skull", "Spooky skull", 48, 48},  {"rainbow", "Rainbow", 64, 40},     {"note", "Music note", 48, 48},
        {"dino", "Little dinosaur", 64, 48}};
    return v;
}

const ClipInfo* clipInfo(const std::string& key) {
    for (auto& c : cliparts())
        if (c.key == key) return &c;
    return nullptr;
}

static Anim burstWord(const std::string& word, RGBA fill1, RGBA fill2, RGBA text1, RGBA text2) {
    Anim a;
    for (int k = 0; k < 2; k++) {
        Image img = canvas(64, 40);
        Draw d(img);
        std::vector<Pt> pts;
        for (int i = 0; i < 28; i++) {
            double rx = i % 2 == 0 ? 31 : 23, ry = i % 2 == 0 ? 19 : 14;
            double ang = i * M_PI / 14 + k * 0.11;
            pts.push_back({32 + rx * cos(ang), 20 + ry * sin(ang)});
        }
        d.polygon(pts, k ? fill2 : fill1, BLACK);
        centerText(d, 0, 0, 64, 40, word, font(15, "impact"), k ? text2 : text1, BLACK);
        a.frames.push_back(img);
    }
    a.duration = 350;
    return a;
}

static Anim clipNew() { return burstWord("NEW!", rgb(255, 230, 0), rgb(255, 40, 40), rgb(255, 0, 0), rgb(255, 255, 0)); }
static Anim clipCool() {
    return burstWord("COOL!", rgb(0, 220, 255), rgb(0, 90, 255), rgb(0, 0, 160), rgb(255, 255, 255));
}

static Anim clipHot() {
    PyRandom rng(2);
    Anim a;
    for (int k = 0; k < 4; k++) {
        Image img = canvas(64, 40);
        Draw d(img);
        for (int cx = 6; cx < 64; cx += 10) {
            double h = rng.randint(22, 36);
            flameShape(d, cx, 40, h, 14, rng, {rgb(230, 30, 0), rgb(255, 140, 0), rgb(255, 240, 80)});
        }
        centerText(d, 0, 4, 64, 40, "HOT!", font(18, "impact"), WHITE, BLACK);
        a.frames.push_back(img);
    }
    a.duration = 120;
    return a;
}

static Anim clipFire() {
    PyRandom rng(4);
    Anim a;
    for (int k = 0; k < 6; k++) {
        Image img = canvas(48, 64);
        Draw d(img);
        double h = rng.randint(50, 60);
        flameShape(d, 24, 62, h, 40, rng, {rgb(200, 20, 0), rgb(255, 120, 0), rgb(255, 220, 40)});
        for (int cx : {12, 36}) {
            double hh = rng.randint(24, 36);
            flameShape(d, cx, 62, hh, 18, rng, {rgb(230, 60, 0), rgb(255, 180, 20)});
        }
        a.frames.push_back(img);
    }
    a.duration = 110;
    return a;
}

static Anim clipStar() {
    Anim a;
    double ss[4] = {1.0, 0.86, 0.72, 0.86};
    for (int k = 0; k < 4; k++) {
        double s = ss[k];
        Image img = canvas(48, 48);
        Draw d(img);
        d.polygon(starPoints(24, 25, 22 * s, 9 * s), rgb(255, 230 - k * 15, 0), rgb(180, 120, 0));
        d.polygon(starPoints(24, 25, 10 * s, 4 * s), rgb(255, 255, 180));
        if (k % 2 == 0)
            sparkle(d, 40, 8, 4, rgb(255, 255, 255, 255));
        else
            sparkle(d, 8, 40, 3, rgb(255, 255, 255, 255));
        a.frames.push_back(img);
    }
    a.duration = 160;
    return a;
}

static Anim clipGlobe() {
    PyRandom rng(8);
    Image strip(Mode::RGB, 128, 64, rgb(20, 70, 220));
    {
        Draw d(strip);
        for (int i = 0; i < 9; i++) {
            long long x = rng.randrange(128);
            long long y = rng.randrange(8, 56);
            for (int j = 0; j < 5; j++) {
                double r = rng.randint(4, 9);
                double ox = x + rng.randint(-8, 8);
                double oy = y + rng.randint(-6, 6);
                for (int dx : {-128, 0, 128}) d.ellipse(ox - r + dx, oy - r, ox + r + dx, oy + r, rgb(40, 170, 60));
            }
        }
    }
    Image mask = Image::gray(64, 64, 0);
    Draw(mask).ellipse(2, 2, 61, 61, grayv(255));
    Anim a;
    for (int k = 0; k < 16; k++) {
        int off = k * 8;
        Image view(Mode::RGB, 64, 64, BLACK);
        if (off + 64 <= 128) {
            view.paste(strip.crop(off, 0, off + 64, 64), 0, 0);
        } else {
            Image left = strip.crop(off, 0, 128, 64), right = strip.crop(0, 0, off + 64 - 128, 64);
            Image cat(Mode::RGB, left.w + right.w, 64, BLACK);
            cat.paste(left, 0, 0);
            cat.paste(right, left.w, 0);
            view.paste(cat, 0, 0);
        }
        Image img = canvas(64, 64);
        img.paste(view, 0, 0, mask);
        Draw d(img);
        for (int lon = 0; lon < 4; lon++) {
            double ang = fmod(lon * 45 + k * 11.25, 180) * M_PI / 180;
            double ww = 29 * fabs(cos(ang));
            d.arc(32 - ww, 3, 32 + ww, 61, 0, 360, rgb(200, 230, 255, 120));
        }
        for (int lat : {18, 32, 46}) {
            double half = sqrt(std::max(0, 29 * 29 - (lat - 32) * (lat - 32)));
            d.line(32 - half, lat, 32 + half, lat, rgb(200, 230, 255, 110));
        }
        d.ellipse(2, 2, 61, 61, std::nullopt, rgb(0, 0, 80));
        d.ellipse(14, 10, 26, 18, rgb(255, 255, 255, 110));
        a.frames.push_back(img);
    }
    a.duration = 90;
    return a;
}

static Anim clipHeart() {
    Anim a;
    for (int s : {40, 44, 40, 36}) {
        Image img = canvas(48, 48);
        Draw d(img);
        heart(d, 24, 22, s, rgb(230, 0, 60));
        d.ellipse(12, 12, 18, 17, rgb(255, 160, 180));
        a.frames.push_back(img);
    }
    a.duration = 180;
    return a;
}

static Anim clipSmiley() {
    Anim a;
    for (int k = 0; k < 6; k++) {
        Image img = canvas(48, 48);
        Draw d(img);
        d.ellipse(2, 2, 45, 45, rgb(255, 220, 0), BLACK, 2);
        d.ellipse(14, 13, 19, 21, BLACK);
        if (k == 5)
            d.line(27, 18, 34, 18, BLACK, 2);
        else
            d.ellipse(28, 13, 33, 21, BLACK);
        d.arc(11, 14, 37, 37, 20, 160, BLACK, 3);
        a.frames.push_back(img);
    }
    a.duration = 300;
    return a;
}

static Anim clipMail() {
    Anim a;
    int dys[4] = {0, -3, -5, -3};
    for (int k = 0; k < 4; k++) {
        Image img = canvas(64, 48);
        Draw d(img);
        int y0 = 12 + dys[k];
        d.rectangle(6, y0, 58, y0 + 30, WHITE, BLACK, 2);
        d.line({{6, (double)y0}, {32, (double)y0 + 18}, {58, (double)y0}}, BLACK, 2);
        d.rectangle(46, y0 + 4, 54, y0 + 12, rgb(230, 0, 0));
        if (k == 1 || k == 2)
            for (int i = 0; i < 3; i++) d.line(2 + i * 6, 46 - i, 8 + i * 6, 44 - i, rgb(120, 120, 120));
        a.frames.push_back(img);
    }
    a.duration = 140;
    return a;
}

static Anim clipArrow() {
    Anim a;
    for (int off : {0, 4, 8, 4}) {
        Image img = canvas(64, 32);
        Draw d(img);
        double x = 4 + off;
        d.polygon({{x, 10}, {x + 30, 10}, {x + 30, 2}, {x + 50, 16}, {x + 30, 30}, {x + 30, 22}, {x, 22}}, rgb(255, 0, 0),
                  rgb(90, 0, 0));
        a.frames.push_back(img);
    }
    a.duration = 120;
    return a;
}

static Anim clipBook() {
    Anim a;
    for (int k = 0; k < 2; k++) {
        Image img = canvas(64, 48);
        Draw d(img);
        d.polygon({{4, 10}, {32, 14}, {60, 10}, {60, 42}, {32, 46}, {4, 42}}, rgb(120, 40, 10));
        d.polygon({{7, 8}, {31, 12}, {31, 42}, {7, 38}}, rgb(255, 255, 240), rgb(80, 80, 80));
        d.polygon({{33, 12}, {57, 8}, {57, 38}, {33, 42}}, rgb(255, 255, 240), rgb(80, 80, 80));
        for (int i = 0; i < 5; i++) {
            d.line(11, 16 + i * 5, 27, 19 + i * 5, rgb(120, 120, 200));
            d.line(37, 19 + i * 5, 53, 16 + i * 5, rgb(120, 120, 200));
        }
        if (k) d.polygon({{33, 12}, {46, 4}, {46, 34}, {33, 42}}, rgb(240, 240, 220), rgb(80, 80, 80));
        a.frames.push_back(img);
    }
    a.duration = 600;
    return a;
}

static Anim clipComputer() {
    Anim a;
    for (int k = 0; k < 2; k++) {
        Image img = canvas(64, 64);
        Draw d(img);
        d.rectangle(6, 4, 58, 44, rgb(225, 220, 195), rgb(80, 80, 70), 2);
        d.rectangle(11, 9, 53, 37, rgb(0, 0, 170));
        d.text(14, 11, "C:\\>", font(8, "mono"), WHITE);
        if (k == 0) d.rectangle(36, 19, 41, 21, WHITE);
        d.rectangle(24, 44, 40, 50, rgb(200, 195, 170));
        d.rectangle(6, 50, 58, 60, rgb(225, 220, 195), rgb(80, 80, 70));
        for (int i = 0; i < 8; i++) d.rectangle(10 + i * 6, 53, 13 + i * 6, 56, rgb(160, 160, 150));
        d.ellipse(50, 39, 54, 42, k == 0 ? rgb(0, 220, 0) : rgb(0, 90, 0));
        a.frames.push_back(img);
    }
    a.duration = 500;
    return a;
}

static Anim clipSkull() {
    Anim a;
    for (int k = 0; k < 2; k++) {
        Image img = canvas(48, 48);
        Draw d(img);
        d.ellipse(6, 2, 42, 34, rgb(240, 240, 230), BLACK, 2);
        d.rectangle(14, 28, 34, 44, rgb(240, 240, 230), BLACK, 2);
        RGBA eye = k ? rgb(255, 0, 0) : BLACK;
        d.ellipse(12, 13, 21, 23, eye);
        d.ellipse(27, 13, 36, 23, eye);
        d.polygon({{24, 24}, {21, 29}, {27, 29}}, BLACK);
        for (int x : {19, 24, 29}) d.line(x, 36, x, 44, BLACK);
        a.frames.push_back(img);
    }
    a.duration = 450;
    return a;
}

static Anim clipRainbow() {
    Image img = canvas(64, 40);
    Draw d(img);
    std::vector<RGBA> cols = {rgb(255, 0, 0), rgb(255, 140, 0), rgb(255, 240, 0), rgb(0, 200, 0), rgb(0, 120, 255),
                              rgb(120, 0, 220)};
    for (size_t i = 0; i < cols.size(); i++) {
        double r = 30 - (int)i * 3;
        d.arc(32 - r, 36 - r, 32 + r, 36 + r, 180, 360, cols[i], 3);
    }
    d.ellipse(0, 30, 16, 40, WHITE);
    d.ellipse(48, 30, 64, 40, WHITE);
    Anim a;
    a.frames.push_back(img);
    a.duration = 1000;
    return a;
}

static Anim clipNote() {
    Anim a;
    for (int dy : {0, -3, 0, 3}) {
        Image img = canvas(48, 48);
        Draw d(img);
        double y = 4 + dy;
        d.ellipse(6, y + 28, 20, y + 38, BLACK);
        d.ellipse(28, y + 24, 42, y + 34, BLACK);
        d.line(19, y + 32, 19, y + 4, BLACK, 3);
        d.line(41, y + 28, 41, y, BLACK, 3);
        d.polygon({{19, y + 4}, {41, y}, {41, y + 7}, {19, y + 11}}, BLACK);
        a.frames.push_back(img);
    }
    a.duration = 200;
    return a;
}

static Anim clipDino() {
    Anim a;
    for (int k = 0; k < 2; k++) {
        Image img = canvas(64, 48);
        Draw d(img);
        RGBA g = rgb(60, 180, 60);
        d.ellipse(14, 16, 46, 38, g);
        d.polygon({{14, 26}, {0, 34}, {16, 32}}, g);
        d.rectangle(38, 6, 46, 24, g);
        d.ellipse(38, 2, 60, 16, g);
        d.ellipse(50, 5, 54, 9, BLACK);
        std::vector<int> legs = k == 0 ? std::vector<int>{20, 34} : std::vector<int>{24, 30};
        for (int lx : legs) d.rectangle(lx, 34, lx + 5, 46, rgb(40, 140, 40));
        for (int i = 0; i < 4; i++)
            d.polygon({{18.0 + i * 7, 17}, {21.0 + i * 7, 10.0 - (i % 2)}, {24.0 + i * 7, 16}}, rgb(255, 140, 0));
        a.frames.push_back(img);
    }
    a.duration = 260;
    return a;
}

const Anim& clipart(const std::string& name) {
    std::lock_guard<std::recursive_mutex> g(artLock());
    static std::map<std::string, Anim> cache;
    static const std::map<std::string, Anim (*)()> makers = {
        {"new", clipNew},     {"hot", clipHot},     {"cool", clipCool},         {"star", clipStar},
        {"globe", clipGlobe}, {"fire", clipFire},   {"heart", clipHeart},       {"smiley", clipSmiley},
        {"mail", clipMail},   {"arrow", clipArrow}, {"book", clipBook},         {"computer", clipComputer},
        {"skull", clipSkull}, {"rainbow", clipRainbow}, {"note", clipNote},     {"dino", clipDino}};
    auto it = cache.find(name);
    if (it != cache.end()) return it->second;
    auto m = makers.find(name);
    Anim a = m != makers.end() ? m->second() : clipStar();
    return cache.emplace(name, std::move(a)).first->second;
}

Anim constructionFrames(int w, int h, const std::string& text) {
    w = std::max(40, w);
    h = std::max(16, h);
    Anim a;
    int stripe = std::max(8, h / 3);
    for (int k = 0; k < 4; k++) {
        Image img(Mode::RGB, w, h, rgb(255, 210, 0));
        Draw d(img);
        int off = k * stripe / 2;
        for (int x = -h - stripe * 2; x < w + h; x += stripe * 2) {
            double xx = x + off;
            d.polygon({{xx, (double)h}, {xx + stripe, (double)h}, {xx + stripe + h, 0}, {xx + h, 0}}, BLACK);
        }
        int pad = std::max(3, h / 6);
        double b0 = pad * 2, b1 = pad, b2 = w - pad * 2, b3 = h - pad;
        d.rectangle(b0, b1, b2, b3, BLACK);
        const Font& f = fitFont(text, b2 - b0 - 8, (b3 - b1) * 0.8, "impact");
        centerText(d, b0, b1, b2, b3, text, f, k % 2 == 0 ? rgb(255, 210, 0) : WHITE);
        a.frames.push_back(img);
    }
    a.duration = 200;
    return a;
}

// ------------------------------------------------------------------ counters, badges, dividers
const std::vector<CounterStyle>& counterStyles() {
    static const std::vector<CounterStyle> v = {{"green", rgb(0, 0, 0), rgb(0, 255, 70)},
                                                {"red", rgb(20, 0, 0), rgb(255, 40, 40)},
                                                {"amber", rgb(10, 5, 0), rgb(255, 180, 0)},
                                                {"odometer", rgb(25, 25, 25), rgb(255, 255, 255)},
                                                {"blue", rgb(0, 0, 30), rgb(80, 200, 255)}};
    return v;
}

std::vector<std::string> counterStyleKeys() {
    std::vector<std::string> out;
    for (auto& s : counterStyles()) out.push_back(s.key);
    return out;
}

Image counterImage(long long number, int digits, const std::string& style, int height) {
    const CounterStyle* st = &counterStyles()[0];
    for (auto& s : counterStyles())
        if (s.key == style) st = &s;
    height = std::max(12, height);
    int dw = std::max(8, (int)(height * 0.68));
    std::string text = std::to_string(number < 0 ? -number : number);
    if ((int)text.size() < digits) text = std::string(digits - text.size(), '0') + text;
    Image img(Mode::RGB, dw * (int)text.size() + 4, height, rgb(120, 120, 120));
    Draw d(img);
    d.rectangle(0, 0, img.w - 1, height - 1, std::nullopt, rgb(60, 60, 60));
    const Font& f = fitFont("8", dw - 3, height - 6, "mono");
    for (size_t i = 0; i < text.size(); i++) {
        int x0 = 2 + (int)i * dw;
        d.rectangle(x0, 2, x0 + dw - 2, height - 3, st->bg);
        if (style == "odometer") d.line(x0, height / 2, x0 + dw - 2, height / 2, rgb(60, 60, 60));
        centerText(d, x0, 2, x0 + dw - 2, height - 3, std::string(1, text[i]), f, st->fg);
    }
    return img;
}

std::vector<Image> counterDigitImages(const std::string& style, int height) {
    std::vector<Image> out;
    for (int dgt = 0; dgt < 10; dgt++) out.push_back(counterImage(dgt, 1, style, height));
    return out;
}

const std::vector<Badge>& badges() {
    static const std::vector<Badge> v = {
        {"webmaker", "MADE WITH", "WebMaker 98", rgb(0, 0, 128), rgb(255, 255, 0)},
        {"800x600", "BEST VIEWED AT", "800 x 600", rgb(0, 0, 0), rgb(0, 255, 0)},
        {"y2k", "CERTIFIED", "Y2K READY", rgb(192, 0, 0), rgb(255, 255, 255)},
        {"html", "VALID", "HTML 3.2", rgb(255, 255, 255), rgb(0, 0, 160)},
        {"free", "GET YOUR OWN", "FREE PAGE!", rgb(255, 102, 0), rgb(255, 255, 255)},
        {"linux", "POWERED BY", "LINUX", rgb(0, 0, 0), rgb(255, 200, 0)},
        {"love", "I LOVE THE", "INTERNET", rgb(255, 105, 180), rgb(255, 255, 255)},
        {"surfer", "CERTIFIED", "CYBERSURFER", rgb(0, 128, 128), rgb(255, 255, 255)},
        {"noframes", "THIS SITE HAS", "NO FRAMES", rgb(128, 0, 128), rgb(255, 255, 0)},
        {"mouse", "THIS PAGE MADE", "WITH A MOUSE", rgb(60, 60, 60), rgb(0, 255, 255)},
        {"anyb", "BEST VIEWED IN", "ANY BROWSER", rgb(0, 100, 0), rgb(255, 255, 255)},
        {"webring", "PROUD MEMBER", "OF A WEBRING", rgb(100, 0, 0), rgb(255, 220, 120)}};
    return v;
}

Image badgeImage(const std::string& preset) {
    const Badge* b = &badges()[0];
    for (auto& x : badges())
        if (x.key == preset) b = &x;
    Image img(Mode::RGB, 88, 31, b->bg);
    Draw d(img);
    d.line(0, 0, 87, 0, WHITE);
    d.line(0, 0, 0, 30, WHITE);
    d.line(87, 0, 87, 30, rgb(40, 40, 40));
    d.line(0, 30, 87, 30, rgb(40, 40, 40));
    d.rectangle(2, 2, 85, 10, b->fg);
    centerText(d, 2, 2, 86, 11, b->top, fitFont(b->top, 80, 8, "regular"), b->bg);
    centerText(d, 2, 12, 86, 29, b->big, fitFont(b->big, 80, 14, "bold"), b->fg);
    return img;
}

const std::vector<std::string>& hrStyles() {
    static const std::vector<std::string> v = {"rainbow", "groove", "dots", "zigzag", "flames", "stars", "barbed"};
    return v;
}

Image hrImage(const std::string& style, int w, int h, const std::string& color) {
    w = std::max(8, w);
    h = std::max(2, h);
    Image img = canvas(w, h);
    Draw d(img);
    RGBA c = hexOr(color, rgb(255, 0, 255));
    if (style == "rainbow") {
        for (int x = 0; x < w; x++) {
            double hue = (double)x / w * 6;
            int i = (int)hue % 6;
            double f = hue - (int)hue;
            int q = (int)(255 * (1 - f)), t = (int)(255 * f);
            RGBA cols[6] = {rgb(255, t, 0), rgb(q, 255, 0), rgb(0, 255, t), rgb(0, q, 255), rgb(t, 0, 255), rgb(255, 0, q)};
            d.line(x, 0, x, h, cols[i]);
        }
        d.line(0, 0, w, 0, rgb(255, 255, 255, 140));
    } else if (style == "dots") {
        RGBA cols[3] = {c, rgb(255, 255, 0), rgb(0, 255, 255)};
        int step = (int)(h * 1.6);
        if (!step) step = 1;
        int i = 0;
        for (int x = 0; x < w; x += step, i++) d.ellipse(x, 0, x + h - 1, h - 1, cols[i % 3]);
    } else if (style == "zigzag") {
        std::vector<Pt> pts;
        int step = std::max(4, h);
        int i = 0;
        for (int x = 0; x < w + step; x += step, i++) pts.push_back({(double)x, i % 2 ? 1.0 : h - 2.0});
        d.line(pts, c, std::max(1, h / 5));
    } else if (style == "flames") {
        PyRandom rng(1);
        for (int cx = 0; cx < w + 8; cx += std::max(6, h / 2)) {
            double fh = rng.uniform(h * 0.6, h);
            flameShape(d, cx, h, fh, std::max(8.0, h * 0.7), rng, {rgb(220, 30, 0), rgb(255, 140, 0), rgb(255, 235, 70)});
        }
    } else if (style == "stars") {
        int step = (int)(h * 1.5);
        if (!step) step = 1;
        int i = 0;
        for (int x = h / 2; x < w; x += step, i++)
            d.polygon(starPoints(x, h / 2.0, h / 2.0, h / 5.0), i % 2 ? c : rgb(255, 230, 0));
    } else if (style == "barbed") {
        int mid = h / 2;
        d.line(0, mid, w, mid, rgb(90, 90, 90), std::max(1, h / 6));
        for (int x = 4; x < w; x += std::max(10, h * 2)) {
            d.line(x - h / 3.0, mid - h / 2.4, x + h / 3.0, mid + h / 2.4, rgb(60, 60, 60), std::max(1, h / 8));
            d.line(x - h / 3.0, mid + h / 2.4, x + h / 3.0, mid - h / 2.4, rgb(60, 60, 60), std::max(1, h / 8));
        }
    } else {  // groove
        d.rectangle(0, 0, w - 1, h - 1, c);
        d.line(0, 0, w, 0, WHITE);
        d.line(0, h - 1, w, h - 1, rgb(64, 64, 64));
    }
    return img;
}

// ------------------------------------------------------------------ bullets
const std::vector<Named>& bullets() {
    static const std::vector<Named> v = {{"star", "Spinning star"}, {"flame", "Flame"},     {"arrow", "Arrow"},
                                         {"ball", "3D ball"},       {"heart", "Beating heart"}, {"check", "Tick"},
                                         {"new", "NEW!"},           {"dot", "Dot"},         {"number", "1. 2. 3."}};
    return v;
}

std::vector<std::string> bulletKeys() {
    std::vector<std::string> out;
    for (auto& b : bullets()) out.push_back(b.key);
    return out;
}

static Anim makeBullet(const std::string& kind, int size) {
    int S = size * 4;
    Anim a;
    a.duration = 100;
    auto fresh = [&] { return canvas(S, S); };
    if (kind == "star") {
        for (int i = 0; i < 10; i++) {
            Image img = fresh();
            Draw d(img);
            double squash = fabs(cos(M_PI * i / 10));
            auto pts = starPoints(S / 2.0, S / 2.0, S * 0.48, S * 0.2);
            for (auto& p : pts) p.x = S / 2.0 + (p.x - S / 2.0) * std::max(0.08, squash);
            d.polygon(pts, squash > 0.3 ? rgb(255, 215, 0) : rgb(230, 170, 0), rgb(150, 90, 0));
            a.frames.push_back(img);
        }
        a.duration = 80;
    } else if (kind == "flame") {
        for (int i = 0; i < 6; i++) {
            Image img = fresh();
            Draw d(img);
            PyRandom rng(i);
            flameShape(d, S / 2.0, S * 0.96, S * 0.9, S * 0.75, rng, {rgb(255, 60, 0), rgb(255, 150, 0), rgb(255, 240, 120)});
            a.frames.push_back(img);
        }
        a.duration = 110;
    } else if (kind == "arrow") {
        for (int off : {0, 1, 2, 3, 2, 1}) {
            Image img = fresh();
            Draw d(img);
            double x0 = S * 0.05 + off * S * 0.06;
            d.polygon({{x0, S * 0.34},
                       {x0 + S * 0.45, S * 0.34},
                       {x0 + S * 0.45, S * 0.15},
                       {x0 + S * 0.8, S * 0.5},
                       {x0 + S * 0.45, S * 0.85},
                       {x0 + S * 0.45, S * 0.66},
                       {x0, S * 0.66}},
                      rgb(0, 200, 0), rgb(0, 90, 0));
            a.frames.push_back(img);
        }
        a.duration = 90;
    } else if (kind == "heart") {
        for (double k : {0.8, 0.9, 1.0, 0.92, 0.84, 0.8}) {
            Image img = fresh();
            Draw d(img);
            heart(d, S / 2.0, S * 0.56, S * 0.95 * k, rgb(230, 0, 60), rgb(120, 0, 30));
            a.frames.push_back(img);
        }
        a.duration = 110;
    } else if (kind == "ball") {
        Image img = fresh();
        Draw d(img);
        for (int r = (int)(S * 0.45); r > 0; r--) {
            double t = r / (S * 0.45);
            RGBA c = rgb((int)(255 - 120 * t * t * t), (int)(60 * (1 - t)), (int)(60 * (1 - t)));
            double cx = S / 2.0 - (1 - t) * S * 0.12, cy = S / 2.0 - (1 - t) * S * 0.12;
            d.ellipse(cx - r, cy - r, cx + r, cy + r, c);
        }
        a.frames.push_back(img);
    } else if (kind == "check") {
        Image img = fresh();
        Draw(img).line({{S * 0.12, S * 0.55}, {S * 0.4, S * 0.82}, {S * 0.9, S * 0.18}}, rgb(0, 170, 0), std::max(2, S / 6),
                       true);
        a.frames.push_back(img);
    } else if (kind == "new") {
        RGBA pairs[2][2] = {{rgb(255, 255, 0), rgb(220, 0, 0)}, {rgb(220, 0, 0), rgb(255, 255, 0)}};
        for (auto& pr : pairs) {
            Image img = fresh();
            Draw d(img);
            d.polygon(starPoints(S / 2.0, S / 2.0, S * 0.5, S * 0.36, 10), pr[1]);
            centerText(d, 0, 0, S, S, "NEW", font((int)(S * 0.3), "impact"), pr[0]);
            a.frames.push_back(img);
        }
        a.duration = 400;
    } else {  // dot (and the number style's stand-in)
        Image img = fresh();
        Draw(img).ellipse(S * 0.25, S * 0.25, S * 0.75, S * 0.75, BLACK);
        a.frames.push_back(img);
    }
    for (auto& f : a.frames) f = f.resize(size, size, Filter::Lanczos);
    return a;
}

const Anim& bulletFrames(const std::string& kind, int size) {
    std::lock_guard<std::recursive_mutex> g(artLock());
    size = std::max(8, size);
    static std::map<std::pair<std::string, int>, Anim> cache;
    auto key = std::make_pair(kind, size);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    return cache.emplace(key, makeBullet(kind, size)).first->second;
}

// ------------------------------------------------------------------ editor icons
static Image makeToolIcon(const std::string& kind) {
    Image img = canvas(32, 32);
    Draw d(img);
    if (kind == "heading") {
        centerText(d, 0, 0, 32, 32, "H1", font(18, "impact"), rgb(0, 0, 160), rgb(255, 200, 0));
    } else if (kind == "text") {
        for (int i = 0; i < 5; i++) d.line(4, 6 + i * 5, 28 - (i % 2) * 6, 6 + i * 5, BLACK, 2);
    } else if (kind == "link") {
        centerText(d, 0, 0, 32, 28, "link", font(12, "bold"), rgb(0, 0, 255));
        d.line(4, 22, 28, 22, rgb(0, 0, 255), 2);
    } else if (kind == "blink") {
        d.rectangle(2, 8, 29, 24, BLACK);
        centerText(d, 2, 8, 30, 24, "BLINK", font(8, "bold"), rgb(255, 255, 0));
    } else if (kind == "marquee") {
        d.rectangle(1, 9, 30, 23, rgb(0, 0, 128));
        centerText(d, 1, 9, 30, 23, "\u00bbABC\u00bb", font(9, "bold"), rgb(255, 255, 0));
    } else if (kind == "image") {
        d.rectangle(2, 5, 29, 26, rgb(120, 200, 255), BLACK);
        d.polygon({{3, 25}, {12, 13}, {19, 21}, {23, 16}, {28, 25}}, rgb(40, 140, 40));
        d.ellipse(20, 7, 26, 13, rgb(255, 230, 0));
    } else if (kind == "clipart") {
        img.paste(clipart("star").frames[0].resize(30, 30), 1, 1);
    } else if (kind == "hr") {
        img.paste(hrImage("rainbow", 28, 6), 2, 13);
    } else if (kind == "construction") {
        img.paste(constructionFrames(30, 14, "!!").frames[0], 1, 9);
    } else if (kind == "counter") {
        img.paste(counterImage(42, 3, "green", 14), 2, 9);
    } else if (kind == "navbar") {
        for (int i = 0; i < 3; i++) {
            d.rectangle(2, 4 + i * 9, 29, 11 + i * 9, rgb(192, 192, 192), rgb(64, 64, 64));
            d.line(3, 5 + i * 9, 28, 5 + i * 9, WHITE);
        }
    } else if (kind == "badge") {
        img.paste(badgeImage("webmaker").resize(30, 11), 1, 10);
    } else if (kind == "email") {
        img.paste(clipart("mail").frames[0].resize(30, 22), 1, 5);
    } else if (kind == "music") {
        img.paste(clipart("note").frames[0].resize(28, 28), 2, 2);
    } else if (kind == "box") {
        d.rectangle(3, 4, 28, 27, rgb(192, 192, 192));
        d.line(3, 4, 28, 4, WHITE, 2);
        d.line(3, 4, 3, 27, WHITE, 2);
        d.line(28, 4, 28, 27, rgb(64, 64, 64), 2);
        d.line(3, 27, 28, 27, rgb(64, 64, 64), 2);
    } else if (kind == "webring") {
        d.ellipse(5, 5, 27, 27, std::nullopt, rgb(200, 0, 0), 3);
        d.ellipse(11, 11, 21, 21, std::nullopt, rgb(0, 0, 200), 2);
    } else if (kind == "button") {
        d.rectangle(2, 9, 29, 23, rgb(192, 192, 192));
        d.line(2, 9, 29, 9, WHITE, 2);
        d.line(2, 9, 2, 23, WHITE, 2);
        d.line(29, 9, 29, 23, rgb(64, 64, 64), 2);
        d.line(2, 23, 29, 23, rgb(64, 64, 64), 2);
        centerText(d, 2, 9, 30, 24, "OK", font(9, "bold"), BLACK);
    } else if (kind == "wordart") {
        Json el = Json::object({{"text", "Aa"}, {"shape", "straight"}, {"wa_font", "Chunky"}, {"fill", "rainbow"},
                                {"outline", 1}, {"depth", "3D"}});
        img.alphaComposite(wordart::render(el, 32, 32));
    } else if (kind == "window") {
        d.rectangle(1, 3, 30, 28, rgb(192, 192, 192), BLACK);
        d.line(1, 3, 30, 3, WHITE);
        d.line(1, 3, 1, 28, WHITE);
        d.rectangle(3, 5, 28, 10, rgb(0, 0, 128));
        d.rectangle(24, 6, 27, 9, rgb(192, 192, 192));
        d.rectangle(4, 12, 27, 26, WHITE, rgb(128, 128, 128));
    } else if (kind == "table") {
        d.rectangle(2, 4, 29, 27, WHITE, rgb(64, 64, 64));
        d.rectangle(3, 5, 28, 10, rgb(0, 0, 128));
        for (int y : {11, 16, 21}) d.line(3, y, 28, y, rgb(128, 128, 128));
        for (int x : {11, 20}) d.line(x, 5, x, 26, rgb(128, 128, 128));
    } else if (kind == "list") {
        const Image& star = bulletFrames("star", 8).frames[0];
        for (int i = 0; i < 3; i++) {
            img.alphaComposite(star, 2, 3 + i * 10);
            d.line(13, 7 + i * 10, 28 - (i % 2) * 5, 7 + i * 10, BLACK, 2);
        }
    } else if (kind == "countdown") {
        d.rectangle(2, 6, 29, 26, WHITE, BLACK);
        d.rectangle(2, 6, 29, 11, rgb(220, 0, 0));
        centerText(d, 2, 11, 30, 26, "25", font(12, "bold"), BLACK);
    } else if (kind == "bloglist") {
        d.rectangle(3, 2, 26, 29, rgb(255, 255, 240), BLACK);
        d.polygon({{19, 2}, {26, 9}, {19, 9}}, rgb(200, 200, 200), BLACK);
        struct L {
            RGBA c;
            int ln;
        };
        L ls[4] = {{rgb(0, 0, 220), 14}, {rgb(90, 90, 90), 18}, {rgb(0, 0, 220), 12}, {rgb(90, 90, 90), 17}};
        for (int i = 0; i < 4; i++) {
            int y = 12 + i * 4 + (i / 2) * 2;
            d.line(6, y, 6 + ls[i].ln, y, ls[i].c, 2);
        }
        d.line(24, 30, 31, 19, rgb(200, 120, 0), 3);
        d.line(23, 31, 24, 29, BLACK, 1);
    } else if (kind == "gallery") {
        for (int i = 0; i < 4; i++) {
            double x = 2 + (i % 2) * 15, y = 3 + (i / 2) * 14;
            d.rectangle(x, y, x + 12, y + 11, rgb(120, 200, 255), BLACK);
            d.polygon({{x + 1, y + 10}, {x + 5, y + 5}, {x + 11, y + 10}}, rgb(40, 140, 40));
        }
    } else {
        d.rectangle(4, 4, 28, 28, std::nullopt, BLACK);
    }
    return img;
}

const Image& toolIcon(const std::string& kind) {
    std::lock_guard<std::recursive_mutex> g(artLock());
    static std::map<std::string, Image> cache;
    auto it = cache.find(kind);
    if (it != cache.end()) return it->second;
    return cache.emplace(kind, makeToolIcon(kind)).first->second;
}

const Image& bgModeIcon(const std::string& mode) {
    std::lock_guard<std::recursive_mutex> g(artLock());
    static std::map<std::string, Image> cache;
    auto it = cache.find(mode);
    if (it != cache.end()) return it->second;
    const int W = 36, H = 26;
    Image img(Mode::RGB, W, H, WHITE);
    Draw d(img);
    auto pic = [&](double x0, double y0, double x1, double y1) {
        d.rectangle(x0, y0, x1 - 1, y1 - 1, rgb(90, 170, 255));
        double w = x1 - x0, h = y1 - y0;
        d.rectangle(x0, y0 + h * 0.7, x1 - 1, y1 - 1, rgb(60, 160, 60));
        d.ellipse(x0 + w * 0.3, y0 + h * 0.15, x0 + w * 0.7, y0 + h * 0.15 + w * 0.4, rgb(255, 200, 0));
    };
    int t = 9;
    if (mode == "tile") {
        for (int x = 1; x < W; x += t)
            for (int y = 1; y < H; y += t) pic(x, y, x + t - 1, y + t - 1);
    } else if (mode == "stretch") {
        pic(1, 1, W - 1, H - 1);
    } else if (mode == "fill") {
        pic(1, -6, W - 1, H + 6);
    } else if (mode == "fit") {
        d.rectangle(1, 1, W - 2, H - 2, rgb(200, 200, 200));
        pic(W / 2 - 12, 1, W / 2 + 12, H - 1);
    } else if (mode == "center") {
        pic(W / 2 - 6, H / 2 - 6, W / 2 + 6, H / 2 + 6);
    } else if (mode == "tile-x") {
        for (int x = 1; x < W; x += t) pic(x, 1, x + t - 1, 1 + t);
    } else if (mode == "tile-y") {
        for (int y = 1; y < H; y += t) pic(1, y, 1 + t, y + t - 1);
    }
    d.rectangle(0, 0, W - 1, H - 1, std::nullopt, BLACK);
    return cache.emplace(mode, img).first->second;
}

const Image& layerIcon(const std::string& name) {
    std::lock_guard<std::recursive_mutex> g(artLock());
    static std::map<std::string, Image> cache;
    auto it = cache.find(name);
    if (it != cache.end()) return it->second;
    Image img = canvas(16, 16);
    Draw d(img);
    if (name == "eye" || name == "eye_off") {
        RGBA col = name == "eye" ? BLACK : rgb(150, 150, 150);
        d.ellipse(1, 4, 14, 11, name == "eye" ? std::optional<RGBA>(WHITE) : std::nullopt, col);
        if (name == "eye")
            d.ellipse(5, 5, 10, 10, rgb(0, 0, 128));
        else
            d.line(2, 13, 13, 2, rgb(200, 0, 0), 2);
    } else {
        RGBA col = name == "lock" ? BLACK : rgb(170, 170, 170);
        d.rectangle(3, 7, 12, 14, name == "lock" ? std::optional<RGBA>(rgb(255, 200, 0)) : std::nullopt, col);
        if (name == "lock")
            d.arc(4, 1, 11, 11, 180, 360, col, 2);
        else
            d.arc(7, 1, 14, 11, 180, 360, col, 2);
    }
    return cache.emplace(name, img).first->second;
}

const std::vector<AlignTool>& alignTools() {
    static const std::vector<AlignTool> v = {
        {"left", "Left edges", "Line up the left edges"},
        {"hcenter", "Centres", "Line up the middles, side to side"},
        {"right", "Right edges", "Line up the right edges"},
        {"top", "Tops", "Line up the top edges"},
        {"vmiddle", "Middles", "Line up the middles, top to bottom"},
        {"bottom", "Bottoms", "Line up the bottom edges"},
        {"dist_h", "Space across", "Equal gaps from left to right (3 or more items)"},
        {"dist_v", "Space down", "Equal gaps from top to bottom (3 or more items)"},
        {"center_page", "Page centre", "Centre on the page, side to side"},
        {"same_w", "Same width", "Make them as wide as the first one you picked"},
        {"same_h", "Same height", "Make them as tall as the first one you picked"},
        {"same_size", "Same size", "Make them the same size as the first one you picked"}};
    return v;
}

Image alignIcon(const std::string& kind) {
    Image img = canvas(20, 20);
    Draw d(img);
    RGBA a = rgb(0, 0, 128), b = rgb(0, 128, 128), line = rgb(200, 0, 0);
    auto box = [&](double x0, double y0, double x1, double y1, RGBA c) { d.rectangle(x0, y0, x1, y1, c, BLACK); };
    if (kind == "left") {
        box(3, 3, 13, 8, a), box(3, 11, 17, 16, b);
        d.line(2, 0, 2, 19, line);
    } else if (kind == "hcenter") {
        box(5, 3, 15, 8, a), box(2, 11, 18, 16, b);
        d.line(10, 0, 10, 19, line);
    } else if (kind == "right") {
        box(7, 3, 17, 8, a), box(3, 11, 17, 16, b);
        d.line(18, 0, 18, 19, line);
    } else if (kind == "top") {
        box(3, 3, 8, 13, a), box(11, 3, 16, 17, b);
        d.line(0, 2, 19, 2, line);
    } else if (kind == "vmiddle") {
        box(3, 5, 8, 15, a), box(11, 2, 16, 18, b);
        d.line(0, 10, 19, 10, line);
    } else if (kind == "bottom") {
        box(3, 7, 8, 17, a), box(11, 3, 16, 17, b);
        d.line(0, 18, 19, 18, line);
    } else if (kind == "dist_h") {
        for (int x : {1, 8, 15}) box(x, 5, x + 3, 14, a);
        d.line(5, 18, 7, 18, line), d.line(12, 18, 14, 18, line);
    } else if (kind == "dist_v") {
        for (int y : {1, 8, 15}) box(5, y, 14, y + 3, a);
        d.line(18, 5, 18, 7, line), d.line(18, 12, 18, 14, line);
    } else if (kind == "center_page") {
        d.rectangle(0, 1, 19, 18, WHITE, rgb(80, 80, 80));
        box(6, 6, 13, 13, a);
        d.line(10, 2, 10, 4, line), d.line(10, 15, 10, 17, line);
    } else if (kind == "same_w") {
        box(3, 2, 16, 7, a), box(3, 11, 16, 17, b);
    } else if (kind == "same_h") {
        box(2, 3, 7, 16, a), box(11, 3, 17, 16, b);
    } else if (kind == "same_size") {
        box(2, 2, 8, 8, a), box(11, 11, 17, 17, b);
        d.line(9, 9, 10, 10, line);
    }
    return img;
}

Image layoutIcon(const std::string& kind, bool frames) {
    const int W = 36, H = 26;
    Image img(Mode::RGB, W, H, WHITE);
    Draw d(img);
    RGBA side = rgb(0, 0, 128), band = rgb(0, 128, 128), lines = rgb(150, 150, 150);
    auto textLines = [&](int x0, int y0, int x1, int y1) {
        for (int y = y0 + 2; y < y1 - 1; y += 3) d.line(x0 + 2, y, x1 - 3, y, lines);
    };
    if (frames) {
        if (kind == "left") {
            d.rectangle(0, 0, 10, H - 1, rgb(192, 192, 192));
            for (int y : {3, 8, 13}) d.rectangle(2, y, 8, y + 3, side);
            d.line(11, 0, 11, H, BLACK);
            d.line(12, 0, 12, H, WHITE);
            textLines(13, 1, W, H - 1);
        } else if (kind == "top") {
            d.rectangle(0, 0, W - 1, 7, rgb(192, 192, 192));
            for (int x : {3, 13, 23}) d.rectangle(x, 2, x + 8, 5, side);
            d.line(0, 8, W, 8, BLACK);
            d.line(0, 9, W, 9, WHITE);
            textLines(0, 10, W, H - 1);
        } else {
            textLines(0, 1, W, H - 1);
        }
    } else {
        if (kind == "top" || kind == "top-left") d.rectangle(0, 0, W - 1, 6, band);
        if (kind == "left" || kind == "top-left") {
            d.rectangle(0, kind == "top-left" ? 7 : 0, 9, H - 1, side);
            textLines(11, kind == "top-left" ? 8 : 1, W, H - 1);
        } else if (kind == "right") {
            d.rectangle(W - 10, 0, W - 1, H - 1, side);
            textLines(0, 1, W - 10, H - 1);
        } else if (kind == "top") {
            textLines(0, 8, W, H - 1);
        } else {
            textLines(0, 1, W, H - 1);
        }
    }
    d.rectangle(0, 0, W - 1, H - 1, std::nullopt, BLACK);
    return img;
}

}  // namespace wm::art
