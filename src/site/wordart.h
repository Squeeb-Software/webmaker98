// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// WordArt: big headline text bent into a shape, with gradient fills, outlines and 3D.
// render() draws it as a picture, used both in the editor and for the exported PNG.
#pragma once

#include <string>
#include <vector>

#include "core/json.h"
#include "core/raster.h"

namespace wm::wordart {

struct Shape {
    std::string key, label, tip;
};
struct Fill {
    std::string key, label;
    std::vector<RGBA> stops;  // empty for rainbow and custom
    bool hasSide;
    RGBA side;
};

const std::vector<Shape>& shapes();
const std::vector<Fill>& fills();
std::vector<std::string> shapeKeys();
std::vector<std::string> fillKeys();
extern const char* const DEPTHS[3];

Image render(const Json& el, int w, int h);  // RGBA, w x h
Image shapeIcon(const std::string& kind);    // 40x24
Image fillIcon(const std::string& kind, const std::string& c1 = "#ff00ff", const std::string& c2 = "#00ffff");

}  // namespace wm::wordart
