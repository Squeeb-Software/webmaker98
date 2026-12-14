// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// TrueType text for the generated graphics, laid out the way Pillow's ImageFont did it in 1.x
// (FreeType, hinted glyphs, the "la" anchor), so badges, counters and WordArt keep their look.
#pragma once

#include <string>

#include "raster.h"

namespace wm {

class Font {
public:
    // kind: "bold", "regular", "mono" or "impact" (the same files 1.x looked for)
    static const Font& get(int size, const std::string& kind = "bold");

    int size() const { return size_; }
    // textbbox((0, 0), text, stroke_width=stroke): left, top, right, bottom
    void bbox(const std::string& text, int& l, int& t, int& r, int& b, int stroke = 0) const;
    double length(const std::string& text) const;  // textlength
    int ascent() const { return ascent_; }
    int descent() const { return descent_; }
    // An L mask of the text drawn at (fx, fy) inside its first pixel; (ox, oy) is where the
    // mask's corner goes relative to the integer drawing position.
    Image mask(const std::string& text, int stroke, double fx, double fy, int& ox, int& oy) const;

    ~Font();
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

private:
    Font(const std::string& path, int size);
    struct Impl;
    Impl* d_;
    int size_ = 0, ascent_ = 0, descent_ = 0;
};

// Path of a font file by its file name, searched the way Pillow's ImageFont.truetype() did
// (the XDG font folders). Empty if not found.
std::string findFontFile(const std::string& fileName);

}  // namespace wm
