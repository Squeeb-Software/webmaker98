// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Picture editing for the Picture element: crop, rotate, flip, retro filters and frames.
// The same render() is used by the editor (to draw the picture) and by the exporter
// (to write the finished image), so what you see is what gets published.
#pragma once

#include <string>
#include <vector>

#include "core/json.h"
#include "core/raster.h"
#include "site/art.h"

namespace wm::imagefx {

struct Filter {
    std::string key, label, tip;
};
struct Frame {
    std::string key, label, color, tip;
};
const std::vector<Filter>& filters();
const std::vector<Frame>& frames();
std::string frameColor(const std::string& style);  // FRAME_COLORS, "#000000" if unknown
bool frameWithoutColor(const std::string& style);  // FRAMES_WITHOUT_COLOR
extern const char* const EDIT_KEYS[8];

bool isEdited(const Json& el);
std::vector<std::string> editKey(const Json& el);  // repr() of each edit setting
// repr() of edit_key(el) as Python printed the tuple
std::string editKeyRepr(const Json& el);

// Every frame of the picture file (RGBA) and its frame time; throws std::runtime_error if unreadable.
art::Anim load(const std::string& src);
Image geometry(const Image& img, const Json& el);  // crop, rotate, flip
bool sourceSize(const Json& el, int& w, int& h);    // after crop / rotate
void insets(const std::string& style, int f, int w, int h, int& l, int& t, int& r, int& b);
Image applyFilter(const Image& img, const std::string& name);
struct Built {
    Image under, over;
    int box[4];
};
Built buildFrame(const std::string& style, int f, const std::string& color, int w, int h);
art::Anim render(const Json& el, int w, int h);  // throws if the file can't be read

Image samplePicture(int w = 48, int h = 36);
struct Preview {
    std::string key;
    Image img;
    std::string tip;
};
std::vector<Preview> filterPreviews(const Json& el, int w = 48, int h = 36);
std::vector<Preview> framePreviews(const Json& el, int w = 48, int h = 36);

}  // namespace wm::imagefx
