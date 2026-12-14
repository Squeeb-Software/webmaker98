// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Reading and writing picture files: every frame of an animated GIF / PNG / WebP composited
// the way Pillow's ImageSequence gave them, GIF and PNG writing for exported sites.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "raster.h"

namespace wm {

struct Frames {
    std::vector<Image> frames;  // RGBA, full size
    int duration = 100;         // ms, from the first frame (100 when missing or 0)
    int w = 0, h = 0;
};

// All frames (at most maxFrames), RGBA. False (with a reason in err) if the file isn't a picture.
bool loadFrames(const std::string& path, Frames& out, std::string* err = nullptr, int maxFrames = 80);
// The first frame only.
bool loadImage(const std::string& path, Image& out, std::string* err = nullptr);
// Size without decoding all of it.
bool imageSize(const std::string& path, int& w, int& h);
// Frames from memory (for downloaded thumbnails).
bool loadFramesFromData(const std::string& data, Frames& out, std::string* err = nullptr, int maxFrames = 80);

bool savePng(const Image& im, const std::string& path, std::string* err = nullptr);
bool saveGif(const std::vector<Image>& frames, int durationMs, const std::string& path, std::string* err = nullptr);
// Encode as a JPEG at this quality and decode it again (for the "deep fried" look).
Image jpegRoundTrip(const Image& rgb, int quality);

// Cached loadFrames keyed by (path, modification time), like imagefx.load in 1.x.
std::shared_ptr<const Frames> cachedFrames(const std::string& path, std::string* err = nullptr);
double fileMtime(const std::string& path);  // seconds as a float, 0 if missing

}  // namespace wm
