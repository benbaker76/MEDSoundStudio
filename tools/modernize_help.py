#!/usr/bin/env python3
"""Makes MED's help look like the new MED: reads the help as converted
(app/data/help-original: the CHMs through chm2web / Aspose, MED's own htm
pages, the decompiled FAQ) and writes app/data/help, same files and folders
(so every link and picture still works), each page rebuilt on one template:

  * a header bar with OctaMED's octagon and the help's books;
  * the page's own text, cleaned: <font>, colours, spacer pictures, layout
    tables and the converters' chrome go; headings, emphasis, lists, real
    tables, pictures and links stay;
  * MED Main Help: its contents tree (from index.html) as a sidebar
    (main/toc.js, drawn by assets/help.js, the page marked), Previous / Next
    in the tree's order;
  * the one-page guides (HighLife, VST): "On this page" from their headings;
  * assets/help.css: the app's palette, dark or light as the system is.

    .venv/bin/python tools/modernize_help.py      (needs beautifulsoup4)
"""
import html
import json
import os
import re
import shutil

from bs4 import BeautifulSoup, Comment, NavigableString, Tag
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "app", "data", "help-original")
OUT = os.path.join(ROOT, "app", "data", "help")
ICON = os.path.join(ROOT, "art", "med-icon.svg")

BOOKS = [   # folder, entry page, title, what it is
    ("main", "index.html", "MED Main Help", "Everything about MED SoundStudio: modules, playing, editing, samples, MIDI"),
    ("highlife", "HighLifeHelp.html", "HighLife Sampler", "discoDSP's HighLife sampler as MED's instruments"),
    ("highlife-instruments", "highlifeins.html", "HighLife Instruments", "Creating HighLife instruments, step by step"),
    ("vsti-host", "VSTiHost.html", "VSTi Host", "Using VST instruments in MED"),
    ("vst-effects", "vstefx.html", "VST Effects", "Using VST effects in MED"),
    ("faq", "getstarted.htm", "FAQ & General Info", "Getting started, commands, keys and questions"),
    ("htm", "shortcuts.htm", "Shortcut Keys", "MED's keyboard shortcuts and other notes"),
]

KEEP_TAGS = {"kbd", "a", "b", "strong", "i", "em", "u", "br", "p", "h1", "h2", "h3", "h4", "h5", "h6", "ul", "ol",
             "li", "table", "thead", "tbody", "tr", "td", "th", "img", "pre", "code", "blockquote", "sub", "sup",
             "dl", "dt", "dd", "hr", "div"}
DROP_TAGS = {"script", "style", "basefont", "meta", "link", "title", "head", "noscript", "map", "area", "iframe",
             "object", "embed", "form", "input", "select", "button"}
KEEP_ATTRS = {"a": {"href", "name", "id", "target"}, "img": {"src", "alt", "width", "height", "class"},
              "td": {"colspan", "rowspan"}, "th": {"colspan", "rowspan"}, "ol": {"start"}}
CHROME_IMAGES = re.compile(r"(spacer|bg_|back\.gif|next\.gif|home\.gif|active_|pic_bg|^\d+\.gif$|/\d+\.gif$)", re.I)


def esc(s):
    return html.escape(s, quote=True)


# ---------------------------------------------------------------- cleaning

def text_of(tag):
    return re.sub(r"\s+", " ", tag.get_text(" ", strip=True)).strip()


def is_layout_table(t):
    """A table used for layout: one cell per row, or one row of one cell."""
    rows = t.find_all("tr", recursive=False) or [r for b in t.find_all(["tbody", "thead"], recursive=False)
                                                 for r in b.find_all("tr", recursive=False)]
    if not rows:
        return True
    cells = [len(r.find_all(["td", "th"], recursive=False)) for r in rows]
    if max(cells) <= 1:
        return True
    # rows of text beside spacer columns: layout too
    texts = [c for r in rows for c in r.find_all(["td", "th"], recursive=False) if text_of(c) or c.find("img")]
    return len(texts) <= 1


def headingize(soup):
    """MED's headings are bold, coloured, short paragraphs (chm2web, the
    1990s pages): the first becomes h1, later ones h2."""
    first = True
    for p in soup.find_all(["p", "div"]):
        t = text_of(p)
        if not t or len(t) > 90:
            continue
        bold = p.find(["b", "strong"])
        coloured = p.find("font", attrs={"color": True}) or p.find("font", attrs={"size": re.compile(r"^[3-7]$")})
        if bold and coloured and text_of(bold) == t:
            p.name = "h1" if first else "h2"
            p.attrs = {}
            for inner in p.find_all(["b", "strong", "font", "span"]):
                inner.unwrap()
            first = False
        elif first and bold and text_of(bold) == t and p.find_previous(["p", "h1", "h2"]) is None:
            p.name = "h1"
            p.attrs = {}
            for inner in p.find_all(["b", "strong", "font", "span"]):
                inner.unwrap()
            first = False


def clean(node):
    """The page's text without the 1990s / converter styling."""
    for c in node.find_all(string=lambda s: isinstance(s, Comment)):
        c.extract()
    for t in node.find_all(DROP_TAGS):
        t.decompose()
    # chm2web's credit line and the like
    for a in node.find_all("a", href=re.compile(r"chm2web|aklabs|mycoolproduct", re.I)):
        tbl = a.find_parent("table")
        (tbl or a).decompose()
    for img in node.find_all("img"):
        src = img.get("src", "")
        if CHROME_IMAGES.search(src) or img.get("width") in ("1",) or img.get("height") in ("1",):
            img.decompose()
    headingize(node)
    # whole sections in bold (the 1990s pages): plain text again
    for b in node.find_all(["b", "strong"]):
        if b.parent is not None and (b.find("br") or len(text_of(b)) > 120):
            b.unwrap()
    # layout tables: their cells' contents, in order
    for t in reversed(node.find_all("table")):
        if t.parent is None:
            continue
        if is_layout_table(t):
            for cell in t.find_all(["td", "th"]):
                cell.name = "div"
                cell.attrs = {}
            for x in t.find_all(["tr", "tbody", "thead"]):
                x.unwrap()
            t.name = "div"
            t.attrs = {}
        else:
            t.attrs = {"class": "data"}
    for t in node.find_all(True):
        if t.name in ("center",):
            t.name = "div"
        if t.name not in KEEP_TAGS:
            t.unwrap()
            continue
        allowed = KEEP_ATTRS.get(t.name, set())
        t.attrs = {k: v for k, v in t.attrs.items() if k in allowed}
        if t.name == "img":
            t["loading"] = "lazy"
            if not t.get("alt"):
                t["alt"] = ""
        if t.name == "a" and t.get("href", "").startswith("http"):
            t["target"] = "_blank"
            t["rel"] = "noopener"
    # empty paragraphs and wrappers; leading indentation
    for _ in range(3):
        for t in node.find_all(["p", "div", "b", "i", "strong", "em", "u"]):
            if not text_of(t) and not t.find(["img", "table", "hr", "br"]):
                t.decompose()
        for t in node.find_all("div"):
            if len(t.contents) == 1 and isinstance(t.contents[0], Tag) and t.contents[0].name in ("div", "table", "p"):
                t.unwrap()
    for s in node.find_all(string=True):
        if isinstance(s, NavigableString) and not isinstance(s, Comment):
            t = re.sub(r"(?<!')MED [Ss]oundstudio", "MED SoundStudio", str(s))
            s.replace_with(t.replace("\xa0\xa0\xa0", " ").replace("\xa0\xa0", " "))
    return node


def size_images(node, page_dir):
    for img in node.find_all("img"):
        src = img.get("src", "")
        if src.startswith(("http:", "https:", "data:")):
            continue
        path = os.path.normpath(os.path.join(page_dir, src.split("?")[0]))
        if not os.path.exists(path):
            img.decompose()   # not in the help (a picture the CHM never had)
            continue
        try:
            with Image.open(path) as im:
                w, h = im.size
        except Exception:
            continue
        if w <= 4 or h <= 4:
            img.decompose()
        elif w <= 40 and h <= 40:
            img["class"] = "icon"
            img["width"], img["height"] = str(w), str(h)


_BY_NAME = {}


def repair_links(node, page_dir, book_dir):
    """Links the conversion left broken: found by file name in the same book
    (the FAQ's ../commandsfaq/..., the help author's file:///C:/... paths),
    else plain text (context-help pages the CHMs never had)."""
    if book_dir not in _BY_NAME:
        idx = {}
        for dp, _, fs in os.walk(book_dir):
            for f in fs:
                idx.setdefault(f.lower(), os.path.join(dp, f))
        _BY_NAME[book_dir] = idx
    idx = _BY_NAME[book_dir]
    for a in node.find_all("a", href=True):
        href = a["href"]
        if re.match(r"^(https?:|mailto:|#)", href, re.I):
            continue
        path, _, frag = href.partition("#")
        if not path:
            continue
        local = re.sub(r"^file:/+[^#]*/", "", path) if path.lower().startswith("file:") else path
        if not path.lower().startswith("file:") and os.path.exists(os.path.normpath(os.path.join(page_dir, path))):
            continue
        found = idx.get(os.path.basename(local).lower().replace("%20", " "))
        if found:
            a["href"] = os.path.relpath(found, page_dir).replace(os.sep, "/") + ("#" + frag if frag else "")
        else:
            a.unwrap()


def key_lines(html_text):
    """Shortcut lists ("F1 - Open main help"): the keys as key caps, when a
    page has many such lines."""
    pat = re.compile(r"(^|<br/?>|<p>|<div>|</p>|</div>)\s*(?:<b>|<strong>)?([^<>\n]{1,34}?)(?:</b>|</strong>)?"
                     r"\s+[-\u2013]\s+(?=\S)")
    if len(pat.findall(html_text)) < 8:
        return html_text
    return pat.sub(lambda m: f"{m.group(1)}<kbd>{m.group(2).strip()}</kbd> \u2013 ", html_text)


def body_html(node):
    return "".join(str(c) for c in node.contents).strip()


# ---------------------------------------------------------------- template

def page(title, book, rel, content, sidebar, pager="", data_toc=None):
    books = "".join(
        f'<a href="{rel}{f}/{e}"{" class=\"on\"" if f == book else ""}>{esc(t)}</a>' for f, e, t, _ in BOOKS)
    toc_attr = f' data-toc="{esc(data_toc)}" data-root="{esc(rel + "main/")}"' if data_toc else ""
    scripts = (f'<script src="{rel}main/toc.js"></script>' if data_toc else "") + f'<script src="{rel}assets/help.js"></script>'
    return f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{esc(title)} · MED SoundStudio Help</title>
<link rel="icon" href="{rel}assets/med-icon.svg">
<link rel="stylesheet" href="{rel}assets/help.css">
</head>
<body>
<header class="topbar">
  <a class="brand" href="{rel}index.html"><img src="{rel}assets/med-icon.svg" alt=""><span>MED SoundStudio</span><small>Help</small></a>
  <nav class="books">{books}</nav>
</header>
<div class="layout">
  <aside class="sidebar"{toc_attr}>{sidebar}</aside>
  <main class="content">
    <article>
{content}
    </article>
    {pager}
  </main>
</div>
{scripts}
</body>
</html>
"""


# ---------------------------------------------------------------- books

def read(path):
    raw = open(path, "rb").read()
    for enc in ("utf-8", "cp1252"):
        try:
            return raw.decode(enc)
        except UnicodeDecodeError:
            pass
    return raw.decode("latin-1")


def soup_of(path):
    return BeautifulSoup(read(path), "html.parser")


def page_title(soup, fallback):
    t = soup.find("title")
    s = text_of(t) if t else ""
    s = re.sub(r"^MED\s*-\s*Main Help\s*-\s*", "", s)
    s = re.sub(r"MED [Ss]oundstudio", "MED SoundStudio", s)
    return s or fallback


def main_toc():
    """chm2web's contents tree in index.html: rows indented 15 px a level."""
    soup = soup_of(os.path.join(SRC, "main", "index.html"))
    items = []
    for tbl in soup.find_all("table", class_="i0tab"):
        td = tbl.find("td")
        depth = max(0, int(td.get("width", "15")) // 15 - 1) if td else 0
        a = tbl.find("a")
        label = text_of(tbl)
        if not label:
            continue
        href = a.get("href", "") if a else ""
        href = re.sub(r"^source/\.\./", "", href)
        items.append({"t": re.sub(r"MED [Ss]oundstudio", "MED SoundStudio", label), "h": href, "d": depth})
    # nest by depth
    root = []
    stack = [(-1, root)]
    for it in items:
        node = {"t": it["t"], "h": it["h"], "c": []}
        while stack[-1][0] >= it["d"]:
            stack.pop()
        stack[-1][1].append(node)
        stack.append((it["d"], node["c"]))
    flat = [it["h"] for it in items if it["h"]]
    return root, flat


def main_content(soup):
    """The page's text: the cell after chm2web's header bar."""
    cell = None
    for t in soup.find_all("table", attrs={"cellpadding": "10"}):
        cell = t.find("td")
        if cell:
            break
    if cell is None:
        cell = soup.body or soup
    return clean(cell)


def build_main(toc_flat):
    src = os.path.join(SRC, "main")
    out = os.path.join(OUT, "main")
    order = {h: i for i, h in enumerate(toc_flat)}
    titles = {}
    pages = ["index.html"] + ["source/" + f for f in sorted(os.listdir(os.path.join(src, "source")))
                              if f.lower().endswith((".htm", ".html"))]
    for p in pages:
        soup = soup_of(os.path.join(src, p))
        titles[p] = page_title(soup, os.path.splitext(os.path.basename(p))[0])
    for p in pages:
        soup = soup_of(os.path.join(src, p))
        rel = "../" if p == "index.html" else "../../"
        content = main_content(soup)
        size_images(content, os.path.dirname(os.path.join(src, p)))
        repair_links(content, os.path.dirname(os.path.join(src, p)), src)
        body = key_lines(body_html(content))
        if not content.find("h1"):
            body = f"<h1>{esc(titles[p])}</h1>\n" + body
        # Previous / Next in the contents' order
        key = p if p != "index.html" else (toc_flat[0] if toc_flat else p)
        pager = ""
        if key in order:
            i = order[key]
            here = "" if p == "index.html" else "../"
            prev = toc_flat[i - 1] if i > 0 else None
            nxt = toc_flat[i + 1] if i + 1 < len(toc_flat) else None
            link = lambda h, cls, label: (f'<a class="{cls}" href="{here}{h}"><small>{label}</small>'
                                          f'<span>{esc(titles.get(h, h))}</span></a>') if h else "<span></span>"
            pager = f'<nav class="pager">{link(prev, "prev", "Previous")}{link(nxt, "next", "Next")}</nav>'
        html_text = page(titles[p], "main", rel, body, '<nav id="toc" aria-label="Contents"></nav>', pager,
                         data_toc=p)
        write(os.path.join(out, p), html_text)


def headings_sidebar(content):
    links = []
    for i, h in enumerate(content.find_all(["h1", "h2", "h3"])):
        hid = h.get("id") or f"s{i}"
        h["id"] = hid
        links.append(f'<a class="l{h.name[1]}" href="#{hid}">{esc(text_of(h))}</a>')
    if not links:
        return ""
    return '<div class="onpage"><h4>On this page</h4>' + "".join(links) + "</div>"


def build_simple(book, rel_depth_root=None):
    """A book of ordinary pages (the Word exports, the FAQ, MED's htm pages)."""
    src = os.path.join(SRC, book)
    for dirpath, _, files in os.walk(src):
        for f in files:
            if not f.lower().endswith((".htm", ".html")):
                continue
            path = os.path.join(dirpath, f)
            relpath = os.path.relpath(path, src)
            depth = relpath.count(os.sep) + 1
            rel = "../" * depth
            soup = soup_of(path)
            title = page_title(soup, os.path.splitext(f)[0])
            content = clean(soup.body or soup)
            if not content.find("h1"):
                content.insert(0, BeautifulSoup(f"<h1>{esc(title)}</h1>", "html.parser"))
            size_images(content, dirpath)
            repair_links(content, dirpath, src)
            side = headings_sidebar(content)
            write(os.path.join(OUT, book, relpath), page(title, book, rel, key_lines(body_html(content)), side))


def build_home():
    cards = "".join(
        f'<a class="card" href="{f}/{e}"><h2>{esc(t)}</h2><p>{esc(d)}</p></a>' for f, e, t, d in BOOKS)
    content = f"""<h1>MED SoundStudio Help</h1>
<p class="lead">The help that came with MED SoundStudio, restored. Dedicated to Ray Burt-Frost of RBF Software.</p>
<div class="cards">{cards}</div>"""
    write(os.path.join(OUT, "index.html"), page("Help", "", "", content, ""))


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def copy_assets():
    """Everything that is not a page (pictures, the tutorials' .med files)."""
    for dirpath, _, files in os.walk(SRC):
        for f in files:
            if f.lower().endswith((".htm", ".html", ".css")):
                continue
            s = os.path.join(dirpath, f)
            d = os.path.join(OUT, os.path.relpath(s, SRC))
            os.makedirs(os.path.dirname(d), exist_ok=True)
            shutil.copy2(s, d)
    a = os.path.join(OUT, "assets")
    os.makedirs(a, exist_ok=True)
    shutil.copy2(ICON, os.path.join(a, "med-icon.svg"))
    here = os.path.join(ROOT, "tools", "help")
    for f in ("help.css", "help.js"):
        shutil.copy2(os.path.join(here, f), os.path.join(a, f))


def main():
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    copy_assets()
    tree, flat = main_toc()
    write(os.path.join(OUT, "main", "toc.js"), "window.MED_TOC = " + json.dumps(tree, ensure_ascii=False) + ";\n")
    build_main(flat)
    for book, _, _, _ in BOOKS:
        if book != "main":
            build_simple(book)
    build_home()
    n = sum(1 for _, _, fs in os.walk(OUT) for f in fs if f.endswith((".htm", ".html")))
    print(n, "pages")


if __name__ == "__main__":
    main()
