#!/usr/bin/env python3
"""Builds TOra's help pages (src/help/*.html) from Markdown (docs/help/*.md).

TOra shows its manual in a QTextBrowser, which understands plain HTML 4 and
a little CSS, and no scripts. This script turns a small, common subset of
Markdown into that kind of HTML, so the pages need nothing but Python 3 to
rebuild. The HTML is committed: building TOra needs neither this script
nor Python.

    utils/help/md2help.py            rebuild every page and toc.html
    utils/help/md2help.py --check    report pages that are out of date

docs/help/contents.txt lists the manual's pages in order, nested by
indentation. A page with a Markdown file docs/help/<name>.md is generated;
a page without one is an old page, listed until it is rewritten. The file
names are those TOra opens for F1 (toHelpContext), so they never change.

toc.html is written from the contents: the help window builds its
Contents tree from its nested lists, and its Search looks only at the
link texts of toc.html, in <dl>/<dd> lists. So toc.html also carries an
index of keywords, from the lines "<!-- index: a; b -->" in the pages,
each pointing at the section it follows.

The Markdown understood:
  # Title (one per page)     ## Section {#anchor}     ### Subsection {#anchor}
  paragraphs, **bold**, *italic*, `code`, [text](page.html#anchor)
  - lists and 1. numbered lists, nested by indenting two or more spaces
  > Note: a block set off as a note
  | tables | with | a header row |, then |---|---|
  ``` fenced code ```
  ![What it shows](images/name.png){width=600}   a picture on its own line
  <!-- index: term; another term -->             keywords for Search
"""

import html
import os
import re
import sys

TOP = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = os.path.join(TOP, "docs", "help")
OUT = os.path.join(TOP, "src", "help")
MANUAL = "TOra manual"

# Plain enough for QTextBrowser; no colors for text or backgrounds, so that
# the pages read in light and dark themes alike.
CSS = """
body { margin: 8px 12px; }
h1 { font-size: x-large; margin-top: 4px; margin-bottom: 8px; }
h2 { font-size: large; margin-top: 18px; margin-bottom: 6px; }
h3 { font-size: medium; margin-top: 14px; margin-bottom: 4px; }
p { margin-top: 4px; margin-bottom: 8px; }
li { margin-top: 2px; margin-bottom: 2px; }
table { margin-top: 4px; margin-bottom: 10px; }
pre { margin-left: 16px; }
code, pre { font-family: monospace; }
.nav { font-size: small; }
.note { margin-left: 16px; }
.figure { margin-top: 8px; margin-bottom: 8px; }
"""


def esc(s):
    return html.escape(s, quote=True)


# ---------------------------------------------------------------- inline

def inline(text):
    """Markdown inline markup to HTML; text is raw (unescaped)."""
    stash = []

    def keep(fragment):
        stash.append(fragment)
        return "\0%d\0" % (len(stash) - 1)

    # code first, so nothing inside it is touched
    text = re.sub(r"`([^`]+)`", lambda m: keep("<code>%s</code>" % esc(m.group(1))), text)
    text = re.sub(r"!\[([^\]]*)\]\(([^)\s]+)\)",
                  lambda m: keep('<img src="%s" alt="%s">' % (esc(m.group(2)), esc(m.group(1)))), text)
    text = re.sub(r"\[([^\]]+)\]\(([^)\s]+)\)",
                  lambda m: keep('<a href="%s">%s</a>' % (esc(m.group(2)), inline(m.group(1)))), text)
    text = esc(text)
    text = re.sub(r"\*\*(.+?)\*\*", r"<b>\1</b>", text)
    text = re.sub(r"(?<![\w*])\*(?!\s)(.+?)(?<!\s)\*(?![\w*])", r"<i>\1</i>", text)
    return re.sub("\0(\\d+)\0", lambda m: stash[int(m.group(1))], text)


# ---------------------------------------------------------------- blocks

HEADING = re.compile(r"^(#{1,4})\s+(.*?)\s*(?:\{#([\w.-]+)\})?\s*$")
LISTITEM = re.compile(r"^(\s*)([-*]|\d+\.)\s+(.*)$")
INDEX = re.compile(r"^<!--\s*index:\s*(.*?)\s*-->\s*$")
FIGURE = re.compile(r"^!\[([^\]]*)\]\(([^)\s]+)\)(?:\{width=(\d+)\})?\s*$")


def slug(title):
    return re.sub(r"[^a-z0-9]+", "-", title.lower()).strip("-")


class Page:
    def __init__(self, name, lines):
        self.name = name            # e.g. newconnection.html
        self.title = None
        self.sections = []          # (level, anchor, title)
        self.index = []             # (term, href)
        self.body = []
        self.parse(lines)

    def parse(self, lines):
        i = 0
        anchor = None
        para = []

        def flush():
            if para:
                self.body.append("<p>%s</p>" % inline(" ".join(para)))
                para.clear()

        while i < len(lines):
            line = lines[i].rstrip("\n")
            stripped = line.strip()
            m = HEADING.match(line)
            if not stripped:
                flush()
                i += 1
            elif stripped.startswith("```"):
                flush()
                code = []
                i += 1
                while i < len(lines) and not lines[i].strip().startswith("```"):
                    code.append(lines[i].rstrip("\n"))
                    i += 1
                i += 1
                self.body.append("<pre>%s</pre>" % esc("\n".join(code)))
            elif m:
                flush()
                level, title, anchor = len(m.group(1)), m.group(2), m.group(3)
                if level == 1:
                    if self.title:
                        sys.exit("%s: more than one # title" % self.name)
                    self.title = title
                    anchor = None
                    self.body.append("<h1>%s</h1>" % inline(title))
                else:
                    anchor = anchor or slug(title)
                    self.sections.append((level, anchor, title))
                    self.body.append('<h%d><a name="%s"></a>%s</h%d>' % (level, anchor, inline(title), level))
                i += 1
            elif INDEX.match(stripped):
                flush()
                href = self.name + ("#" + anchor if anchor else "")
                for term in INDEX.match(stripped).group(1).split(";"):
                    if term.strip():
                        self.index.append((term.strip(), href))
                i += 1
            elif FIGURE.match(stripped):
                flush()
                f = FIGURE.match(stripped)
                width = ' width="%s"' % f.group(3) if f.group(3) else ""
                self.body.append('<p class="figure"><img src="%s" alt="%s"%s></p>'
                                 % (esc(f.group(2)), esc(f.group(1)), width))
                i += 1
            elif stripped.startswith(">"):
                flush()
                quote = []
                while i < len(lines) and lines[i].strip().startswith(">"):
                    quote.append(lines[i].strip()[1:].strip())
                    i += 1
                self.body.append('<table class="note" cellpadding="6" border="1" cellspacing="0" width="100%%">'
                                 '<tr><td>%s</td></tr></table>' % inline(" ".join(quote)))
            elif stripped.startswith("|"):
                flush()
                rows = []
                while i < len(lines) and lines[i].strip().startswith("|"):
                    rows.append(lines[i].strip())
                    i += 1
                self.body.append(self.table(rows))
            elif LISTITEM.match(line):
                flush()
                i = self.list(lines, i)
            else:
                para.append(stripped)
                i += 1
        flush()
        if not self.title:
            sys.exit("%s: no # title" % self.name)

    @staticmethod
    def table(rows):
        def cells(row):
            return [c.strip() for c in row.strip("|").split("|")]
        out = ['<table cellpadding="4" cellspacing="0" border="1">']
        head, rest = rows[0], rows[1:]
        if rest and re.match(r"^\|?\s*:?-{3,}", rest[0]):
            rest = rest[1:]
            out.append("<tr>%s</tr>" % "".join("<th align=\"left\">%s</th>" % inline(c) for c in cells(head)))
        else:
            rest = rows
        for r in rest:
            out.append("<tr>%s</tr>" % "".join("<td>%s</td>" % inline(c) for c in cells(r)))
        out.append("</table>")
        return "\n".join(out)

    def list(self, lines, i):
        """Lists nested by indentation; returns the index after them."""
        stack = []      # (indent, tag)
        out = []
        item_open = []  # per level: is an <li> open
        text = []       # the raw lines of the item being read

        def flush():
            # an item's lines are joined first, so that markup may span them
            if text:
                out.append(inline(" ".join(text)))
                text.clear()

        while i < len(lines):
            line = lines[i].rstrip("\n")
            m = LISTITEM.match(line)
            if m:
                flush()
                indent, marker, first = len(m.group(1)), m.group(2), m.group(3)
                tag = "ol" if marker[0].isdigit() else "ul"
                while stack and indent < stack[-1][0]:
                    out.append("</li></%s>" % stack.pop()[1])
                    item_open.pop()
                if not stack or indent > stack[-1][0]:
                    stack.append((indent, tag))
                    item_open.append(False)
                    out.append("<%s>" % tag)
                if item_open[-1]:
                    out.append("</li>")
                out.append("<li>")
                text.append(first)
                item_open[-1] = True
                i += 1
            elif line.strip() and stack and (line.startswith(" ") or line.startswith("\t")) \
                    and not FIGURE.match(line.strip()):
                text.append(line.strip())      # continuation of the item
                i += 1
            else:
                break
        flush()
        while stack:
            out.append("</li></%s>" % stack.pop()[1])
        self.body.append("".join(out))
        return i


# ---------------------------------------------------------------- contents

def read_contents():
    """[(depth, file, title)] from docs/help/contents.txt."""
    entries = []
    with open(os.path.join(SRC, "contents.txt"), encoding="utf-8") as f:
        for raw in f:
            if not raw.strip() or raw.lstrip().startswith("#"):
                continue
            depth = (len(raw) - len(raw.lstrip(" "))) // 2
            name, _, title = raw.strip().partition(" ")
            entries.append((depth, name, title.strip()))
    return entries


def nav(prev, nxt):
    parts = ['<a href="toc.html">Contents</a>']
    if prev:
        parts.append('Previous: <a href="%s">%s</a>' % (prev[1], esc(prev[2])))
    if nxt:
        parts.append('Next: <a href="%s">%s</a>' % (nxt[1], esc(nxt[2])))
    return '<p class="nav">%s</p>' % " &nbsp;|&nbsp; ".join(parts)


def document(title, body):
    return ('<!DOCTYPE html PUBLIC "-//W3C//DTD HTML 4.01//EN">\n<html><head>'
            '<meta http-equiv="Content-Type" content="text/html; charset=utf-8">'
            "<title>%s</title><style>%s</style></head>\n<body>\n%s\n</body></html>\n"
            % (esc(title), CSS.strip(), body))


BUILT = {}     # the pages built from Markdown, by file name


def build():
    contents = read_contents()
    pages = {}
    for depth, name, title in contents:
        md = os.path.join(SRC, name[:-5] + ".md")
        if os.path.exists(md):
            with open(md, encoding="utf-8") as f:
                pages[name] = Page(name, f.readlines())
    for md in os.listdir(SRC):
        if md.endswith(".md") and md[:-3] + ".html" not in pages:
            sys.exit("docs/help/%s is not in contents.txt" % md)

    BUILT.clear()
    BUILT.update(pages)
    files = {}
    for n, (depth, name, title) in enumerate(contents):
        if name not in pages:
            continue
        page = pages[name]
        prev = contents[n - 1] if n > 0 else None
        nxt = contents[n + 1] if n + 1 < len(contents) else None
        body = [nav(prev, nxt)] + page.body + ["<hr>", nav(prev, nxt)]
        files[name] = document("%s - %s" % (page.title, MANUAL), "\n".join(body))

    # toc.html: nested <dl>/<dd> lists, which the Contents tree and the
    # Search of TOra's help window both read
    # The top level is not wrapped in a list of its own: the help window
    # would hang it under an empty "--------" entry.
    toc = ["<h1>%s</h1>" % MANUAL]
    # one entry per page and per section, each with its depth
    nodes = []
    for depth, name, title in contents:
        page = pages.get(name)
        nodes.append((depth, name, page.title if page else title))
        for level, anchor, stitle in (page.sections if page else []):
            nodes.append((depth + level - 1, "%s#%s" % (name, anchor), stitle))

    # a nested list sits inside the <dd> of its parent: the page then shows
    # it indented, and Search takes the parent's title as its context
    def emit(i, depth):
        while i < len(nodes) and nodes[i][0] == depth:
            _, href, title = nodes[i]
            toc.append('<dd><a href="%s">%s</a>' % (href, esc(title)))
            i += 1
            if i < len(nodes) and nodes[i][0] > depth:
                toc.append("<dl>")
                i = emit(i, nodes[i][0])
                toc.append("</dl>")
            toc.append("</dd>")
        return i

    emit(0, 0)
    terms = sorted({(t, h) for p in pages.values() for t, h in p.index}, key=lambda x: (x[0].lower(), x[0], x[1]))
    if terms:
        toc.append('<dd><a name="index"></a><a href="toc.html#index">Index</a><dl>')
        toc.extend('<dd><a href="%s">%s</a></dd>' % (h, esc(t)) for t, h in terms)
        toc.append("</dl></dd>")
    files["toc.html"] = document(MANUAL, "\n".join(toc))
    return files


def check_links(contents, pages):
    """Every page and anchor the code opens for F1 must exist."""
    names = {name for _, name, _ in contents}
    problems = []
    for folder, _, files in os.walk(os.path.join(TOP, "src")):
        if os.path.join("src", "help") in folder:
            continue
        for f in files:
            if not f.endswith((".cpp", ".h")) or f == "tohelp.h":   # its comment has examples
                continue
            text = open(os.path.join(folder, f), encoding="utf-8", errors="replace").read()
            for name, anchor in re.findall(r'"([a-z_0-9]+\.html)(?:#([A-Za-z_0-9.-]+))?"', text):
                where = os.path.relpath(os.path.join(folder, f), TOP)
                if name not in names and name != "toc.html":
                    problems.append("%s opens %s, which is not in contents.txt" % (where, name))
                elif anchor and name in pages and anchor not in {a for _, a, _ in pages[name].sections}:
                    problems.append("%s opens %s#%s, which has no such section" % (where, name, anchor))
    return problems


def check_files(files):
    """Every page, and every picture a page shows, must be in src/tora.qrc."""
    qrc = open(os.path.join(TOP, "src", "tora.qrc"), encoding="utf-8").read()
    listed = set(re.findall(r"<file>help/([^<]+)</file>", qrc))
    problems = ["%s is not listed in src/tora.qrc" % n for n in sorted(files) if n not in listed]
    for name, text in sorted(files.items()):
        for picture in re.findall(r'<img src="([^"]+)"', text):
            if not os.path.exists(os.path.join(OUT, picture)):
                problems.append("%s shows %s, which does not exist" % (name, picture))
            elif picture not in listed:
                problems.append("%s shows %s, which is not listed in src/tora.qrc" % (name, picture))
    return problems


def main():
    check = "--check" in sys.argv[1:]
    stale = []
    files = build()
    problems = check_links(read_contents(), BUILT) + check_files(files)
    for problem in problems:
        print("problem: " + problem)
    for name, text in sorted(files.items()):
        path = os.path.join(OUT, name)
        old = open(path, encoding="utf-8").read() if os.path.exists(path) else None
        if old != text:
            stale.append(name)
            if not check:
                with open(path, "w", encoding="utf-8") as f:
                    f.write(text)
    if problems:
        sys.exit(1)
    if check:
        if stale:
            print("out of date: " + " ".join(stale))
            sys.exit(1)
        print("all help pages are up to date")
    elif stale:
        print("written: " + " ".join(stale))


if __name__ == "__main__":
    main()
