// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// webmaker98 [site.wm98]                 open the editor
// webmaker98 --export SITE.wm98 OUTDIR   make the web pages without opening a window
// webmaker98 --export-sample OUTDIR      export the example site (used by the release checks)
#include <glib.h>

#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

#include "core/imageio.h"
#include "core/json.h"
#include "site/art.h"
#include "site/exporter.h"
#include "site/model.h"
#include "version.h"

namespace wm::gui {
int runApp(int argc, char** argv);
}

static int exportTo(const wm::Json& project, const std::string& out) {
    try {
        auto r = wm::exportSite(project, out);
        printf("%zu page(s) written to %s\n", r.files.size(), out.c_str());
        for (auto& w : r.warnings) fprintf(stderr, "warning: %s\n", w.c_str());
        return 0;
    } catch (const std::exception& ex) {
        fprintf(stderr, "Export failed: %s\n", ex.what());
        return 1;
    }
}

int main(int argc, char** argv) {
    if (argc > 1 && (!strcmp(argv[1], "--version") || !strcmp(argv[1], "-v"))) {
        printf("WebMaker 98 %s\n", WM_VERSION);
        return 0;
    }
    if (argc > 1 && (!strcmp(argv[1], "--help") || !strcmp(argv[1], "-h"))) {
        printf("Usage:\n"
               "  webmaker98 [SITE.wm98]                open the editor\n"
               "  webmaker98 --export SITE.wm98 OUTDIR  export a saved site as web pages\n"
               "  webmaker98 --export-sample OUTDIR     export the example site\n"
               "  webmaker98 --version\n");
        return 0;
    }
    if (argc == 4 && !strcmp(argv[1], "--icon")) {  // used by the build: the app icon at SIZE pixels
        int size = atoi(argv[2]);
        if (size < 8 || size > 1024) return 2;
        wm::Image globe = wm::art::clipart("globe").frames.at(0).convert(wm::Mode::RGBA);
        wm::Image icon = globe.resize(size, size, size >= 64 ? wm::Filter::Nearest : wm::Filter::Lanczos);
        std::string err;
        if (!wm::savePng(icon, argv[3], &err)) {
            fprintf(stderr, "Couldn't write %s: %s\n", argv[3], err.c_str());
            return 1;
        }
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "--export")) {
        if (argc != 4) {
            fprintf(stderr, "Usage: webmaker98 --export SITE.wm98 OUTDIR\n");
            return 2;
        }
        gchar* raw = nullptr;
        gsize len = 0;
        GError* err = nullptr;
        if (!g_file_get_contents(argv[2], &raw, &len, &err)) {
            fprintf(stderr, "Couldn't open that file: %s\n", err->message);
            g_error_free(err);
            return 1;
        }
        std::string text(raw, len);
        g_free(raw);
        wm::Json project;
        try {
            project = wm::Json::parse(text);
            if (!project.isObject() || !project.get("pages").truthy()) throw std::runtime_error("no pages");
            project = wm::model::ensureDefaults(project);
        } catch (const std::exception& ex) {
            fprintf(stderr, "Couldn't open that file: %s\n", ex.what());
            return 1;
        }
        return exportTo(project, argv[3]);
    }
    if (argc > 1 && !strcmp(argv[1], "--export-sample")) {
        if (argc != 3) {
            fprintf(stderr, "Usage: webmaker98 --export-sample OUTDIR\n");
            return 2;
        }
        return exportTo(wm::model::newProject(true), argv[2]);
    }
    return wm::gui::runApp(argc, argv);
}
