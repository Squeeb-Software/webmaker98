// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
#include "site/online.h"

#include <gio/gio.h>
#include <glib.h>
#include <libsoup/soup.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <map>
#include <stdexcept>

#include "site/model.h"

namespace fs = std::filesystem;

namespace wm::online {

const char* const UA = "WebMaker98/1.0 (retro homepage builder)";
const char* const GIFCITIES = "https://gifcities.org";
const char* const TEXTURES = "https://thejang.com/textures/";

std::string cacheDir() { return std::string(g_get_home_dir()) + "/.cache/webmaker98/web"; }
std::string libraryDir() { return std::string(g_get_home_dir()) + "/.local/share/webmaker98/library"; }

std::string fetch(const std::string& url, int timeoutSeconds) {
    SoupSession* session = soup_session_new_with_options("user-agent", UA, "timeout", (guint)timeoutSeconds, nullptr);
    SoupMessage* msg = soup_message_new("GET", url.c_str());
    if (!msg) {
        g_object_unref(session);
        throw std::runtime_error("unknown url type: " + url);
    }
    GError* err = nullptr;
    GBytes* body = soup_session_send_and_read(session, msg, nullptr, &err);
    guint status = soup_message_get_status(msg);
    std::string reason = soup_message_get_reason_phrase(msg) ? soup_message_get_reason_phrase(msg) : "";
    g_object_unref(msg);
    g_object_unref(session);
    if (!body) {
        std::string m = err ? err->message : "download failed";
        if (err) g_error_free(err);
        throw std::runtime_error("<urlopen error " + m + ">");
    }
    if (status >= 400) {
        g_bytes_unref(body);
        throw std::runtime_error("HTTP Error " + std::to_string(status) + ": " + reason);
    }
    gsize n = 0;
    const char* data = (const char*)g_bytes_get_data(body, &n);
    std::string out(data ? data : "", n);
    g_bytes_unref(body);
    return out;
}

static std::string sha1(const std::string& s) {
    gchar* h = g_compute_checksum_for_string(G_CHECKSUM_SHA1, s.c_str(), (gssize)s.size());
    std::string out = h;
    g_free(h);
    return out;
}

std::string urlPath(const std::string& url) {
    // urlparse: scheme, then //netloc, then the path up to ?, # (and ;params of the last segment)
    size_t i = 0;
    size_t colon = url.find(':');
    if (colon != std::string::npos && colon > 0) {
        bool ok = g_ascii_isalpha(url[0]);
        for (size_t k = 0; k < colon && ok; k++) ok = g_ascii_isalnum(url[k]) || url[k] == '+' || url[k] == '-' || url[k] == '.';
        if (ok) i = colon + 1;
    }
    if (url.compare(i, 2, "//") == 0) {
        size_t e = url.find_first_of("/?#", i + 2);
        i = e == std::string::npos ? url.size() : e;
    }
    size_t end = url.find_first_of("?#", i);
    std::string path = url.substr(i, end == std::string::npos ? std::string::npos : end - i);
    size_t slash = path.rfind('/');
    size_t semi = path.find(';', slash == std::string::npos ? 0 : slash);
    if (semi != std::string::npos) path = path.substr(0, semi);
    return path;
}

static std::string ext(const std::string& url) {
    std::string base = urlPath(url);
    size_t slash = base.rfind('/');
    if (slash != std::string::npos) base = base.substr(slash + 1);
    size_t dot = base.rfind('.');
    size_t lead = base.find_first_not_of('.');
    std::string e;
    if (dot != std::string::npos && lead != std::string::npos && dot > lead) e = model::pyLower(base.substr(dot));
    for (const char* ok : {".gif", ".jpg", ".jpeg", ".png", ".webp", ".bmp"})
        if (e == ok) return e;
    return ".img";
}

std::string cached(const std::string& url) {
    std::string dir = cacheDir();
    g_mkdir_with_parents(dir.c_str(), 0755);
    std::string path = dir + "/" + sha1(url).substr(0, 20) + ext(url);
    if (!g_file_test(path.c_str(), G_FILE_TEST_EXISTS)) {
        std::string data = fetch(url);
        GError* err = nullptr;
        if (!g_file_set_contents(path.c_str(), data.data(), (gssize)data.size(), &err)) {
            std::string m = err->message;
            g_error_free(err);
            throw std::runtime_error(m);
        }
    }
    return path;
}

std::string keep(const std::string& url, const std::string& sub) {
    std::string src = cached(url);
    std::string folder = sub.empty() ? libraryDir() : libraryDir() + "/" + sub;
    g_mkdir_with_parents(folder.c_str(), 0755);
    std::string base = urlPath(url);
    size_t slash = base.rfind('/');
    if (slash != std::string::npos) base = base.substr(slash + 1);
    if (base.empty()) base = "image" + ext(url);
    std::string clean;
    bool run = false;
    for (char c : base) {
        bool ok = g_ascii_isalnum(c) || c == '.' || c == '_' || c == '-';
        if (ok) {
            clean += c;
            run = false;
        } else if (!run) {
            clean += '_';
            run = true;
        }
    }
    std::string dest = folder + "/" + sha1(url).substr(0, 8) + "_" + clean;
    std::error_code ec;
    if (!fs::exists(fs::u8path(dest), ec)) {
        fs::copy_file(fs::u8path(src), fs::u8path(dest), fs::copy_options::overwrite_existing, ec);
        if (ec) throw std::runtime_error(ec.message());
        auto t = fs::last_write_time(fs::u8path(src), ec);
        if (!ec) fs::last_write_time(fs::u8path(dest), t, ec);
    }
    return dest;
}

// ------------------------------------------------------------------ text helpers
static void appendUtf8(std::string& out, gunichar c) {
    char b[8];
    int n = g_unichar_to_utf8(c, b);
    out.append(b, n);
}

std::string htmlUnescape(const std::string& s) {
    static const std::map<std::string, gunichar> named = {
        {"amp", '&'},     {"lt", '<'},      {"gt", '>'},       {"quot", '"'},    {"apos", '\''},  {"nbsp", 0xa0},
        {"copy", 0xa9},   {"reg", 0xae},    {"trade", 0x2122}, {"hellip", 0x2026}, {"mdash", 0x2014},
        {"ndash", 0x2013}, {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"ldquo", 0x201c}, {"rdquo", 0x201d},
        {"laquo", 0xab},  {"raquo", 0xbb},  {"middot", 0xb7},  {"bull", 0x2022}, {"eacute", 0xe9}, {"egrave", 0xe8},
        {"aacute", 0xe1}, {"agrave", 0xe0}, {"ouml", 0xf6},    {"uuml", 0xfc},   {"auml", 0xe4},  {"szlig", 0xdf},
        {"ccedil", 0xe7}, {"ntilde", 0xf1}, {"deg", 0xb0},     {"frac12", 0xbd}, {"times", 0xd7}, {"shy", 0xad},
    };
    std::string out;
    size_t i = 0;
    while (i < s.size()) {
        if (s[i] != '&') {
            out += s[i++];
            continue;
        }
        size_t j = i + 1;
        if (j < s.size() && s[j] == '#') {
            j++;
            bool hex = j < s.size() && (s[j] == 'x' || s[j] == 'X');
            if (hex) j++;
            size_t k = j;
            while (k < s.size() && (hex ? g_ascii_isxdigit(s[k]) : g_ascii_isdigit(s[k]))) k++;
            if (k > j) {
                unsigned long v = strtoul(s.substr(j, k - j).c_str(), nullptr, hex ? 16 : 10);
                if (v == 0 || v > 0x10ffff || (v >= 0xd800 && v <= 0xdfff)) v = 0xfffd;
                if (v >= 0x80 && v <= 0x9f) {  // windows-1252, as html.unescape does
                    static const gunichar cp[32] = {0x20ac, 0x81,   0x201a, 0x192,  0x201e, 0x2026, 0x2020, 0x2021,
                                                    0x2c6,  0x2030, 0x160,  0x2039, 0x152,  0x8d,   0x17d,  0x8f,
                                                    0x90,   0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
                                                    0x2dc,  0x2122, 0x161,  0x203a, 0x153,  0x9d,   0x17e,  0x178};
                    v = cp[v - 0x80];
                }
                appendUtf8(out, (gunichar)v);
                i = k < s.size() && s[k] == ';' ? k + 1 : k;
                continue;
            }
        } else {
            size_t k = j;
            while (k < s.size() && g_ascii_isalnum(s[k])) k++;
            auto it = named.find(s.substr(j, k - j));
            if (it != named.end()) {
                appendUtf8(out, it->second);
                i = k < s.size() && s[k] == ';' ? k + 1 : k;
                continue;
            }
        }
        out += s[i++];
    }
    return out;
}

std::string urlJoin(const std::string& base, const std::string& ref) {
    GError* err = nullptr;
    gchar* r = g_uri_resolve_relative(base.c_str(), ref.c_str(), G_URI_FLAGS_ENCODED, &err);
    if (!r) {
        if (err) g_error_free(err);
        return ref;
    }
    std::string out = r;
    g_free(r);
    return out;
}

static std::string quotePlus(const std::string& s) {
    std::string out;
    char b[4];
    for (unsigned char c : s) {
        if (g_ascii_isalnum(c) || c == '_' || c == '.' || c == '-' || c == '~') {
            out += (char)c;
        } else if (c == ' ') {
            out += '+';
        } else {
            snprintf(b, sizeof b, "%%%02X", c);
            out += b;
        }
    }
    return out;
}

static std::string validUtf8(const std::string& raw) {
    gchar* v = g_utf8_make_valid(raw.data(), (gssize)raw.size());
    std::string out = v;
    g_free(v);
    return out;
}

static std::string latin1(const std::string& raw) {
    gchar* v = g_convert(raw.data(), (gssize)raw.size(), "UTF-8", "ISO-8859-1", nullptr, nullptr, nullptr);
    std::string out = v ? v : "";
    g_free(v);
    return out;
}

// all matches of a regex: each match's groups (1..n)
static std::vector<std::vector<std::string>> findAll(const char* pattern, const std::string& text, bool caseless,
                                                    bool firstOnly = false) {
    std::vector<std::vector<std::string>> out;
    GError* err = nullptr;
    GRegex* re = g_regex_new(pattern, (GRegexCompileFlags)((caseless ? G_REGEX_CASELESS : 0)), (GRegexMatchFlags)0, &err);
    if (!re) {
        if (err) g_error_free(err);
        return out;
    }
    GMatchInfo* mi = nullptr;
    g_regex_match(re, text.c_str(), (GRegexMatchFlags)0, &mi);
    while (g_match_info_matches(mi)) {
        std::vector<std::string> groups;
        int n = g_match_info_get_match_count(mi);
        for (int g = 1; g < n; g++) {
            gchar* s = g_match_info_fetch(mi, g);
            groups.push_back(s ? s : "");
            g_free(s);
        }
        out.push_back(groups);
        if (firstOnly) break;
        g_match_info_next(mi, nullptr);
    }
    g_match_info_free(mi);
    g_regex_unref(re);
    return out;
}

std::vector<GifResult> gifcitiesSearch(const std::string& query, int offset, int pageSize, bool& hasMore) {
    std::string qs = "q=" + quotePlus(query) + "&offset=" + std::to_string(offset) + "&page_size=" + std::to_string(pageSize);
    std::string text = validUtf8(fetch(std::string(GIFCITIES) + "/search?" + qs));
    std::vector<GifResult> results;
    const std::string marker = "<div class=\"result\">";
    size_t pos = text.find(marker);
    while (pos != std::string::npos) {
        size_t start = pos + marker.size();
        size_t next = text.find(marker, start);
        std::string block = text.substr(start, next == std::string::npos ? std::string::npos : next - start);
        pos = next;
        GifResult r;
        auto img = findAll("<img[^>]*?width=\"(\\d+)\"[^>]*?height=\"(\\d+)\"[^>]*?src=\"([^\"]+)\"", block, false, true);
        std::string url;
        if (img.empty()) {
            auto img2 = findAll("<img[^>]*?src=\"([^\"]+\\.gif)\"", block, false, true);
            if (img2.empty()) continue;
            url = img2[0][0];
        } else {
            r.w = atoi(img[0][0].c_str());
            r.h = atoi(img[0][1].c_str());
            url = img[0][2];
        }
        auto page = findAll("<a href=\"(https?://web\\.archive\\.org[^\"]+)\"", block, false, true);
        r.url = htmlUnescape(urlJoin(GIFCITIES, url));
        r.page = page.empty() ? "" : htmlUnescape(page[0][0]);
        results.push_back(r);
    }
    hasMore = text.find("next page") != std::string::npos && (int)results.size() >= pageSize;
    return results;
}

std::vector<std::pair<std::string, std::string>> textureCategories() {
    std::string text = latin1(fetch(TEXTURES));
    std::vector<std::pair<std::string, std::string>> cats;
    std::vector<std::string> seen;
    for (auto& m : findAll("<a href=\"(backgrounds_[^\"]+\\.htm)\"[^>]*>([^<]+)</a>", text, true)) {
        std::string low = model::pyLower(m[0]);
        if (std::find(seen.begin(), seen.end(), low) != seen.end()) continue;
        seen.push_back(low);
        std::string label = htmlUnescape(m[1]);
        std::string nb = "\xc2\xa0", fixed;
        for (size_t i = 0; i < label.size();) {
            if (label.compare(i, 2, nb) == 0) {
                fixed += ' ';
                i += 2;
            } else {
                fixed += label[i++];
            }
        }
        cats.push_back({model::pyStrip(fixed), urlJoin(TEXTURES, m[0])});
    }
    return cats;
}

std::vector<std::string> textureList(const std::string& pageUrl) {
    std::string text = latin1(fetch(pageUrl));
    std::vector<std::string> urls;
    for (auto& m : findAll("src=\"([^\"]+\\.(?:jpg|jpeg|gif|png))\"", text, true)) {
        const std::string& src = m[0];
        std::string low = model::pyLower(src);
        if (src.find('/') != std::string::npos && low.rfind("http://pagead", 0) != 0 && low.rfind("sphere", 0) != 0 &&
            src.find("Texture") != std::string::npos) {
            std::string u = urlJoin(pageUrl, src);
            if (std::find(urls.begin(), urls.end(), u) == urls.end()) urls.push_back(u);
        }
    }
    return urls;
}

}  // namespace wm::online
