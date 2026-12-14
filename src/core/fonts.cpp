// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
#include "fonts.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_GLYPH_H
#include FT_STROKER_H
#include <fontconfig/fontconfig.h>
#include <glib.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace wm {

namespace {
std::recursive_mutex& ftLock() {
    static std::recursive_mutex m;
    return m;
}

FT_Library library() {
    static FT_Library lib = [] {
        FT_Library l = nullptr;
        FT_Init_FreeType(&l);
        return l;
    }();
    return lib;
}

inline int PIXEL(long x) { return (int)(((x + 32) & -64) >> 6); }

std::u32string decode(const std::string& s) {
    std::u32string out;
    const char* p = s.c_str();
    const char* end = p + s.size();
    while (p < end) {
        gunichar c = g_utf8_get_char_validated(p, end - p);
        if (c == (gunichar)-1 || c == (gunichar)-2) {
            out += (char32_t)(unsigned char)*p;
            p++;
            continue;
        }
        out += (char32_t)c;
        p = g_utf8_next_char(p);
    }
    return out;
}

std::string searchDir(const std::string& dir, const std::string& name, int depth = 0) {
    if (depth > 8) return "";
    GDir* d = g_dir_open(dir.c_str(), 0, nullptr);
    if (!d) return "";
    std::vector<std::string> subdirs;
    std::string found;
    while (const char* e = g_dir_read_name(d)) {
        std::string path = dir + "/" + e;
        if (g_file_test(path.c_str(), G_FILE_TEST_IS_DIR))
            subdirs.push_back(path);
        else if (name == e && found.empty())
            found = path;
    }
    g_dir_close(d);
    if (!found.empty()) return found;
    std::sort(subdirs.begin(), subdirs.end());
    for (auto& s : subdirs) {
        found = searchDir(s, name, depth + 1);
        if (!found.empty()) return found;
    }
    return "";
}

std::string fontconfigMatch(const std::string& pattern) {
    FcInit();
    FcPattern* pat = FcNameParse((const FcChar8*)pattern.c_str());
    if (!pat) return "";
    FcConfigSubstitute(nullptr, pat, FcMatchPattern);
    FcDefaultSubstitute(pat);
    FcResult res;
    FcPattern* m = FcFontMatch(nullptr, pat, &res);
    std::string out;
    if (m) {
        FcChar8* file = nullptr;
        if (FcPatternGetString(m, FC_FILE, 0, &file) == FcResultMatch && file) out = (const char*)file;
        FcPatternDestroy(m);
    }
    FcPatternDestroy(pat);
    return out;
}

struct Glyph {
    FT_UInt index;
    long advance;  // 26.6
};
}  // namespace

std::string findFontFile(const std::string& fileName) {
    static std::mutex m;
    static std::map<std::string, std::string> cache;
    std::lock_guard<std::mutex> g(m);
    auto it = cache.find(fileName);
    if (it != cache.end()) return it->second;
    std::vector<std::string> dirs;
    const char* home = g_getenv("XDG_DATA_HOME");
    dirs.push_back(std::string(home && *home ? home : (std::string(g_get_home_dir()) + "/.local/share")) + "/fonts");
    dirs.push_back(std::string(g_get_home_dir()) + "/.fonts");
    const char* sys = g_getenv("XDG_DATA_DIRS");
    std::string sysdirs = sys && *sys ? sys : "/usr/local/share:/usr/share";
    for (auto& part : std::vector<std::string>([&] {
             std::vector<std::string> v;
             size_t a = 0;
             while (a <= sysdirs.size()) {
                 size_t b = sysdirs.find(':', a);
                 if (b == std::string::npos) b = sysdirs.size();
                 if (b > a) v.push_back(sysdirs.substr(a, b - a));
                 a = b + 1;
             }
             return v;
         }()))
        dirs.push_back(part + "/fonts");
    std::string found;
    for (auto& d : dirs) {
        found = searchDir(d, fileName);
        if (!found.empty()) break;
    }
    cache[fileName] = found;
    return found;
}

struct Font::Impl {
    FT_Face face = nullptr;
    bool kerning = false;

    std::vector<Glyph> layout(const std::u32string& text) const {
        std::vector<Glyph> out;
        FT_UInt last = 0;
        for (char32_t ch : text) {
            Glyph g;
            g.index = FT_Get_Char_Index(face, ch);
            g.advance = 0;
            if (FT_Load_Glyph(face, g.index, FT_LOAD_DEFAULT) == 0) g.advance = face->glyph->metrics.horiAdvance;
            if (kerning && last && g.index && !out.empty()) {
                FT_Vector delta;
                if (FT_Get_Kerning(face, last, g.index, FT_KERNING_DEFAULT, &delta) == 0)
                    out.back().advance += PIXEL(delta.x);
            }
            last = g.index;
            out.push_back(g);
        }
        return out;
    }

    // Pillow's bounding_box_and_anchors() for anchor "la"
    void box(const std::vector<Glyph>& glyphs, int& width, int& height, int& xoff, int& yoff) const {
        long position = 0;
        int xmin = 0, xmax = 0, ymin = 0, ymax = 0;
        for (auto& g : glyphs) {
            int px = PIXEL(position);
            position += g.advance;
            int advanced = PIXEL(position);
            if (advanced > xmax) xmax = advanced;
            if (FT_Load_Glyph(face, g.index, FT_LOAD_DEFAULT)) continue;
            FT_Glyph glyph;
            if (FT_Get_Glyph(face->glyph, &glyph)) continue;
            FT_BBox bb;
            FT_Glyph_Get_CBox(glyph, FT_GLYPH_BBOX_PIXELS, &bb);
            bb.xMax += px;
            bb.xMin += px;
            xmax = std::max(xmax, (int)bb.xMax);
            xmin = std::min(xmin, (int)bb.xMin);
            ymax = std::max(ymax, (int)bb.yMax);
            ymin = std::min(ymin, (int)bb.yMin);
            FT_Done_Glyph(glyph);
        }
        int yanchor = PIXEL(face->size->metrics.ascender);
        width = xmax - xmin;
        height = ymax - ymin;
        xoff = xmin;
        yoff = yanchor - ymax;
    }
};

Font::Font(const std::string& path, int size) : d_(new Impl), size_(size) {
    if (!path.empty() && FT_New_Face(library(), path.c_str(), 0, &d_->face) == 0) {
        FT_Set_Pixel_Sizes(d_->face, 0, size);
        d_->kerning = FT_HAS_KERNING(d_->face);
        ascent_ = PIXEL(d_->face->size->metrics.ascender);
        descent_ = -PIXEL(d_->face->size->metrics.descender);
    } else {
        d_->face = nullptr;
    }
}

Font::~Font() {
    if (d_->face) FT_Done_Face(d_->face);
    delete d_;
}

const Font& Font::get(int size, const std::string& kind) {
    std::lock_guard<std::recursive_mutex> g(ftLock());
    size = std::max(6, size);
    static std::map<std::pair<std::string, int>, std::unique_ptr<Font>> cache;
    auto key = std::make_pair(kind, size);
    auto it = cache.find(key);
    if (it != cache.end()) return *it->second;
    static const std::map<std::string, std::vector<std::string>> files = {
        {"bold", {"DejaVuSans-Bold.ttf", "LiberationSans-Bold.ttf", "FreeSansBold.ttf"}},
        {"regular", {"DejaVuSans.ttf", "LiberationSans-Regular.ttf", "FreeSans.ttf"}},
        {"mono", {"DejaVuSansMono-Bold.ttf", "LiberationMono-Bold.ttf", "FreeMonoBold.ttf"}},
        {"impact", {"Impact.ttf", "impact.ttf", "DejaVuSansCondensed-Bold.ttf", "DejaVuSans-Bold.ttf"}},
    };
    std::string path;
    auto f = files.find(kind);
    if (f != files.end())
        for (auto& name : f->second) {
            path = findFontFile(name);
            if (!path.empty()) break;
        }
    if (path.empty()) {
        static const std::map<std::string, std::string> fc = {
            {"bold", "sans:bold"}, {"regular", "sans"}, {"mono", "monospace:bold"}, {"impact", "sans:bold:condensed"}};
        auto q = fc.find(kind);
        path = fontconfigMatch(q != fc.end() ? q->second : "sans");
    }
    auto* font = new Font(path, size);
    cache[key].reset(font);
    return *font;
}

void Font::bbox(const std::string& text, int& l, int& t, int& r, int& b, int stroke) const {
    std::lock_guard<std::recursive_mutex> g(ftLock());
    l = t = r = b = 0;
    if (!d_->face) return;
    int w, h, xo, yo;
    d_->box(d_->layout(decode(text)), w, h, xo, yo);
    l = xo - stroke;
    t = yo - stroke;
    r = l + w + 2 * stroke;
    b = t + h + 2 * stroke;
}

double Font::length(const std::string& text) const {
    std::lock_guard<std::recursive_mutex> g(ftLock());
    if (!d_->face) return 0;
    long sum = 0;
    for (auto& gl : d_->layout(decode(text))) sum += gl.advance;
    return sum / 64.0;
}

Image Font::mask(const std::string& text, int stroke, double fx, double fy, int& ox, int& oy) const {
    std::lock_guard<std::recursive_mutex> g(ftLock());
    ox = oy = 0;
    if (!d_->face) return Image::gray(0, 0);
    auto glyphs = d_->layout(decode(text));
    int width, height, xoff, yoff;
    d_->box(glyphs, width, height, xoff, yoff);
    width += stroke * 2 + (int)ceil(fx);
    height += stroke * 2 + (int)ceil(fy);
    Image out = Image::gray(std::max(0, width), std::max(0, height));
    ox = xoff - stroke;
    oy = yoff - stroke;
    if (!out.valid()) return out;
    // where the pen starts inside the mask: left edge at x_min, baseline below the box's top
    int ymax = PIXEL(d_->face->size->metrics.ascender) - yoff;
    FT_Stroker stroker = nullptr;
    if (stroke > 0) {
        FT_Stroker_New(library(), &stroker);
        FT_Stroker_Set(stroker, (FT_Fixed)stroke * 64, FT_STROKER_LINECAP_ROUND, FT_STROKER_LINEJOIN_ROUND, 0);
    }
    long position = 0;
    for (auto& gl : glyphs) {
        int px = PIXEL(position);
        position += gl.advance;
        if (FT_Load_Glyph(d_->face, gl.index, stroke ? (FT_LOAD_DEFAULT | FT_LOAD_NO_BITMAP) : FT_LOAD_DEFAULT)) continue;
        FT_Glyph glyph;
        if (FT_Get_Glyph(d_->face->glyph, &glyph)) continue;
        if (stroker) FT_Glyph_Stroke(&glyph, stroker, 1);
        if (glyph->format == FT_GLYPH_FORMAT_OUTLINE && (fx != 0 || fy != 0)) {
            FT_Vector delta{(FT_Pos)std::lround(fx * 64), (FT_Pos)-std::lround(fy * 64)};
            FT_Glyph_Transform(glyph, nullptr, &delta);
        }
        if (FT_Glyph_To_Bitmap(&glyph, FT_RENDER_MODE_NORMAL, nullptr, 1)) {
            FT_Done_Glyph(glyph);
            continue;
        }
        auto* bg = (FT_BitmapGlyph)glyph;
        FT_Bitmap& bm = bg->bitmap;
        int x0 = px - xoff + stroke + bg->left;
        int y0 = ymax + stroke - bg->top;
        for (unsigned int row = 0; row < bm.rows; row++) {
            int yy = y0 + (int)row;
            if (yy < 0 || yy >= out.h) continue;
            const unsigned char* src = bm.buffer + (long)row * bm.pitch;
            for (unsigned int col = 0; col < bm.width; col++) {
                int xx = x0 + (int)col;
                if (xx < 0 || xx >= out.w) continue;
                int v;
                if (bm.pixel_mode == FT_PIXEL_MODE_MONO)
                    v = (src[col >> 3] & (0x80 >> (col & 7))) ? 255 : 0;
                else if (bm.pixel_mode == FT_PIXEL_MODE_GRAY)
                    v = bm.num_grays == 256 ? src[col] : src[col] * 255 / std::max(1, bm.num_grays - 1);
                else
                    continue;
                uint8_t& t = out.px[(size_t)yy * out.w + xx];
                if (v > t) t = (uint8_t)v;
            }
        }
        FT_Done_Glyph(glyph);
    }
    if (stroker) FT_Stroker_Done(stroker);
    return out;
}

}  // namespace wm
