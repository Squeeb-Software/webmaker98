// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
#include "site/exporter.h"

#include <glib.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>

#include "core/imageio.h"
#include "site/art.h"
#include "site/export_strings.h"
#include "site/imagefx.h"
#include "site/model.h"
#include "site/wordart.h"

namespace fs = std::filesystem;

namespace wm {

using model::gs;

static const char* const RAINBOW[8] = {"#ff0000", "#ff8000", "#ffff00", "#00ff00",
                                       "#00ffff", "#0080ff", "#8000ff", "#ff00ff"};

std::string esc(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#x27;"; break;
            default: out += c;
        }
    }
    return out;
}

std::string textHtml(const std::string& s) {
    std::string e = esc(s), out;
    for (char c : e) {
        if (c == '\n')
            out += "<br>\n";
        else
            out += c;
    }
    return out;
}

namespace {

// str() of a value, as an f-string prints it
std::string S(const Json& v) { return v.isString() ? v.asString() : v.toStr(); }
std::string escJ(const Json& v) { return esc(S(v)); }

std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    if (from.empty()) return s;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}

long long floordiv(long long a, long long b) {
    long long q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
    return q;
}

int pyRound(double v) { return (int)std::nearbyint(v); }

// `x or y` for a value that is printed
std::string orS(const Json& v, const std::string& def) { return v.truthy() ? S(v) : def; }

bool pyIsSpace(gunichar c) {
    return g_unichar_isspace(c) || c == 0x1c || c == 0x1d || c == 0x1e || c == 0x1f || c == 0x85;
}

// repr() of a tuple of already-repr'd parts
std::string tup(std::initializer_list<std::string> parts) {
    std::string out = "(";
    bool first = true;
    for (auto& p : parts) {
        if (!first) out += ", ";
        out += p;
        first = false;
    }
    if (parts.size() == 1) out += ",";
    return out + ")";
}
std::string R(const Json& v) { return pyRepr(v); }
std::string R(const std::string& s) { return pyReprStr(s); }
std::string R(const char* s) { return pyReprStr(s); }
std::string R(int v) { return std::to_string(v); }

std::string md5hex(const std::string& s) {
    gchar* h = g_compute_checksum_for_string(G_CHECKSUM_MD5, s.c_str(), (gssize)s.size());
    std::string out = h;
    g_free(h);
    return out;
}

bool isFile(const std::string& p) {
    std::error_code ec;
    return !p.empty() && fs::is_regular_file(fs::u8path(p), ec);
}

std::string baseName(const std::string& p) {
    size_t k = p.find_last_of('/');
    return k == std::string::npos ? p : p.substr(k + 1);
}

std::string justify(const std::string& align) {
    if (align == "left") return "flex-start";
    if (align == "right") return "flex-end";
    return "center";
}

void writeText(const std::string& path, const std::string& text) {
    std::ofstream f(fs::u8path(path), std::ios::binary | std::ios::trunc);
    if (!f) throw std::runtime_error("Can't write " + path);
    f << text;
    if (!f) throw std::runtime_error("Can't write " + path);
}

}  // namespace

Exporter::Exporter(const Json& project, const std::string& outdir, bool preview)
    : p_(project), out_(outdir), imgDir_(outdir + "/images"), preview_(preview) {
    files_ = model::pageFilenames(project);
}

// ------------------------------------------------------------------ assets
std::string Exporter::saveFrames(const std::string& stem, const std::vector<Image>& frames, int duration) {
    std::error_code ec;
    fs::create_directories(fs::u8path(imgDir_), ec);
    std::string name, err;
    if (frames.size() > 1) {
        name = stem + ".gif";
        std::string path = imgDir_ + "/" + name;
        if (!fs::exists(fs::u8path(path), ec)) {
            std::vector<Image> fr;
            for (auto& f : frames) fr.push_back(f.convert(Mode::RGBA));
            if (!saveGif(fr, duration, path, &err)) throw std::runtime_error(err);
        }
    } else {
        name = stem + ".png";
        std::string path = imgDir_ + "/" + name;
        if (!fs::exists(fs::u8path(path), ec))
            if (!savePng(frames.at(0), path, &err)) throw std::runtime_error(err);
    }
    return "images/" + name;
}

std::string Exporter::asset(const std::string& keyRepr, const std::vector<Image>& frames, int duration) {
    return saveFrames("wm_" + md5hex(keyRepr).substr(0, 10), frames, duration);
}

std::string Exporter::userFile(const std::string& src, const std::string& folder) {
    if (src.empty()) return "";
    auto it = copied_.find(src);
    if (it != copied_.end()) return it->second;
    if (!isFile(src)) {
        warnings_.push_back("Missing file: " + src);
        return "";
    }
    std::string d = out_ + "/" + folder;
    std::error_code ec;
    fs::create_directories(fs::u8path(d), ec);
    std::string base = replaceAll(baseName(src), " ", "_");
    // os.path.splitext: the last dot, not counting leading dots
    std::string stem = base, ext;
    size_t dot = base.find_last_of('.');
    size_t lead = base.find_first_not_of('.');
    if (dot != std::string::npos && lead != std::string::npos && dot > lead) {
        stem = base.substr(0, dot);
        ext = base.substr(dot);
    }
    std::string name = base;
    int n = 2;
    auto taken = [&](const std::string& v) {
        for (auto& kv : copied_)
            if (kv.second == v) return true;
        return false;
    };
    while (taken(folder + "/" + name)) name = stem + "_" + std::to_string(n++) + ext;
    fs::path dst = fs::u8path(d + "/" + name);
    fs::copy_file(fs::u8path(src), dst, fs::copy_options::overwrite_existing);
    // like shutil.copy2: keep the modification time
    auto t = fs::last_write_time(fs::u8path(src), ec);
    if (!ec) fs::last_write_time(dst, t, ec);
    copied_[src] = folder + "/" + name;
    return copied_[src];
}

// ------------------------------------------------------------------ helpers
std::string Exporter::href(const std::string& t) {
    std::string target = model::pyStrip(t);
    if (target.empty() || target == "http://" || target == "https://") return "";
    if (target.rfind("page:", 0) == 0) {
        auto it = files_.find(target.substr(5));
        return it == files_.end() ? "" : it->second;
    }
    return target;
}

static std::string linkOf(const Json& v) { return v.truthy() ? S(v) : ""; }

std::string Exporter::richHtml(const Json& el) {
    std::string out;
    Json runs = model::richRuns(el);
    for (auto& run : runs.arr()) {
        std::string s = textHtml(S(run.at(0)));
        Json st = run.size() > 1 ? run.at(1) : Json::object();
        if (!st.isObject()) st = Json::object();
        if (st.get("b").truthy()) s = "<b>" + s + "</b>";
        if (st.get("i").truthy()) s = "<i>" + s + "</i>";
        if (st.get("u").truthy()) s = "<u>" + s + "</u>";
        std::string h = href(linkOf(st.get("link")));
        if (!h.empty()) s = "<a href=\"" + esc(h) + "\">" + s + "</a>";
        out += s;
    }
    return out;
}

std::string Exporter::fontCss(const Json& page, const Json& el, const std::string& colorDefault) {
    std::string fam = el.get("font").truthy() ? S(el.get("font")) : gs(page, "font");
    auto st = model::FONT_STACKS.find(fam);
    std::string stack = st != model::FONT_STACKS.end() ? st->second : "'" + fam + "', sans-serif";
    std::string color = el.get("color").truthy() ? S(el.get("color"))
                        : !colorDefault.empty()  ? colorDefault
                                                 : gs(page, "text_color");
    std::string css = "font-family:" + stack + ";font-size:" + std::to_string(el.i("size", 16)) + "px;color:" + color + ";";
    css += el.get("bold").truthy() ? "font-weight:bold;" : "font-weight:normal;";
    if (el.get("italic").truthy()) css += "font-style:italic;";
    return css;
}

std::string Exporter::wrapLink(const std::string& inner, const Json& link) {
    std::string h = href(linkOf(link));
    return h.empty() ? inner : "<a href=\"" + esc(h) + "\">" + inner + "</a>";
}

std::string Exporter::linkHtml(const Json& page, const Json& el, const std::string& text, const std::string& hr,
                               const std::string& style) {
    std::string fcss = fontCss(page, el, gs(page, "link_color"));
    std::string own = "color:" + orS(el.get("color"), gs(page, "link_color")) + ";";
    if (style == "button") {
        fcss = replaceAll(fcss, own, "color:" + orS(el.get("color"), "#000000") + ";");
        return "<a class=\"wm-btn\" href=\"" + esc(hr) + "\" style=\"" + fcss + "\">" + textHtml(text) + "</a>";
    }
    if (style == "3D button") {
        fcss = replaceAll(fcss, own, "color:" + orS(el.get("color"), "#ffffff") + ";");
        return "<a class=\"wm-btn3d\" href=\"" + esc(hr) + "\" style=\"" + fcss + "\">" + textHtml(text) + "</a>";
    }
    if (style == "neon") {
        std::string col = orS(el.get("color"), gs(page, "link_color"));
        return "<a class=\"wm-neon\" href=\"" + esc(hr) + "\" style=\"" + fcss + "text-shadow:0 0 6px " + col +
               ",0 0 12px " + col + ";box-shadow:0 0 8px " + col + ";\">" + textHtml(text) + "</a>";
    }
    return "<div class=\"wm-flex\" style=\"justify-content:center\"><a class=\"wm-text\" href=\"" + esc(hr) +
           "\" style=\"" + fcss + "\">" + textHtml(text) + "</a></div>";
}

// ------------------------------------------------------------------ elements
std::string Exporter::element(const Json& page, const Json& el, bool& known) {
    known = true;
    const std::string type = gs(el, "type");
    const std::string W = S(el.get("w")), H = S(el.get("h"));
    const int w = (int)el.i("w"), h = (int)el.i("h");

    if (type == "heading") {
        std::string color = orS(el.get("color"), gs(page, "heading_color"));
        std::string css = fontCss(page, el, color) + "margin:0;width:100%;text-align:" + S(el.get("align")) +
                          ";line-height:1.1;";
        std::string eff = S(el.get("effect"));
        std::string text = escJ(el.get("text"));
        if (eff == "shadow") {
            css += "text-shadow:3px 3px 0 #000;";
        } else if (eff == "outline") {
            css += "text-shadow:-2px -2px 0 #000,2px -2px 0 #000,-2px 2px 0 #000,2px 2px 0 #000;";
        } else if (eff == "glow") {
            css += "text-shadow:0 0 6px " + color + ",0 0 14px " + color + ",0 0 22px #fff;";
        } else if (eff == "3D") {
            css += "text-shadow:1px 1px 0 #888,2px 2px 0 #777,3px 3px 0 #666,4px 4px 0 #555,5px 5px 0 #333;";
        } else if (eff == "rainbow") {
            css += "text-shadow:2px 2px 0 #000;";
            std::string src = S(el.get("text"));
            text.clear();
            int i = 0;
            for (const char* p = src.c_str(); *p; p = g_utf8_next_char(p)) {
                std::string ch(p, g_utf8_next_char(p) - p);
                if (pyIsSpace(g_utf8_get_char(p))) {
                    text += esc(ch);
                } else {
                    text += std::string("<font color=\"") + RAINBOW[i % 8] + "\">" + esc(ch) + "</font>";
                    i++;
                }
            }
        }
        return "<div class=\"wm-flex\"><h1 style=\"" + css + "\">" + text + "</h1></div>";
    }
    if (type == "text") {
        std::string css = fontCss(page, el) + "text-align:" + S(el.get("align")) + ";width:100%;height:100%;line-height:1.3;";
        if (el.get("bg").truthy()) css += "background:" + S(el.get("bg")) + ";padding:4px;box-sizing:border-box;";
        return "<div style=\"" + css + "\">" + richHtml(el) + "</div>";
    }
    if (type == "image") {
        std::string src;
        std::string file = el.get("src").truthy() ? S(el.get("src")) : "";
        if (!file.empty() && isFile(file) && imagefx::isEdited(el)) {
            // cropped / turned / filtered / framed: write the finished picture at its page size
            try {
                art::Anim a = imagefx::render(el, w, h);
                std::string key = tup({R("imgfx"), R(file), pyReprFloat(fileMtime(file)), R(el.get("w")),
                                       R(el.get("h")), imagefx::editKeyRepr(el)});
                src = asset(key, a.frames, a.duration);
            } catch (const std::exception& ex) {  // fall back to the plain picture
                warnings_.push_back("Couldn't apply picture edits to " + baseName(file) + ": " + ex.what());
                src = userFile(file);
            }
        } else {
            src = userFile(file);
        }
        if (src.empty()) return "<!-- picture: no image chosen -->";
        std::string border = std::to_string(el.i("border", 0));
        std::string img = "<img src=\"" + esc(src) + "\" width=\"" + W + "\" height=\"" + H + "\" alt=\"" +
                          escJ(el.get("alt", Json(""))) + "\" border=\"" + border +
                          "\" style=\"width:100%;height:100%;box-sizing:border-box;border:" + border + "px solid " +
                          (el.get("link").truthy() ? gs(page, "link_color") : std::string("#000")) + "\">";
        return wrapLink(img, el.get("link"));
    }
    if (type == "clipart") {
        const art::Anim& a = art::clipart(S(el.get("art")));
        std::string src = asset(tup({R("clip"), R(el.get("art"))}), a.frames, a.duration);
        std::string img = "<img src=\"" + src + "\" width=\"" + W + "\" height=\"" + H + "\" alt=\"" +
                          escJ(el.get("art")) +
                          "\" border=\"0\" style=\"width:100%;height:100%;image-rendering:pixelated\">";
        return wrapLink(img, el.get("link"));
    }
    if (type == "link") {
        std::string hr = href(linkOf(el.get("target")));
        return linkHtml(page, el, S(el.get("text")), hr.empty() ? "#" : hr, S(el.get("style")));
    }
    if (type == "marquee") {
        std::string css = fontCss(page, el) + "line-height:" + H + "px;height:" + H + "px;";
        if (el.get("bg").truthy()) css += "background:" + S(el.get("bg")) + ";";
        std::string d = S(el.get("direction"));
        std::string attrs = d == "bounce" ? "behavior=\"alternate\"" : "direction=\"" + d + "\"";
        return "<marquee " + attrs + " scrollamount=\"" + std::to_string(el.i("speed")) + "\" style=\"" + css + "\">" +
               escJ(el.get("text")) + "</marquee>";
    }
    if (type == "blink") {
        return "<div class=\"wm-flex\" style=\"justify-content:" + justify(S(el.get("align"))) +
               "\"><span class=\"wm-blink\" style=\"" + fontCss(page, el) + "\">" + escJ(el.get("text")) +
               "</span></div>";
    }
    if (type == "hr") {
        std::string style = S(el.get("style"));
        if (style == "groove") {
            Json hv = el.get("h");
            std::string half = hv.isDouble() ? pyReprFloat(std::max(2.0, std::floor(hv.asDouble() / 2)))
                                             : std::to_string(std::max(2LL, floordiv(hv.asInt(), 2)));
            return "<div class=\"wm-flex\"><hr size=\"" + half + "\" style=\"width:100%;margin:0;border:2px groove " +
                   S(el.get("color")) + ";\"></div>";
        }
        Image img = art::hrImage(style, w, h, S(el.get("color")));
        std::string src =
            asset(tup({R("hr"), R(el.get("style")), R(el.get("w")), R(el.get("h")), R(el.get("color"))}), {img});
        return "<img src=\"" + src + "\" width=\"" + W + "\" height=\"" + H + "\" alt=\"----\">";
    }
    if (type == "construction") {
        art::Anim a = art::constructionFrames(w, h, S(el.get("text")));
        std::string src = asset(tup({R("uc"), R(el.get("w")), R(el.get("h")), R(el.get("text"))}), a.frames, a.duration);
        return "<img src=\"" + src + "\" width=\"" + W + "\" height=\"" + H + "\" alt=\"" + escJ(el.get("text")) + "\">";
    }
    if (type == "counter") {
        int hh = std::max(12, std::min(h - 6, 60));
        std::string style = S(el.get("style"));
        Image img = art::counterImage(el.i("number"), (int)el.i("digits", 6), style, hh);
        std::string src =
            asset(tup({R("ctr"), R(el.get("number")), R(el.get("digits")), R(el.get("style")), R(hh)}), {img});
        std::string still = "<img src=\"" + src + "\" width=\"" + std::to_string(img.w) + "\" height=\"" +
                            std::to_string(img.h) + "\" alt=\"" + S(el.get("number")) + "\">";
        if (S(el.get("mode", Json("live"))) == "live" && el.get("counter_key").truthy()) {
            std::string digits;
            auto ims = art::counterDigitImages(style, hh);
            for (size_t d = 0; d < ims.size(); d++) {
                if (d) digits += "|";
                digits += asset(tup({R("ctrd"), R((int)d), R(el.get("style")), R(hh)}), {ims[d]});
            }
            liveCounters_ = true;
            still = "<span class=\"wm-counter\" data-key=\"" + escJ(el.get("counter_key")) + "\" data-start=\"" +
                    std::to_string(el.i("number")) + "\" data-digits=\"" + std::to_string(el.i("digits")) +
                    "\" data-once=\"" + (el.get("count_once").truthy() ? "1" : "0") + "\" data-imgs=\"" + digits +
                    "\" style=\"display:inline-flex\">" + still + "</span>";
        }
        return "<div class=\"wm-flex\" style=\"justify-content:center;gap:8px\"><span style=\"" + fontCss(page, el) +
               "\">" + escJ(el.get("label")) + "</span>" + still + "</div>";
    }
    if (type == "navbar") {
        std::string dir = S(el.get("orientation")) == "horizontal" ? "row" : "column";
        std::string items;
        for (auto& pg : model::contentPages(p_))
            items += "<div>" + linkHtml(page, el, gs(pg, "title"), files_[gs(pg, "id")], S(el.get("style"))) + "</div>";
        return "<div class=\"wm-nav\" style=\"flex-direction:" + dir + "\">" + items + "</div>";
    }
    if (type == "badge") {
        Image img = art::badgeImage(S(el.get("preset")));
        std::string src = asset(tup({R("badge"), R(el.get("preset"))}), {img});
        std::string tag = "<img src=\"" + src + "\" width=\"" + W + "\" height=\"" + H + "\" alt=\"" +
                          escJ(el.get("preset")) + "\" border=\"0\">";
        return wrapLink(tag, el.get("link"));
    }
    if (type == "email") {
        const art::Anim& a = art::clipart("mail");
        std::string src = asset(tup({R("clip"), R("mail")}), a.frames, a.duration);
        std::string hr = "mailto:" + S(el.get("address"));
        int ih = std::max(16, h - 4);
        int iw = (int)((double)a.frames[0].w * ih / a.frames[0].h);
        std::string fcss = fontCss(page, el, gs(page, "link_color"));
        return "<a href=\"" + esc(hr) + "\" class=\"wm-flex\" style=\"justify-content:center;gap:6px;" + fcss +
               "\"><img src=\"" + src + "\" width=\"" + std::to_string(iw) + "\" height=\"" + std::to_string(ih) +
               "\" border=\"0\" alt=\"mail\"><span>" + escJ(el.get("text")) + "</span></a>";
    }
    if (type == "music") {
        std::string src = userFile(el.get("src").truthy() ? S(el.get("src")) : "", "music");
        if (src.empty()) return "<!-- music: no file chosen -->";
        bool ap = el.get("autoplay").truthy(), lp = el.get("loop").truthy();
        std::string attrs = std::string(ap ? " autoplay" : "") + (lp ? " loop" : "");
        return "<audio src=\"" + esc(src) + "\" controls" + attrs + " style=\"width:100%;height:100%\"><embed src=\"" +
               esc(src) + "\" autostart=\"" + (ap ? "true" : "false") + "\" loop=\"" + (lp ? "true" : "false") +
               "\"></audio>";
    }
    if (type == "box") {
        std::string css = fontCss(page, el) + "width:100%;height:100%;box-sizing:border-box;padding:8px;";
        if (el.get("bg").truthy()) css += "background:" + S(el.get("bg")) + ";";
        if (S(el.get("border")) != "none" && el.get("border_width").truthy())
            css += "border:" + S(el.get("border_width")) + "px " + S(el.get("border")) + " " +
                   S(el.get("border_color")) + ";";
        return "<div style=\"" + css + "\">" + richHtml(el) + "</div>";
    }
    if (type == "wordart") {
        Image img = wordart::render(el, w, h);
        std::string key = "(" + R("wordart") + ", " + R(el.get("w")) + ", " + R(el.get("h"));
        for (auto& kv : model::spec("wordart")->props.items())
            if (kv.first != "link") key += ", " + pyReprStr(pyRepr(el.get(kv.first)));
        key += ")";
        std::string src = asset(key, {img});
        std::string tag = "<img src=\"" + src + "\" width=\"" + W + "\" height=\"" + H + "\" alt=\"" +
                          escJ(el.get("text")) + "\" border=\"0\" style=\"width:100%;height:100%\">";
        return wrapLink(tag, el.get("link"));
    }
    if (type == "window") {
        std::string tc = orS(el.get("title_color"), "#000080");
        RGBA c = art::hexOr(tc);
        auto li = [](int v) { return std::min(255, (int)(v + (255 - v) * 0.45)); };
        char light[16];
        snprintf(light, sizeof light, "#%02x%02x%02x", li(c.r), li(c.g), li(c.b));
        std::string btns = el.get("buttons").truthy()
                               ? "<span class=\"wm-win-btns\"><b>_</b><b>&#9633;</b><b>X</b></span>"
                               : "";
        bool drag = el.get("draggable").truthy();
        if (drag) pageJs_.insert("window");
        std::string body = fontCss(page, el) + "background:" + orS(el.get("body_bg"), "#ffffff") + ";";
        return std::string("<div class=\"wm-win\"") + (drag ? " data-drag" : "") +
               "><div class=\"wm-win-title\" style=\"background:linear-gradient(90deg," + tc + "," + light +
               ")\"><span>" + escJ(el.get("title")) + "</span>" + btns + "</div><div class=\"wm-win-body\" style=\"" +
               body + "\">" + richHtml(el) + "</div></div>";
    }
    if (type == "table") {
        auto rows = model::tableRows(el);
        std::string bc = orS(el.get("border_color"), "#c0c0c0");
        std::string bw = std::to_string(el.i("border_width", 3));
        std::string style = S(el.get("border", Json("3D")));
        std::string fcss = fontCss(page, el);
        std::string tcss, cellBorder, attrs;
        if (style == "3D") {
            tcss = "border:" + bw + "px outset " + bc + ";border-collapse:separate;border-spacing:2px;";
            cellBorder = "border:1px inset " + bc + ";";
            attrs = "border=\"" + bw + "\" cellspacing=\"2\"";
        } else if (style == "thin") {
            tcss = "border:1px solid " + bc + ";border-collapse:collapse;";
            cellBorder = "border:1px solid " + bc + ";";
            attrs = "border=\"1\" cellspacing=\"0\"";
        } else {
            tcss = "border:0;border-collapse:collapse;";
            attrs = "border=\"0\" cellspacing=\"0\"";
        }
        std::string align = S(el.get("align", Json("left")));
        std::string out = "<table " + attrs + " cellpadding=\"4\" style=\"width:100%;height:100%;table-layout:fixed;" +
                          tcss + fcss + "text-align:" + align + "\">";
        bool header = el.get("header").truthy();
        for (size_t i = 0; i < rows.size(); i++) {
            bool head = i == 0 && header;
            std::string bg, extra, tag;
            if (head) {
                bg = orS(el.get("header_bg"), "#000080");
                extra = "color:" + orS(el.get("header_color"), "#fff") + ";";
                tag = "th";
            } else {
                bool odd = ((long)i - (header ? 1 : 0)) % 2 == 1;
                Json stripe = el.get("stripe");
                bg = orS(odd && stripe.truthy() ? stripe : el.get("bg"), "transparent");
                tag = "td";
            }
            std::string cells;
            for (auto& c : rows[i]) {
                std::string t = textHtml(c);
                cells += "<" + tag + " style=\"" + cellBorder + "background:" + bg + ";" + extra +
                         "padding:4px;overflow:hidden;text-align:" + align + "\">" + (t.empty() ? "&nbsp;" : t) +
                         "</" + tag + ">";
            }
            out += "<tr>" + cells + "</tr>";
        }
        return out + "</table>";
    }
    if (type == "list" || type == "bloglist") {
        bool blog = type == "bloglist";
        std::optional<std::vector<model::BlogEntry>> entries;
        if (blog) {
            entries = model::blogEntries(p_, el);
            if (!entries || entries->empty()) return "<!-- blog posts: no posts yet -->";
        }
        int size = (int)el.i("size", blog ? 18 : 16);
        std::string kind = S(el.get("bullet", Json(blog ? "arrow" : "star")));
        int bsize = std::max(8, pyRound(size * 0.95));
        std::string src;
        if (kind != "number") {
            const art::Anim& a = art::bulletFrames(kind, bsize);
            src = asset(tup({R("bullet"), R(kind), R(bsize)}), a.frames, a.duration);
        }
        std::string out;
        if (!blog) {
            auto items = model::listItems(el);
            for (size_t i = 0; i < items.size(); i++) {
                std::string mark = !src.empty() ? "<img src=\"" + src + "\" width=\"" + std::to_string(bsize) +
                                                      "\" height=\"" + std::to_string(bsize) + "\" alt=\"*\">"
                                                : "<b style=\"min-width:" + std::to_string(bsize) + "px\">" +
                                                      std::to_string(i + 1) + ".</b>";
                out += "<li style=\"margin-bottom:" + std::to_string(el.i("spacing", 6)) + "px\">" + mark + "<span>" +
                       textHtml(items[i]) + "</span></li>";
            }
            return "<ul class=\"wm-list\" style=\"" + fontCss(page, el) + "\">" + out + "</ul>";
        }
        std::string color = orS(el.get("color"), gs(page, "text_color"));
        for (size_t i = 0; i < entries->size(); i++) {
            auto& e = (*entries)[i];
            std::string hr = esc(files_[gs(e.page, "id")]);
            std::string mark =
                !src.empty()
                    ? "<img src=\"" + src + "\" width=\"" + std::to_string(bsize) + "\" height=\"" +
                          std::to_string(bsize) + "\" alt=\"*\" style=\"margin-top:" +
                          std::to_string(std::max(0LL, floordiv(size - bsize, 2) + 2)) + "px\">"
                    : "<b style=\"min-width:" + std::to_string(bsize) + "px\">" + std::to_string(i + 1) + ".</b>";
            std::string line = "<a href=\"" + hr + "\">" + esc(e.title) + "</a>";
            if (!e.date.empty())
                line += " <span class=\"wm-blog-date\" style=\"font-size:" + std::to_string(pyRound(size * 0.8)) +
                        "px;color:" + color + "\">- " + esc(e.date) + "</span>";
            if (!e.excerpt.empty())
                line += "<div class=\"wm-blog-ex\" style=\"font-size:" + std::to_string(pyRound(size * 0.85)) +
                        "px;color:" + color + "\">" + textHtml(e.excerpt) + " <a href=\"" + hr +
                        "\">Read more</a></div>";
            out += "<div class=\"wm-blog-post\" style=\"margin-bottom:" + std::to_string(el.i("spacing", 12)) + "px\">" +
                   mark + "<div>" + line + "</div></div>";
        }
        return "<div class=\"wm-blog\" style=\"" + fontCss(page, el, gs(page, "link_color")) + "\">" + out + "</div>";
    }
    if (type == "countdown") {
        auto n = model::daysUntil(gs(el, "date", ""));
        auto words = model::countdownWords(el, n);
        if (!n) return "<!-- countdown: no date chosen -->";
        bool time = gs(el, "show") == "days + time";
        std::string imgs;
        int hh = std::max(12, std::min(h - 8, (int)el.i("size", 22) + 8));
        std::string style = S(el.get("style", Json("text")));
        std::string num;
        if (style != "text" && !time) {
            std::vector<std::string> digits;
            auto ims = art::counterDigitImages(style, hh);
            for (size_t d = 0; d < ims.size(); d++) {
                digits.push_back(asset(tup({R("ctrd"), R((int)d), R(style), R(hh)}), {ims[d]}));
                if (d) imgs += "|";
                imgs += digits.back();
            }
            for (char ch : words.number)
                num += "<img src=\"" + digits[ch - '0'] + "\" alt=\"" + std::string(1, ch) + "\">";
        } else {
            num = esc(words.number);
        }
        std::string after = words.after;
        if (time && *n > 0) after = model::countdownAfterTime(el);
        std::string after1 = model::countdownWords(el, 1).after;
        pageJs_.insert("countdown");
        return "<div class=\"wm-flex wm-countdown\" data-date=\"" + escJ(el.get("date")) + "\" data-show=\"" +
               escJ(el.get("show")) + "\" data-after=\"" + escJ(el.get("after", Json(""))) + "\" data-after1=\"" +
               esc(after1) + "\" data-done=\"" + escJ(el.get("done", Json(""))) + "\" data-imgs=\"" + imgs +
               "\" style=\"justify-content:" + justify(S(el.get("align"))) + ";gap:8px;" + fontCss(page, el) +
               "white-space:nowrap\"><span class=\"wm-cd-b\">" + esc(words.before) +
               "</span><span class=\"wm-cd-n\" style=\"display:inline-flex\">" + num + "</span><span class=\"wm-cd-a\">" +
               esc(after) + "</span></div>";
    }
    if (type == "gallery") {
        std::vector<std::string> pics;
        Json all = el.get("pictures");
        if (all.isArray())
            for (auto& p : all.arr())
                if (p.truthy()) pics.push_back(S(p));
        if (pics.empty()) return "<!-- gallery: no pictures -->";
        auto g = model::galleryLayout(el);
        std::string frame = S(el.get("frame", Json("3D")));
        int bw = model::galleryFrameWidth(frame);
        std::string fc = orS(el.get("frame_color"), "#c0c0c0");
        std::string border = frame == "3D"       ? "border:" + std::to_string(bw) + "px outset " + fc + ";"
                             : frame == "sunken" ? "border:" + std::to_string(bw) + "px inset " + fc + ";"
                             : frame == "solid"  ? "border:" + std::to_string(bw) + "px solid " + fc + ";"
                                                 : "";
        std::string out;
        size_t count = std::min(pics.size(), g.pos.size());
        for (size_t i = 0; i < count; i++) {
            const std::string& path = pics[i];
            auto [x, y] = g.pos[i];
            std::string full = userFile(path);
            if (full.empty()) continue;
            int tw = g.cw - 2 * bw, th = g.ch - 2 * bw;
            Image thumb;
            try {
                art::Anim a = imagefx::load(path);
                thumb = fit(a.frames.at(0).convert(Mode::RGB), std::max(1, tw), std::max(1, th), Filter::Lanczos);
            } catch (const std::exception& ex) {
                warnings_.push_back("Couldn't make a thumbnail of " + baseName(path) + ": " + ex.what());
                continue;
            }
            std::string src = asset(tup({R("thumb"), R(path), pyReprFloat(fileMtime(path)), R(tw), R(th)}), {thumb});
            out += "<a href=\"" + esc(full) + "\" target=\"_blank\" style=\"left:" + std::to_string(x) +
                   "px;top:" + std::to_string(y) + "px;width:" + std::to_string(g.cw) + "px;height:" +
                   std::to_string(g.ch) + "px;" + border + "\"><img src=\"" + src + "\" alt=\"" + esc(baseName(path)) +
                   "\" border=\"0\"></a>";
        }
        pageJs_.insert("gallery");
        std::string bg = el.get("bg").truthy() ? "background:" + S(el.get("bg")) + ";" : "";
        return "<div class=\"wm-gallery\" style=\"" + bg + "\">" + out + "</div>";
    }
    if (type == "webring") {
        auto st = model::FONT_STACKS.find(gs(page, "font"));
        std::string fam = st != model::FONT_STACKS.end() ? st->second : "sans-serif";
        std::string c = S(el.get("color"));
        auto lnk = [&](const std::string& label, const Json& url) {
            std::string hr = href(linkOf(url));
            return "<a href=\"" + esc(hr.empty() ? "#" : hr) + "\" style=\"color:" + c + "\">" + label + "</a>";
        };
        return "<div style=\"width:100%;height:100%;box-sizing:border-box;border:4px ridge #c0c0c0;background:" +
               S(el.get("bg")) + ";color:" + c + ";font-family:" + fam +
               ";font-size:13px;text-align:center;display:flex;flex-direction:column;justify-content:center;gap:6px\">"
               "<div>This site is a proud member of the <b>" +
               escJ(el.get("name")) + "</b> webring!</div><div>[ " + lnk("&lt;&lt; Prev", el.get("prev")) + " | " +
               lnk("Ring Home", el.get("home")) + " | " + lnk("Next &gt;&gt;", el.get("next")) + " ]</div></div>";
    }
    known = false;
    return "";
}

// ------------------------------------------------------------------ pages
std::string Exporter::pageHtml(const Json& page) {
    int width = (int)page.i("width");
    std::string bgAttr, bgCss = "background-color:" + gs(page, "bg_color") + ";";
    std::string tile;
    if (page.get("bg_image").truthy()) {
        tile = userFile(S(page.get("bg_image")));
    } else {
        std::string pat = page.get("bg_pattern").isString() ? page.get("bg_pattern").asString() : "";
        if (!pat.empty() && pat != "none") {
            auto img = art::background(pat);
            if (img) tile = asset(tup({R("bg"), R(pat)}), {*img});
        }
    }
    if (!tile.empty()) {
        bgAttr = " background=\"" + esc(tile) + "\"";
        bgCss += "background-image:url('" + tile + "');";
        std::string mode = S(page.get("bg_mode", Json("tile"))), css = "background-repeat:repeat;";
        for (auto& m : model::BG_MODES)
            if (m.key == mode) css = m.extra;
        bgCss += css;
        if (page.get("bg_fixed").truthy()) bgCss += "background-attachment:fixed;";
    }
    auto st = model::FONT_STACKS.find(gs(page, "font"));
    std::string fam = st != model::FONT_STACKS.end() ? st->second : "serif";
    liveCounters_ = false;
    pageJs_.clear();
    std::vector<std::string> body;
    if (S(page.get("layout", Json("none"))) != "none") body.push_back(layoutTable(page));
    for (auto& el : page.get("elements").arr()) {
        if (el.get("hidden").truthy()) continue;
        std::string style = "left:" + S(el.get("x")) + "px;top:" + S(el.get("y")) + "px;width:" + S(el.get("w")) +
                            "px;height:" + S(el.get("h")) + "px;";
        if (gs(el, "type") == "bloglist") style += "overflow:visible;";  // the list can be a little taller in some browsers
        bool known = false;
        std::string inner = element(page, el, known);
        if (!known) continue;
        body.push_back("<div class=\"wm-el\" style=\"" + style + "\">" + inner + "</div>");
    }
    std::string effect;
    {
        auto& fx = exportstr::effectJs();
        auto it = page.get("effect").isString() ? fx.find(page.get("effect").asString()) : fx.end();
        if (it != fx.end()) effect = it->second;
    }
    for (auto& k : pageJs_) effect += exportstr::widgetJs().at(k);  // std::set is sorted, like sorted()
    if (liveCounters_) {
        std::string js = exportstr::COUNTER_JS;
        js = replaceAll(js, "@SERVICE@", model::COUNTER_SERVICE);
        js = replaceAll(js, "@NS@", model::COUNTER_NAMESPACE);
        js = replaceAll(js, "@PREVIEW@", preview_ ? "true" : "false");
        effect += js;
    }
    std::string script = effect.empty() ? "" : "<script type=\"text/javascript\">" + effect + "\n</script>\n";
    // links in the Menu frame open in the main frame
    std::string base = gs(page, "role") == "menu" && model::framesOn(p_) ? "\n<base target=\"main\">" : "";
    std::string joined;
    for (size_t i = 0; i < body.size(); i++) {
        if (i) joined += "\n";
        joined += body[i];
    }
    std::string text = gs(page, "text_color"), link = gs(page, "link_color"), vlink = gs(page, "vlink_color"),
                bg = gs(page, "bg_color");
    return std::string("<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.01 Transitional//EN\">\n"
                       "<html>\n"
                       "<head>\n"
                       "<meta http-equiv=\"Content-Type\" content=\"text/html; charset=utf-8\">\n"
                       "<meta name=\"generator\" content=\"WebMaker 98\">") +
           base + "\n<meta name=\"viewport\" content=\"width=" + std::to_string(width + 20) + "\">\n<title>" +
           escJ(page.get("title")) + "</title>\n<style type=\"text/css\">" + exportstr::CSS +
           "\nhtml { min-height:100%; }\nbody { " + bgCss + " color:" + text + "; font-family:" + fam +
           "; }\na { color:" + link + "; } a:visited { color:" + vlink + "; }\n</style>\n</head>\n<body bgcolor=\"" + bg +
           "\" text=\"" + text + "\" link=\"" + link + "\" vlink=\"" + vlink + "\" alink=\"#ff0000\"" + bgAttr +
           ">\n<!-- Made with WebMaker 98 - no HTML was harmed in the making of this page -->\n"
           "<div class=\"wm-page\" style=\"width:" +
           std::to_string(width) + "px;height:" + std::to_string(page.i("height")) + "px\">\n" + joined + "\n</div>\n" +
           script + "</body>\n</html>\n";
}

std::string Exporter::layoutTable(const Json& page) {
    // A sidebar / banner layout, done the 1997 way: a table behind everything else.
    int W = (int)page.i("width"), H = (int)page.i("height");
    std::map<std::string, model::Box> boxes;
    for (auto& b : model::layoutBoxes(page)) boxes[b.name] = b;
    std::string edge = S(page.get("side_edge", Json("ridge")));
    int bw = model::edgeWidth(edge);
    std::string col = orS(page.get("side_color"), "#000080");
    std::string css = "background-color:" + col + ";";
    std::string sp = S(page.get("side_pattern", Json("none")));
    if (sp != "none") {
        auto tile = art::background(sp);
        if (tile) css += "background-image:url('" + asset(tup({R("bg"), R(page.get("side_pattern"))}), {*tile}) + "');";
    }
    if (bw) {
        std::string style = edge == "ridge" ? "ridge" : edge == "raised" ? "outset" : edge == "sunken" ? "inset" : "solid";
        css += "border:" + std::to_string(bw) + "px " + style + " " + (edge != "solid" ? col : std::string("#000000")) + ";";
    }
    auto cell = [&](const std::string& name, const std::string& extra = "") {
        auto& b = boxes.at(name);
        std::string cw = std::to_string(b.x1 - b.x0 - 2 * bw), ch = std::to_string(b.y1 - b.y0 - 2 * bw);
        return "<td width=\"" + cw + "\" height=\"" + ch + "\" bgcolor=\"" + col + "\"" + extra + " style=\"" + css +
               "width:" + cw + "px;height:" + ch + "px\">&nbsp;</td>";
    };
    std::string rows, lay = S(page.get("layout"));
    if (boxes.count("top")) rows += "<tr>" + cell("top", lay == "top-left" ? " colspan=\"2\"" : "") + "</tr>";
    if (lay == "left" || lay == "top-left")
        rows += "<tr>" + cell("side") + "<td>&nbsp;</td></tr>";
    else if (lay == "right")
        rows += "<tr><td>&nbsp;</td>" + cell("side") + "</tr>";
    else if (lay == "top")
        rows += "<tr><td>&nbsp;</td></tr>";
    return "<table class=\"wm-layout\" width=\"" + std::to_string(W) + "\" height=\"" + std::to_string(H) +
           "\" border=\"0\" cellspacing=\"0\" cellpadding=\"0\" style=\"position:absolute;left:0;top:0;width:" +
           std::to_string(W) + "px;height:" + std::to_string(H) + "px;border-collapse:collapse\">" + rows + "</table>";
}

std::string Exporter::framesetHtml() {
    Json menu = model::menuPage(p_);
    Json home = model::contentPages(p_).at(0);
    std::string mode = S(p_.get("frames", Json("left")));
    std::string split = mode == "top" ? "rows=\"" + std::to_string(menu.i("height") + 4) + ",*\""
                                      : "cols=\"" + std::to_string(menu.i("width") + 20) + ",*\"";
    std::string border = p_.b("frame_border", true) ? "frameborder=\"1\" border=\"6\" framespacing=\"6\""
                                                    : "frameborder=\"0\" border=\"0\" framespacing=\"0\"";
    std::string m = files_[gs(menu, "id")], h = files_[gs(home, "id")];
    return "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.01 Frameset//EN\">\n<html>\n<head>\n"
           "<meta http-equiv=\"Content-Type\" content=\"text/html; charset=utf-8\">\n"
           "<meta name=\"generator\" content=\"WebMaker 98\">\n<title>" +
           escJ(home.get("title")) + "</title>\n</head>\n<frameset " + split + " " + border + ">\n  <frame src=\"" + m +
           "\" name=\"menu\" scrolling=\"auto\">\n  <frame src=\"" + h +
           "\" name=\"main\" scrolling=\"auto\">\n  <noframes>\n  <body>\n"
           "  <p>This site uses frames, but your browser doesn't show them.\n  <a href=\"" +
           h + "\">Go to the home page</a> or <a href=\"" + m +
           "\">the menu</a>.</p>\n  </body>\n  </noframes>\n</frameset>\n</html>\n";
}

std::string Exporter::run() {
    std::error_code ec;
    fs::create_directories(fs::u8path(out_), ec);
    if (ec) throw std::runtime_error("Can't make the folder " + out_ + ": " + ec.message());
    for (auto& page : p_.get("pages").arr()) writeText(out_ + "/" + files_[gs(page, "id")], pageHtml(page));
    if (model::framesOn(p_)) writeText(out_ + "/index.html", framesetHtml());
    return out_ + "/index.html";
}

ExportResult exportSite(const Json& project, const std::string& outdir, bool preview) {
    Exporter ex(project, outdir, preview);
    ExportResult r;
    r.index = ex.run();
    r.files = ex.files();
    r.warnings = ex.warnings();
    return r;
}

}  // namespace wm
