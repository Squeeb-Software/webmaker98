// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
#include "site/model.h"

#include <glib.h>

#include <algorithm>
#include <set>

#include "site/art.h"

namespace wm::model {

const std::vector<std::string> FONTS = {"(theme default)", "Comic Sans MS", "Times New Roman", "Arial", "Arial Black",
                                        "Courier New", "Impact", "Verdana", "Georgia", "Trebuchet MS"};

const std::map<std::string, std::string> FONT_STACKS = {
    {"Comic Sans MS", "'Comic Sans MS', 'Comic Neue', 'Chalkboard SE', cursive"},
    {"Times New Roman", "'Times New Roman', Times, 'Liberation Serif', serif"},
    {"Arial", "Arial, Helvetica, 'Liberation Sans', sans-serif"},
    {"Arial Black", "'Arial Black', Gadget, sans-serif"},
    {"Courier New", "'Courier New', Courier, 'Liberation Mono', monospace"},
    {"Impact", "Impact, Haettenschweiler, 'Arial Narrow Bold', sans-serif"},
    {"Verdana", "Verdana, Geneva, sans-serif"},
    {"Georgia", "Georgia, serif"},
    {"Trebuchet MS", "'Trebuchet MS', Helvetica, sans-serif"},
};

const std::vector<std::string> PAGE_EFFECTS = {"none", "sparkle trail", "falling snow", "sparkles + snow", "falling stars"};
const std::vector<std::string> MARQUEE_DIRS = {"left", "right", "bounce"};
const std::vector<std::string> ALIGNS = {"left", "center", "right"};
const std::vector<std::string> HEADING_EFFECTS = {"none", "shadow", "outline", "glow", "rainbow", "3D"};
const std::vector<std::string> LINK_STYLES = {"text", "button", "3D button", "neon"};
const std::vector<std::string> COUNTER_MODES = {"live", "fixed number"};
const char* const COUNTER_SERVICE = "https://abacus.jasoncameron.dev";
const char* const COUNTER_NAMESPACE = "webmaker98";
const char* const WINDOW_DEFAULT_TEXT =
    "Welcome to my little window on the web! You can drag me around by my title bar, and close me with the X.";
const std::vector<std::string> TABLE_BORDERS = {"3D", "thin", "none"};
const std::vector<std::string> DATE_STYLES = {"December 3, 2026", "3 December 2026", "Dec 3, 2026",
                                              "2026-12-03",       "12/03/2026",      "03/12/2026"};
const std::vector<std::string> POST_COUNTS = {"all", "newest 3", "newest 5", "newest 10"};
const std::vector<std::string> MONTHS = {"January", "February", "March",     "April",   "May",      "June",
                                         "July",    "August",   "September", "October", "November", "December"};
const std::vector<std::string> GALLERY_FRAMES = {"3D", "sunken", "solid", "none"};
const std::vector<std::string> COUNTDOWN_SHOWS = {"days", "days + time"};
const std::vector<std::string> BOX_BORDERS = {"outset", "inset",  "ridge",  "groove", "solid",
                                              "dashed", "dotted", "double", "none"};
const std::vector<std::string> SIDE_EDGES = {"ridge", "raised", "sunken", "solid", "none"};

// ------------------------------------------------------------------ schema helpers
namespace {
Field F(const char* key, const char* kind, const char* label) { return Field{key, kind, label, {}, false, 0, 0, ""}; }
Field R(const char* key, const char* kind, const char* label, int lo, int hi) {
    return Field{key, kind, label, {}, true, lo, hi, ""};
}
Field C(const char* key, const char* label, const std::vector<std::string>& choices) {
    return Field{key, "choice", label, choices, false, 0, 0, ""};
}
Field O(const char* key, const char* kind, const char* label, const char* opt) {
    return Field{key, kind, label, {}, false, 0, 0, opt};
}
Schema cat(std::initializer_list<Schema> parts) {
    Schema out;
    for (auto& p : parts) out.insert(out.end(), p.begin(), p.end());
    return out;
}
const Schema TEXT_STYLE = {F("font", "font", "Font"), R("size", "int", "Size (px)", 6, 200),
                           O("color", "color", "Colour", "theme"), F("bold", "bool", "Bold"),
                           F("italic", "bool", "Italic")};
using J = Json;
}  // namespace

const std::vector<ElementSpec>& elementSpecs() {
    static const std::vector<ElementSpec> v = [] {
        std::vector<std::string> countdownStyles = {"text"};
        for (auto& k : art::counterStyleKeys()) countdownStyles.push_back(k);
        std::vector<ElementSpec> e;
        e.push_back({"heading", "Heading", 600, 64, "Big title text",
                     J::object({{"text", "Welcome to my Homepage!"}, {"font", ""}, {"size", 36}, {"color", ""},
                                {"bold", true}, {"italic", false}, {"align", "center"}, {"effect", "shadow"}}),
                     cat({{F("text", "text", "Text")}, TEXT_STYLE,
                          {C("align", "Align", ALIGNS), C("effect", "Effect", HEADING_EFFECTS)}})});
        e.push_back({"text", "Text", 420, 120, "Paragraph of text",
                     J::object({{"text",
                                 "Hi! Thanks for stopping by my little corner of the World Wide Web. Have a look around "
                                 "and come back soon!"},
                                {"font", ""}, {"size", 16}, {"color", ""}, {"bold", false}, {"italic", false},
                                {"align", "left"}, {"bg", ""}, {"rich", J::array()}}),
                     cat({{F("text", "multiline", "Text")}, TEXT_STYLE,
                          {C("align", "Align", ALIGNS), O("bg", "color", "Background", "none")}})});
        e.push_back({"image", "Picture", 200, 150, "Your own image file (double-click to choose)",
                     J::object({{"src", ""}, {"alt", ""}, {"link", ""}, {"border", 0}, {"crop", J::array({0, 0, 1, 1})},
                                {"rotate", 0}, {"flip_h", false}, {"flip_v", false}, {"filter", "none"},
                                {"frame", "none"}, {"frame_size", 10}, {"frame_color", "#c0c0c0"}}),
                     {F("src", "image", "Image file"), F("edit", "picedit", "Edit"), F("filter", "filter", "Filter"),
                      F("frame", "frame", "Frame"), R("frame_size", "int", "Frame size", 2, 60),
                      F("frame_color", "color", "Frame colour"), F("alt", "text", "Alt text"),
                      F("link", "link", "Links to"), R("border", "int", "Link border", 0, 20)}});
        e.push_back({"clipart", "Clip Art", 64, 64, "Animated GIF clip art", J::object({{"art", "star"}, {"link", ""}}),
                     {F("art", "clipart", "Clip art"), F("link", "link", "Links to")}});
        e.push_back({"link", "Link / Button", 180, 36, "Clickable link to a page or website",
                     J::object({{"text", "Click here!"}, {"target", ""}, {"style", "button"}, {"font", ""}, {"size", 16},
                                {"color", ""}, {"bold", true}, {"italic", false}}),
                     cat({{F("text", "text", "Text"), F("target", "link", "Links to"), C("style", "Style", LINK_STYLES)},
                          TEXT_STYLE})});
        e.push_back({"marquee", "Marquee", 600, 32, "Scrolling text",
                     J::object({{"text", "*** Welcome to my totally awesome web site!!! ***"}, {"direction", "left"},
                                {"speed", 6}, {"font", ""}, {"size", 20}, {"color", ""}, {"bold", true},
                                {"italic", false}, {"bg", ""}}),
                     cat({{F("text", "text", "Text"), C("direction", "Direction", MARQUEE_DIRS),
                           R("speed", "int", "Speed", 1, 20)},
                          TEXT_STYLE,
                          {O("bg", "color", "Background", "none")}})});
        e.push_back({"blink", "Blink", 160, 44, "Blinking text",
                     J::object({{"text", "NEW!"}, {"font", "Impact"}, {"size", 28}, {"color", "#ff0000"}, {"bold", true},
                                {"italic", false}, {"align", "center"}}),
                     cat({{F("text", "text", "Text")}, TEXT_STYLE, {C("align", "Align", ALIGNS)}})});
        e.push_back({"hr", "Divider", 600, 12, "Horizontal rule / divider line",
                     J::object({{"style", "rainbow"}, {"color", "#ff00ff"}}),
                     {C("style", "Style", art::hrStyles()), F("color", "color", "Colour")}});
        e.push_back({"construction", "Construction", 420, 56, "Animated UNDER CONSTRUCTION banner",
                     J::object({{"text", "UNDER CONSTRUCTION"}}), {F("text", "text", "Text")}});
        e.push_back({"counter", "Hit Counter", 330, 36,
                     "Visitor counter. 'live' counts real visits to your published page using the free Abacus counter "
                     "service (visitors need to be online). 'fixed number' just shows the number.",
                     J::object({{"label", "You are visitor #"}, {"mode", "live"}, {"number", 0}, {"count_once", false},
                                {"digits", 6}, {"style", "green"}, {"font", ""}, {"size", 14}, {"color", ""},
                                {"bold", true}, {"italic", false}}),
                     cat({{F("label", "text", "Label"), C("mode", "Counts", COUNTER_MODES),
                           R("number", "int", "Start at", 0, 99999999), F("count_once", "bool", "Each visitor once"),
                           R("digits", "int", "Digits", 1, 10), C("style", "Style", art::counterStyleKeys())},
                          TEXT_STYLE})});
        e.push_back({"navbar", "Nav Bar", 600, 40, "Links to all your pages, made automatically",
                     J::object({{"orientation", "horizontal"}, {"style", "3D button"}, {"font", ""}, {"size", 14},
                                {"color", ""}, {"bold", true}, {"italic", false}}),
                     cat({{C("orientation", "Layout", {"horizontal", "vertical"}), C("style", "Style", LINK_STYLES)},
                          TEXT_STYLE})});
        e.push_back({"badge", "88x31 Badge", 88, 31, "Tiny retro web button",
                     J::object({{"preset", "webmaker"}, {"link", ""}}),
                     {F("preset", "badge", "Badge"), F("link", "link", "Links to")}});
        e.push_back({"email", "E-mail Me", 200, 48, "Animated mail link",
                     J::object({{"address", "me@example.com"}, {"text", "E-mail me!"}, {"font", ""}, {"size", 16},
                                {"color", ""}, {"bold", true}, {"italic", false}}),
                     cat({{F("address", "text", "E-mail address"), F("text", "text", "Text")}, TEXT_STYLE})});
        e.push_back({"music", "Music", 300, 40, "Background music player (MIDI/MP3/OGG)",
                     J::object({{"src", ""}, {"autoplay", true}, {"loop", true}}),
                     {F("src", "audio", "Music file"), F("autoplay", "bool", "Auto-play"), F("loop", "bool", "Loop")}});
        e.push_back({"box", "Box / Panel", 300, 200, "Coloured panel to put things on",
                     J::object({{"bg", "#c0c0c0"}, {"border", "outset"}, {"border_width", 4}, {"border_color", "#c0c0c0"},
                                {"text", ""}, {"font", ""}, {"size", 14}, {"color", "#000000"}, {"bold", false},
                                {"italic", false}, {"rich", J::array()}}),
                     cat({{O("bg", "color", "Background", "none"), C("border", "Border", BOX_BORDERS),
                           R("border_width", "int", "Border width", 0, 30), F("border_color", "color", "Border colour"),
                           F("text", "multiline", "Text")},
                          TEXT_STYLE})});
        e.push_back({"wordart", "WordArt", 520, 120, "Big bendy headline text with fancy colours",
                     J::object({{"text", "My Awesome Page!"}, {"shape", "arch"}, {"fill", "rainbow"},
                                {"wa_font", "Chunky"}, {"color1", "#ff00ff"}, {"color2", "#00ffff"}, {"outline", 2},
                                {"outline_color", "#000000"}, {"depth", "3D"}, {"link", ""}}),
                     {F("text", "text", "Text"), F("shape", "wa_shape", "Shape"), F("fill", "wa_fill", "Colours"),
                      F("color1", "color", "Top colour"), F("color2", "color", "Bottom colour"),
                      C("wa_font", "Letters", {"Chunky", "Bold", "Plain", "Typewriter"}),
                      R("outline", "int", "Outline", 0, 8), F("outline_color", "color", "Outline colour"),
                      C("depth", "Depth", {"3D", "shadow", "none"}), F("link", "link", "Links to")}});
        e.push_back({"window", "Window", 360, 220, "A Windows 95-style window to put text in",
                     J::object({{"title", "My Window"}, {"text", WINDOW_DEFAULT_TEXT}, {"rich", J::array()},
                                {"body_bg", "#ffffff"}, {"title_color", "#000080"}, {"buttons", true}, {"draggable", true},
                                {"font", ""}, {"size", 14}, {"color", "#000000"}, {"bold", false}, {"italic", false}}),
                     cat({{F("title", "text", "Title"), F("text", "multiline", "Text"),
                           F("body_bg", "color", "Inside colour"), F("title_color", "color", "Title bar"),
                           F("buttons", "bool", "_ □ X buttons"), F("draggable", "bool", "Drag & close on web")},
                          TEXT_STYLE})});
        e.push_back({"table", "Table", 440, 150, "Rows and columns, like a mini spreadsheet",
                     J::object({{"cells", J::array({J::array({"#", "Favourite thing", "Why"}),
                                                    J::array({"1", "Dial-up modems", "That sound!"}),
                                                    J::array({"2", "Floppy disks", "1.44 MB of pure power"}),
                                                    J::array({"3", "GeoCities", "Free web pages!"})})},
                                {"header", true}, {"border", "3D"}, {"border_width", 3}, {"border_color", "#c0c0c0"},
                                {"bg", "#ffffff"}, {"header_bg", "#000080"}, {"header_color", "#ffffff"},
                                {"stripe", "#e0e8ff"}, {"align", "left"}, {"font", ""}, {"size", 14},
                                {"color", "#000000"}, {"bold", false}, {"italic", false}}),
                     cat({{F("cells", "cells", "Cells"), F("header", "bool", "Header row"),
                           C("border", "Border", TABLE_BORDERS), R("border_width", "int", "Border width", 1, 12),
                           F("border_color", "color", "Border colour"), O("bg", "color", "Cell colour", "none"),
                           O("stripe", "color", "Every 2nd row", "none"), F("header_bg", "color", "Header colour"),
                           F("header_color", "color", "Header text"), C("align", "Align", ALIGNS)},
                          TEXT_STYLE})});
        e.push_back({"list", "List", 320, 130, "A list with animated bullets",
                     J::object({{"items", "My favourite links\nPictures of my cat\nMy MIDI collection\nSign my guestbook!"},
                                {"bullet", "star"}, {"spacing", 6}, {"font", ""}, {"size", 16}, {"color", ""},
                                {"bold", false}, {"italic", false}}),
                     cat({{F("items", "lines", "Items"), F("bullet", "bullet", "Bullet"),
                           R("spacing", "int", "Gap between", 0, 60)},
                          TEXT_STYLE})});
        e.push_back({"countdown", "Countdown", 440, 44, "Counts down the days to a date, every day by itself",
                     J::object({{"date", ""}, {"before", "Only"}, {"after", "days until Christmas!"},
                                {"done", "Merry Christmas!!!"}, {"show", "days"}, {"style", "text"}, {"font", ""},
                                {"size", 22}, {"color", ""}, {"bold", true}, {"italic", false}, {"align", "center"}}),
                     cat({{F("date", "date", "Count to"), F("before", "text", "Words before"),
                           F("after", "text", "Words after"), F("done", "text", "On the day"),
                           C("show", "Show", COUNTDOWN_SHOWS), C("style", "Number style", countdownStyles),
                           C("align", "Align", ALIGNS)},
                          TEXT_STYLE})});
        e.push_back({"gallery", "Gallery", 440, 180, "Thumbnails that open the full picture (double-click to add)",
                     J::object({{"pictures", J::array()}, {"columns", 3}, {"gap", 10}, {"frame", "3D"},
                                {"frame_color", "#c0c0c0"}, {"bg", ""}}),
                     {F("pictures", "pictures", "Pictures"), R("columns", "int", "Columns", 1, 8),
                      R("gap", "int", "Gap", 0, 40), C("frame", "Frame", GALLERY_FRAMES),
                      F("frame_color", "color", "Frame colour"), O("bg", "color", "Background", "none")}});
        e.push_back({"bloglist", "Blog Posts", 440, 200,
                     "Lists your blog posts, newest first. It updates by itself whenever you add a post",
                     J::object({{"blog", ""}, {"count", "all"}, {"show_date", true}, {"date_style", DATE_STYLES[0]},
                                {"excerpt", true}, {"bullet", "arrow"}, {"spacing", 12}, {"font", ""}, {"size", 18},
                                {"color", ""}, {"bold", true}, {"italic", false}}),
                     cat({{F("blog", "blogpick", "Blog"), C("count", "Show", POST_COUNTS),
                           F("show_date", "bool", "Show dates"), C("date_style", "Date style", DATE_STYLES),
                           F("excerpt", "bool", "First words"), F("bullet", "bullet", "Bullet"),
                           R("spacing", "int", "Gap between", 0, 60)},
                          TEXT_STYLE})});
        e.push_back({"webring", "Webring", 420, 84, "Webring navigation widget",
                     J::object({{"name", "Cool Cats"}, {"prev", "http://"}, {"next", "http://"}, {"home", "http://"},
                                {"bg", "#000080"}, {"color", "#ffffff"}}),
                     {F("name", "text", "Webring name"), F("prev", "text", "Previous URL"), F("next", "text", "Next URL"),
                      F("home", "text", "Ring home URL"), F("bg", "color", "Background"),
                      F("color", "color", "Text colour")}});
        return e;
    }();
    return v;
}

const ElementSpec* spec(const std::string& type) {
    for (auto& s : elementSpecs())
        if (s.type == type) return &s;
    return nullptr;
}

const std::vector<std::string> TOOLBOX_ORDER = {"heading", "wordart", "text",    "list",     "image",    "gallery",
                                                "clipart", "link",    "marquee", "blink",    "hr",       "construction",
                                                "counter", "countdown", "navbar", "badge",   "email",    "music",
                                                "box",     "window",  "table",   "bloglist", "webring"};

const std::vector<Theme>& themes() {
    static const std::vector<Theme> v = [] {
        auto t = [](const char* pat, const char* bg, const char* text, const char* link, const char* vlink,
                    const char* heading, const char* font) {
            return J::object({{"bg_pattern", pat}, {"bg_color", bg}, {"text_color", text}, {"link_color", link},
                              {"vlink_color", vlink}, {"heading_color", heading}, {"font", font}});
        };
        std::vector<Theme> v;
        v.push_back({"Outer Space", t("stars", "#000000", "#ffffff", "#00ffff", "#ff66ff", "#ffff00", "Arial")});
        v.push_back({"Cosmic Nebula", t("nebula", "#100020", "#e0e0ff", "#66ffcc", "#ff99ff", "#ff66ff", "Verdana")});
        v.push_back({"Cloud Nine", t("clouds", "#66aaff", "#000080", "#ff0000", "#800080", "#ffffff", "Comic Sans MS")});
        v.push_back({"Sweetheart", t("hearts", "#ffd2e8", "#800040", "#cc0066", "#660066", "#ff0080", "Comic Sans MS")});
        v.push_back(
            {"Purple Party", t("checker", "#ff99ff", "#000000", "#0000ff", "#660099", "#ffff00", "Comic Sans MS")});
        v.push_back({"L33t Hacker", t("matrix", "#000000", "#00ff00", "#00ff00", "#00aa00", "#00ff00", "Courier New")});
        v.push_back({"Neon Grid", t("synthgrid", "#180030", "#ff99ff", "#00ffff", "#ff66ff", "#00ffff", "Trebuchet MS")});
        v.push_back({"Stone Temple", t("stone", "#808080", "#ffffcc", "#ffcc00", "#ff9966", "#ffffff", "Georgia")});
        v.push_back({"Under the Sea", t("water", "#003080", "#ffffff", "#ffff00", "#ffcc99", "#66ffff", "Verdana")});
        v.push_back({"Inferno", t("lava", "#400000", "#ffff66", "#ffffff", "#ffcc00", "#ffcc00", "Impact")});
        v.push_back(
            {"Homework Helper", t("notebook", "#fffffa", "#000000", "#0000ee", "#551a8b", "#cc0000", "Comic Sans MS")});
        v.push_back({"Sunset Strip", t("sunset", "#200040", "#ffffff", "#ffff00", "#ffcc66", "#ffff99", "Arial Black")});
        v.push_back(
            {"Rainbow Dreams", t("rainbow", "#ffffcc", "#330066", "#0000ff", "#990099", "#ff00cc", "Comic Sans MS")});
        v.push_back({"Flower Power", t("flowers", "#b4f08c", "#003300", "#cc0066", "#663399", "#ff3399", "Comic Sans MS")});
        v.push_back({"Groovy Tie-Dye", t("tiedye", "#ff00ff", "#000000", "#0000ff", "#660066", "#ffffff", "Impact")});
        Json xmas = t("xmas", "#004620", "#ffffff", "#ffd700", "#ffb0b0", "#ff3030", "Georgia");
        xmas.set("effect", "falling snow");
        v.push_back({"Merry Christmas", xmas});
        v.push_back(
            {"Spooky Halloween", t("halloween", "#2d0c46", "#ffb347", "#7cff4f", "#c77dff", "#ff7518", "Trebuchet MS")});
        v.push_back(
            {"Classic Grey", t("none", "#c0c0c0", "#000000", "#0000ee", "#551a8b", "#000080", "Times New Roman")});
        return v;
    }();
    return v;
}

const Theme* theme(const std::string& name) {
    for (auto& t : themes())
        if (t.name == name) return &t;
    return nullptr;
}

const Schema GEOMETRY_SCHEMA = {R("x", "int", "X", -2000, 5000), R("y", "int", "Y", -2000, 20000),
                                R("w", "int", "Width", 4, 5000), R("h", "int", "Height", 4, 20000)};

const std::vector<Choice3> BG_MODES = {
    {"tile", "Tile", "background-repeat:repeat;"},
    {"stretch", "Stretch", "background-repeat:no-repeat;background-size:100% 100%;"},
    {"fill", "Fill", "background-repeat:no-repeat;background-size:cover;background-position:center center;"},
    {"fit", "Fit", "background-repeat:no-repeat;background-size:contain;background-position:center center;"},
    {"center", "Center", "background-repeat:no-repeat;background-position:center center;"},
    {"tile-x", "Tile across", "background-repeat:repeat-x;background-position:left top;"},
    {"tile-y", "Tile down", "background-repeat:repeat-y;background-position:left top;"},
};
const std::map<std::string, std::string> BG_MODE_HINTS = {
    {"tile", "Repeat the picture to cover the page (classic 90s wallpaper)"},
    {"stretch", "Stretch one copy over the whole page (may squash the picture)"},
    {"fill", "Cover the whole page, keeping the picture's shape (edges may be cut off)"},
    {"fit", "Show the whole picture as big as it fits; the background colour fills the rest"},
    {"center", "One copy in the middle of the page"},
    {"tile-x", "Repeat in a row along the top of the page"},
    {"tile-y", "Repeat in a column down the left side (great for sidebar strips)"},
};
const std::vector<Choice3> PAGE_LAYOUTS = {
    {"none", "None", "One big page"},
    {"left", "Left side", "A sidebar down the left, for your menu"},
    {"right", "Right side", "A sidebar down the right"},
    {"top", "Banner", "A band across the top, for your title"},
    {"top-left", "Both", "A banner across the top and a sidebar down the left"},
};
const std::vector<Choice3> FRAME_MODES = {
    {"off", "No frames", "Every page stands on its own"},
    {"left", "Menu left", "A Menu frame down the left of every page"},
    {"top", "Menu top", "A Menu frame across the top of every page"},
};

const Schema PAGE_SCHEMA = {
    F("title", "text", "Page title"),
    C("width", "Page width", {"640", "800", "1024"}),
    R("height", "pageheight", "Page length", 200, 20000),
    F("theme", "theme", "Theme"),
    F("bg_pattern", "background", "Background"),
    F("bg_image", "image", "Own picture"),
    F("bg_mode", "bgmode", "Layout"),
    F("bg_fixed", "bool", "Fixed background"),
    F("bg_color", "color", "Back colour"),
    F("text_color", "color", "Text colour"),
    F("heading_color", "color", "Heading colour"),
    F("link_color", "color", "Link colour"),
    F("vlink_color", "color", "Visited link"),
    F("font", "font", "Font"),
    C("effect", "Mouse effect", PAGE_EFFECTS),
    F("layout", "pagelayout", "Page layout"),
    R("side_size", "int", "Sidebar width", 40, 500),
    R("top_size", "int", "Banner height", 30, 500),
    F("side_color", "color", "Sidebar colour"),
    F("side_pattern", "sidepattern", "Sidebar pattern"),
    C("side_edge", "Sidebar edge", SIDE_EDGES),
    F("frames", "frames", "Site frames"),
};

static Schema without(const Schema& s, std::set<std::string> drop) {
    Schema out;
    for (auto& f : s)
        if (!drop.count(f.key)) out.push_back(f);
    return out;
}

const Schema POST_SCHEMA = cat({{F("title", "text", "Post title"), F("date", "postdate", "Post date"),
                                 F("blog", "blogpick", "In blog")},
                                without(PAGE_SCHEMA, {"title"})});
const Schema BLOG_SCHEMA =
    cat({{F("title", "text", "Blog title"), F("posts", "blogposts", "Posts")}, without(PAGE_SCHEMA, {"title"})});
const Schema MENU_PAGE_SCHEMA =
    cat({{F("title", "text", "Page title"), F("frames", "frames", "Site frames"), F("menu_size", "menusize", "Menu size")},
         without(PAGE_SCHEMA,
                 {"title", "width", "frames", "layout", "side_size", "top_size", "side_color", "side_pattern", "side_edge"})});

int galleryFrameWidth(const std::string& frame) {
    if (frame == "3D" || frame == "sunken") return 3;
    if (frame == "solid") return 2;
    return 0;
}

int edgeWidth(const std::string& edge) {
    if (edge == "ridge") return 4;
    if (edge == "raised" || edge == "sunken") return 3;
    if (edge == "solid") return 2;
    return 0;
}

// ------------------------------------------------------------------ Python-isms
std::string gs(const Json& obj, const std::string& key, const std::string& def) {
    if (!obj.has(key)) return def;
    Json v = obj.get(key);
    if (v.isString()) return v.asString();
    if (v.isNull()) return def;
    return v.toStr();
}

static bool isSpaceAt(const char* p, const char** next) {
    gunichar c = g_utf8_get_char(p);
    *next = g_utf8_next_char(p);
    return g_unichar_isspace(c) || c == 0x1c || c == 0x1d || c == 0x1e || c == 0x1f || c == 0x85;
}

std::vector<std::string> pySplit(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    const char* p = s.c_str();
    const char* end = p + s.size();
    while (p < end) {
        const char* n;
        if (isSpaceAt(p, &n)) {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur.append(p, n - p);
        }
        p = n;
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

std::string pyStrip(const std::string& s) {
    const char* p = s.c_str();
    const char* end = p + s.size();
    const char* a = p;
    const char* n;
    while (a < end && isSpaceAt(a, &n)) a = n;
    const char* b = a;
    const char* lastEnd = a;
    while (b < end) {
        bool sp = isSpaceAt(b, &n);
        if (!sp) lastEnd = n;
        b = n;
    }
    return std::string(a, lastEnd - a);
}

std::string pyLower(const std::string& s) {
    gchar* low = g_utf8_strdown(s.c_str(), (gssize)s.size());
    std::string out = low ? low : s;
    g_free(low);
    return out;
}

// ------------------------------------------------------------------ elements
Json richRuns(const Json& el) {
    Json rich = el.get("rich");
    std::string text = gs(el, "text", "");
    if (rich.truthy() && rich.isArray()) {
        std::string joined;
        bool ok = true;
        for (auto& r : rich.arr()) {
            if (!r.isArray() || r.size() < 1 || !r.at(0).isString()) {
                ok = false;
                break;
            }
            joined += r.at(0).asString();
        }
        if (ok && joined == text) return rich;
    }
    return Json::array({Json::array({text, Json::object()})});
}

static std::string uuidHex() {
    gchar* u = g_uuid_string_random();
    std::string out;
    for (const char* p = u; *p; p++)
        if (*p != '-') out += *p;
    g_free(u);
    return out;
}

std::string uid() { return uuidHex().substr(0, 10); }

Json renew(Json el) {
    el.set("id", uid());
    if (el.get("type").isString() && el.get("type").asString() == "counter")
        el.set("counter_key", "wm-" + uuidHex().substr(0, 24));
    return el;
}

Json newElement(const std::string& kind, int x, int y) {
    const ElementSpec* s = spec(kind);
    Json el = Json::object({{"id", uid()}, {"type", kind}, {"x", x}, {"y", y}, {"w", s ? s->w : 100}, {"h", s ? s->h : 100}});
    if (s) {
        Json props = s->props.deepcopy();
        for (auto& kv : props.items()) el.set(kv.first, kv.second);
    }
    if (kind == "clipart") {
        const art::ClipInfo* ci = art::clipInfo(gs(el, "art"));
        if (ci) {
            el.set("w", ci->w);
            el.set("h", ci->h);
        }
    }
    if (kind == "countdown") el.set("date", nextChristmas());
    return renew(el);
}

GalleryLayout galleryLayout(const Json& el) {
    int cols = std::max(1, (int)el.i("columns", 3));
    int gap = std::max(0, (int)el.i("gap", 10));
    GalleryLayout g;
    int w = (int)el.i("w", 0);
    // Python's // floors
    int avail = w - gap * (cols + 1);
    int q = avail >= 0 ? avail / cols : -((-avail + cols - 1) / cols);
    g.cw = std::max(12, q);
    g.ch = std::max(9, g.cw * 3 / 4);
    Json pics = el.get("pictures");
    int n = pics.isArray() ? (int)pics.size() : 0;
    for (int i = 0; i < n; i++) g.pos.push_back({gap + (i % cols) * (g.cw + gap), gap + (i / cols) * (g.ch + gap)});
    int rows = std::max(1, (n + cols - 1) / cols);
    g.total = gap + rows * (g.ch + gap);
    return g;
}

std::vector<std::vector<std::string>> tableRows(const Json& el) {
    Json cells = el.get("cells");
    std::vector<std::vector<std::string>> rows;
    if (!cells.truthy() || !cells.isArray()) {
        rows.push_back({""});
        return rows;
    }
    size_t cols = 1;
    for (auto& r : cells.arr()) cols = std::max(cols, r.isArray() ? r.size() : (size_t)0);
    for (auto& r : cells.arr()) {
        std::vector<std::string> row;
        if (r.isArray())
            for (auto& c : r.arr()) row.push_back(c.isString() ? c.asString() : c.toStr());
        while (row.size() < cols) row.push_back("");
        rows.push_back(row);
    }
    return rows;
}

std::vector<std::string> listItems(const Json& el) {
    std::string items = el.get("items").truthy() ? gs(el, "items") : "";
    std::vector<std::string> out;
    size_t a = 0;
    while (a <= items.size()) {
        size_t b = items.find('\n', a);
        if (b == std::string::npos) b = items.size();
        std::string line = items.substr(a, b - a);
        if (!pyStrip(line).empty()) out.push_back(line);
        a = b + 1;
    }
    return out;
}

// ------------------------------------------------------------------ dates
static long daysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    long yoe = y - era * 400;
    long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe;
}

long Date::ordinal() const { return daysFromCivil(y, m, d); }

std::string Date::iso() const {
    char b[40];
    snprintf(b, sizeof b, "%04d-%02d-%02d", y, m, d);
    return b;
}

Date today() {
    // The tests pin the date (countdowns write the number of days into the page)
    if (const char* fixed = g_getenv("WM98_TODAY"))
        if (auto d = parseIsoDate(fixed)) return *d;
    GDateTime* now = g_date_time_new_now_local();
    Date d{g_date_time_get_year(now), g_date_time_get_month(now), g_date_time_get_day_of_month(now)};
    g_date_time_unref(now);
    return d;
}

static int daysInMonth(int y, int m) {
    static const int dm[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return dm[m - 1];
}

std::optional<Date> parseIsoDate(const std::string& t) {
    auto digits = [&](size_t a, size_t n, int& out) {
        if (a + n > t.size()) return false;
        out = 0;
        for (size_t i = a; i < a + n; i++) {
            if (t[i] < '0' || t[i] > '9') return false;
            out = out * 10 + (t[i] - '0');
        }
        return true;
    };
    Date d;
    if (t.size() == 10 && t[4] == '-' && t[7] == '-') {
        if (!digits(0, 4, d.y) || !digits(5, 2, d.m) || !digits(8, 2, d.d)) return std::nullopt;
    } else if (t.size() == 8) {
        if (!digits(0, 4, d.y) || !digits(4, 2, d.m) || !digits(6, 2, d.d)) return std::nullopt;
    } else {
        return std::nullopt;
    }
    if (d.y < 1 || d.m < 1 || d.m > 12 || d.d < 1 || d.d > daysInMonth(d.y, d.m)) return std::nullopt;
    return d;
}

std::string nextChristmas(std::optional<Date> from) {
    Date t = from ? *from : today();
    Date x{t.y, 12, 25};
    if (x.ordinal() >= t.ordinal()) return x.iso();
    return Date{t.y + 1, 12, 25}.iso();
}

std::optional<long> daysUntil(const std::string& dateText, std::optional<Date> from) {
    auto d = parseIsoDate(pyStrip(dateText));
    if (!d) return std::nullopt;
    Date t = from ? *from : today();
    return d->ordinal() - t.ordinal();
}

CountdownWords countdownWords(const Json& el, std::optional<long> n) {
    if (!n) return {"", "?", "(pick a date)"};
    if (*n <= 0) return {"", "", gs(el, "done", "")};
    std::string after = gs(el, "after", "");
    if (*n == 1 && after.rfind("days", 0) == 0) after = "day" + after.substr(4);
    return {gs(el, "before", ""), std::to_string(*n), after};
}

std::string countdownAfterTime(const Json& el) {
    // re.sub(r"^days?\b\s*", "", after)
    std::string after = gs(el, "after", "");
    size_t i = 0;
    if (after.rfind("day", 0) == 0) {
        i = 3;
        if (i < after.size() && after[i] == 's') i++;
        // \b: the next character must not be a word character
        bool boundary = true;
        if (i < after.size()) {
            gunichar c = g_utf8_get_char(after.c_str() + i);
            if (g_unichar_isalnum(c) || c == '_') boundary = false;
        }
        if (!boundary && after[3] == 's') {
            // "days" didn't fit; maybe "day" alone ends at a boundary? ("dayss" -> no)
            i = 3;
            gunichar c = g_utf8_get_char(after.c_str() + 3);
            boundary = !(g_unichar_isalnum(c) || c == '_');
        }
        if (!boundary) return after;
        const char* p = after.c_str() + i;
        const char* end = after.c_str() + after.size();
        while (p < end) {
            const char* n;
            if (!isSpaceAt(p, &n)) break;
            p = n;
        }
        return std::string(p, end - p);
    }
    return after;
}

// ------------------------------------------------------------------ pages and projects
Json newPage(const std::string& title, const std::string& themeName) {
    Json page = Json::object({{"id", uid()},
                              {"title", title},
                              {"theme", themeName},
                              {"bg_image", ""},
                              {"bg_mode", "tile"},
                              {"bg_fixed", false},
                              {"effect", "none"},
                              {"width", "800"},
                              {"height", 900},
                              {"layout", "none"},
                              {"side_size", 180},
                              {"top_size", 110},
                              {"side_color", "#000080"},
                              {"side_pattern", "none"},
                              {"side_edge", "ridge"},
                              {"elements", Json::array()}});
    const Theme* t = theme(themeName);
    if (t)
        for (auto& kv : t->values.items()) page.set(kv.first, kv.second);
    return page;
}

void applyTheme(Json page, const std::string& name) {
    const Theme* t = theme(name);
    if (!t) return;
    const Theme* old = page.get("theme").isString() ? theme(page.get("theme").asString()) : nullptr;
    if (old && old->values.get("effect").truthy() && page.get("effect") == old->values.get("effect") &&
        !t->values.has("effect"))
        page.set("effect", "none");
    page.set("theme", name);
    for (auto& kv : t->values.items()) page.set(kv.first, kv.second);
    page.set("bg_image", "");
    page.set("bg_mode", "tile");
}

Json newProject(bool sample) {
    Json home = newPage("Home");
    Json proj = Json::object(
        {{"format", "webmaker98"}, {"version", 1}, {"frames", "off"}, {"frame_border", true}, {"pages", Json::array({home})}});
    if (!sample) return proj;
    home.set("effect", "sparkle trail");
    auto add = [&](const std::string& kind, int x, int y, std::initializer_list<std::pair<std::string, Json>> kw) {
        Json el = newElement(kind, x, y);
        for (auto& kv : kw) el.set(kv.first, kv.second);
        home.get("elements").push(el);
        return el;
    };
    add("heading", 100, 24, {{"text", "~*~ Welcome to My Homepage ~*~"}, {"effect", "rainbow"}});
    add("marquee", 100, 96, {});
    add("clipart", 40, 24, {{"art", "globe"}, {"w", 64}, {"h", 64}});
    add("clipart", 696, 24, {{"art", "globe"}, {"w", 64}, {"h", 64}});
    add("construction", 190, 150, {});
    add("text", 60, 230,
        {{"w", 460},
         {"h", 150},
         {"text",
          "Hello and welcome, fellow netizen! This page was made with WebMaker 98 -- no HTML coding needed. Drag things "
          "from the Toolbox on the left onto the page, click them to change their settings on the right, then press "
          "Export to make your web site!"}});
    add("clipart", 560, 236, {{"art", "computer"}, {"w", 128}, {"h", 128}});
    add("blink", 560, 380, {{"text", "NEW!"}, {"w", 128}});
    add("hr", 100, 440, {});
    add("navbar", 100, 470, {});
    add("counter", 235, 540, {});
    add("email", 300, 600, {});
    Date t = today();
    add("text", 200, 680,
        {{"w", 400},
         {"h", 30},
         {"size", 12},
         {"align", "center"},
         {"text", "Last updated: " + MONTHS[t.m - 1] + " " + std::to_string(t.d) + ", " + std::to_string(t.y)}});
    const char* presets[4] = {"webmaker", "800x600", "y2k", "linux"};
    for (int i = 0; i < 4; i++) add("badge", 212 + i * 96, 720, {{"preset", presets[i]}});
    home.set("height", 800);
    return proj;
}

Json ensureDefaults(Json proj) {
    proj.setdefault("frames", "off");
    proj.setdefault("frame_border", true);
    std::set<std::string> blogIds;
    Json pages = proj.get("pages", Json::array());
    for (auto& p : pages.arr())
        if (gs(p, "role") == "blog") blogIds.insert(gs(p, "id"));
    for (auto& page : pages.arr()) {
        if (!page.isObject()) continue;
        if (page.get("blog").truthy() && !blogIds.count(gs(page, "blog"))) page.erase("blog");
        std::string th = page.get("theme").isString() && theme(page.get("theme").asString()) ? page.get("theme").asString()
                                                                                             : "Outer Space";
        Json base = newPage(page.has("title") ? gs(page, "title") : "Page", th);
        for (auto& kv : base.items()) page.setdefault(kv.first, kv.second);
        Json width = page.get("width");
        page.set("width", width.isString() ? width.asString() : width.toStr());
        Json kept = Json::array();
        Json els = page.get("elements");
        if (els.isArray())
            for (auto& el : els.arr())
                if (el.isObject() && el.get("type").isString() && spec(el.get("type").asString())) kept.push(el);
        page.set("elements", kept);
        for (auto& el : kept.arr()) {
            const ElementSpec* s = spec(el.get("type").asString());
            for (auto& kv : s->props.items()) el.setdefault(kv.first, kv.second.deepcopy());
            el.setdefault("id", uid());
            if (el.get("type").asString() == "counter" && !el.get("counter_key").truthy())
                el.set("counter_key", "wm-" + uuidHex().substr(0, 24));
        }
    }
    return proj;
}

std::string slug(const std::string& text) {
    std::string low = pyLower(text), s;
    bool dash = false;
    for (unsigned char c : low) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            if (dash && !s.empty()) s += '-';
            dash = false;
            s += (char)c;
        } else {
            dash = true;
        }
    }
    // a leading run became a leading "-", which strip("-") removes; the trailing run is dropped above
    return s.empty() ? "page" : s;
}

std::vector<Box> layoutBoxes(const Json& page) {
    int W = (int)page.i("width"), H = (int)page.i("height");
    std::string lay = gs(page, "layout", "none");
    int s = std::max(10, std::min(W - 10, (int)page.i("side_size", 180)));
    int t = std::max(10, std::min(H - 10, (int)page.i("top_size", 110)));
    std::vector<Box> boxes;
    if (lay == "top" || lay == "top-left") boxes.push_back({"top", 0, 0, W, t});
    if (lay == "left")
        boxes.push_back({"side", 0, 0, s, H});
    else if (lay == "top-left")
        boxes.push_back({"side", 0, t, s, H});
    else if (lay == "right")
        boxes.push_back({"side", W - s, 0, W, H});
    return boxes;
}

Json menuPage(const Json& proj) {
    for (auto& p : proj.get("pages").arr())
        if (gs(p, "role") == "menu") return p;
    return Json();
}

bool framesOn(const Json& proj) { return gs(proj, "frames", "off") != "off" && !menuPage(proj).isNull(); }

std::vector<Json> contentPages(const Json& proj) {
    std::vector<Json> out;
    for (auto& p : proj.get("pages").arr())
        if (gs(p, "role") != "menu" && !p.get("blog").truthy()) out.push_back(p);
    return out;
}

std::vector<Json> blogs(const Json& proj) {
    std::vector<Json> out;
    for (auto& p : proj.get("pages").arr())
        if (gs(p, "role") == "blog") out.push_back(p);
    return out;
}

Json findPage(const Json& proj, const std::string& id) {
    for (auto& p : proj.get("pages").arr())
        if (gs(p, "id") == id) return p;
    return Json();
}

Json blogOf(const Json& proj, const Json& page) {
    if (gs(page, "role") == "blog") return page;
    if (page.get("blog").truthy()) return findPage(proj, gs(page, "blog"));
    return Json();
}

std::optional<Date> postDate(const Json& page) {
    Json d = page.get("date", Json(""));
    return parseIsoDate(pyStrip(d.isString() ? d.asString() : d.toStr()));
}

std::vector<Json> posts(const Json& proj, const Json& blog) {
    std::string bid = gs(blog, "id");
    std::vector<std::pair<long, Json>> mine;
    const auto& pages = proj.get("pages").arr();
    for (size_t i = 0; i < pages.size(); i++)
        if (pages[i].get("blog").isString() && pages[i].get("blog").asString() == bid) mine.push_back({(long)i, pages[i]});
    std::stable_sort(mine.begin(), mine.end(), [](const auto& a, const auto& b) {
        auto da = postDate(a.second), db = postDate(b.second);
        long oa = da ? da->ordinal() : Date{1, 1, 1}.ordinal(), ob = db ? db->ordinal() : Date{1, 1, 1}.ordinal();
        if (oa != ob) return oa > ob;
        return a.first > b.first;
    });
    std::vector<Json> out;
    for (auto& m : mine) out.push_back(m.second);
    return out;
}

std::string formatDate(std::optional<Date> d, const std::string& style) {
    if (!d) return "(no date)";
    size_t i = 0;
    for (size_t k = 0; k < DATE_STYLES.size(); k++)
        if (DATE_STYLES[k] == (style.empty() ? DATE_STYLES[0] : style)) i = k;
    const std::string& m = MONTHS[d->m - 1];
    char b[64];
    switch (i) {
        case 0: snprintf(b, sizeof b, "%s %d, %d", m.c_str(), d->d, d->y); break;
        case 1: snprintf(b, sizeof b, "%d %s %d", d->d, m.c_str(), d->y); break;
        case 2: snprintf(b, sizeof b, "%s %d, %d", m.substr(0, 3).c_str(), d->d, d->y); break;
        case 3: return d->iso();
        case 4: snprintf(b, sizeof b, "%02d/%02d/%d", d->m, d->d, d->y); break;
        default: snprintf(b, sizeof b, "%02d/%02d/%d", d->d, d->m, d->y); break;
    }
    return b;
}

std::string postExcerpt(const Json& page, int words) {
    for (auto& el : page.get("elements").arr()) {
        std::string t = gs(el, "type");
        if ((t == "text" || t == "box" || t == "window") && !el.get("post_role").truthy() &&
            !pyStrip(gs(el, "text")).empty()) {
            auto ws = pySplit(gs(el, "text"));
            std::string out;
            for (int i = 0; i < words && i < (int)ws.size(); i++) {
                if (i) out += " ";
                out += ws[i];
            }
            if ((int)ws.size() > words) out += " ...";
            return out;
        }
    }
    return "";
}

std::optional<std::vector<BlogEntry>> blogEntries(const Json& proj, const Json& el) {
    Json blog = el.get("blog").truthy() ? findPage(proj, gs(el, "blog")) : Json();
    if (blog.isNull() || gs(blog, "role") != "blog") {
        auto all = blogs(proj);
        blog = all.empty() ? Json() : all[0];
    }
    if (blog.isNull()) return std::nullopt;
    auto ps = posts(proj, blog);
    std::string count = gs(el, "count");
    size_t n = count == "newest 3" ? 3 : count == "newest 5" ? 5 : count == "newest 10" ? 10 : 0;
    if (n && ps.size() > n) ps.resize(n);
    std::vector<BlogEntry> out;
    for (auto& p : ps) {
        BlogEntry e;
        e.page = p;
        e.title = gs(p, "title");
        if (el.b("show_date", true)) {
            Json ds = el.get("date_style");
            e.date = formatDate(postDate(p), ds.truthy() && ds.isString() ? ds.asString() : "");
        }
        if (el.b("excerpt", true)) e.excerpt = postExcerpt(p);
        out.push_back(e);
    }
    return out;
}

std::map<std::string, std::string> pageFilenames(const Json& proj) {
    bool framed = framesOn(proj);
    std::map<std::string, std::string> names;
    std::set<std::string> used = {"index.html"};
    if (framed) {
        used.insert("menu.html");
        used.insert("home.html");
    }
    auto content = contentPages(proj);
    std::string first = content.empty() ? std::string("\x01none") : gs(content[0], "id");
    for (auto& page : proj.get("pages").arr()) {
        std::string name;
        if (gs(page, "role") == "menu")
            name = framed ? "menu.html" : "";
        else if (gs(page, "id") == first)
            name = framed ? "home.html" : "index.html";
        if (name.empty()) {
            std::string base = slug(gs(page, "title"));
            Json blog = page.get("blog").truthy() ? findPage(proj, gs(page, "blog")) : Json();
            if (!blog.isNull()) base = slug(gs(blog, "title")) + "-" + base;
            if (base == "index") base = "index-page";
            name = base + ".html";
            int n = 2;
            while (used.count(name)) name = base + "-" + std::to_string(n++) + ".html";
        }
        used.insert(name);
        names[gs(page, "id")] = name;
    }
    return names;
}

}  // namespace wm::model
