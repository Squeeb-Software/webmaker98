// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Fetching retro graphics from the web.
//
// * GifCities (https://gifcities.org) - the Internet Archive's search engine for
//   animated GIFs rescued from GeoCities.
// * Texture Station (https://thejang.com/textures/) - a 1996 collection of tiling
//   background textures.
//
// Downloads are cached in ~/.cache/webmaker98/web.  Anything actually placed on a
// page is copied into ~/.local/share/webmaker98/library so projects keep working
// even if the cache is cleared.
//
// Everything here blocks: call it from a worker thread. Errors throw std::runtime_error.
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace wm::online {

extern const char* const UA;
std::string cacheDir();
std::string libraryDir();
extern const char* const GIFCITIES;
extern const char* const TEXTURES;

std::string fetch(const std::string& url, int timeoutSeconds = 25);
std::string cached(const std::string& url);  // download once, return the local cache path
std::string keep(const std::string& url, const std::string& sub = "");  // copy into the permanent library

struct GifResult {
    std::string url;
    int w = 0, h = 0;
    std::string page;
};
std::vector<GifResult> gifcitiesSearch(const std::string& query, int offset, int pageSize, bool& hasMore);
std::vector<std::pair<std::string, std::string>> textureCategories();  // (label, page url)
std::vector<std::string> textureList(const std::string& pageUrl);

// helpers shared with tests
std::string htmlUnescape(const std::string& s);
std::string urlJoin(const std::string& base, const std::string& ref);
std::string urlPath(const std::string& url);  // urllib.parse.urlparse(url).path

}  // namespace wm::online
