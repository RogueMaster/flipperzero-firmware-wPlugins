#!/usr/bin/env python3
"""Generate the screenshot gallery for GitHub Pages and the curated overview image.

    python3 tools/gen_gallery.py            # writes docs/index.html
    python3 tools/gen_gallery.py --poster   # also renders docs/overview.png with headless Chrome

Inputs: the 65 frames in docs/screenshots/ (written by tests/run_tests.sh) and the two
phone-page previews docs/phone_page_idle.png / docs/phone_page_busy.png.
Stdlib only (the poster step needs a local Chrome/Chromium, nothing else).

For GitHub Pages: repository Settings -> Pages -> Deploy from a branch -> main, folder /docs.
docs/index.html then becomes the site root and links to screenshots/ relatively.
"""
from __future__ import annotations

import html
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"
SHOTS = DOCS / "screenshots"

VERSION = "1.1"
# The launcher mark: the same 10x10 folder glyph as icon.png and the phone sender page.
ICON_PATH = (
    "M1 0h3v1H1ZM0 1h5v1H0ZM0 2h10v1H0ZM0 3h1v1H0ZM9 3h1v1H9ZM0 4h1v1H0ZM2 4h4v1H2ZM9 4h1v1H9"
    "ZM0 5h1v1H0ZM9 5h1v1H9ZM0 6h1v1H0ZM2 6h5v1H2ZM9 6h1v1H9ZM0 7h1v1H0ZM9 7h1v1H9ZM0 8h10v1H0Z"
)
FAVICON = (
    "data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 32 32'%3E"
    "%3Crect width='32' height='32' rx='7' fill='%23161513'/%3E"
    "%3Cpath transform='translate(2 2) scale(2.8)' fill='%23ff8200' d='"
    + ICON_PATH
    + "'/%3E%3C/svg%3E"
)

# Captions for screenshots 01..65 (the same names as the README screenshot index).
CAPTIONS = {
    1: "Main menu",
    2: "Browse root",
    3: "Browse, select mode",
    4: "Batch actions menu",
    5: "File item menu",
    6: "Folder item menu",
    7: "Page menu",
    8: "Select by extension",
    9: "Filter menu",
    10: "Quick access",
    11: "Quick item menu",
    12: "Search form",
    13: "Search in progress",
    14: "Search results",
    15: "Result item menu",
    16: "Storage analyzer, start",
    17: "Storage analyzer, scanning",
    18: "Storage summary",
    19: "Storage: largest files",
    20: "Largest file menu",
    21: "Storage: folders",
    22: "Storage: extensions",
    23: "Duplicate finder, start",
    24: "Duplicate finder, scanning",
    25: "Duplicate finder, summary",
    26: "Duplicate group menu",
    27: "Duplicate group",
    28: "Duplicate item menu",
    29: "Duplicate delete confirm",
    30: "Recycle bin",
    31: "Recycle item menu",
    32: "Recycle page menu",
    33: "Recycle delete confirm",
    34: "Text viewer",
    35: "Text viewer lines",
    36: "Text viewer menu",
    37: "Editor",
    38: "Editor menu",
    39: "Editor save confirm",
    40: "Editor discard confirm",
    41: "Hex view",
    42: "Hex view, ASCII off",
    43: "Hex viewer menu",
    44: "File info",
    45: "Folder info",
    46: "Favorites",
    47: "Favorites menu",
    48: "Recent files",
    49: "Recent menu",
    50: "Operation history",
    51: "History details",
    52: "Settings",
    53: "About, page 1",
    54: "About, page 2",
    55: "Progress",
    56: "Conflict dialog",
    57: "Replace confirmation",
    58: "Message",
    59: "Clipboard menu",
    60: "Receive: waiting for phone",
    61: "Receive: progress",
    62: "Receive: saved",
    63: "Receive: failed",
    64: "About, page 3 (receive, part 1)",
    65: "About, page 4 (receive, part 2)",
}

# Every frame, grouped for the gallery page: (anchor, heading, blurb, numbers).
GROUPS = [
    (
        "start",
        "Start",
        "One six-row menu on the launcher tile; every tool is a few presses away.",
        [1],
    ),
    (
        "browse",
        "Browse & quick access",
        "Folders and files with type icons, a six-row window and a scrollbar; Select Mode, filters and quick-access shortcuts.",
        [2, 3, 9, 10, 11],
    ),
    (
        "actions",
        "Actions & dialogs",
        "Hold OK for the item, batch and page menus; confirmations and the name-conflict dialog.",
        [4, 5, 6, 7, 8, 55, 56, 57, 58, 59],
    ),
    (
        "search",
        "Search",
        "Name, type, size and date filters, with the match shown as the search runs.",
        [12, 13, 14, 15],
    ),
    (
        "storage",
        "Storage Analyzer",
        "What fills the SD card: totals, largest files, folders by size and file types by extension.",
        [16, 17, 18, 19, 20, 21, 22],
    ),
    (
        "duplicates",
        "Duplicate Finder",
        "Content hashes find identical files, grouped so you choose which copy to keep.",
        [23, 24, 25, 26, 27, 28, 29],
    ),
    (
        "recycle",
        "Recycle Bin",
        "Deleted items wait in /ext/.file_manager_pro/recycle and can be restored in one press.",
        [30, 31, 32, 33],
    ),
    (
        "viewers",
        "Viewers & editor",
        "Text preview with line numbers and Find, a small text editor with save/discard confirmation, and a hex view with ASCII.",
        [34, 35, 36, 37, 38, 39, 40, 41, 42, 43],
    ),
    (
        "info",
        "File & folder info",
        "Path, size, type, permissions and timestamps.",
        [44, 45],
    ),
    (
        "organise",
        "Favorites, Recent & History",
        "Saved places, recently opened items, and the last 32 operations with their details.",
        [46, 47, 48, 49, 50, 51],
    ),
    (
        "settings",
        "Settings & About",
        "Hidden files, sort order, recycle bin, delete confirmation; About carries the phone-receive guide.",
        [52, 53, 54, 64, 65],
    ),
    (
        "receive",
        "Receive from Phone",
        "Files sent from a phone over Bluetooth LE into the open folder, verified with a 64-bit hash.",
        [60, 61, 62, 63],
    ),
]

# The curated compilation (docs/overview.png): 7 groups of 3 frames.
POSTER = [
    ("Browse & select", [(1, "Main menu"), (2, "Folder browser"), (3, "Select mode")]),
    (
        "Actions & safety",
        [
            (7, "Folder actions menu"),
            (4, "Batch actions, 3 selected"),
            (57, "Replace confirmation"),
        ],
    ),
    (
        "Search & storage",
        [(12, "Search form"), (18, "Storage Analyzer"), (21, "Folders by size")],
    ),
    (
        "Duplicates & recycle",
        [(25, "Duplicates found"), (27, "Duplicate group"), (30, "Recycle Bin")],
    ),
    ("View & edit", [(34, "Text viewer"), (37, "Text editor"), (41, "Hex view")]),
    (
        "Receive from Phone",
        [
            (60, "Waiting for the phone"),
            (61, "Receiving file 1 of 2"),
            (62, "Saved and verified"),
        ],
    ),
    ("Settings & info", [(52, "Settings"), (44, "File info"), (53, "About")]),
]

PHONE = [
    (
        "phone_page_idle.png",
        "Phone sender page",
        "Not connected: status, Connect, and the four setup steps.",
    ),
    (
        "phone_page_busy.png",
        "Phone sender page",
        "Sending the second of three files at 46%.",
    ),
]


# ---------------------------------------------------------------------------------------------
def shot_files() -> dict[int, str]:
    """Map frame number -> file name, and make sure CAPTIONS and GROUPS cover every frame."""
    found: dict[int, str] = {}
    for p in sorted(SHOTS.glob("*.png")):
        m = re.match(r"^(\d{2})_", p.name)
        if m:
            found[int(m.group(1))] = p.name
    assert sorted(found) == list(range(1, 66)), sorted(found)
    assert sorted(CAPTIONS) == list(
        range(1, 66)
    ), "CAPTIONS out of step with the frame numbers"
    grouped = sorted(n for _, _, _, nums in GROUPS for n in nums)
    assert grouped == list(range(1, 66)), "GROUPS must list every frame exactly once"
    return found


def mark(height: int = 34) -> str:
    return (
        '<svg viewBox="0 0 10 10" width="%d" height="%d" shape-rendering="crispEdges" aria-hidden="true" '
        'focusable="false"><path fill="#ff8200" d="%s"/></svg>'
        % (height, height, ICON_PATH)
    )


def esc(s: str) -> str:
    return html.escape(s, quote=True)


# ---------------------------------------------------------------------------------------------
GALLERY_CSS = """
:root { color-scheme: dark; --bg:#0d0c0b; --surface:#161513; --raised:#211f1c; --line:rgba(255,255,255,.08);
  --line-2:rgba(255,255,255,.16); --ink:#f3efe9; --dim:#aaa49b; --mute:#928d84; --accent:#ff8200; --on-accent:#1a1206;
  --r-card:16px; --r-ctl:10px; --ease:cubic-bezier(.2,.7,.2,1); }
*, *::before, *::after { box-sizing: border-box; }
html { scroll-behavior: smooth; scroll-padding-top: 16px; }
body { margin:0; background:var(--bg); color:var(--ink); font:15px/1.55 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif; -webkit-font-smoothing:antialiased; }
a { color:inherit; }
img { display:block; max-width:100%; height:auto; }
.wrap { max-width:1160px; margin:0 auto; padding:28px max(20px, env(safe-area-inset-right)) 48px max(20px, env(safe-area-inset-left)); }

.hero { display:flex; align-items:center; gap:18px; padding:8px 0 18px; }
.mark { flex:none; width:64px; height:64px; display:grid; place-items:center; background:var(--surface); border:1px solid var(--line); border-radius:16px; }
h1 { margin:0; font-size:32px; line-height:1.15; font-weight:600; letter-spacing:-.015em; }
h1 span { color:var(--accent); }
.lede { margin:6px 0 0; color:var(--dim); max-width:62ch; }
.chips { list-style:none; display:flex; flex-wrap:wrap; gap:8px; margin:0 0 18px; padding:0; }
.chips li { padding:5px 10px; border:1px solid var(--line); border-radius:8px; background:var(--surface); font:12.5px/1.4 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace; color:var(--dim); }
.chips li b { color:var(--ink); font-weight:600; }
.actions { display:flex; flex-wrap:wrap; gap:10px; margin:0 0 26px; }
.btn { display:inline-flex; align-items:center; min-height:44px; padding:0 18px; border-radius:var(--r-ctl); border:1px solid var(--line-2); background:var(--raised); color:var(--ink); font-weight:600; font-size:14.5px; text-decoration:none; transition:background-color .15s var(--ease), border-color .15s var(--ease); }
.btn:hover { background:#2a2723; border-color:rgba(255,255,255,.26); }
.btn.primary { background:var(--accent); border-color:var(--accent); color:var(--on-accent); }
.btn.primary:hover { background:#ff9024; border-color:#ff9024; }

.toc { display:flex; flex-wrap:wrap; gap:6px 8px; padding:14px 0 6px; margin:0 0 8px; border-top:1px solid var(--line); }
.toc a { padding:4px 10px; border-radius:8px; color:var(--dim); font-size:13px; text-decoration:none; border:1px solid transparent; }
.toc a:hover { color:var(--ink); border-color:var(--line); background:var(--surface); }

.poster { margin:14px 0 8px; border:1px solid var(--line); border-radius:var(--r-card); background:var(--surface); padding:10px; }
.poster img { border-radius:10px; }
.fine { color:var(--mute); font-size:12.5px; margin:0 0 10px; }

.group { margin:40px 0 0; }
.group h2 { display:flex; align-items:baseline; gap:10px; margin:0 0 4px; font-size:20px; font-weight:600; letter-spacing:-.01em; }
.group h2 i { flex:none; width:8px; height:8px; border-radius:2px; background:var(--accent); transform:translateY(-2px); }
.group h2 small { margin-left:auto; font:12px ui-monospace,SFMono-Regular,Menlo,Consolas,monospace; color:var(--mute); font-weight:400; }
.group p.blurb { margin:0 0 16px; color:var(--dim); max-width:78ch; }
.grid { display:grid; grid-template-columns:repeat(auto-fill, minmax(250px, 1fr)); gap:20px 20px; }
figure.shot { margin:0; }
figure.shot a.screen { display:block; border:1px solid var(--line-2); border-radius:10px; overflow:hidden; background:#1a1205; transition:border-color .15s var(--ease); }
figure.shot a.screen:hover { border-color:var(--accent); }
figure.shot img { width:100%; aspect-ratio:2/1; }
figure.shot figcaption { display:flex; gap:8px; align-items:baseline; margin-top:8px; font-size:13.5px; line-height:1.4; color:var(--dim); }
figure.shot figcaption .n { flex:none; font:11.5px ui-monospace,SFMono-Regular,Menlo,Consolas,monospace; color:var(--mute); }

#phone .duo { display:grid; grid-template-columns:repeat(auto-fit, minmax(220px, 260px)); gap:20px; }
#phone figure { margin:0; }
#phone img { border:1px solid var(--line-2); border-radius:14px; }
#phone figcaption { margin-top:8px; color:var(--dim); font-size:13.5px; }

footer { margin-top:48px; padding-top:18px; border-top:1px solid var(--line); color:var(--mute); font-size:12.5px; line-height:1.6; }
footer code { font:12px ui-monospace,SFMono-Regular,Menlo,Consolas,monospace; color:var(--dim); }
@media (max-width:560px) { h1 { font-size:26px; } .mark { width:52px; height:52px; } .mark svg { width:28px; height:28px; } .wrap { padding-top:20px; } }
@media (prefers-reduced-motion: reduce) { html { scroll-behavior:auto; } *, *::before, *::after { transition:none !important; } }
"""

GALLERY_JS = """
/* On GitHub Pages the site root is /docs, so repo files (dist/, tools/) are one level up in the
   repository rather than on this host. Point those links at the repository page when the page
   is served from <user>.github.io/<repo>/. Locally the relative hrefs work as written. */
(function () {
  if (!/\\.github\\.io$/.test(location.hostname)) return;
  var user = location.hostname.split(".")[0];
  var repo = location.pathname.split("/").filter(Boolean)[0];
  if (!user || !repo) return;
  document.querySelectorAll("a[data-repo-path]").forEach(function (a) {
    a.href = "https://github.com/" + user + "/" + repo + "/blob/main/" + a.getAttribute("data-repo-path");
  });
})();
"""


def build_gallery() -> str:
    shots = shot_files()
    total = len(GROUPS)
    out: list[str] = []
    w = out.append
    w("<!doctype html>")
    w('<html lang="en">')
    w("<head>")
    w('<meta charset="utf-8">')
    w(
        '<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">'
    )
    w('<meta name="theme-color" content="#0d0c0b">')
    w("<title>File Manager Pro &mdash; screenshots</title>")
    w(
        '<meta name="description" content="Screenshots of File Manager Pro, a standalone file manager for Flipper Zero on Momentum firmware.">'
    )
    w('<link rel="icon" href="%s">' % FAVICON)
    w("<style>%s</style>" % GALLERY_CSS)
    w("</head>")
    w("<body>")
    w('<div class="wrap">')
    w('<header class="hero">')
    w('<span class="mark">%s</span>' % mark(36))
    w("<div><h1>File Manager <span>Pro</span></h1>")
    w(
        '<p class="lede">A standalone file manager for Flipper Zero on Momentum firmware: browse, copy, move, '
        "recycle, search, analyse storage, find duplicates, view, edit, and receive files from a phone over Bluetooth LE.</p></div>"
    )
    w("</header>")
    w('<ul class="chips">')
    w(
        "<li><b>65</b> screens</li><li><b>128 &times; 64</b>, 1-bit</li><li>Flipper Zero &middot; Momentum <b>API 87.1</b></li>"
        "<li>Version <b>%s</b></li><li><b>143,248</b> bytes</li>" % VERSION
    )
    w("</ul>")
    w('<div class="actions">')
    w(
        '<a class="btn primary" href="../dist/file_manager_pro.fap" data-repo-path="dist/file_manager_pro.fap">Download the FAP</a>'
    )
    w(
        '<a class="btn" href="../tools/phone/fmp_receive.html" data-repo-path="tools/phone/fmp_receive.html">Phone sender page</a>'
    )
    w('<a class="btn" href="overview.png">Overview image</a>')
    w("</div>")
    w('<nav class="toc" aria-label="Sections">')
    for anchor, title, _blurb, _nums in GROUPS:
        w('<a href="#%s">%s</a>' % (anchor, esc(title)))
    w('<a href="#phone">Phone page</a>')
    w("</nav>")

    w('<section class="poster" aria-label="Overview">')
    w(
        '<a href="overview.png"><img src="overview.png" width="1264" alt="Overview poster: 21 of the 65 screens, grouped from Browse &amp; select to Settings &amp; info"></a>'
    )
    w("</section>")
    w(
        '<p class="fine">Every frame is rendered by the app&rsquo;s own drawing code through the 128&times;64 host test canvas '
        "(same pixels as the device, shown 3&times; larger in the Flipper&rsquo;s orange). They are not photographs of hardware, "
        "and the storage figures show the host disk used by the test fixtures.</p>"
    )

    for anchor, title, blurb, nums in GROUPS:
        w('<section class="group" id="%s">' % anchor)
        w(
            "<h2><i></i>%s<small>%s</small></h2>"
            % (
                esc(title),
                (
                    "%02d&ndash;%02d" % (nums[0], nums[-1])
                    if len(nums) > 1
                    else "%02d" % nums[0]
                ),
            )
        )
        w('<p class="blurb">%s</p>' % esc(blurb))
        w('<div class="grid">')
        for n in nums:
            name = shots[n]
            cap = CAPTIONS[n]
            w(
                '<figure class="shot"><a class="screen" href="screenshots/%s"><img src="screenshots/%s" width="384" height="192" loading="lazy" alt="%s: %s"></a>'
                '<figcaption><span class="n">%02d</span><span>%s</span></figcaption></figure>'
                % (
                    name,
                    name,
                    esc(cap),
                    "screen %02d of File Manager Pro" % n,
                    n,
                    esc(cap),
                )
            )
        w("</div>")
        w("</section>")

    w('<section class="group" id="phone">')
    w("<h2><i></i>Phone sender page<small>2 views</small></h2>")
    w(
        '<p class="blurb">The page the phone opens (Chrome or Edge, one self-contained HTML file). Shown at 390&times;844 like a phone held upright.</p>'
    )
    w('<div class="duo">')
    for fname, title, cap in PHONE:
        w(
            '<figure><a href="%s"><img src="%s" width="390" height="844" loading="lazy" alt="%s: %s"></a><figcaption>%s: %s</figcaption></figure>'
            % (fname, fname, esc(title), esc(cap), esc(title), esc(cap))
        )
    w("</div>")
    w("</section>")

    w("<footer>")
    w(
        "File Manager Pro %s for Flipper Zero on Momentum firmware. Screens rendered by the host test suite "
        "(<code>sh tests/run_tests.sh</code>) into <code>docs/screenshots/</code>; this page and "
        "<code>docs/overview.png</code> are generated by <code>tools/gen_gallery.py</code>."
        % VERSION
    )
    w("</footer>")
    w("</div>")
    w("<script>%s</script>" % GALLERY_JS)
    w("</body>")
    w("</html>")
    return "\n".join(out) + "\n"


# ---------------------------------------------------------------------------------------------
POSTER_CSS = """
:root { --bg:#0d0c0b; --surface:#161513; --line:rgba(255,255,255,.09); --line-2:rgba(255,255,255,.16); --ink:#f3efe9; --dim:#aaa49b; --mute:#928d84; --accent:#ff8200; }
* { box-sizing:border-box; }
html, body { margin:0; background:var(--bg); }
body { width:1264px; color:var(--ink); font:15px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif; -webkit-font-smoothing:antialiased; }
.poster { padding:36px 36px 34px; }
header.top { display:flex; align-items:center; gap:18px; padding-bottom:24px; margin-bottom:30px; border-bottom:1px solid var(--line); }
.top .mark { flex:none; width:64px; height:64px; display:grid; place-items:center; background:var(--surface); border:1px solid var(--line-2); border-radius:16px; }
.top h1 { margin:0; font-size:32px; line-height:1.12; font-weight:600; letter-spacing:-.015em; }
.top h1 span { color:var(--accent); }
.top p { margin:5px 0 0; color:var(--dim); font-size:15.5px; }
.top .ver { margin-left:auto; text-align:right; font:13px/1.55 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace; color:var(--mute); }
.top .ver b { display:block; color:var(--ink); font-weight:600; font-size:15px; }
section.group { margin:0 0 30px; }
section.group h2 { display:flex; align-items:center; gap:10px; margin:0 0 12px; font-size:14px; font-weight:600; color:var(--ink); letter-spacing:.01em; }
section.group h2 i { flex:none; width:8px; height:8px; border-radius:2px; background:var(--accent); }
section.group h2 span { font:12px ui-monospace,SFMono-Regular,Menlo,Consolas,monospace; font-weight:400; color:var(--mute); }
section.group h2::after { content:""; flex:1; height:1px; background:var(--line); margin-left:8px; }
.grid { display:grid; grid-template-columns:repeat(3, 384px); gap:20px; }
figure { margin:0; }
.screen { display:block; border:1px solid var(--line-2); border-radius:10px; overflow:hidden; background:#1a1205; line-height:0; }
.screen img { display:block; width:384px; height:192px; }
figcaption { display:flex; gap:8px; align-items:baseline; margin-top:9px; font-size:14px; font-weight:500; color:var(--ink); }
figcaption .n { flex:none; font:12px ui-monospace,SFMono-Regular,Menlo,Consolas,monospace; font-weight:400; color:var(--accent); }
footer.bottom { display:flex; justify-content:space-between; gap:20px; padding-top:16px; border-top:1px solid var(--line); color:var(--mute); font-size:12.5px; }
"""


def build_poster() -> str:
    shots = shot_files()
    out: list[str] = []
    w = out.append
    w("<!doctype html>")
    w('<html lang="en"><head><meta charset="utf-8">')
    w('<meta name="viewport" content="width=1264">')
    w("<title>File Manager Pro - overview</title>")
    w("<style>%s</style></head>" % POSTER_CSS)
    w('<body><div class="poster">')
    w('<header class="top"><span class="mark">%s</span>' % mark(40))
    w(
        "<div><h1>File Manager <span>Pro</span></h1>"
        "<p>A standalone file manager for Flipper Zero &middot; 21 of the 65 screens</p></div>"
    )
    w(
        '<div class="ver"><b>Version %s</b>Momentum firmware<br>128 &times; 64, 1-bit</div>'
        % VERSION
    )
    w("</header>")
    count = 0
    for title, items in POSTER:
        lo, hi = items[0][0], items[-1][0]
        nums = " &nbsp; ".join("%02d" % n for n, _ in items)
        w(
            '<section class="group"><h2><i></i>%s<span>%s</span></h2><div class="grid">'
            % (esc(title), nums)
        )
        for n, cap in items:
            name = shots[n]
            uri = (SHOTS / name).as_uri()
            w(
                '<figure><span class="screen"><img src="%s" width="384" height="192" alt="%s"></span>'
                '<figcaption><span class="n">%02d</span><span>%s</span></figcaption></figure>'
                % (uri, esc(cap), n, esc(cap))
            )
            count += 1
        w("</div></section>")
    w(
        '<footer class="bottom"><span>Rendered by the app&rsquo;s own drawing code through the 128&times;64 test canvas, shown 3&times; larger.</span>'
        "<span>All 65 screens: docs/screenshots/</span></footer>"
    )
    w("</div></body></html>")
    assert count == 21, count
    return "\n".join(out) + "\n"


def find_chrome() -> str | None:
    candidates = [
        os.environ.get("CHROME"),
        "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
        "/Applications/Chromium.app/Contents/MacOS/Chromium",
        shutil.which("google-chrome"),
        shutil.which("chromium"),
        shutil.which("chromium-browser"),
        shutil.which("chrome"),
    ]
    for c in candidates:
        if c and Path(c).exists():
            return c
    return None


def render_poster(chrome: str, target: Path) -> tuple[int, int]:
    """Two-pass headless Chrome render: measure the page height, then screenshot the poster at 2x."""
    page = build_poster()
    with tempfile.TemporaryDirectory(prefix="fmp-poster-") as tmp:
        src = Path(tmp) / "poster.html"
        probe = page.replace(
            "</body>",
            "<script>window.addEventListener('load', function () {"
            " document.documentElement.setAttribute('data-h', document.documentElement.scrollHeight); });</script></body>",
        )
        src.write_text(probe, encoding="utf-8")
        prof = str(Path(tmp) / "profile")
        base = [
            chrome,
            "--headless=new",
            "--disable-gpu",
            "--hide-scrollbars",
            "--allow-file-access-from-files",
            "--user-data-dir=" + prof,
            "--window-size=1264,900",
            "--virtual-time-budget=2500",
        ]
        dom = subprocess.run(
            base + ["--dump-dom", src.as_uri()],
            capture_output=True,
            text=True,
            timeout=120,
        ).stdout
        m = re.search(r'data-h="(\d+)"', dom)
        if not m:
            raise SystemExit(
                "could not measure the poster height (headless Chrome produced no layout)"
            )
        height = int(m.group(1))
        src.write_text(page, encoding="utf-8")
        png = Path(tmp) / "overview.png"
        subprocess.run(
            [
                chrome,
                "--headless=new",
                "--disable-gpu",
                "--hide-scrollbars",
                "--allow-file-access-from-files",
                "--user-data-dir=" + prof,
                "--force-device-scale-factor=2",
                "--window-size=1264,%d" % height,
                "--virtual-time-budget=2500",
                "--screenshot=" + str(png),
                src.as_uri(),
            ],
            capture_output=True,
            text=True,
            timeout=180,
            check=True,
        )
        shutil.copyfile(png, target)
    return 1264 * 2, height * 2


# ---------------------------------------------------------------------------------------------
def main(argv: list[str]) -> int:
    shots = shot_files()
    page = build_gallery()
    (DOCS / "index.html").write_text(page, encoding="utf-8")
    print(
        "wrote %s (%d bytes, %d screens in %d groups)"
        % (DOCS / "index.html", len(page), len(shots), len(GROUPS))
    )
    if "--poster" in argv:
        chrome = find_chrome()
        if not chrome:
            print(
                "poster: no Chrome/Chromium found; set CHROME=/path/to/chrome",
                file=sys.stderr,
            )
            return 1
        w, h = render_poster(chrome, DOCS / "overview.png")
        print("wrote %s (%dx%d px, 2x scale)" % (DOCS / "overview.png", w, h))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
