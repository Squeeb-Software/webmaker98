# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Libre Life
"""Records what WebMaker 98 1.x does with each test project, for tests/test_compat.cpp to compare.

    python3 tests/tools/make_expected.py <folder holding a 1.x webmaker98 package>

for example a checkout of the v1.2.0 tag (needs Pillow). For each tests/data/projects/NAME.wm98 it
writes tests/expected/NAME/:
    saved.json     the project as 1.x saves it after opening it (ensure_defaults + json.dump)
    warnings.txt   the export warnings, one per line
    files.txt      every file the export made
    *.html         the exported pages
Paths under tests/data/media are written as @MEDIA@, and the hashed picture names (wm_0123456789)
are numbered in order of appearance, because they depend on where the files are and when they
were last changed. Hit counter keys made up while opening the project (they are random) become
wm-NEWKEY.
"""
import datetime, json, os, re, shutil, sys, tempfile

sys.path.insert(0, sys.argv[1])
from webmaker98 import export, model  # noqa: E402

# Countdowns write the number of days left into the page, so the date is pinned; tests/test_compat.cpp
# sets the same date through WM98_TODAY.
TODAY = datetime.date(2026, 12, 14)


class PinnedDate(datetime.date):
    @classmethod
    def today(cls):
        return TODAY


class PinnedDatetime:
    date = PinnedDate

    def __getattr__(self, name):
        return getattr(datetime, name)


model.datetime = PinnedDatetime()

TESTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
MEDIA = os.path.normpath(os.path.join(TESTS, "data", "media"))


class Names:
    """wm_<hash> -> wm_IMG001, in order of first appearance."""

    def __init__(self, original):
        self.map = {}
        self.original = original  # the project file, to tell new counter keys from saved ones

    def __call__(self, text):
        def sub(mo):
            return self.map.setdefault(mo.group(0), "wm_IMG%03d" % (len(self.map) + 1))
        text = re.sub(r"wm_[0-9a-f]{10}", sub, text.replace(MEDIA, "@MEDIA@"))
        return re.sub(r"wm-[0-9a-f]{24}", lambda mo: mo.group(0) if mo.group(0) in self.original else "wm-NEWKEY", text)


def main():
    for fn in sorted(os.listdir(os.path.join(TESTS, "data", "projects"))):
        if not fn.endswith(".wm98"):
            continue
        name = fn[:-5]
        with open(os.path.join(TESTS, "data", "projects", fn), encoding="utf-8") as f:
            original = f.read()
        proj = model.ensure_defaults(json.loads(original.replace("@MEDIA@", MEDIA)))
        norm = Names(original)
        out = os.path.join(TESTS, "expected", name)
        shutil.rmtree(out, ignore_errors=True)
        os.makedirs(out)
        with open(os.path.join(out, "saved.json"), "w", encoding="utf-8") as f:
            f.write(norm(json.dumps(proj, indent=1)))
        site = tempfile.mkdtemp()
        try:
            _index, _files, warnings = export.export_site(proj, site)
            pages = sorted(p for p in os.listdir(site) if p.endswith(".html"))
            for p in pages:
                with open(os.path.join(site, p), encoding="utf-8") as f:
                    html = norm(f.read())
                with open(os.path.join(out, p), "w", encoding="utf-8") as f:
                    f.write(html)
            made = []
            for root, _dirs, files in os.walk(site):
                for x in files:
                    made.append(norm(os.path.relpath(os.path.join(root, x), site)))
            with open(os.path.join(out, "files.txt"), "w", encoding="utf-8") as f:
                f.write("".join(x + "\n" for x in sorted(made)))
            with open(os.path.join(out, "warnings.txt"), "w", encoding="utf-8") as f:
                f.write("".join(norm(w) + "\n" for w in warnings))
        finally:
            shutil.rmtree(site)
        print(name, len(pages), "pages,", len(warnings), "warnings")


main()
