// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Procedurally generated retro graphics: tiled backgrounds, clip art, under-construction
// banners, hit counters, 88x31 badges, dividers, bullets and the editor's little icons.
// Drawn the same way as WebMaker 98 1.x (same shapes, same seeded randomness), so the program
// ships without image files and every exported site gets freshly rendered GIFs and PNGs.
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/fonts.h"
#include "core/pyrandom.h"
#include "core/raster.h"

namespace wm::art {

struct Anim {
    std::vector<Image> frames;
    int duration = 100;  // ms per frame
};

struct Named {
    std::string key, label;
};

const Font& font(int size, const std::string& kind = "bold");
const Font& fitFont(const std::string& text, double maxW, double maxH, const std::string& kind = "bold");
void centerText(Draw& d, double x0, double y0, double x1, double y1, const std::string& text, const Font& f,
                RGBA fill, std::optional<RGBA> shadow = std::nullopt);
// art._hex: "#rgb" / "#rrggbb" (or without the #); def when it isn't one
RGBA hexOr(const std::string& c, RGBA def = rgb(255, 255, 255));
std::vector<Pt> starPoints(double cx, double cy, double rOut, double rIn, int n = 5, double rot = -1.5707963267948966);
void flameShape(Draw& d, double cx, double base, double h, double w, PyRandom& rng, const std::vector<RGBA>& cols);
void heart(Draw& d, double cx, double cy, double s, RGBA fill, std::optional<RGBA> outline = std::nullopt);
void sparkle(Draw& d, double x, double y, double r, RGBA color);

// ---- backgrounds: seamless RGB tiles
const std::vector<Named>& backgrounds();
std::shared_ptr<const Image> background(const std::string& name);  // nullptr for "none" / unknown

// ---- clip art
struct ClipInfo {
    std::string key, label;
    int w, h;
};
const std::vector<ClipInfo>& cliparts();
const ClipInfo* clipInfo(const std::string& key);
const Anim& clipart(const std::string& name);  // unknown names give the star
Anim constructionFrames(int w, int h, const std::string& text = "UNDER CONSTRUCTION");

// ---- counters, badges, dividers
struct CounterStyle {
    std::string key;
    RGBA bg, fg;
};
const std::vector<CounterStyle>& counterStyles();
std::vector<std::string> counterStyleKeys();
Image counterImage(long long number, int digits = 6, const std::string& style = "green", int height = 30);
std::vector<Image> counterDigitImages(const std::string& style = "green", int height = 30);

struct Badge {
    std::string key, top, big;
    RGBA bg, fg;
};
const std::vector<Badge>& badges();
Image badgeImage(const std::string& preset);

const std::vector<std::string>& hrStyles();
Image hrImage(const std::string& style, int w, int h, const std::string& color = "#ff00ff");

// ---- bullets for lists
const std::vector<Named>& bullets();
std::vector<std::string> bulletKeys();
const Anim& bulletFrames(const std::string& kind, int size = 16);

// ---- editor icons
const Image& toolIcon(const std::string& kind);   // 32x32
const Image& bgModeIcon(const std::string& mode);  // 36x26
const Image& layerIcon(const std::string& name);   // 16x16: eye / eye_off / lock / unlock
struct AlignTool {
    std::string key, label, tip;
};
const std::vector<AlignTool>& alignTools();
Image alignIcon(const std::string& kind);                 // 20x20
Image layoutIcon(const std::string& kind, bool frames = false);  // 36x26

}  // namespace wm::art
