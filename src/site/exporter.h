// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Turns a WebMaker 98 project into a folder of plain static HTML + images.
#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

#include "core/json.h"
#include "core/raster.h"

namespace wm {

std::string esc(const std::string& s);        // html.escape(s, quote=True)
std::string textHtml(const std::string& s);   // escaped, new lines become <br>

struct ExportResult {
    std::string index;                          // path of index.html
    std::map<std::string, std::string> files;   // page id -> file name
    std::vector<std::string> warnings;
};

class Exporter {
public:
    Exporter(const Json& project, const std::string& outdir, bool preview = false);
    std::string run();  // throws std::runtime_error when files can't be written
    const std::map<std::string, std::string>& files() const { return files_; }
    const std::vector<std::string>& warnings() const { return warnings_; }

    std::string pageHtml(const Json& page);

private:
    Json p_;
    std::string out_, imgDir_;
    bool preview_, liveCounters_ = false;
    std::map<std::string, std::string> files_, copied_;
    std::vector<std::string> warnings_;
    std::set<std::string> pageJs_;

    std::string saveFrames(const std::string& stem, const std::vector<Image>& frames, int duration);
    std::string asset(const std::string& keyRepr, const std::vector<Image>& frames, int duration = 100);
    std::string userFile(const std::string& src, const std::string& folder = "images");
    std::string href(const std::string& target);
    std::string richHtml(const Json& el);
    std::string fontCss(const Json& page, const Json& el, const std::string& colorDefault = "");
    std::string wrapLink(const std::string& inner, const Json& link);
    std::string linkHtml(const Json& page, const Json& el, const std::string& text, const std::string& href,
                         const std::string& style);
    std::string element(const Json& page, const Json& el, bool& known);
    std::string layoutTable(const Json& page);
    std::string framesetHtml();
};

ExportResult exportSite(const Json& project, const std::string& outdir, bool preview = false);

}  // namespace wm
