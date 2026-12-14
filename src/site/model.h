// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Project data model: element types and their editable properties, themes, pages, blogs.
// A project is kept as JSON exactly as it is saved (the same .wm98 files as 1.x), so old
// projects load as they are and anything this version doesn't know about is kept.
#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/json.h"

namespace wm::model {

// ---- lists of choices
extern const std::vector<std::string> FONTS;
extern const std::map<std::string, std::string> FONT_STACKS;
extern const std::vector<std::string> PAGE_EFFECTS, MARQUEE_DIRS, ALIGNS, HEADING_EFFECTS, LINK_STYLES, COUNTER_MODES,
    TABLE_BORDERS, DATE_STYLES, POST_COUNTS, MONTHS, GALLERY_FRAMES, COUNTDOWN_SHOWS, BOX_BORDERS, SIDE_EDGES;
extern const char* const COUNTER_SERVICE;
extern const char* const COUNTER_NAMESPACE;
extern const char* const WINDOW_DEFAULT_TEXT;

// ---- schema: (key, kind, label, options)
struct Field {
    std::string key, kind, label;
    std::vector<std::string> choices;  // for "choice"
    bool hasRange = false;
    int lo = 0, hi = 0;  // for "int" and friends
    std::string opt;     // for "color": "theme" or "none" (what an empty value means)
};
using Schema = std::vector<Field>;

struct ElementSpec {
    std::string type, label;
    int w, h;
    std::string hint;
    Json props;  // defaults, in their saved order
    Schema schema;
};
const std::vector<ElementSpec>& elementSpecs();  // in the order 1.x listed them
const ElementSpec* spec(const std::string& type);
extern const std::vector<std::string> TOOLBOX_ORDER;

struct Theme {
    std::string name;
    Json values;
};
const std::vector<Theme>& themes();
const Theme* theme(const std::string& name);

extern const Schema GEOMETRY_SCHEMA, PAGE_SCHEMA, POST_SCHEMA, BLOG_SCHEMA, MENU_PAGE_SCHEMA;

struct Choice3 {
    std::string key, label, extra;  // extra: CSS for BG_MODES, tip for layouts and frame modes
};
extern const std::vector<Choice3> BG_MODES, PAGE_LAYOUTS, FRAME_MODES;
extern const std::map<std::string, std::string> BG_MODE_HINTS;
int galleryFrameWidth(const std::string& frame);
int edgeWidth(const std::string& edge);

// ---- elements
Json richRuns(const Json& el);
std::string uid();
Json newElement(const std::string& kind, int x = 0, int y = 0);
Json renew(Json el);
struct GalleryLayout {
    int cw, ch;
    std::vector<std::pair<int, int>> pos;
    int total;
};
GalleryLayout galleryLayout(const Json& el);
std::vector<std::vector<std::string>> tableRows(const Json& el);
std::vector<std::string> listItems(const Json& el);

// ---- dates
struct Date {
    int y = 1, m = 1, d = 1;
    long ordinal() const;
    std::string iso() const;
    bool operator<(const Date& o) const { return ordinal() < o.ordinal(); }
    bool operator==(const Date& o) const { return y == o.y && m == o.m && d == o.d; }
};
Date today();
std::optional<Date> parseIsoDate(const std::string& text);  // date.fromisoformat
std::string nextChristmas(std::optional<Date> from = std::nullopt);
std::optional<long> daysUntil(const std::string& dateText, std::optional<Date> from = std::nullopt);
struct CountdownWords {
    std::string before, number, after;
};
CountdownWords countdownWords(const Json& el, std::optional<long> n);
std::string countdownAfterTime(const Json& el);

// ---- pages and projects
Json newPage(const std::string& title = "Home", const std::string& theme = "Outer Space");
void applyTheme(Json page, const std::string& theme);
Json newProject(bool sample = true);
Json ensureDefaults(Json proj);
std::string slug(const std::string& text);
struct Box {
    std::string name;
    int x0, y0, x1, y1;
};
std::vector<Box> layoutBoxes(const Json& page);
Json menuPage(const Json& proj);
bool framesOn(const Json& proj);
std::vector<Json> contentPages(const Json& proj);
std::vector<Json> blogs(const Json& proj);
Json findPage(const Json& proj, const std::string& id);
Json blogOf(const Json& proj, const Json& page);
std::optional<Date> postDate(const Json& page);
std::vector<Json> posts(const Json& proj, const Json& blog);
std::string formatDate(std::optional<Date> d, const std::string& style = "");
std::string postExcerpt(const Json& page, int words = 24);
struct BlogEntry {
    Json page;
    std::string title, date, excerpt;
};
std::optional<std::vector<BlogEntry>> blogEntries(const Json& proj, const Json& el);
std::map<std::string, std::string> pageFilenames(const Json& proj);  // page id -> file name

// ---- small Python-isms used everywhere
std::string gs(const Json& obj, const std::string& key, const std::string& def = "");  // str(obj.get(key, def))
std::vector<std::string> pySplit(const std::string& s);  // str.split()
std::string pyStrip(const std::string& s);
std::string pyLower(const std::string& s);

}  // namespace wm::model
