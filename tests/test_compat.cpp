// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Checks that WebMaker 98 2.x handles a project exactly as 1.x did:
//   test_compat <name>
// opens tests/data/projects/<name>.wm98 and compares with tests/expected/<name>/ (written by
// tests/tools/make_expected.py from the 1.x code):
//   - the project as saved after opening it, byte for byte,
//   - saving, opening and saving again changes nothing,
//   - the exported HTML pages, the list of files made, and the export warnings,
//   - every exported picture can be read back.
// Picture paths and hashed picture names are normalised the same way the expected files were.
#include <glib.h>
#include <glib/gstdio.h>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
#include <regex>
#include <string>
#include <vector>

#include "core/imageio.h"
#include "core/json.h"
#include "site/exporter.h"
#include "site/model.h"

static int failures = 0;

static void fail(const std::string& what) {
    fprintf(stderr, "FAIL: %s\n", what.c_str());
    failures++;
}

static std::string readFile(const std::string& path) {
    gchar* raw = nullptr;
    gsize len = 0;
    if (!g_file_get_contents(path.c_str(), &raw, &len, nullptr)) {
        fail("can't read " + path);
        return "";
    }
    std::string s(raw, len);
    g_free(raw);
    return s;
}

static std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    for (size_t p = 0; (p = s.find(from, p)) != std::string::npos; p += to.size()) s.replace(p, from.size(), to);
    return s;
}

// wm_<hash> -> wm_IMG001, ... in order of first appearance; tests/data/media -> @MEDIA@;
// hit counter keys made up while opening the project (they are random) -> wm-NEWKEY
struct Names {
    std::string media, original;
    std::map<std::string, std::string> map;
    std::string operator()(const std::string& text) {
        std::string s = replaceAll(text, media, "@MEDIA@");
        static const std::regex re("wm_[0-9a-f]{10}");
        std::string out;
        auto it = std::sregex_iterator(s.begin(), s.end(), re);
        size_t last = 0;
        for (; it != std::sregex_iterator(); ++it) {
            out += s.substr(last, it->position() - last);
            auto [m, added] = map.emplace(it->str(), "");
            if (added) {
                char b[16];
                snprintf(b, sizeof b, "wm_IMG%03zu", map.size());
                m->second = b;
            }
            out += m->second;
            last = it->position() + it->length();
        }
        out += s.substr(last);
        static const std::regex key("wm-[0-9a-f]{24}");
        std::string done;
        last = 0;
        for (auto k = std::sregex_iterator(out.begin(), out.end(), key); k != std::sregex_iterator(); ++k) {
            done += out.substr(last, k->position() - last);
            done += original.find(k->str()) != std::string::npos ? k->str() : "wm-NEWKEY";
            last = k->position() + k->length();
        }
        return done + out.substr(last);
    }
};

// Where two texts first differ, with a little context, so a failure says what changed.
static std::string firstDifference(const std::string& want, const std::string& got) {
    size_t i = 0;
    while (i < want.size() && i < got.size() && want[i] == got[i]) i++;
    size_t from = i > 60 ? i - 60 : 0;
    return "at byte " + std::to_string(i) + "\n  1.x: ..." + want.substr(from, 160) + "\n  2.x: ..." +
           got.substr(from, 160);
}

static void expectSame(const std::string& what, const std::string& want, const std::string& got) {
    if (want != got) fail(what + " differs " + firstDifference(want, got));
}

static std::vector<std::string> listFiles(const std::string& root, const std::string& rel = "") {
    std::vector<std::string> out, names;
    GDir* d = g_dir_open((root + "/" + rel).c_str(), 0, nullptr);
    if (!d) return out;
    while (const char* n = g_dir_read_name(d)) names.push_back(n);
    g_dir_close(d);
    std::sort(names.begin(), names.end());
    for (auto& n : names) {
        std::string r = rel.empty() ? n : rel + "/" + n;
        if (g_file_test((root + "/" + r).c_str(), G_FILE_TEST_IS_DIR)) {
            auto sub = listFiles(root, r);
            out.insert(out.end(), sub.begin(), sub.end());
        } else {
            out.push_back(r);
        }
    }
    return out;
}

static void removeTree(const std::string& path) {
    if (g_file_test(path.c_str(), G_FILE_TEST_IS_DIR)) {
        GDir* d = g_dir_open(path.c_str(), 0, nullptr);
        if (d) {
            while (const char* n = g_dir_read_name(d)) removeTree(path + "/" + n);
            g_dir_close(d);
        }
        g_rmdir(path.c_str());
    } else {
        g_unlink(path.c_str());
    }
}

static std::string lines(const std::vector<std::string>& v) {
    std::string s;
    for (auto& x : v) s += x + "\n";
    return s;
}

int main(int argc, char** argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: test_compat <project name>\n");
        return 2;
    }
    const std::string name = argv[1], tests = WM_TESTS_DIR;
    g_setenv("WM98_TODAY", "2026-12-14", TRUE);  // the date tests/tools/make_expected.py pins
    const std::string expected = tests + "/expected/" + name;
    Names norm;
    norm.media = tests + "/data/media";

    // ---- opening and saving
    norm.original = readFile(tests + "/data/projects/" + name + ".wm98");
    std::string text = replaceAll(norm.original, "@MEDIA@", norm.media);
    wm::Json project;
    try {
        project = wm::model::ensureDefaults(wm::Json::parse(text));
    } catch (const std::exception& ex) {
        fail(std::string("opening the project: ") + ex.what());
        return 1;
    }
    std::string saved = project.dump(1);
    expectSame("saved project", readFile(expected + "/saved.json"), norm(saved));
    try {
        std::string again = wm::model::ensureDefaults(wm::Json::parse(saved)).dump(1);
        expectSame("project saved a second time", saved, again);
    } catch (const std::exception& ex) {
        fail(std::string("reopening the saved project: ") + ex.what());
    }

    // ---- exporting
    gchar* tmp = g_dir_make_tmp("wm98-test-XXXXXX", nullptr);
    if (!tmp) {
        fail("can't make a temporary folder");
        return 1;
    }
    std::string site = tmp;
    g_free(tmp);
    try {
        wm::ExportResult r = wm::exportSite(project, site);
        std::vector<std::string> files = listFiles(site), pages;
        for (auto& f : files)
            if (f.size() > 5 && f.compare(f.size() - 5, 5, ".html") == 0 && f.find('/') == std::string::npos)
                pages.push_back(f);
        for (auto& p : pages) {  // sorted, like make_expected.py, so the picture numbers line up
            std::string want = readFile(expected + "/" + p);
            if (!want.empty() || g_file_test((expected + "/" + p).c_str(), G_FILE_TEST_EXISTS))
                expectSame(p, want, norm(readFile(site + "/" + p)));
        }
        std::vector<std::string> made;
        for (auto& f : files) made.push_back(norm(f));
        std::sort(made.begin(), made.end());
        expectSame("list of exported files", readFile(expected + "/files.txt"), lines(made));
        std::vector<std::string> warnings;
        for (auto& w : r.warnings) warnings.push_back(norm(w));
        expectSame("export warnings", readFile(expected + "/warnings.txt"), lines(warnings));
        int pictures = 0;
        for (auto& f : files) {
            bool picture = f.rfind("images/", 0) == 0;
            if (!picture) continue;
            wm::Image im;
            if (!wm::loadImage(site + "/" + f, im) || im.w <= 0 || im.h <= 0)
                fail("exported picture can't be read: " + f);
            pictures++;
        }
        printf("%s: %zu pages, %d pictures, %zu warnings checked\n", name.c_str(), pages.size(), pictures,
               r.warnings.size());
    } catch (const std::exception& ex) {
        fail(std::string("exporting: ") + ex.what());
    }
    removeTree(site);
    return failures ? 1 : 0;
}
