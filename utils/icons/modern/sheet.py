#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.
"""Builds a contact sheet of TOra's modern icon set (style C, soft gradient).

Every icon is rendered the way TOra draws it (see render.py): through Qt's
SVG image plugin at the exact size, with currentColor replaced by the
palette's text color. The tiles are embedded in one self-contained HTML
file; a headless browser can then save it as PNG.

Usage: sheet.py ICONDIR OUT.html [TITLE] [NAME ...]   (ICONDIR is src/icons/modern;
       with names, NAME or NAME=Label, the sheet shows a batch:
       those icons and no toolbar)
"""

import base64
import html
import os
import sys

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

from PySide6.QtCore import QBuffer, QByteArray, QIODevice, QSize
from PySide6.QtGui import QGuiApplication, QImageReader

# Breeze (KDE Plasma) window and text colors
THEMES = {
    "light": {"bg": "#EFF0F1", "text": "#232629", "bar": "#E3E5E7", "sep": "#C3C7CB"},
    "dark": {"bg": "#2A2E32", "text": "#FCFCFC", "bar": "#31363B", "sep": "#4D5359"},
}

# name, label, source ("tora" = original, or the Fluent icon it is)
GROUPS = [
    ("Database actions", [("execute", "Execute", "tora"), ("executeall", "Run script", "tora"),
                          ("commit", "Commit", "tora"), ("rollback", "Rollback", "tora"),
                          ("explainplan", "Explain plan", "tora"), ("tobrowser", "Schema browser", "tora"),
                          ("tosession", "Sessions", "tora"), ("describe", "Describe", "tora")]),
    ("Generic actions", [("new", "New", "tora"), ("fileopen", "Open", "tora"), ("filesave", "Save", "tora"),
                         ("print", "Print", "tora"), ("undo", "Undo", "tora"), ("redo", "Redo", "tora"),
                         ("cut", "Cut", "tora"), ("copy", "Copy", "tora"), ("paste", "Paste", "tora"),
                         ("search", "Find", "tora"), ("refresh", "Refresh", "Fluent arrow_sync"),
                         ("close", "Close", "Fluent dismiss_circle")]),
]

# TOra's toolbars, after the main window's and the SQL worksheet's
TOOLBARS = [
    ("Main toolbar", [["new", "fileopen", "filesave", "print"], ["undo", "redo"],
                      ["cut", "copy", "paste"], ["search"],
                      ["commit", "rollback"], ["tobrowser", "tosession"]]),
    ("Worksheet toolbar", [["execute", "executeall"], ["explainplan", "describe"],
                           ["refresh"], ["commit", "rollback"], ["close"]]),
]

ICONDIR = None
_cache = {}


def tile(path, size, theme):
    key = (path, size, theme)
    if key in _cache:
        return _cache[key]
    with open(path, "rb") as f:
        data = f.read().replace(b"currentColor", THEMES[theme]["text"].encode())
    ba = QByteArray(data)
    buf = QBuffer(ba)
    buf.open(QIODevice.ReadOnly)
    reader = QImageReader(buf, QByteArray(b"svg"))
    reader.setScaledSize(QSize(size, size))
    image = reader.read()
    if image.isNull():
        sys.exit(f"cannot render {path}: {reader.errorString()}")
    out = QByteArray()
    obuf = QBuffer(out)
    obuf.open(QIODevice.WriteOnly)
    image.save(obuf, "PNG")
    uri = "data:image/png;base64," + base64.b64encode(bytes(out)).decode()
    _cache[key] = uri
    return uri


def icon_path(name, size):
    return os.path.join(ICONDIR, *(["16"] if size == 16 else []), name + ".svg")


def img(uri, size, zoom=1, title=""):
    t = f' title="{html.escape(title)}"' if title else ""
    return f'<img src="{uri}" width="{size * zoom}" height="{size * zoom}"{t}>'


def icon_table(columns, path_of, theme, zoom16=True):
    """columns: [(label, path_fn(size), note)]"""
    th = "".join(f"<th>{html.escape(c[0])}{('<br><span class=note>' + c[2] + '</span>') if c[2] else ''}</th>" for c in columns)
    rows = []
    for size in (16, 24):
        cells = "".join(f"<td>{img(tile(c[1](size), size, theme), size)}</td>" for c in columns)
        rows.append(f"<tr><td class=rl>{size} px</td>{cells}</tr>")
    if zoom16:
        cells = "".join(f"<td>{img(tile(c[1](16), 16, theme), 16, 3)}</td>" for c in columns)
        rows.append(f"<tr><td class=rl>16 px<br>at 3×</td>{cells}</tr>")
    return f'<table class="icons {theme}"><tr><th></th>{th}</tr>{"".join(rows)}</table>'


def toolbar(size, theme):
    out = []
    for title, groups in TOOLBARS:
        parts = []
        for g in groups:
            parts.append("".join(f'<span class=btn style="padding:{(size // 4) + 1}px">'
                                 f'{img(tile(icon_path(n, size), size, theme), size, title=n)}</span>' for n in g))
        out.append(f'<div class="bar {theme}"><span class=grip></span>{"<span class=sep></span>".join(parts)}'
                   f'<span class=bartitle>{title}</span></div>')
    return "".join(out)


CSS = """
body { font: 13px/1.4 "Noto Sans", "DejaVu Sans", sans-serif; color: #1d1f21; background: #fff; margin: 24px; width: 1500px; }
h1 { font-size: 22px; margin: 0 0 4px; } h2 { font-size: 17px; margin: 28px 0 8px; border-bottom: 1px solid #ccc; padding-bottom: 4px; }
h3 { font-size: 14px; margin: 14px 0 6px; } p.meta { color: #555; margin: 0 0 4px; max-width: 1400px; }
img { image-rendering: pixelated; vertical-align: middle; }
.pair { display: flex; gap: 16px; align-items: flex-start; }
table.icons { border-collapse: separate; border-spacing: 0; border-radius: 6px; padding: 6px 10px; }
table.icons th { font-weight: 600; font-size: 11px; padding: 2px 6px 6px; text-align: center; min-width: 64px; }
table.icons td { text-align: center; padding: 5px 6px; } td.rl { font-size: 11px; text-align: right !important; opacity: .75; min-width: 40px; }
.light { background: #EFF0F1; color: #232629; } .dark { background: #2A2E32; color: #FCFCFC; }
.note { font-weight: 400; font-size: 10px; opacity: .8; }
.bar { display: inline-flex; align-items: center; border-radius: 4px; padding: 2px 6px; margin: 0 8px 6px 0; }
.bar.light { background: #E3E5E7; border: 1px solid #C9CDD1; } .bar.dark { background: #31363B; border: 1px solid #1E2124; }
.btn { display: inline-block; line-height: 0; border-radius: 3px; }
.sep { display: inline-block; width: 1px; align-self: stretch; margin: 3px 5px; }
.light .sep { background: #C3C7CB; } .dark .sep { background: #4D5359; }
.grip { display: inline-block; width: 3px; align-self: stretch; margin: 4px 6px 4px 0; border-left: 1px dotted currentColor; border-right: 1px dotted currentColor; opacity: .35; }
.bartitle { font-size: 10px; opacity: .6; margin-left: 10px; }
.mock { margin-bottom: 10px; } .mock .lbl { font-size: 11px; color: #555; margin: 4px 0 2px; }
code { font-size: 10px; }
ul { margin: 4px 0; padding-left: 20px; color: #333; }
"""


def build(title, groups, with_toolbars, base_commit):
    h = [f"<!DOCTYPE html><html><head><meta charset=utf-8><title>{html.escape(title)}</title><style>{CSS}</style></head><body>"]
    h.append(f"<h1>{html.escape(title)}</h1>")
    h.append("<p class=meta>Style C, soft gradient. Every tile is rendered as TOra renders icons: Qt 6.11's SVG image plugin at the exact pixel size "
             "(16 px icons from their own 16 px drawing). Backgrounds: Breeze light #EFF0F1 and Breeze dark #2A2E32; one file per icon serves both. "
             f"Under each name: <i>original</i> = drawn for TOra, otherwise the Fluent UI System Icons file used unchanged (MIT). TOra worktree base: {base_commit[:8]}. "
             "The PNG is this page at 2× with pixel doubling, so each icon pixel is a 2×2 block.</p>")
    for i, (gtitle, items) in enumerate(groups, 1):
        h.append(f"<h2>{i} · {html.escape(gtitle)}</h2>")
        cols = [(lbl, (lambda s, n=name: icon_path(n, s)), ("original" if src == "tora" else html.escape(src)) + f"<br><code>{name}</code>")
                for name, lbl, src in items]
        for theme in ("light", "dark"):
            h.append(icon_table(cols, None, theme))
            h.append("<div style='height:8px'></div>")
    if with_toolbars:
        h.append(f"<h2>{len(groups) + 1} · Toolbar mockup</h2>")
        h.append("<p class=meta>Order after TOra's main window toolbars (file, edit, search, connection, tools) and the SQL worksheet toolbar. "
                 "24 px is TOra's default toolbar size, 16 px the small setting.</p>")
        for size in (24, 16):
            for theme in ("light", "dark"):
                h.append(f"<div class=mock><div class=lbl>{size} px · {theme}</div>{toolbar(size, theme)}</div>")
    h.append("</body></html>")
    return "".join(h)


def main():
    global ICONDIR
    app = QGuiApplication(sys.argv[:1])
    ICONDIR, out = sys.argv[1], sys.argv[2]
    title = sys.argv[3] if len(sys.argv) > 3 else "TOra modern icons (style C): database and generic actions"
    names = sys.argv[4:]
    if names:
        # NAME or NAME=Label
        items = [(n.split("=")[0], n.split("=")[-1], "tora") for n in names]
        # at most 20 icons to a row, so that the sheet keeps its width,
        # in rows of equal length
        nrows = -(-len(items) // 20)
        per = -(-len(items) // nrows)
        rows = [items[i:i + per] for i in range(0, len(items), per)]
        groups = [(title if len(rows) == 1 else f"{title}, part {k} of {len(rows)}", r)
                  for k, r in enumerate(rows, 1)]
    else:
        groups = GROUPS
    with open(out, "w") as f:
        f.write(build(title, groups, not names, os.environ.get("BASE_COMMIT", "")))
    del app


if __name__ == "__main__":
    main()
