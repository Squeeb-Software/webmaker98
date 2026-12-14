# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Libre Life
"""Makes the test projects in tests/data/projects with WebMaker 98 1.x's own model code.

    python3 tests/tools/make_projects.py <folder holding a 1.x webmaker98 package>

for example a checkout of the v1.2.0 tag. Picture paths are written as @MEDIA@/..., which the tests
replace with the real tests/data/media folder. Rerunning gives new element ids, so the expected
output (tests/tools/make_expected.py) has to be remade afterwards.
"""
import json, os, sys, copy
sys.path.insert(0, sys.argv[1])
from webmaker98 import model as m
M = "@MEDIA@"
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "projects")
proj = m.new_project(True)
home = proj["pages"][0]
home.update(layout="top-left", side_pattern="stars", side_edge="ridge")
y = [900]
def add(page, kind, **kw):
    el = m.new_element(kind, 20, y[0]); y[0] += 50
    el.update(kw); page["elements"].append(el); return el
pg2 = m.new_page("Fancy Stuff!", "Inferno"); proj["pages"].append(pg2)
pg2.update(bg_image=M + "/a/my pic.png", bg_mode="fill", bg_fixed=True, layout="right", side_edge="solid",
           side_pattern="nebula", effect="sparkles + snow")
pg3 = m.new_page("index", "Cloud Nine"); proj["pages"].append(pg3); pg3.update(layout="top", side_edge="none", bg_mode="tile-y")
menu = m.new_page("Menu", "Classic Grey"); menu["role"] = "menu"; proj["pages"].append(menu)
add(menu, "navbar", orientation="vertical")
blog = m.new_page("My Blog", "Sweetheart"); blog["role"] = "blog"; proj["pages"].append(blog)
for i, d in enumerate(["2026-01-05", "2026-03-01", "", "2026-03-01", "bad"]):
    p = m.new_page("Post %d" % i, "Sweetheart"); p["blog"] = blog["id"]; p["date"] = d; proj["pages"].append(p)
    add(p, "heading", text="Post %d" % i, post_role="title")
    add(p, "text", text=("word " * (10 + 5 * i)).strip())
for eff in m.HEADING_EFFECTS:
    add(home, "heading", effect=eff, text="Hi <there> & 'you' ★ x", color="" if eff != "glow" else "#ff0000")
add(home, "text", text="Plain\nlines & <b>", bg="#ffffff", font="Comic Sans MS", italic=True)
add(home, "text", text="Bold link", rich=[["Bold", {"b": True, "i": True, "u": True}], [" ", {}],
                                          ["link", {"link": "page:" + pg2["id"]}]])
add(home, "text", text="mismatch", rich=[["other", {"b": True}]], size="17")
add(home, "image", src=M + "/a/my pic.png", link="http://example.com", border=3, alt="A \"pic\"")
add(home, "image", src=M + "/b/my pic.png", filter="web216", frame="polaroid", crop=[0.1, 0, 0.9, 1], rotate=90)
add(home, "image", src=M + "/a/missing.png")
add(home, "image", src="")
add(home, "image", src=M + "/a/flower.gif", flip_h=True)
for art_name in ["star", "globe", "mail", "nonexistent"]:
    add(home, "clipart", art=art_name, link="page:" + pg3["id"])
for st in m.LINK_STYLES:
    add(home, "link", style=st, target="page:" + blog["id"])
add(home, "link", target="http://", color="#123456", style="button")
add(home, "link", target="  https://x.org/?a=1&b=2 ", style="neon", color="#00ff00")
for d in m.MARQUEE_DIRS:
    add(home, "marquee", direction=d, bg="#000000" if d == "left" else "", speed=3.7)
add(home, "blink", align="right")
for st in ["rainbow", "groove", "dots", "zigzag", "flames", "stars", "barbed"]:
    add(home, "hr", style=st, h=13)
add(home, "construction", text="Work & stuff")
add(home, "counter", mode="fixed number", number=1234, digits=8, style="odometer")
add(home, "counter", count_once=True, number=-5, h=100)
add(home, "counter", counter_key="")
add(home, "navbar", style="text")
for b in ["webmaker", "800x600", "y2k", "linux", "nope"]:
    add(home, "badge", preset=b, link="mailto:me@example.com")
add(home, "email", address="a&b@example.com", h=20)
add(home, "music", src=M + "/a/tune.mid", autoplay=False)
add(home, "music", src="")
for bd in ["outset", "none", "dashed"]:
    add(home, "box", border=bd, text="Box text", bg="" if bd == "dashed" else "#c0c0c0", border_width=0 if bd == "dashed" else 4)
add(home, "wordart", link="page:" + pg2["id"])
add(home, "wordart", text="It's \"quoted\"", shape="wave", fill="custom", depth="shadow")
add(home, "window", draggable=False, buttons=False, title_color="#ff8800", title="Win <1>")
add(home, "window", title_color="", body_bg="")
for b in m.TABLE_BORDERS:
    add(home, "table", border=b, header=(b != "thin"), stripe="" if b == "none" else "#eeeeee", bg="" if b == "none" else "#ffffff")
add(home, "table", cells=[["a", "b\nc"], [""], [1, None]], header_color="", header_bg="")
add(home, "list", bullet="number", items="one\ntwo & three\n\nfour")
add(home, "list", bullet="flame", size=21)
add(home, "list", size=7)
add(home, "countdown")
add(home, "countdown", style="green", date="2030-01-01", after="days to go", align="left")
add(home, "countdown", show="days + time", date="2030-06-01")
add(home, "countdown", date="")
add(home, "countdown", date="2001-01-01", done="Done <now>")
add(home, "countdown", style="odometer", date="2026-12-15")
add(home, "gallery", pictures=[M + "/a/my pic.png", "", M + "/b/my pic.png", M + "/a/flower.gif", M + "/nope.png", M + "/b/sky.gif"], frame="sunken", bg="#ffffff")
add(home, "gallery", pictures=[M + "/b/sky.gif"], frame="none", columns=1)
add(home, "gallery", pictures=[])
add(home, "bloglist")
add(home, "bloglist", count="newest 3", show_date=False, bullet="number", blog="nope")
add(home, "bloglist", date_style="03/12/2026", excerpt=False, size=7, color="#ff0000")
add(home, "webring", prev="page:" + pg2["id"], next="http://", home="ring.html")
h = add(home, "heading", text="hidden"); h["hidden"] = True
add(pg2, "text", text="Second page")
add(pg3, "bloglist", blog=blog["id"])
proj["frames"] = "left"


def save(project, name):
    with open(os.path.join(OUT, name + ".wm98"), "w", encoding="utf-8") as f:
        json.dump(project, f, indent=1)


save(proj, "everything-frames-left")
p2 = copy.deepcopy(proj); p2["frames"] = "top"; p2["frame_border"] = False
save(p2, "everything-frames-top")
p3 = copy.deepcopy(proj); p3["frames"] = "off"
save(p3, "everything-no-frames")

# An early-style file: only the basic keys, plus a guestbook (an element 1.2 dropped)
old = {"pages": [
    {"id": "p1", "title": "My Home Page", "elements": [
        {"id": "e1", "type": "heading", "x": 40, "y": 30, "w": 500, "h": 60, "text": "Welcome!!"},
        {"id": "e2", "type": "text", "x": 40, "y": 110, "w": 400, "h": 80, "text": "Hello & welcome to my page"},
        {"id": "e3", "type": "guestbook", "x": 40, "y": 220, "w": 300, "h": 200, "title": "Sign my guestbook!"},
        {"id": "e4", "type": "image", "x": 360, "y": 220, "w": 48, "h": 48, "src": M + "/a/my pic.png"},
        {"id": "e5", "type": "marquee", "x": 40, "y": 440, "w": 500, "h": 30, "text": "Thanks 4 visiting"},
    ]},
    {"id": "p2", "title": "Links", "elements": [
        {"id": "e6", "type": "link", "x": 40, "y": 40, "w": 200, "h": 30, "text": "Back home", "target": "page:p1"},
    ]},
]}
save(old, "old-minimal")
