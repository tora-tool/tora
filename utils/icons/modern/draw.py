#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.
"""Draws TOra's modern icon set, style C (soft gradient).

Every icon of the classic set (src/icons/classic) is drawn again under the
same name, twice: on a 24 pixel grid (<name>.svg) and on a 16 pixel grid
(16/<name>.svg), so that both sizes are sharp. Shapes are built as
QPainterPaths, combined with Qt's boolean operations (cutouts around
badges, inner edges) and written out as plain SVG paths and linear
gradients, which Qt's SVG image plugin draws. refresh and close are not
drawn here: they are Fluent UI System Icons, used unchanged (MANIFEST.md).

The eight database icons of the pilot can still be drawn in styles A (flat
color) and B (outline plus a color accent) for comparison; every other icon
exists in C only.

Usage: draw.py OUTDIR [STYLE]   (writes OUTDIR/<name>.svg for 24 px and
                                 OUTDIR/16/<name>.svg for 16 px; STYLE is C)

All artwork here is original, drawn for TOra.
"""

import math
import os
import sys

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

from PySide6.QtCore import QPointF, QRectF, Qt
from PySide6.QtGui import QGuiApplication, QPainterPath, QPainterPathStroker, QPolygonF

# --- palette ---------------------------------------------------------------

BLUE_D, BLUE, BLUE_L, BLUE_LL = "#0F4F8C", "#1F74CC", "#5AA6F0", "#B5D8FA"
GREEN_D, GREEN, GREEN_L = "#0B6B2E", "#1E9E48", "#5CCB6E"
ORANGE_D, ORANGE, ORANGE_L = "#A8420A", "#E2661A", "#FF9D57"
PURPLE_D, PURPLE, PURPLE_L = "#4F3496", "#7454C8", "#B39CF2"
TEAL_D, TEAL, TEAL_L = "#0B5F66", "#13909A", "#5CCAD2"
SLATE = "#6B7A89"
# Edges of light objects (pages, paper): a blue-tinted mid tone, never a dark gray
EDGE = "#46698F"
RED_D, RED, RED_L = "#9E1F26", "#D93A41", "#FF7A7F"
STEEL_D, STEEL, STEEL_L = "#4F6E92", "#8EA6C0", "#E1E9F2"
WOOD_D, WOOD, WOOD_L = "#9A5E22", "#C98A45", "#E9B970"
AMBER_D, AMBER, AMBER_L = "#A86A00", "#E39B12", "#FFC54D"
PAGE, PAGE_D = "#D5DEE8", "#A3B3C4"
WHITE = "#FFFFFF"
CUR = "currentColor"

# --- geometry helpers ------------------------------------------------------


def rect(x, y, w, h, r=0.0):
    p = QPainterPath()
    if r:
        p.addRoundedRect(QRectF(x, y, w, h), r, r)
    else:
        p.addRect(QRectF(x, y, w, h))
    return p


def ell(x, y, w, h):
    p = QPainterPath()
    p.addEllipse(QRectF(x, y, w, h))
    return p


def circ(cx, cy, r):
    return ell(cx - r, cy - r, 2 * r, 2 * r)


def poly(*pts):
    p = QPainterPath()
    p.addPolygon(QPolygonF([QPointF(x, y) for x, y in pts]))
    p.closeSubpath()
    return p


def union(*paths):
    out = QPainterPath()
    for p in paths:
        out = out.united(p)
    return out


def sub(a, *bs):
    for b in bs:
        a = a.subtracted(b)
    return a


def inter(a, b):
    return a.intersected(b)


def _stroke(p, width, join=Qt.MiterJoin, cap=Qt.FlatCap):
    s = QPainterPathStroker()
    s.setWidth(width)
    s.setJoinStyle(join)
    s.setCapStyle(cap)
    s.setMiterLimit(8)
    return s.createStroke(p)


def ring(p, w=1.0):
    """The band of width w just inside the outline of p."""
    return inter(p, _stroke(p, 2 * w))


def grow(p, d=1.0):
    """p enlarged by d all round (used to cut gaps around badges)."""
    return union(p, _stroke(p, 2 * d, Qt.RoundJoin, Qt.RoundCap))


def polyline(pts, w, cap=Qt.RoundCap, join=Qt.RoundJoin):
    p = QPainterPath(QPointF(*pts[0]))
    for x, y in pts[1:]:
        p.lineTo(x, y)
    return _stroke(p, w, join, cap)


def arc_stroke(cx, cy, r, start, sweep, w, cap=Qt.FlatCap):
    """A stroked circular arc; angles in degrees, counterclockwise, 0 = east."""
    p = QPainterPath()
    box = QRectF(cx - r, cy - r, 2 * r, 2 * r)
    p.arcMoveTo(box, start)
    p.arcTo(box, start, sweep)
    return _stroke(p, w, Qt.RoundJoin, cap)


def lower_half_of(p, y):
    """The part of p below the horizontal line y."""
    return inter(p, rect(-10, y, 60, 60))


# --- paints ----------------------------------------------------------------
# A paint is a color string, or ("lin", x1, y1, x2, y2, [(offset, color), ...])
# with coordinates relative to the shape's bounding box.


def lin(x1, y1, x2, y2, *stops):
    return ("lin", x1, y1, x2, y2, list(stops))


def vgrad(top, bottom):
    return lin(0, 0, 0, 1, (0, top), (1, bottom))


def dgrad(light, dark):
    return lin(0, 0, 1, 1, (0, light), (1, dark))


def cylgrad(edge, mid, hi):
    """Horizontal shading of a cylinder: dark edges, a highlight left of center."""
    return lin(0, 0, 1, 0, (0, mid), (0.3, hi), (0.75, mid), (1, edge))


# --- shared parts ----------------------------------------------------------


def cylinder(x, y, w, h, cap):
    top = ell(x, y, w, cap)
    bottom = ell(x, y + h - cap, w, cap)
    body = union(top, rect(x, y + cap / 2, w, h - cap), bottom)
    return body, top


def cylinder_layers(style, S, x, y, w, h, cap, cut=None, band=True):
    """A database cylinder, optionally with a cutout (for a badge)."""
    body, top = cylinder(x, y, w, h, cap)
    # A band: the lower edge of a disk, a third of the way down
    by = y + (h - cap) * (0.45 if S == 16 else 0.42)
    band_path = lower_half_of(ring(ell(x, by, w, cap), 1.0), by + cap / 2) if band else QPainterPath()
    rim = lower_half_of(ring(top, 1.0), y + cap / 2)
    if cut is not None:
        body, top, band_path, rim = (sub(q, cut) for q in (body, top, band_path, rim))
    if style == "A":
        return [(body, BLUE), (top, BLUE_L), (band_path, BLUE_D)]
    if style == "B":
        return [(union(ring(body), rim, band_path), CUR)]
    return [
        (body, cylgrad(BLUE_D, BLUE, BLUE_L)),
        (top, vgrad(BLUE_LL, BLUE_L)),
        (sub(ring(body), top), BLUE_D, 0.55),
        (band_path, BLUE_D, 0.45),
        (rim, WHITE, 0.35),
    ]


def badge(style, cx, cy, r, color, light, dark):
    c = circ(cx, cy, r)
    if style == "A":
        return [(c, color)]
    if style == "B":
        return [(c, color)]
    return [(c, dgrad(light, dark)), (ring(c), dark, 0.5)]


def page(style, S, x, y, w, h, fold, cut=None):
    """A page with a folded top right corner."""
    body = poly((x, y), (x + w - fold, y), (x + w, y + fold), (x + w, y + h), (x, y + h))
    flap = poly((x + w - fold, y), (x + w - fold, y + fold), (x + w, y + fold))
    if cut is not None:
        body = sub(body, cut)
    if style == "A":
        return [(body, PAGE), (flap, PAGE_D)]
    if style == "B":
        return [(union(ring(body), ring(flap)), CUR)]
    return [(body, vgrad("#F4F7FB", "#CBD6E2")), (flap, dgrad("#E9EEF4", "#9FB0C2")),
            (ring(body), EDGE, 0.75)]


# --- the icons ---------------------------------------------------------------


def execute(style, S):
    if S == 24:
        tri = poly((5, 3), (5, 21), (21, 12))
        top = poly((5, 3), (5, 12), (21, 12))
    else:
        tri = poly((3, 2), (3, 14), (14, 8))
        top = poly((3, 2), (3, 8), (14, 8))
    if style == "A":
        return [(tri, GREEN), (top, GREEN_L)]
    if style == "B":
        return [(tri, GREEN), (ring(tri), CUR)]
    return [(tri, vgrad(GREEN_L, GREEN_D)), (top, WHITE, 0.12), (ring(tri), GREEN_D, 0.6)]


def run_script(style, S):
    if S == 24:
        play = poly((11, 11), (11, 23), (22, 17))
        cut = grow(play, 1.5)
        layers = page(style, S, 2, 1, 15, 20, 5, cut)
        lines = [rect(5, 6, 6, 2), rect(5, 10, 8, 2), rect(5, 14, 4, 2)]
    else:
        play = poly((8, 8), (8, 16), (15.5, 12))
        cut = grow(play, 1)
        layers = page(style, S, 1, 0, 10, 14, 3, cut)
        lines = [rect(3, 4, 4, 1), rect(3, 6, 5, 1), rect(3, 8, 3, 1)]
    lines = sub(union(*lines), cut)
    line_paint = {"A": BLUE, "B": CUR, "C": BLUE}[style]
    layers.append((lines, line_paint))
    if style == "C":
        layers += [(play, vgrad(GREEN_L, GREEN_D)), (ring(play), GREEN_D, 0.6)]
    else:
        layers.append((play, GREEN))
    return layers


def _cyl_badge_geom(S):
    if S == 24:
        return dict(x=2, y=1, w=16, h=20, cap=6, cx=17, cy=17, r=6)
    return dict(x=1, y=0.5, w=11, h=13.5, cap=4, cx=11.5, cy=11.5, r=4.5)


def commit(style, S):
    g = _cyl_badge_geom(S)
    cut = circ(g["cx"], g["cy"], g["r"] + (1.5 if S == 24 else 1))
    layers = cylinder_layers(style, S, g["x"], g["y"], g["w"], g["h"], g["cap"], cut)
    layers += badge(style, g["cx"], g["cy"], g["r"], GREEN, GREEN_L, GREEN_D)
    cx, cy = g["cx"], g["cy"]
    if S == 24:
        check = polyline([(cx - 3.2, cy + 0.2), (cx - 0.8, cy + 2.6), (cx + 3.2, cy - 2)], 2)
    else:
        check = polyline([(cx - 2.4, cy + 0.1), (cx - 0.6, cy + 1.9), (cx + 2.4, cy - 1.6)], 1.5)
    layers.append((check, WHITE))
    return layers


def rollback(style, S):
    g = _cyl_badge_geom(S)
    cut = circ(g["cx"], g["cy"], g["r"] + (1.5 if S == 24 else 1))
    layers = cylinder_layers(style, S, g["x"], g["y"], g["w"], g["h"], g["cap"], cut)
    layers += badge(style, g["cx"], g["cy"], g["r"], ORANGE, ORANGE_L, ORANGE_D)
    cx, cy = g["cx"], g["cy"]
    # An undo arrow: a head pointing left at the top, a bend round the
    # right and a short tail at the bottom.
    if S == 24:
        ax, ay, ar, w, tip, back, half = cx + 0.6, cy + 0.4, 2.7, 1.8, cx - 4.2, cx - 1.2, 2.4
    else:
        ax, ay, ar, w, tip, back, half = cx + 0.6, cy + 0.3, 1.9, 1.4, cx - 3.4, cx - 1.0, 1.9
    bend = arc_stroke(ax, ay, ar, -90, 180, w)
    top = rect(back - 0.2, ay - ar - w / 2, ax - back + 0.2, w)
    tail = rect(cx - (2.2 if S == 24 else 1.6), ay + ar - w / 2, ax - cx + (2.2 if S == 24 else 1.6), w)
    head = poly((tip, ay - ar), (back, ay - ar - half), (back, ay - ar + half))
    glyph = union(bend, top, tail, head)
    layers.append((glyph, WHITE))
    return layers


def explain_plan(style, S):
    if S == 24:
        root = rect(1, 2, 10, 6, 1.5)
        kids = [rect(9, 10, 14, 5, 1.5), rect(9, 17, 14, 5, 1.5)]
        wires = union(rect(5, 8, 2, 12), rect(5, 11.5, 4, 2), rect(5, 18.5, 4, 2))
    else:
        root = rect(1, 1, 7, 4, 1)
        kids = [rect(6, 6, 9, 4, 1), rect(6, 11, 9, 4, 1)]
        wires = union(rect(3, 5, 1, 8), rect(3, 7.5, 3, 1), rect(3, 12.5, 3, 1))
    kid = union(*kids)
    if style == "A":
        return [(wires, SLATE), (kid, PURPLE_L), (root, PURPLE)]
    if style == "B":
        return [(wires, CUR), (ring(kid), CUR), (root, PURPLE)]
    return [(wires, "#8E72DA"), (kid, vgrad("#D5C9FA", PURPLE_L)), (ring(kid), PURPLE, 0.55),
            (root, vgrad(PURPLE_L, PURPLE_D)), (ring(root), PURPLE_D, 0.6)]


def schema_browser(style, S):
    if S == 24:
        x, y, w, h, head = 1, 2, 18, 16, 5
        cx, cy, r, rw = 16, 16, 4.5, 2
        handle = polyline([(19.4, 19.4), (22, 22)], 3, Qt.RoundCap)
        cols, rows = [7, 13], [11.5]
    else:
        x, y, w, h, head = 0, 1, 13, 11, 4
        cx, cy, r, rw = 10.5, 10.5, 3.5, 1.5
        handle = polyline([(13.1, 13.1), (15, 15)], 2, Qt.RoundCap)
        cols, rows = [4, 8.5], [8]
    lens_disc = circ(cx, cy, r)
    lens_ring = sub(lens_disc, circ(cx, cy, r - rw))
    lens = union(lens_ring, handle)
    cut = grow(union(lens_disc, handle), 1)
    table = sub(rect(x, y, w, h), cut)
    header = inter(table, rect(x, y, w, head))
    lw = 1
    grid = union(*[rect(c, y + head, lw, h - head) for c in cols], *[rect(x, rr, w, lw) for rr in rows])
    grid = inter(grid, table)
    glass = circ(cx, cy, r - rw)
    if style == "A":
        body = sub(table, header, grid)
        return [(body, BLUE_LL), (header, BLUE), (lens, AMBER)]
    if style == "B":
        return [(union(ring(table), inter(table, rect(x, y + head - 1, w, 1)), grid), CUR), (lens, AMBER)]
    body = sub(table, header)
    return [(body, vgrad("#F2F8FF", "#C9E1F8")), (header, vgrad(BLUE_L, BLUE)),
            (grid, BLUE_L, 0.7), (ring(table), BLUE_D, 0.5),
            (glass, WHITE, 0.35), (lens, vgrad(AMBER_L, AMBER_D))]


def sessions(style, S):
    if S == 24:
        cyl = (12, 1, 11, 14, 4)
        head = circ(7.5, 9, 3.5)
        shoulders = union(ell(1, 14, 13, 14), QPainterPath())
        person_clip = rect(0, 0, 24, 23)
    else:
        cyl = (8, 0.5, 8, 10, 3)
        head = circ(5, 6, 2.5)
        shoulders = ell(0.5, 9.5, 9, 10)
        person_clip = rect(0, 0, 16, 15.5)
    body = inter(shoulders, person_clip)
    if S == 24:
        body = inter(body, rect(0, 0, 24, 22))
    person = union(head, body)
    cut = grow(person, 1.5 if S == 24 else 1)
    layers = cylinder_layers(style, S, *cyl, cut=cut, band=(S == 24))
    if style == "A":
        layers += [(body, TEAL), (head, TEAL)]
    elif style == "B":
        layers += [(person, TEAL)]
    else:
        layers += [(body, vgrad(TEAL_L, TEAL_D)), (head, vgrad(TEAL_L, TEAL)),
                   (ring(body), TEAL_D, 0.5), (ring(head), TEAL_D, 0.5)]
    return layers


def describe(style, S):
    if S == 24:
        card = (1, 1, 16, 20)
        rows = [5, 10, 15]
        mark, mx, lx, lw, lh = 3, 4, 9, [6, 5, 4], 2
        cx, cy, r = 17, 17, 6
    else:
        card = (0.5, 0.5, 11, 14)
        rows = [3, 6, 9]
        mark, mx, lx, lw, lh = 2, 2.5, 5.5, [4, 3, 2], 1
        cx, cy, r = 11.5, 11.5, 4.5
    cut = circ(cx, cy, r + (1.5 if S == 24 else 1))
    c = sub(rect(*card, 1.5 if S == 24 else 1), cut)
    marks = sub(union(*[rect(mx, y, mark, mark) for y in rows]), cut)
    lines = sub(union(*[rect(lx, y + (mark - lh) / 2, lw[i], lh) for i, y in enumerate(rows)]), cut)
    if S == 24:
        dot = circ(cx, cy - 2.6, 1.3)
        stem = rect(cx - 1, cy - 0.6, 2, 4.6)
    else:
        dot = circ(cx, cy - 2, 1)
        stem = rect(cx - 0.75, cy - 0.4, 1.5, 3.4)
    info = union(dot, stem)
    if style == "A":
        layers = [(c, PAGE), (marks, ORANGE), (lines, BLUE)]
    elif style == "B":
        layers = [(union(ring(c), marks, lines), CUR)]
    else:
        layers = [(c, vgrad("#F4F7FB", "#CBD6E2")), (ring(c), EDGE, 0.75),
                  (marks, vgrad(ORANGE_L, ORANGE)), (lines, BLUE)]
    layers += badge(style, cx, cy, r, BLUE, BLUE_L, BLUE_D)
    layers.append((info, WHITE))
    return layers


# --- generic actions (style C only) -------------------------------------------
# Drawn for the set that was chosen, soft gradient. The style argument is
# accepted for a uniform signature and ignored.

LIGHT_PAGE = vgrad("#FFFFFF", "#D3DDE8")


def _paper(p):
    return [(p, LIGHT_PAGE), (ring(p), EDGE, 0.75)]


def _mirror(p, S):
    from PySide6.QtGui import QTransform
    return QTransform(-1, 0, 0, 1, S, 0).map(p)


def new_file(style, S):
    if S == 24:
        cx, cy, r, arm, w = 17, 17, 6, 3.5, 2
        layers = page("C", S, 2, 1, 15, 20, 5, circ(cx, cy, r + 1.5))
    else:
        cx, cy, r, arm, w = 11.5, 11.5, 4.5, 2.5, 1.5
        layers = page("C", S, 1, 0, 10, 14, 3, circ(cx, cy, r + 1))
    layers += badge("C", cx, cy, r, GREEN, GREEN_L, GREEN_D)
    plus = union(rect(cx - arm, cy - w / 2, 2 * arm, w), rect(cx - w / 2, cy - arm, w, 2 * arm))
    return layers + [(plus, WHITE)]


def file_open(style, S):
    if S == 24:
        back = poly((1, 3), (8, 3), (10, 5), (20, 5), (20, 21), (1, 21))
        front = poly((5, 10), (23, 10), (19.5, 21), (1, 21))
    else:
        back = poly((0.5, 2), (5, 2), (6.5, 3.5), (13.5, 3.5), (13.5, 14), (0.5, 14))
        front = poly((3.5, 7), (15.5, 7), (13, 14), (0.5, 14))
    back = sub(back, front)
    return [(back, vgrad("#E9A93A", WOOD_D)), (ring(back), WOOD_D, 0.6),
            (front, vgrad("#FFE08A", "#F0AE34")), (ring(front), WOOD_D, 0.7)]


def file_save(style, S):
    if S == 24:
        body = rect(2, 2, 20, 20, 2.5)
        shutter = rect(7, 4, 10, 6, 0.5)
        slot = rect(13, 5, 2, 3.5)
        label = rect(5.5, 12.5, 13, 9.5, 1)
        lines = union(rect(8, 15, 8, 1.5), rect(8, 18, 8, 1.5))
    else:
        body = rect(1, 1, 14, 14, 2)
        shutter = rect(4, 2, 8, 4)
        slot = rect(9, 2.75, 1.5, 2.5)
        label = rect(3.5, 8.5, 9, 6.5, 0.5)
        lines = union(rect(5, 10.5, 6, 1), rect(5, 12.5, 6, 1))
    return [(body, dgrad(BLUE_L, BLUE_D)), (ring(body), BLUE_D, 0.6),
            (shutter, vgrad(STEEL_L, STEEL)), (slot, BLUE_D),
            (label, LIGHT_PAGE), (lines, BLUE_L)]


def file_save_as(style, S):
    """Save As: the floppy of file_save with a pencil across its lower right corner."""
    if S == 24:
        whole, pencil = _pencil((11, 23), (23, 11), 4.5)
        cut = grow(whole, 1.5)
    else:
        whole, pencil = _pencil((7.5, 15.5), (15.5, 7.5), 3.2)
        cut = grow(whole, 1)
    return [(sub(layer[0], cut),) + tuple(layer[1:]) for layer in file_save(style, S)] + pencil


def print_doc(style, S):
    if S == 24:
        paper_in = rect(6, 1, 12, 9)
        body = rect(1, 8, 22, 10, 2.5)
        tray = rect(5, 14, 14, 1.5)
        paper_out = rect(6, 15, 12, 8)
        lines = union(rect(8, 17.5, 8, 1.5), rect(8, 20, 5, 1.5))
        led = circ(19, 11, 1.2)
    else:
        paper_in = rect(4, 0.5, 8, 6)
        body = rect(0.5, 5, 15, 7.5, 1.5)
        tray = rect(3, 9.5, 10, 1)
        paper_out = rect(4, 10, 8, 5.5)
        lines = union(rect(5.5, 11.5, 5, 1), rect(5.5, 13.5, 3, 1))
        led = rect(12, 6.5, 1.5, 1.5)
    body = sub(body, paper_out)
    return (_paper(sub(paper_in, body)) +
            [(body, vgrad("#8FB0D6", "#3F6491")), (ring(body), BLUE_D, 0.55),
             (tray, BLUE_D, 0.8), (led, GREEN_L)] + _paper(paper_out) + [(lines, BLUE_L)])


def _undo_arrow(S):
    if S == 24:
        tip, back, half, w = 1.5, 9, 5.5, 3
        ax, ay, ar = 14.5, 13, 5.5
        tail0 = 7
    else:
        tip, back, half, w = 0.5, 6, 4, 2
        ax, ay, ar = 9.5, 8.75, 3.75
        tail0 = 4.5
    top_y = ay - ar
    bend = arc_stroke(ax, ay, ar, -90, 180, w)
    bar = rect(back - 0.3, top_y - w / 2, ax - back + 0.3, w)
    tail = rect(tail0, ay + ar - w / 2, ax - tail0, w)
    head = poly((tip, top_y), (back, top_y - half), (back, top_y + half))
    return union(bend, bar, tail, head)


def undo(style, S):
    a = _undo_arrow(S)
    return [(a, vgrad("#7DBDFF", BLUE)), (ring(a), BLUE_D, 0.35)]


def redo(style, S):
    a = _mirror(_undo_arrow(S), S)
    return [(a, vgrad("#7DBDFF", BLUE)), (ring(a), BLUE_D, 0.35)]


def cut(style, S):
    if S == 24:
        rings = [(6, 18.5), (18, 18.5)]
        ro, ri = 4, 2
        blades = [polyline([(8, 15), (17.5, 1.5)], 2.8, Qt.RoundCap), polyline([(16, 15), (6.5, 1.5)], 2.8, Qt.RoundCap)]
        pivot = circ(12, 9.3, 1)
    else:
        rings = [(4, 12.5), (12, 12.5)]
        ro, ri = 3, 1.4
        blades = [polyline([(5.4, 10.2), (11.8, 1)], 2, Qt.RoundCap), polyline([(10.6, 10.2), (4.2, 1)], 2, Qt.RoundCap)]
        pivot = circ(8, 6.4, 0.7)
    loops = union(*[sub(circ(x, y, ro), circ(x, y, ri)) for x, y in rings])
    holes = union(*[circ(x, y, ri) for x, y in rings])
    blade = sub(union(*blades), loops, holes)
    return [(blade, lin(0, 0, 1, 1, (0, STEEL_L), (1, STEEL))), (ring(blade), STEEL_D, 0.8),
            (pivot, STEEL_D),
            (loops, vgrad(RED_L, RED)), (ring(loops), RED_D, 0.35)]


def copy(style, S):
    if S == 24:
        back, front = rect(2, 1, 13, 16, 1.5), rect(8, 6, 14, 17, 1.5)
        lines = union(rect(11, 10, 8, 1.5), rect(11, 13.5, 8, 1.5), rect(11, 17, 5, 1.5))
        gap = 1.5
    else:
        back, front = rect(1, 1, 9, 11, 1), rect(6, 5, 9, 11, 1)
        lines = union(rect(8, 7, 5, 1), rect(8, 9.5, 5, 1), rect(8, 12, 3, 1))
        gap = 1
    back = sub(back, grow(front, gap))
    return _paper(back) + _paper(front) + [(lines, BLUE_L)]


def paste(style, S):
    if S == 24:
        board = rect(3, 3, 18, 20.5, 2)
        sheet = rect(6, 7, 12, 14)
        clip = rect(8, 0.5, 8, 5.5, 1.5)
        hole = rect(10.5, 1.8, 3, 1.4, 0.7)
        lines = union(rect(8, 10.5, 8, 1.5), rect(8, 14, 8, 1.5), rect(8, 17.5, 5, 1.5))
    else:
        board = rect(1.5, 2, 13, 13.5, 1.5)
        sheet = rect(3.5, 5, 9, 9)
        clip = rect(5, 0.5, 6, 3.5, 1)
        hole = rect(7, 1.3, 2, 1, 0.5)
        lines = union(rect(5, 7, 6, 1), rect(5, 9, 6, 1), rect(5, 11, 4, 1))
    clip = sub(clip, hole)
    board = sub(board, grow(clip, 0.5 if S == 16 else 1))
    return ([(board, vgrad(WOOD_L, WOOD_D)), (ring(board), WOOD_D, 0.6)] + _paper(sheet) +
            [(lines, BLUE_L), (clip, vgrad(STEEL_L, STEEL_D)), (ring(clip), STEEL_D, 0.7)])


def find(style, S):
    if S == 24:
        cx, cy, r, rw = 9.5, 9.5, 7.5, 2.5
        handle = polyline([(15.3, 15.3), (21.5, 21.5)], 4, Qt.RoundCap)
    else:
        cx, cy, r, rw = 6.5, 6.5, 5.25, 1.75
        handle = polyline([(10.5, 10.5), (14.5, 14.5)], 2.75, Qt.RoundCap)
    disc = circ(cx, cy, r)
    rim = sub(disc, circ(cx, cy, r - rw))
    glass = circ(cx, cy, r - rw)
    shine = inter(glass, circ(cx - r * 0.25, cy - r * 0.25, (r - rw) * 0.75))
    handle = sub(handle, disc)
    return [(glass, vgrad("#EAF4FF", BLUE_LL), 0.85), (shine, WHITE, 0.6),
            (handle, vgrad(WOOD, WOOD_D)), (ring(handle), WOOD_D, 0.5),
            (rim, vgrad(AMBER_L, AMBER_D)), (ring(rim), AMBER_D, 0.5)]



# --- batch 2: the rest of the main and worksheet toolbars -----------------------


def _plug(S, x, y, light, mid, dark, cable=True):
    """A plug pointing right: body at (x, y), two prongs, a cable to the left."""
    if S == 24:
        body = rect(x, y, 7, 10, 2)
        prongs = union(rect(x + 7, y + 2, 3.5, 2), rect(x + 7, y + 6, 3.5, 2))
        wire = rect(0, y + 3.75, x + 0.5, 2.5) if cable and x > 0 else QPainterPath()
    else:
        body = rect(x, y, 5, 7, 1)
        prongs = union(rect(x + 5, y + 1.25, 2.5, 1.5), rect(x + 5, y + 4.25, 2.5, 1.5))
        wire = rect(0, y + 2.75, x + 0.5, 1.5) if cable and x > 0 else QPainterPath()
    return ([(prongs, vgrad(STEEL_L, STEEL)), (ring(prongs), STEEL_D, 0.6),
             (wire, mid), (body, vgrad(light, mid)), (ring(body), dark, 0.45)])


def connect(style, S):
    if S == 24:
        layers = cylinder_layers("C", S, 13, 2, 10, 20, 4)
        layers += _plug(S, 3, 7, GREEN_L, GREEN, GREEN_D)
    else:
        layers = cylinder_layers("C", S, 9, 1, 7, 14, 3, band=False)
        layers += _plug(S, 2, 4.5, GREEN_L, GREEN, GREEN_D)
    return layers


def disconnect(style, S):
    if S == 24:
        layers = cylinder_layers("C", S, 14, 2, 9, 20, 4)
        layers += _plug(S, 0, 7, RED_L, RED, RED_D, cable=False)
        sparks = union(polyline([(11.5, 6), (12.6, 8)], 1.4), polyline([(11.5, 18), (12.6, 16)], 1.4))
    else:
        layers = cylinder_layers("C", S, 10, 1, 6, 14, 3, band=False)
        layers += _plug(S, 0, 4.5, RED_L, RED, RED_D, cable=False)
        sparks = QPainterPath()
    return layers + [(sparks, AMBER)]


def _swap_arrows(cx, cy, S):
    if S == 24:
        w, l, hh, hl, dy = 1.6, 3.2, 2.0, 2.4, 1.9
    else:
        w, l, hh, hl, dy = 1.1, 2.3, 1.5, 1.8, 1.4
    top = union(rect(cx - l, cy - dy - w / 2, l + 0.3, w),
                poly((cx + l, cy - dy), (cx, cy - dy - hh), (cx, cy - dy + hh)))
    bottom = union(rect(cx - 0.3, cy + dy - w / 2, l + 0.3, w),
                   poly((cx - l, cy + dy), (cx, cy + dy - hh), (cx, cy + dy + hh)))
    return union(top, bottom)


def changeconnect(style, S):
    g = _cyl_badge_geom(S)
    cut = circ(g["cx"], g["cy"], g["r"] + (1.5 if S == 24 else 1))
    layers = cylinder_layers("C", S, g["x"], g["y"], g["w"], g["h"], g["cap"], cut)
    layers += badge("C", g["cx"], g["cy"], g["r"], PURPLE, PURPLE_L, PURPLE_D)
    return layers + [(_swap_arrows(g["cx"], g["cy"], S), WHITE)]


def _padlock(S, x, y):
    if S == 24:
        body = rect(x, y, 10, 8, 1.5)
        shackle = union(arc_stroke(x + 5, y, 3, 0, 180, 2), rect(x + 1, y - 0.5, 2, 1), rect(x + 7, y - 0.5, 2, 1))
        hole = union(circ(x + 5, y + 3.3, 1.2), rect(x + 4.4, y + 3.3, 1.2, 2.6))
    else:
        body = rect(x, y, 7, 6, 1)
        shackle = union(arc_stroke(x + 3.5, y, 2.1, 0, 180, 1.4), rect(x + 0.7, y - 0.5, 1.4, 1), rect(x + 4.9, y - 0.5, 1.4, 1))
        hole = rect(x + 3, y + 2, 1, 2.5)
    return union(body, shackle), body, shackle, hole


def lockconnection(style, S):
    if S == 24:
        whole, body, shackle, hole = _padlock(S, 13, 14)
        layers = cylinder_layers("C", S, 1, 1, 16, 20, 6, grow(whole, 1.5))
    else:
        whole, body, shackle, hole = _padlock(S, 9, 9.5)
        layers = cylinder_layers("C", S, 0.5, 0.5, 11, 14, 4, grow(whole, 1))
    body = sub(body, hole)
    return layers + [(shackle, vgrad(STEEL_L, STEEL_D)), (ring(shackle), STEEL_D, 0.5),
                     (body, vgrad(AMBER_L, AMBER_D)), (ring(body), AMBER_D, 0.6)]


def clock(style, S):
    if S == 24:
        cx, cy, r, rw = 12, 13.5, 9.5, 2
        crown = union(rect(10, 0.5, 4, 2, 0.5), rect(11, 2, 2, 2))
        button = polyline([(18.6, 5.6), (20.2, 4)], 2, Qt.RoundCap)
        hands = union(polyline([(cx, cy), (cx, cy - 5.5)], 1.6), polyline([(cx, cy), (cx + 3.8, cy + 1.6)], 1.6))
        dot = circ(cx, cy, 1.4)
    else:
        cx, cy, r, rw = 8, 9, 6.5, 1.5
        crown = union(rect(6.5, 0.5, 3, 1.3, 0.3), rect(7.25, 1.5, 1.5, 1.2))
        button = polyline([(12.4, 3.6), (13.5, 2.5)], 1.5, Qt.RoundCap)
        hands = union(rect(7.5, 5, 1, 4.5), rect(8, 8.5, 3, 1))
        dot = QPainterPath()
    face = circ(cx, cy, r - rw)
    rim = sub(circ(cx, cy, r), face)
    return [(crown, vgrad(STEEL_L, STEEL_D)), (button, STEEL),
            (face, vgrad("#FFFFFF", "#D9E3EE")), (rim, vgrad("#7DBDFF", BLUE)), (ring(rim), BLUE_D, 0.35),
            (hands, BLUE_D), (dot, RED)]


def _triangle(S, up):
    if S == 24:
        t = poly((12, 6.5), (19.5, 17.5), (4.5, 17.5)) if up else poly((12, 17.5), (19.5, 6.5), (4.5, 6.5))
        return grow(t, 1.5)
    t = poly((8, 4.5), (12.5, 11.5), (3.5, 11.5)) if up else poly((8, 11.5), (12.5, 4.5), (3.5, 4.5))
    return grow(t, 1)


def up(style, S):
    t = _triangle(S, True)
    return [(t, vgrad("#7DBDFF", BLUE)), (ring(t), BLUE_D, 0.4)]


def down(style, S):
    t = _triangle(S, False)
    return [(t, vgrad("#7DBDFF", BLUE)), (ring(t), BLUE_D, 0.4)]


def eraselog(style, S):
    if S == 24:
        cx, cy, length, width = 16.5, 16, 13, 6.5
        layers_page = (2, 1, 15, 20, 5)
        lines = [rect(5, 6, 8, 1.5), rect(5, 9.5, 8, 1.5), rect(5, 13, 5, 1.5)]
        gap = 1.5
    else:
        cx, cy, length, width = 11, 10.5, 9, 4.5
        layers_page = (1, 0, 10, 14, 3)
        lines = [rect(3, 3.5, 5, 1), rect(3, 5.5, 5, 1), rect(3, 7.5, 3, 1)]
        gap = 1
    a = math.radians(-45)
    ux, uy = math.cos(a), math.sin(a)     # along the eraser, up and to the right
    vx, vy = -uy, ux                      # across it
    def pt(t, s):
        return (cx + ux * t + vx * s, cy + uy * t + vy * s)
    hl, hw = length / 2, width / 2
    eraser = poly(pt(-hl, -hw), pt(hl, -hw), pt(hl, hw), pt(-hl, hw))
    tip = poly(pt(-hl, -hw), pt(-hl * 0.15, -hw), pt(-hl * 0.15, hw), pt(-hl, hw))
    sleeve = sub(eraser, tip)
    cut = grow(eraser, gap)
    layers = page("C", S, *layers_page, cut=cut)
    layers.append((sub(union(*lines), cut), BLUE_L))
    return layers + [(sleeve, vgrad(BLUE_L, BLUE)), (tip, vgrad("#FFB3C1", "#E46A86")),
                     (ring(eraser), BLUE_D, 0.45)]


def executestep(style, S):
    if S == 24:
        tri = poly((1.5, 6.5), (1.5, 17.5), (9.5, 12))
        lines = [rect(12, 3, 11, 3, 1), rect(12, 10.5, 11, 3, 1), rect(12, 18, 11, 3, 1)]
    else:
        tri = poly((0.5, 4), (0.5, 12), (6, 8))
        lines = [rect(8, 1.5, 8, 2, 0.5), rect(8, 7, 8, 2, 0.5), rect(8, 12.5, 8, 2, 0.5)]
    others = union(lines[0], lines[2])
    return [(tri, vgrad(GREEN_L, GREEN_D)), (ring(tri), GREEN_D, 0.6),
            (others, vgrad(STEEL_L, STEEL)), (ring(others), STEEL_D, 0.6),
            (lines[1], vgrad(BLUE_L, BLUE)), (ring(lines[1]), BLUE_D, 0.5)]


def _ribbon(S, x, y, w, h):
    notch = w * 0.5
    r = poly((x, y), (x + w, y), (x + w, y + h), (x + w / 2, y + h - notch), (x, y + h))
    return [(r, vgrad(AMBER_L, AMBER_D)), (ring(r), AMBER_D, 0.5)]


def _saved_page(S, cut):
    """A page with a bookmark ribbon: saved SQL."""
    if S == 24:
        layers = page("C", S, 2, 1, 15, 20, 5, cut)
        lines = sub(union(rect(10, 6, 3, 1.5), rect(5, 12, 8, 1.5), rect(5, 15.5, 5, 1.5)), cut)
        rib = _ribbon(S, 4.5, 1, 4, 8)
    else:
        layers = page("C", S, 1, 0, 10, 14, 3, cut)
        lines = sub(union(rect(5.5, 4, 2, 1), rect(3, 8, 5, 1), rect(3, 10, 3, 1)), cut)
        rib = _ribbon(S, 2.5, 0, 2.5, 6)
    return layers + [(lines, BLUE_L)] + rib


def insertsaved(style, S):
    if S == 24:
        cx, cy, r = 17, 17, 6
        arrow = union(rect(cx - 1, cy - 3.8, 2, 4.3), poly((cx - 3.6, cy + 0.2), (cx + 3.6, cy + 0.2), (cx, cy + 3.9)))
    else:
        cx, cy, r = 11.5, 11.5, 4.5
        arrow = union(rect(cx - 0.75, cy - 2.9, 1.5, 3.1), poly((cx - 2.6, cy + 0.1), (cx + 2.6, cy + 0.1), (cx, cy + 2.9)))
    layers = _saved_page(S, circ(cx, cy, r + (1.5 if S == 24 else 1)))
    return layers + badge("C", cx, cy, r, GREEN, GREEN_L, GREEN_D) + [(arrow, WHITE)]


def recall(style, S):
    if S == 24:
        play = poly((11, 11), (11, 23), (22, 17))
        cut = grow(play, 1.5)
    else:
        play = poly((8, 8), (8, 16), (15.5, 12))
        cut = grow(play, 1)
    return _saved_page(S, cut) + [(play, vgrad(GREEN_L, GREEN_D)), (ring(play), GREEN_D, 0.6)]


def savelast(style, S):
    layers = file_save(style, S)
    if S == 24:
        return layers + _ribbon(S, 16.5, 0, 5, 11)
    return layers + _ribbon(S, 12, 0, 3.5, 7.5)


def sqlid(style, S):
    if S == 24:
        card = rect(1, 4, 22, 16, 2)
        band = inter(card, rect(1, 4, 22, 4))
        i_bar = rect(4.5, 10.5, 2.5, 7)
        outer = union(rect(9, 10.5, 3.5, 7), ell(9, 10.5, 7, 7))
        inner = union(rect(11.5, 13, 1, 2), ell(10.5, 13, 3, 2))
        lines = union(rect(18, 11, 3, 1.5), rect(18, 14.5, 3, 1.5))
    else:
        card = rect(0, 3, 16, 11, 1.5)
        band = inter(card, rect(0, 3, 16, 3))
        i_bar = rect(2, 7.5, 1.5, 5)
        outer = union(rect(5, 7.5, 2.5, 5), ell(5, 7.5, 5, 5))
        inner = union(rect(6.5, 9, 1, 2), ell(6.5, 9, 2, 2))
        lines = union(rect(11.5, 8, 3, 1), rect(11.5, 10.5, 3, 1))
    d = sub(outer, inner)
    letters = union(i_bar, d)
    return [(card, LIGHT_PAGE), (band, vgrad(BLUE_L, BLUE)), (ring(card), EDGE, 0.75),
            (letters, vgrad(BLUE, BLUE_D)), (lines, BLUE_L)]


def stop(style, S):
    if S == 24:
        cx, cy, r = 12, 12, 11
        bar = rect(6, 10.5, 12, 3, 0.5)
    else:
        cx, cy, r = 8, 8, 7.6
        bar = rect(4, 7, 8, 2)
    k = r / math.cos(math.radians(22.5))
    octagon = poly(*[(cx + k * math.cos(math.radians(22.5 + 45 * i)) * math.cos(math.radians(22.5)),
                      cy + k * math.sin(math.radians(22.5 + 45 * i)) * math.cos(math.radians(22.5))) for i in range(8)])
    return [(octagon, vgrad(RED_L, RED)), (ring(octagon), RED_D, 0.4), (bar, WHITE)]


def pause(style, S):
    if S == 24:
        left, right = rect(5, 3, 5, 18, 1), rect(14, 3, 5, 18, 1)
    else:
        left, right = rect(3, 2, 4, 12, 0.75), rect(9, 2, 4, 12, 0.75)
    bars = union(left, right)
    return [(bars, vgrad(BLUE_L, BLUE)), (union(ring(left), ring(right)), BLUE_D, 0.4)]


def tooutput(style, S):
    if S == 24:
        win = rect(1, 3, 22, 18, 2)
        title = inter(win, rect(1, 3, 22, 4.5))
        prompt = polyline([(5, 11), (8.5, 13.75), (5, 16.5)], 2)
        cursor = rect(11, 15.5, 7, 2)
    else:
        win = rect(0, 2, 16, 12, 1.5)
        title = inter(win, rect(0, 2, 16, 3))
        prompt = polyline([(2.5, 7), (5, 9), (2.5, 11)], 1.5)
        cursor = rect(7, 10, 5, 1.5)
    return [(win, LIGHT_PAGE), (title, vgrad(BLUE_L, BLUE)), (ring(win), EDGE, 0.75),
            (prompt, GREEN), (cursor, BLUE_L)]



# --- batch 3: the Tools toolbar ------------------------------------------------

from PySide6.QtGui import QTransform


def wedge(cx, cy, r, start, sweep):
    """A pie slice; angles in degrees, counterclockwise, 0 = east."""
    p = QPainterPath(QPointF(cx, cy))
    p.arcTo(QRectF(cx - r, cy - r, 2 * r, 2 * r), start, sweep)
    p.closeSubpath()
    return p


def _fit(p, x, y, scale):
    """p scaled by scale about its bounding box corner, moved to (x, y)."""
    b = p.boundingRect()
    return QTransform(scale, 0, 0, scale, x - b.x() * scale, y - b.y() * scale).map(p)


def _bolt(S):
    if S == 24:
        return poly((13, 1), (5, 13), (11, 13), (9, 23), (19, 10), (13, 10), (17, 1))
    return poly((9, 0.5), (3, 9), (7, 9), (5.5, 15.5), (13, 6.5), (9, 6.5), (12, 0.5))


def _bolt_layers(b):
    return [(b, vgrad(AMBER_L, AMBER)), (ring(b), AMBER_D, 0.75)]


def _magnifier(cx, cy, r, rw, end, hw):
    """The lens of find: an amber rim, pale glass and a wooden handle to end."""
    disc = circ(cx, cy, r)
    glass = circ(cx, cy, r - rw)
    rim = sub(disc, glass)
    k = (r - 0.5) * math.sqrt(0.5)
    handle = sub(polyline([(cx + k, cy + k), end], hw, Qt.RoundCap), disc)
    return union(disc, handle), [
        (glass, vgrad("#EAF4FF", BLUE_LL), 0.85),
        (handle, vgrad(WOOD, WOOD_D)), (ring(handle), WOOD_D, 0.5),
        (rim, vgrad(AMBER_L, AMBER_D)), (ring(rim), AMBER_D, 0.5)]


def _pencil(tip, end, w):
    """A pencil from its point at tip to its eraser at end."""
    (x0, y0), (x1, y1) = tip, end
    L = math.hypot(x1 - x0, y1 - y0)
    ux, uy = (x1 - x0) / L, (y1 - y0) / L
    vx, vy = -uy, ux

    def pt(t, s):
        return (x0 + ux * t + vx * s, y0 + uy * t + vy * s)
    h = w / 2
    cone, eras, ferr = w * 1.1, w * 0.75, w * 0.45
    whole = poly(pt(0, 0), pt(cone, -h), pt(L, -h), pt(L, h), pt(cone, h))
    wood = poly(pt(0, 0), pt(cone, -h), pt(cone, h))
    lead = poly(pt(0, 0), pt(cone * 0.4, -h * 0.4), pt(cone * 0.4, h * 0.4))
    body = poly(pt(cone, -h), pt(L - eras - ferr, -h), pt(L - eras - ferr, h), pt(cone, h))
    band = poly(pt(L - eras - ferr, -h), pt(L - eras, -h), pt(L - eras, h), pt(L - eras - ferr, h))
    rubber = poly(pt(L - eras, -h), pt(L, -h), pt(L, h), pt(L - eras, h))
    layers = [(sub(wood, lead), WOOD_L), (lead, BLUE_D),
              (body, dgrad(AMBER_L, AMBER)), (band, vgrad(STEEL_L, STEEL)),
              (rubber, vgrad("#FFB3C1", "#E46A86")), (ring(whole), AMBER_D, 0.55)]
    return whole, layers


def _cyl_cut(S, shape, gap=None):
    """The badge cylinder of commit with shape cut out of it."""
    g = _cyl_badge_geom(S)
    gap = gap if gap is not None else (1.5 if S == 24 else 1)
    return cylinder_layers("C", S, g["x"], g["y"], g["w"], g["h"], g["cap"], grow(shape, gap))


def _card(p, header=None):
    """A pale card with an optional blue header band."""
    layers = [(p, LIGHT_PAGE)]
    if header is not None:
        layers.append((inter(p, header), vgrad(BLUE_L, BLUE)))
    return layers + [(ring(p), EDGE, 0.75)]


def toworksheet(style, S):
    """SQL Editor: a page of syntax-colored code."""
    if S == 24:
        layers = page("C", S, 3, 1, 18, 22, 5)
        rows = [[(6, 8, 4, BLUE), (11, 8, 5, ORANGE)], [(8, 12, 9, GREEN)],
                [(6, 16, 3, BLUE), (10, 16, 6, PURPLE)]]
        h = 2
    else:
        layers = page("C", S, 2, 0, 12, 15, 4)
        rows = [[(4, 5, 3, BLUE), (8, 5, 3, ORANGE)], [(5, 8, 6, GREEN)],
                [(4, 11, 2, BLUE), (7, 11, 4, PURPLE)]]
        h = 1
    for row in rows:
        for x, y, w, c in row:
            layers.append((rect(x, y, w, h), c))
    return layers


def compile_code(style, S):
    """Compile, and the PL/SQL Editor: a lightning bolt."""
    return _bolt_layers(_bolt(S))


def toanalyze(style, S):
    """Statistics Manager: a database with a bar-chart badge."""
    g = _cyl_badge_geom(S)
    cx, cy, r = g["cx"], g["cy"], g["r"]
    layers = _cyl_cut(S, circ(cx, cy, r))
    layers += badge("C", cx, cy, r, TEAL, TEAL_L, TEAL_D)
    if S == 24:
        bars = union(rect(13.5, 17.5, 2, 3), rect(16, 15.5, 2, 5), rect(18.5, 13.5, 2, 7))
    else:
        bars = union(rect(9, 12, 1, 2), rect(11, 11, 1, 3), rect(13, 10, 1, 4))
    return layers + [(bars, WHITE)]


def tobackup(style, S):
    """Backup Manager: a lifebuoy."""
    if S == 24:
        cx, cy, R, ri = 12, 12, 10.5, 5
    else:
        cx, cy, R, ri = 8, 8, 7.5, 3.5
    hole = circ(cx, cy, ri)
    buoy = sub(circ(cx, cy, R), hole)
    red = sub(union(*[wedge(cx, cy, R + 1, a - 25, 50) for a in (45, 135, 225, 315)]), hole)
    red = inter(red, buoy)
    white = sub(buoy, red)
    return [(white, LIGHT_PAGE), (red, vgrad(RED_L, RED)),
            (ring(buoy), RED_D, 0.5)]


def tocurrent(style, S):
    """Current Session: a person on a round target."""
    if S == 24:
        disc = circ(12, 12, 11)
        head = circ(12, 9, 4)
        body = ell(4, 14.5, 16, 15)
    else:
        disc = circ(8, 8, 7.5)
        head = circ(8, 6, 2.75)
        body = ell(2.5, 9.5, 11, 10)
    body = inter(body, disc)
    gap = 1 if S == 24 else 0.75
    neck = sub(body, grow(head, gap))
    return [(disc, vgrad("#E4F0FC", BLUE_L)), (ring(disc), BLUE, 0.8),
            (neck, vgrad(TEAL_L, TEAL_D)), (head, vgrad(TEAL_L, TEAL)),
            (ring(head), TEAL_D, 0.5)]


def toinvalid(style, S):
    """Invalid Objects: a database with the bolt of compile."""
    if S == 24:
        b = _fit(_bolt(24), 13.5, 10.5, 0.57)
    else:
        b = _fit(_bolt(16), 9.5, 6.5, 0.6)
    return _cyl_cut(S, b) + _bolt_layers(b)


def _cycle_arrows(cx, cy, r, w, hl, hh, starts, sweep):
    out = QPainterPath()
    for a0 in starts:
        a = math.radians(a0 + sweep)
        px, py = cx + r * math.cos(a), cy - r * math.sin(a)
        tx, ty = -math.sin(a), -math.cos(a)       # along the sweep
        nx, ny = math.cos(a), -math.sin(a)        # outward
        head = poly((px + tx * hl, py + ty * hl), (px + nx * hh, py + ny * hh), (px - nx * hh, py - ny * hh))
        out = union(out, arc_stroke(cx, cy, r, a0, sweep + 2, w), head)
    return out


def torollback(style, S):
    """Rollback Segments: three orange arrows chasing round a circle."""
    if S == 24:
        a = _cycle_arrows(12, 12, 8, 3, 4, 3.5, (110, 230, 350), 78)
    else:
        a = _cycle_arrows(8, 8, 5.25, 2, 2.8, 2.5, (110, 230, 350), 74)
    return [(a, vgrad(ORANGE_L, ORANGE)), (ring(a), ORANGE_D, 0.5)]


def toscript(style, S):
    """DB Extraction/Compare/Search: a script page and a database."""
    if S == 24:
        cyl = (11, 8, 12, 15, 4.5)
        body, _ = cylinder(*cyl)
        cut = grow(body, 1.5)
        layers = page("C", S, 1, 1, 14, 18, 4, cut)
        lines = sub(union(rect(4, 6, 6, 1.5), rect(4, 9.5, 7, 1.5), rect(4, 13, 5, 1.5)), cut)
        layers.append((lines, BLUE_L))
        return layers + cylinder_layers("C", S, *cyl)
    cyl = (8, 5, 8, 10.5, 3)
    body, _ = cylinder(*cyl)
    cut = grow(body, 1)
    layers = page("C", S, 1, 0, 9, 12, 3, cut)
    lines = sub(union(rect(3, 4, 3, 1), rect(3, 6, 4, 1), rect(3, 8, 3, 1)), cut)
    layers.append((lines, BLUE_L))
    return layers + cylinder_layers("C", S, *cyl, band=False)


def _shield(S):
    p = QPainterPath()
    if S == 24:
        p.moveTo(12, 1.5)
        p.lineTo(20.5, 4.5)
        p.lineTo(20.5, 11)
        p.cubicTo(20.5, 17, 16.5, 20.5, 12, 22.5)
        p.cubicTo(7.5, 20.5, 3.5, 17, 3.5, 11)
        p.lineTo(3.5, 4.5)
    else:
        p.moveTo(8, 0.5)
        p.lineTo(14, 2.5)
        p.lineTo(14, 7.5)
        p.cubicTo(14, 11.5, 11, 14, 8, 15.5)
        p.cubicTo(5, 14, 2, 11.5, 2, 7.5)
        p.lineTo(2, 2.5)
    p.closeSubpath()
    return p


def tosecurity(style, S):
    """Security Manager: a shield with a keyhole."""
    s = _shield(S)
    if S == 24:
        hole = union(circ(12, 10, 2.4), poly((10.6, 11), (13.4, 11), (14.2, 17), (9.8, 17)))
        left = rect(0, 0, 12, 24)
    else:
        hole = union(circ(8, 6.5, 1.7), poly((7, 7.2), (9, 7.2), (9.6, 11.5), (6.4, 11.5)))
        left = rect(0, 0, 8, 16)
    return [(s, vgrad(BLUE_L, BLUE_D)), (inter(s, left), WHITE, 0.14), (ring(s), BLUE_D, 0.6),
            (hole, WHITE)]


def tosgatrace(style, S):
    """SGA Trace: a memory module under a magnifier."""
    if S == 24:
        stick = rect(1, 3, 22, 11, 1.5)
        chips = [rect(3.5, 5, 4, 5), rect(9, 5, 4, 5), rect(14.5, 5, 4, 5)]
        pins = [rect(x, 11.5, 1.2, 2.5) for x in (3, 5, 7, 9, 11, 13, 15, 17, 19)]
        lens, lens_layers = _magnifier(16, 16, 5, 1.8, (21.8, 21.8), 2.8)
        gap = 1.5
    else:
        stick = rect(0, 2, 16, 8, 1)
        chips = [rect(2, 3.5, 3, 3.5), rect(6.5, 3.5, 3, 3.5), rect(11, 3.5, 3, 3.5)]
        pins = [rect(x, 8, 1, 2) for x in (2, 4, 6, 8)]
        lens, lens_layers = _magnifier(10.5, 10.5, 3.75, 1.4, (14.6, 14.6), 2)
        gap = 1
    cut = grow(lens, gap)
    stick = sub(stick, cut)
    chips = sub(union(*chips), cut)
    pins = sub(union(*pins), cut)
    return ([(stick, vgrad(GREEN_L, GREEN_D)), (ring(stick), GREEN_D, 0.6),
             (chips, vgrad(BLUE, BLUE_D)), (pins, vgrad(AMBER_L, AMBER))] + lens_layers)


def _drums(S, x, w, ys, h, cap, cut=None):
    """A stack of flat drums, bottom one drawn first: storage."""
    layers = []
    for y in reversed(ys):
        body, top = cylinder(x, y, w, h, cap)
        rim = lower_half_of(ring(top, 1.0), y + cap / 2)
        if cut is not None:
            body, top, rim = (sub(q, cut) for q in (body, top, rim))
        layers += [(body, cylgrad(TEAL_D, TEAL, TEAL_L)), (top, vgrad("#8EDDE2", TEAL_L)),
                   (ring(body), TEAL_D, 0.85), (rim, WHITE, 0.35)]
    return layers


def tostorage(style, S):
    """Storage Manager: a stack of drums."""
    if S == 24:
        return _drums(S, 3, 18, (1, 8, 15), 8, 5)
    return _drums(S, 1, 14, (0.5, 5.5, 10.5), 5, 3.5)


def _briefcase(S):
    if S == 24:
        case = rect(1, 7, 22, 15, 2)
        handle = sub(rect(8, 3, 8, 6, 2), rect(10, 5, 4, 4))
        seam = rect(1, 12.5, 22, 1.5)
        clasp = rect(10.5, 11, 3, 4, 0.75)
    else:
        case = rect(0.5, 4.5, 15, 10.5, 1.5)
        handle = sub(rect(5, 1.5, 6, 4, 1.5), rect(6.5, 3, 3, 3))
        seam = rect(0.5, 8, 15, 1)
        clasp = rect(7, 7, 2, 3, 0.5)
    handle = sub(handle, case)
    return case, [(handle, vgrad(WOOD, WOOD_D)), (ring(handle), WOOD_D, 0.5),
                  (case, vgrad(WOOD_L, WOOD_D)), (inter(seam, case), WOOD_D, 0.55),
                  (ring(case), WOOD_D, 0.6), (clasp, vgrad(AMBER_L, AMBER_D))]


def totemplate(style, S):
    """Project Manager: a briefcase."""
    return _briefcase(S)[1]


def totemporary(style, S):
    """Temporary Objects: an hourglass."""
    if S == 24:
        caps = union(rect(5, 1, 14, 2.5, 1), rect(5, 20.5, 14, 2.5, 1))
        glass = poly((7, 3.5), (17, 3.5), (17, 6), (13, 11), (13, 13), (17, 18), (17, 20.5),
                     (7, 20.5), (7, 18), (11, 13), (11, 11), (7, 6))
        sand = union(poly((8.5, 7), (15.5, 7), (12.6, 10.8), (11.4, 10.8)),
                     rect(11.6, 10.5, 0.8, 6.5),
                     poly((7.5, 20.5), (16.5, 20.5), (16.5, 19.3), (12, 16), (7.5, 19.3)))
    else:
        caps = union(rect(3, 0.5, 10, 2, 0.5), rect(3, 13.5, 10, 2, 0.5))
        glass = poly((4.5, 2.5), (11.5, 2.5), (11.5, 4), (8.8, 7.3), (8.8, 8.7), (11.5, 12),
                     (11.5, 13.5), (4.5, 13.5), (4.5, 12), (7.2, 8.7), (7.2, 7.3), (4.5, 4))
        sand = union(poly((5.5, 4.5), (10.5, 4.5), (8.6, 7), (7.4, 7)),
                     rect(7.6, 7, 0.8, 4),
                     poly((5, 13.5), (11, 13.5), (11, 12.6), (8, 10.5), (5, 12.6)))
    return [(glass, vgrad("#F2F8FF", BLUE_LL)), (ring(glass), EDGE, 0.7),
            (inter(sand, glass), vgrad(AMBER_L, AMBER)),
            (caps, vgrad(WOOD, WOOD_D)), (ring(caps), WOOD_D, 0.5)]


def totuning(style, S):
    """Server Tuning: a gauge with green, amber and red zones."""
    if S == 24:
        cx, cy, R, clip, rb, bw, nl, nw, hr = 12, 15.5, 11, 20, 7.5, 2.5, 7, 1.8, 2
    else:
        cx, cy, R, clip, rb, bw, nl, nw, hr = 8, 10.5, 7.5, 14, 5, 1.75, 4.6, 1.3, 1.4
    face = inter(circ(cx, cy, R), rect(0, 0, 2 * cx, clip))
    zones = [(180, GREEN), (120, AMBER), (60, RED)]
    layers = [(face, vgrad("#FFFFFF", "#CBD8E6")), (ring(face), EDGE, 0.85)]
    for start, c in zones:
        layers.append((arc_stroke(cx, cy, rb, start, -60, bw), c))
    a = math.radians(55)
    needle = polyline([(cx, cy), (cx + nl * math.cos(a), cy - nl * math.sin(a))], nw, Qt.RoundCap)
    return layers + [(needle, BLUE_D), (circ(cx, cy, hr), vgrad(BLUE, BLUE_D))]


def unittest(style, S):
    """PL/SQL Unit Tester: a checklist, two tests passed and one failed."""
    if S == 24:
        card = rect(2, 1, 20, 22, 2)
        rows = (6, 12, 18)
        checks = [polyline([(5, y), (6.8, y + 1.8), (9.8, y - 1.6)], 2) for y in rows[:2]]
        y = rows[2]
        cross = union(polyline([(5.2, y - 2), (9.2, y + 2)], 2), polyline([(5.2, y + 2), (9.2, y - 2)], 2))
        lines = union(*[rect(12, yy - 1, 7, 2) for yy in rows])
    else:
        card = rect(1, 0.5, 14, 15, 1.5)
        rows = (4, 8, 12)
        checks = [polyline([(3, y), (4.3, y + 1.3), (6.5, y - 1.3)], 1.5) for y in rows[:2]]
        y = rows[2]
        cross = union(polyline([(3.2, y - 1.4), (6, y + 1.4)], 1.5), polyline([(3.2, y + 1.4), (6, y - 1.4)], 1.5))
        lines = union(*[rect(8, yy - 0.5, 5, 1) for yy in rows])
    return _card(card) + [(lines, BLUE_L), (union(*checks), GREEN), (cross, RED)]


def awrtool(style, S):
    """AWR Report: a report page with a bar chart."""
    if S == 24:
        layers = page("C", S, 3, 1, 18, 22, 5)
        title = rect(6, 5, 7, 2)
        bars = [(6, 13, 3, 6, BLUE, BLUE_L), (10.5, 9, 3, 10, ORANGE, ORANGE_L), (15, 11, 3, 8, GREEN, GREEN_L)]
    else:
        layers = page("C", S, 2, 0, 12, 15, 4)
        title = rect(4, 3, 5, 1)
        bars = [(4, 9, 2, 4, BLUE, BLUE_L), (7, 6, 2, 7, ORANGE, ORANGE_L), (10, 8, 2, 5, GREEN, GREEN_L)]
    layers.append((title, BLUE_L))
    for x, y, w, h, c, cl in bars:
        layers.append((rect(x, y, w, h), vgrad(cl, c)))
    return layers


def tosqledit(style, S):
    """SQL Dictionary Editor: a database and a pencil."""
    if S == 24:
        whole, pencil = _pencil((11.5, 22.5), (22.5, 9), 4.5)
    else:
        whole, pencil = _pencil((7.5, 15.5), (15.5, 6), 3.2)
    return _cyl_cut(S, whole) + pencil


def erschema(style, S):
    """ER Schema: two entities joined by a relation."""
    if S == 24:
        a, b = rect(1, 1, 12, 9, 1.5), rect(11, 14, 12, 9, 1.5)
        ha, hb = rect(1, 1, 12, 3.5), rect(11, 14, 12, 3.5)
        rows = union(rect(3.5, 6.5, 7, 1.5), rect(13.5, 19.5, 7, 1.5))
        link = union(rect(6, 10, 2, 9.5), rect(6, 17.5, 5, 2),
                     polyline([(8.5, 15.8), (10.8, 18.5)], 1.4), polyline([(8.5, 21.2), (10.8, 18.5)], 1.4))
    else:
        a, b = rect(1, 1, 8, 6, 1), rect(7, 9, 8, 6, 1)
        ha, hb = rect(1, 1, 8, 2), rect(7, 9, 8, 2)
        rows = union(rect(3, 4, 4, 1), rect(9, 12, 4, 1))
        link = union(rect(4, 7, 1, 6), rect(4, 12, 3, 1))
    return _card(a, ha) + _card(b, hb) + [(rows, BLUE_L), (link, TEAL)]



# --- batch 4: generic actions and result views ---------------------------------


def _cut_layers(layers, cut):
    out = []
    for layer in layers:
        out.append((sub(layer[0], cut),) + tuple(layer[1:]))
    return out


def _blue_shape(p):
    return [(p, vgrad("#7DBDFF", BLUE)), (ring(p), BLUE_D, 0.4)]


def _slash(S):
    if S == 24:
        return polyline([(3, 21.5), (21, 3.5)], 2.6)
    return polyline([(2, 14.5), (14, 2)], 1.8)


def _no(layers, S):
    """layers struck through with a red slash, a gap cut round it."""
    s = _slash(S)
    return _cut_layers(layers, grow(s, 1 if S == 24 else 0.75)) + [(s, vgrad(RED_L, RED)), (ring(s), RED_D, 0.3)]


def add(style, S):
    if S == 24:
        p = union(rect(9, 3, 6, 18, 1.5), rect(3, 9, 18, 6, 1.5))
    else:
        p = union(rect(6, 2, 4, 12, 1), rect(2, 6, 12, 4, 1))
    return [(p, vgrad(GREEN_L, GREEN_D)), (ring(p), GREEN_D, 0.6)]


def minus(style, S):
    p = rect(3, 9, 18, 6, 1.5) if S == 24 else rect(2, 6, 12, 4, 1)
    return [(p, vgrad(RED_L, RED)), (ring(p), RED_D, 0.5)]


def trash(style, S):
    if S == 24:
        body = poly((5, 7.5), (19, 7.5), (17.5, 22.5), (6.5, 22.5))
        lid = rect(3, 4.5, 18, 3, 1)
        handle = sub(rect(9, 1.5, 6, 4, 1), rect(10.5, 3, 3, 2))
        ribs = union(rect(9, 10, 1.5, 10), rect(13.5, 10, 1.5, 10))
    else:
        body = poly((3.5, 5), (12.5, 5), (11.5, 15), (4.5, 15))
        lid = rect(2, 3, 12, 2, 0.5)
        handle = sub(rect(6, 1, 4, 2.5, 0.5), rect(7, 2, 2, 1))
        ribs = union(rect(6, 7, 1, 6), rect(9, 7, 1, 6))
    handle = sub(handle, lid)
    return [(handle, STEEL), (body, vgrad(STEEL_L, STEEL)), (ring(body), STEEL_D, 0.8),
            (ribs, STEEL_D, 0.6), (lid, vgrad(STEEL_L, STEEL)), (ring(lid), STEEL_D, 0.8)]


def _funnel(S):
    if S == 24:
        return poly((2, 3), (22, 3), (14, 12.5), (14, 20), (10, 22.5), (10, 12.5))
    return poly((1, 2), (15, 2), (9.5, 8.5), (9.5, 13), (6.5, 15), (6.5, 8.5))


def _funnel_layers(S):
    f = _funnel(S)
    top = inter(f, rect(0, 0, S, 5 if S == 24 else 3.5))
    return [(f, vgrad(BLUE_L, BLUE)), (top, WHITE, 0.25), (ring(f), BLUE_D, 0.55)]


def filter_(style, S):
    return _funnel_layers(S)


def nofilter(style, S):
    return _no(_funnel_layers(S), S)


def _text_lines(S, short_rows, short_x):
    if S == 24:
        ys, h, x0, x1 = (3, 8.5, 14, 19.5), 2.5, 2, 22
    else:
        ys, h, x0, x1 = (1, 5, 9, 13), 2, 1, 15
    p = QPainterPath()
    for i, y in enumerate(ys):
        x = short_x if i in short_rows else x0
        p = union(p, rect(x, y, x1 - x, h, 0.5))
    return [(p, vgrad(BLUE_L, BLUE))]


def indent(style, S):
    if S == 24:
        arrow = poly((2, 8), (2, 17), (8.5, 12.5))
        lines = _text_lines(S, (1, 2), 11)
    else:
        arrow = poly((1, 4.5), (1, 11.5), (5.5, 8))
        lines = _text_lines(S, (1, 2), 8)
    return lines + [(arrow, vgrad(GREEN_L, GREEN)), (ring(arrow), GREEN_D, 0.5)]


def deindent(style, S):
    if S == 24:
        arrow = poly((8.5, 8), (8.5, 17), (2, 12.5))
        lines = _text_lines(S, (1, 2), 11)
    else:
        arrow = poly((5.5, 4.5), (5.5, 11.5), (1, 8))
        lines = _text_lines(S, (1, 2), 8)
    return lines + [(arrow, vgrad(GREEN_L, GREEN)), (ring(arrow), GREEN_D, 0.5)]


def wordwrap(style, S):
    if S == 24:
        line = rect(2, 3, 20, 2.5, 0.5)
        wrap = union(rect(2, 9.5, 14.5, 2.5), arc_stroke(16.5, 14.25, 3.5, 90, -180, 2.5),
                     rect(11, 16.5, 5.5, 2.5), poly((5.5, 17.75), (11.5, 13.25), (11.5, 22.25)))
    else:
        line = rect(1, 1.5, 14, 2, 0.5)
        wrap = union(rect(1, 6.5, 10, 2), arc_stroke(11, 9.75, 2.75, 90, -180, 2),
                     rect(7, 11.5, 4, 2), poly((2.5, 12.5), (7, 8.75), (7, 16.25)))
    return [(line, vgrad(BLUE_L, BLUE)), (wrap, vgrad(ORANGE_L, ORANGE)), (ring(wrap), ORANGE_D, 0.45)]


def next_(style, S):
    t = grow(poly((7, 4.5), (18, 12), (7, 19.5)), 1.5) if S == 24 else grow(poly((5, 3.5), (12, 8), (5, 12.5)), 1)
    return _blue_shape(t)


def previous(style, S):
    return [(_mirror(l[0], S),) + tuple(l[1:]) for l in next_(style, S)]


def forward(style, S):
    if S == 24:
        p = union(grow(poly((3, 5), (13, 12), (3, 19)), 1.5), rect(16, 3, 4, 18, 1))
    else:
        p = union(grow(poly((2, 4), (8.5, 8), (2, 12)), 1), rect(11, 2, 3, 12, 0.75))
    return _blue_shape(p)


def rewind(style, S):
    return [(_mirror(l[0], S),) + tuple(l[1:]) for l in forward(style, S)]


def return_(style, S):
    if S == 24:
        p = union(polyline([(18, 3.5), (18, 12.5), (8, 12.5)], 3, Qt.FlatCap, Qt.RoundJoin),
                  poly((2.5, 12.5), (9, 6.5), (9, 18.5)))
    else:
        p = union(polyline([(12.5, 2), (12.5, 8.5), (5, 8.5)], 2, Qt.FlatCap, Qt.RoundJoin),
                  poly((1, 8.5), (5.5, 4.5), (5.5, 12.5)))
    return _blue_shape(p)


def noclock(style, S):
    return _no(clock(style, S), S)


def tree(style, S):
    if S == 24:
        nodes = [rect(2, 1, 8, 8, 1.5), rect(14, 8, 8, 7, 1.5), rect(14, 16, 8, 7, 1.5)]
        wires = union(rect(5, 9, 2, 11.5), rect(5, 10.5, 9, 2), rect(5, 18.5, 9, 2))
    else:
        nodes = [rect(1, 1, 5, 5, 1), rect(10, 5, 5, 5, 1), rect(10, 11, 5, 5, 1)]
        wires = union(rect(3, 6, 1, 8), rect(3, 7, 7, 1), rect(3, 13, 7, 1))
    n = union(*nodes)
    return [(wires, ORANGE_D, 0.8), (n, vgrad(AMBER_L, ORANGE)), (ring(n), ORANGE_D, 0.6)]


def chart(style, S):
    if S == 24:
        card = rect(1, 2, 22, 20, 2)
        a = polyline([(4.5, 16), (9, 10.5), (13, 13.5), (19.5, 6)], 2)
        b = polyline([(4.5, 19), (9, 16), (14, 18), (19.5, 13)], 2)
    else:
        card = rect(0, 1, 16, 14, 1.5)
        a = polyline([(2.5, 10.5), (6, 6.5), (9, 9), (13.5, 3.5)], 1.5)
        b = polyline([(2.5, 13), (6, 11), (9.5, 12.5), (13.5, 9)], 1.5)
    return _card(card) + [(b, ORANGE), (a, BLUE)]


def grid(style, S):
    """Display charts: a pie chart."""
    cx, cy, r = (12, 12, 10.5) if S == 24 else (8, 8, 7.5)
    parts = [(90, -150, BLUE_L, BLUE, BLUE_D), (-60, -130, ORANGE_L, ORANGE, ORANGE_D),
             (170, -80, GREEN_L, GREEN, GREEN_D)]
    layers = []
    for start, sweep, l, m, d in parts:
        w = wedge(cx, cy, r, start, sweep)
        layers += [(w, vgrad(l, m)), (ring(w, 0.75), d, 0.6)]
    return layers


def axis(style, S):
    if S == 24:
        p = union(rect(3, 4, 2.5, 17), rect(3, 18.5, 17, 2.5),
                  poly((4.25, 0.5), (0.5, 5.5), (8, 5.5)), poly((23.5, 19.75), (18.5, 16), (18.5, 23.5)),
                  rect(5.5, 7.5, 2, 1.5), rect(5.5, 12.5, 2, 1.5), rect(10, 16.5, 1.5, 2), rect(15, 16.5, 1.5, 2))
    else:
        p = union(rect(2, 3, 2, 11), rect(2, 12, 11, 2),
                  poly((3, 0.5), (0.5, 3.5), (5.5, 3.5)), poly((15.5, 13), (12.5, 10.5), (12.5, 15.5)))
    return _blue_shape(p)


def legend(style, S):
    if S == 24:
        card = rect(3, 1, 18, 22, 2)
        ys, sw, sx, lx, lw, lh = (5, 10.5, 16), 4, 6, 12, 6, 2
    else:
        card = rect(2, 0.5, 12, 15, 1.5)
        ys, sw, sx, lx, lw, lh = (3, 7, 11), 3, 4, 8, 4, 1
    layers = _card(card)
    for y, (l, d) in zip(ys, ((BLUE_L, BLUE), (ORANGE_L, ORANGE), (GREEN_L, GREEN))):
        layers.append((rect(sx, y, sw, sw), vgrad(l, d)))
        layers.append((rect(lx, y + (sw - lh) / 2, lw, lh), BLUE_L))
    return layers


def single(style, S):
    """Single record view: a form of labeled fields."""
    if S == 24:
        card, head = rect(1, 2, 22, 20, 2), rect(1, 2, 22, 4.5)
        fields = [(9.5, 4, 10, 11, 9, 4), (15.5, 4, 16, 11, 15, 4)]
        lw = 5
    else:
        card, head = rect(0, 1.5, 16, 13, 1.5), rect(0, 1.5, 16, 3)
        fields = [(6.5, 2, 7, 6.5, 6, 3), (10.5, 2, 11, 6.5, 10, 3)]
        lw = 3
    layers = _card(card, head)
    for by, lx, ly, bx, bty, bh in fields:
        box = rect(bx, bty, (21 if S == 24 else 14.5) - bx, bh, 0.5)
        layers += [(rect(lx, ly, lw, 2 if S == 24 else 1), BLUE_L), (box, WHITE), (ring(box, 0.75 if S == 16 else 1), BLUE_L)]
    return layers


def _storage_badge(S):
    """The drums of tostorage, made room for a badge; returns layers, cx, cy, r."""
    g = _cyl_badge_geom(S)
    cx, cy, r = g["cx"], g["cy"], g["r"]
    cut = circ(cx, cy, r + (1.5 if S == 24 else 1))
    if S == 24:
        layers = _drums(S, 2, 16, (1, 7.75, 14.5), 7.5, 5, cut)
    else:
        layers = _drums(S, 1, 11, (0.5, 5, 9.5), 5, 3.5, cut)
    return layers, cx, cy, r


def coalesce(style, S):
    """Coalesce tablespace: the drums with a badge of two arrows meeting."""
    layers, cx, cy, r = _storage_badge(S)
    layers += badge("C", cx, cy, r, PURPLE, PURPLE_L, PURPLE_D)
    if S == 24:
        g = union(poly((cx - 4.2, cy - 3), (cx - 4.2, cy + 3), (cx - 0.6, cy)),
                  poly((cx + 4.2, cy - 3), (cx + 4.2, cy + 3), (cx + 0.6, cy)))
    else:
        g = union(poly((cx - 3.2, cy - 2.2), (cx - 3.2, cy + 2.2), (cx - 0.5, cy)),
                  poly((cx + 3.2, cy - 2.2), (cx + 3.2, cy + 2.2), (cx + 0.5, cy)))
    return layers + [(g, WHITE)]


def shrink(style, S):
    if S == 24:
        bar = rect(3, 9.5, 18, 5, 1.5)
        arrows = union(poly((7, 1.5), (17, 1.5), (12, 7.5)), poly((7, 22.5), (17, 22.5), (12, 16.5)))
    else:
        bar = rect(1, 6, 14, 4, 1)
        arrows = union(poly((4, 0.5), (12, 0.5), (8, 4.5)), poly((4, 15.5), (12, 15.5), (8, 11.5)))
    return [(bar, vgrad(GREEN_L, GREEN_D)), (ring(bar), GREEN_D, 0.6)] + _blue_shape(arrows)


def _page_and_pencil(S):
    if S == 24:
        whole, pencil = _pencil((11.5, 22.5), (22.5, 9), 4.5)
        cut = grow(whole, 1.5)
        layers = page("C", S, 2, 1, 15, 20, 5, cut)
        lines = [rect(5, 6, 6, 1.5), rect(5, 9.5, 9, 1.5), rect(5, 13, 6, 1.5)]
    else:
        whole, pencil = _pencil((7.5, 15.5), (15.5, 6), 3.2)
        cut = grow(whole, 1)
        layers = page("C", S, 1, 0, 10, 14, 3, cut)
        lines = [rect(3, 3.5, 4, 1), rect(3, 5.5, 5, 1), rect(3, 7.5, 3, 1)]
    return layers + [(sub(union(*lines), cut), BLUE_L)] + pencil


def logging(style, S):
    return _page_and_pencil(S)


def _eye(cx, cy, S):
    if S == 24:
        R, d, pr = 5.3, 2.8, 1.6
    else:
        R, d, pr = 3.83, 2.03, 1.1
    almond = inter(circ(cx, cy + d, R), circ(cx, cy - d, R))
    return almond, circ(cx, cy, pr)


def sql(style, S):
    """Display SQL: the page of code of toworksheet with an eye badge."""
    if S == 24:
        cx, cy, r = 17, 17, 6
    else:
        cx, cy, r = 11.5, 11.5, 4.5
    cut = circ(cx, cy, r + (1.5 if S == 24 else 1))
    layers = _cut_layers(toworksheet(style, S), cut)
    almond, pupil = _eye(cx, cy, S)
    return layers + badge("C", cx, cy, r, BLUE, BLUE_L, BLUE_D) + [(almond, WHITE), (pupil, BLUE_D)]


def background(style, S):
    """Run in background: a window with a play badge."""
    if S == 24:
        win, title = rect(1, 2, 18, 16, 2), rect(1, 2, 18, 4)
        play = poly((11, 11), (11, 23), (22, 17))
        cut = grow(play, 1.5)
    else:
        win, title = rect(0, 1, 13, 11, 1.5), rect(0, 1, 13, 2.5)
        play = poly((8, 8), (8, 16), (15.5, 12))
        cut = grow(play, 1)
    return (_cut_layers(_card(win, title), cut) +
            [(play, vgrad(GREEN_L, GREEN_D)), (ring(play), GREEN_D, 0.6)])


def _bulb(S, on):
    if S == 24:
        glass = union(circ(12, 9.5, 6.5), poly((8.3, 13.5), (15.7, 13.5), (14.8, 17), (9.2, 17)))
        base = rect(8.5, 17, 7, 4, 1)
        threads = union(rect(8.5, 18.25, 7, 0.8), rect(8.5, 19.75, 7, 0.8))
        tip = rect(10, 20.5, 4, 2.5, 1)
        rays = union(*[polyline([(12 + 8.5 * math.cos(math.radians(a)), 9.5 - 8.5 * math.sin(math.radians(a))),
                                 (12 + 10.8 * math.cos(math.radians(a)), 9.5 - 10.8 * math.sin(math.radians(a)))], 1.6)
                       for a in (165, 125, 90, 55, 15)]) if on else QPainterPath()
    else:
        glass = union(circ(8, 6, 5), poly((5.2, 9), (10.8, 9), (10, 11.5), (6, 11.5)))
        base = rect(5.5, 11.5, 5, 2.5, 0.5)
        threads = rect(5.5, 12.5, 5, 0.6)
        tip = rect(6.5, 13.5, 3, 2, 0.75)
        rays = QPainterPath()
    if on:
        g = [(glass, vgrad("#FFF6C2", AMBER_L)), (ring(glass), AMBER_D, 0.75), (rays, AMBER)]
    else:
        g = [(glass, vgrad("#E8EEF5", STEEL)), (ring(glass), STEEL_D, 0.85)]
    return [(tip, STEEL_D)] + g + [(base, vgrad(STEEL_L, STEEL_D)), (threads, STEEL_D, 0.7)]


def online(style, S):
    return _bulb(S, True)


def offline(style, S):
    return _bulb(S, False)


def kill(style, S):
    """Kill session: a person with a red cross badge."""
    if S == 24:
        head, body, clip = circ(9, 7, 4.5), ell(1, 13, 16, 17), rect(0, 0, 24, 22.5)
        cx, cy, r, k, w = 17, 17, 6, 2.6, 2
    else:
        head, body, clip = circ(6, 4.5, 3), ell(0.5, 8.5, 11, 12), rect(0, 0, 16, 15.5)
        cx, cy, r, k, w = 11.5, 11.5, 4.5, 1.9, 1.5
    cut = circ(cx, cy, r + (1.5 if S == 24 else 1))
    body = sub(inter(body, clip), cut, grow(head, 1 if S == 24 else 0.75))
    head = sub(head, cut)
    x = union(polyline([(cx - k, cy - k), (cx + k, cy + k)], w), polyline([(cx - k, cy + k), (cx + k, cy - k)], w))
    return ([(body, vgrad(TEAL_L, TEAL_D)), (ring(body), TEAL_D, 0.5),
             (head, vgrad(TEAL_L, TEAL)), (ring(head), TEAL_D, 0.5)] +
            badge("C", cx, cy, r, RED, RED_L, RED_D) + [(x, WHITE)])



# --- batch 5: database objects, storage and security ------------------------------


def _badge_geom(S):
    return (17, 17, 6, 1.5) if S == 24 else (11.5, 11.5, 4.5, 1)


def _wrench(cx, cy, s):
    handle = polyline([(cx - 3.3 * s, cy + 3.3 * s), (cx + 0.8 * s, cy - 0.8 * s)], 2 * s)
    head = circ(cx + 1.3 * s, cy - 1.3 * s, 2.7 * s)
    ax, ay, h = cx + 3 * s, cy - 3 * s, 1.5 * s
    jaw = poly((ax, ay - h), (ax + h, ay), (ax, ay + h), (ax - h, ay))
    return sub(union(handle, head), jaw)


def _glyph(kind, cx, cy, S):
    s = 1.0 if S == 24 else 0.75
    if kind == "add":
        arm, w = (3.5, 2) if S == 24 else (2.5, 1.5)
        return union(rect(cx - arm, cy - w / 2, 2 * arm, w), rect(cx - w / 2, cy - arm, w, 2 * arm))
    if kind in ("drop", "cancel"):
        k, w = (2.6, 2) if S == 24 else (1.9, 1.5)
        return union(polyline([(cx - k, cy - k), (cx + k, cy + k)], w), polyline([(cx - k, cy + k), (cx + k, cy - k)], w))
    if kind == "save":
        if S == 24:
            return polyline([(cx - 3.2, cy + 0.2), (cx - 0.8, cy + 2.6), (cx + 3.2, cy - 2)], 2)
        return polyline([(cx - 2.4, cy + 0.1), (cx - 0.6, cy + 1.9), (cx + 2.4, cy - 1.6)], 1.5)
    if kind == "mod":
        return _wrench(cx, cy, 1.0 if S == 24 else 0.85)
    if kind == "write":
        return _pencil((cx - 3.4 * s, cy + 3.4 * s), (cx + 3.4 * s, cy - 3.4 * s), 2.6 * s)[0]
    if kind == "read":
        return _eye(cx, cy, S)
    if kind == "copy":
        back, front = rect(cx - 3.5 * s, cy - 3.5 * s, 4.5 * s, 4.5 * s, 0.5), rect(cx - 1 * s, cy - 1 * s, 4.5 * s, 4.5 * s, 0.5)
        return union(sub(back, grow(front, 0.8 * s)), front)
    if kind == "minus":
        arm, w = (3.5, 2) if S == 24 else (2.5, 1.5)
        return rect(cx - arm, cy - w / 2, 2 * arm, w)
    if kind == "toggle":
        a, w = (2.6, 1.6) if S == 24 else (2, 1.2)
        top = cy - a * 0.75
        return union(rect(cx - a, top - w / 2, 2 * a, w), rect(cx - w / 2, top - a, w, 2 * a),
                     rect(cx - a, cy + a * 1.05 - w / 2, 2 * a, w))
    if kind in ("up", "down"):
        k = 1 if kind == "down" else -1
        h = 3.4 * s
        return union(rect(cx - 0.9 * s, cy - k * 3.6 * s - (0 if k > 0 else -0), 1.8 * s, 0.1),
                     rect(cx - 0.9 * s, min(cy - k * 3.6 * s, cy), 1.8 * s, 3.6 * s),
                     poly((cx - h, cy), (cx + h, cy), (cx, cy + k * 3.6 * s)))
    if kind == "move":
        return union(rect(cx - 3.6 * s, cy - 1 * s, 4 * s, 2 * s), poly((cx + 3.8 * s, cy), (cx, cy - 3.4 * s), (cx, cy + 3.4 * s)))
    raise ValueError(kind)


BADGE_COLORS = {"add": (GREEN, GREEN_L, GREEN_D), "save": (GREEN, GREEN_L, GREEN_D),
                "drop": (RED, RED_L, RED_D), "cancel": (RED, RED_L, RED_D),
                "mod": (BLUE, BLUE_L, BLUE_D), "move": (BLUE, BLUE_L, BLUE_D),
                "read": (TEAL, TEAL_L, TEAL_D), "write": (ORANGE, ORANGE_L, ORANGE_D),
                "copy": (PURPLE, PURPLE_L, PURPLE_D), "minus": (RED, RED_L, RED_D),
                "up": (BLUE, BLUE_L, BLUE_D), "down": (BLUE, BLUE_L, BLUE_D),
                "toggle": (BLUE, BLUE_L, BLUE_D)}


def _badged(base, S, kind):
    """base (layers drawn for the full grid) with a lower right badge of kind."""
    cx, cy, r, gap = _badge_geom(S)
    layers = _cut_layers(base, circ(cx, cy, r + gap))
    layers += badge("C", cx, cy, r, *BADGE_COLORS[kind])
    g = _glyph(kind, cx, cy, S)
    if kind == "read":
        almond, pupil = g
        return layers + [(almond, WHITE), (pupil, TEAL_D)]
    return layers + [(g, WHITE)]


def _table(x, y, w, h, head, cols, rows, highlight=None):
    t = rect(x, y, w, h)
    header = rect(x, y, w, head)
    grid_ = union(*[rect(c, y + head, 1, h - head) for c in cols], *[rect(x, rr, w, 1) for rr in rows])
    layers = [(sub(t, header), vgrad("#F2F8FF", "#C9E1F8"))]
    if highlight is not None:
        layers.append((rect(x, highlight[0], w, highlight[1] - highlight[0]), vgrad(AMBER_L, "#F5B638")))
    return layers + [(header, vgrad(BLUE_L, BLUE)), (grid_, BLUE_L, 0.75), (ring(t), BLUE_D, 0.55)]


def _table_badge(S, highlight=False):
    """A table for the lower right badge: tobrowser's grid, larger."""
    if S == 24:
        return _table(1, 2, 19, 18, 5, [7, 13], [11, 15], (12, 15) if highlight else None)
    return _table(0, 1, 13, 12, 4, [4, 8], [7, 10], (8, 10) if highlight else None)


def table(style, S):
    if S == 24:
        return _table(1, 3, 22, 18, 5, [8, 15], [12, 16])
    return _table(0, 2, 16, 12, 4, [5, 10], [10])


def importdata(style, S):
    """Import Table Data: a table with the arrow of insertsaved, rows coming in."""
    if S == 24:
        cx, cy, r = 17, 17, 6
        arrow = union(rect(cx - 1, cy - 3.8, 2, 4.3), poly((cx - 3.6, cy + 0.2), (cx + 3.6, cy + 0.2), (cx, cy + 3.9)))
    else:
        cx, cy, r = 11.5, 11.5, 4.5
        arrow = union(rect(cx - 0.75, cy - 2.9, 1.5, 3.1), poly((cx - 2.6, cy + 0.1), (cx + 2.6, cy + 0.1), (cx, cy + 2.9)))
    cut = circ(cx, cy, r + (1.5 if S == 24 else 1))
    layers = [(sub(layer[0], cut),) + tuple(layer[1:]) for layer in _table_badge(S)]
    return layers + badge("C", cx, cy, r, GREEN, GREEN_L, GREEN_D) + [(arrow, WHITE)]


def addtable(style, S):
    return _badged(_table_badge(S), S, "add")


def modtable(style, S):
    return _badged(_table_badge(S), S, "mod")


def view(style, S):
    return _badged(_table_badge(S), S, "read")


def _index_base(S):
    if S == 24:
        arrow = poly((0.5, 9.5), (0.5, 18.5), (5.5, 14))
        return _table(7, 2, 16, 19, 5, [12, 17], [11, 15]) + [(arrow, vgrad(ORANGE_L, ORANGE)), (ring(arrow), ORANGE_D, 0.5)]
    arrow = poly((0, 5.5), (0, 12.5), (3.5, 9))
    return _table(5, 1, 11, 13, 4, [8, 12], [8, 11]) + [(arrow, vgrad(ORANGE_L, ORANGE)), (ring(arrow), ORANGE_D, 0.5)]


def index(style, S):
    return _index_base(S)


def addindex(style, S):
    return _badged(_index_base(S), S, "add")


def modindex(style, S):
    return _badged(_index_base(S), S, "mod")


def addrecord(style, S):
    return _badged(_table_badge(S, True), S, "add")


def duplicaterecord(style, S):
    return _badged(_table_badge(S, True), S, "copy")


def saverecord(style, S):
    return _badged(_table_badge(S, True), S, "save")


def canceledit(style, S):
    return _badged(_table_badge(S, True), S, "cancel")


def database(style, S):
    if S == 24:
        return cylinder_layers("C", S, 3, 1, 18, 22, 6)
    return cylinder_layers("C", S, 2, 0.5, 12, 15, 4)


def schema(style, S):
    if S == 24:
        boxes = union(rect(7, 1, 10, 7, 1.5), rect(1, 15, 9, 7, 1.5), rect(14, 15, 9, 7, 1.5))
        wires = union(rect(11, 8, 2, 4), rect(4.5, 11, 15, 2), rect(4.5, 11, 2, 4), rect(17.5, 11, 2, 4))
    else:
        boxes = union(rect(5, 1, 6, 5, 1), rect(0.5, 10, 6, 5, 1), rect(9.5, 10, 6, 5, 1))
        wires = union(rect(7.5, 6, 1, 2), rect(3, 7.5, 10, 1), rect(3, 7.5, 1, 2.5), rect(12, 7.5, 1, 2.5))
    return [(wires, EDGE), (boxes, vgrad(BLUE_L, BLUE)), (ring(boxes), BLUE_D, 0.6)]


def _link(cx, cy, L, W, t):
    outer = rect(-L / 2, -W / 2, L, W, W / 2)
    inner = rect(-L / 2 + t, -W / 2 + t, L - 2 * t, W - 2 * t, W / 2 - t)
    tr = QTransform().translate(cx, cy).rotate(45)
    return tr.map(sub(outer, inner))


def modconstraint(style, S):
    """Constraint: two links of a chain."""
    if S == 24:
        a, b, gap = _link(8, 8, 13, 7, 2.2), _link(16, 16, 13, 7, 2.2), 1
    else:
        a, b, gap = _link(5.25, 5.25, 9, 4.8, 1.6), _link(10.75, 10.75, 9, 4.8, 1.6), 0.75
    # b passes over a at one crossing and under it at the other
    over = inter(b, rect(0, 0, S, S))
    half = poly((0, 0), (S, 0), (0, S))
    a_cut = sub(a, inter(grow(b, gap), half))
    b_cut = sub(b, sub(grow(a, gap), half))
    paint = lin(0, 0, 1, 1, (0, STEEL_L), (1, STEEL))
    return [(a_cut, paint), (ring(a_cut, 0.8), STEEL_D, 0.85), (b_cut, paint), (ring(b_cut, 0.8), STEEL_D, 0.85)]


def _digits(S):
    def arc_path(cx, cy, r, start, sweep, then=()):
        p = QPainterPath()
        box = QRectF(cx - r, cy - r, 2 * r, 2 * r)
        p.arcMoveTo(box, start)
        p.arcTo(box, start, sweep)
        for x, y in then:
            p.lineTo(x, y)
        return p
    if S == 24:
        w = 2
        one = polyline([(4, 10), (6.5, 7.8), (6.5, 16.5)], w, Qt.FlatCap, Qt.MiterJoin)
        two = _stroke(arc_path(11.5, 10.3, 2.4, 160, -205, [(9.2, 15.5), (14.3, 15.5)]), w, Qt.MiterJoin, Qt.FlatCap)
        three = union(_stroke(arc_path(18.5, 10.1, 2.1, 160, -250), w, Qt.RoundJoin, Qt.FlatCap),
                      _stroke(arc_path(18.5, 14.1, 2.3, 90, -250), w, Qt.RoundJoin, Qt.FlatCap))
    else:
        w = 1.4
        one = polyline([(1.8, 6.6), (3.6, 5), (3.6, 11)], w, Qt.FlatCap, Qt.MiterJoin)
        two = _stroke(arc_path(7.5, 6.8, 1.6, 160, -205, [(6, 10.3), (9.3, 10.3)]), w, Qt.MiterJoin, Qt.FlatCap)
        three = union(_stroke(arc_path(12.4, 6.6, 1.45, 160, -250), w, Qt.RoundJoin, Qt.FlatCap),
                      _stroke(arc_path(12.4, 9.4, 1.55, 90, -250), w, Qt.RoundJoin, Qt.FlatCap))
    return one, two, three


def sequence(style, S):
    """Sequence: a counter card reading 1 2 3."""
    card = rect(1, 4, 22, 16, 2) if S == 24 else rect(0, 3, 16, 10, 1.5)
    one, two, three = _digits(S)
    return _card(card) + [(one, BLUE), (two, GREEN_D), (three, ORANGE_D)]


def _tag(x, y, w, h):
    point = h / 2
    t = poly((x, y), (x + w - point, y), (x + w, y + h / 2), (x + w - point, y + h), (x, y + h))
    t = inter(t, rect(x, y, w, h, min(1.5, h / 4)).united(rect(x + w / 2, y, w, h)))
    return t


def _tag_layers(t, hole, l, m, d):
    t = sub(t, hole)
    return [(t, vgrad(l, m)), (ring(t), d, 0.55)]


def synonym(style, S):
    """Synonym: two name tags for one object."""
    if S == 24:
        a, b = _tag(1, 2, 16, 9), _tag(6, 13, 17, 9)
        ha, hb = circ(13, 6.5, 1.3), circ(18.5, 17.5, 1.3)
        gap = 1.5
    else:
        a, b = _tag(0, 1, 11, 6), _tag(4, 9, 12, 6)
        ha, hb = circ(8, 4, 0.9), circ(12.5, 12, 0.9)
        gap = 1
    a = sub(a, grow(b, gap))
    return _tag_layers(a, ha, BLUE_L, BLUE, BLUE_D) + _tag_layers(b, hb, ORANGE_L, ORANGE, ORANGE_D)


def _person(S, color):
    l, m, d = color
    if S == 24:
        head, body, clip = circ(9, 7, 4.5), ell(1, 13, 16, 17), rect(0, 0, 24, 22.5)
    else:
        head, body, clip = circ(6, 4.5, 3), ell(0.5, 8.5, 11, 12), rect(0, 0, 16, 15.5)
    body = sub(inter(body, clip), grow(head, 1 if S == 24 else 0.75))
    return [(body, vgrad(l, d)), (ring(body), d, 0.5), (head, vgrad(l, m)), (ring(head), d, 0.5)]


def adduser(style, S):
    return _badged(_person(S, (TEAL_L, TEAL, TEAL_D)), S, "add")


def copyuser(style, S):
    return _badged(_person(S, (TEAL_L, TEAL, TEAL_D)), S, "copy")


def addrole(style, S):
    """Add role: a role is drawn as a person in purple."""
    return _badged(_person(S, (PURPLE_L, PURPLE, PURPLE_D)), S, "add")


def addrollback(style, S):
    if S == 24:
        a = _cycle_arrows(10, 10, 7, 2.6, 3.5, 3.1, (110, 230, 350), 78)
    else:
        a = _cycle_arrows(6.5, 6.5, 4.6, 1.8, 2.5, 2.2, (110, 230, 350), 74)
    return _badged([(a, vgrad(ORANGE_L, ORANGE)), (ring(a), ORANGE_D, 0.5)], S, "add")


def addproject(style, S):
    return _badged(toworksheet(style, S), S, "add")


def addtemplate(style, S):
    return _badged(_briefcase(S)[1], S, "add")


def _datafile(S):
    """A single drum: a datafile."""
    if S == 24:
        return _drums(S, 1, 18, (3,), 15, 6)
    return _drums(S, 0.5, 12.5, (1.5,), 10.5, 4)


def addfile(style, S):
    return _badged(_datafile(S), S, "add")


def modfile(style, S):
    return _badged(_datafile(S), S, "mod")


def movefile(style, S):
    return _badged(_datafile(S), S, "move")


def _drums_full(S):
    if S == 24:
        return _drums(S, 2, 16, (1, 7.75, 14.5), 7.5, 5)
    return _drums(S, 1, 11, (0.5, 5, 9.5), 5, 3.5)


def addtablespace(style, S):
    return _badged(_drums_full(S), S, "add")


def modtablespace(style, S):
    return _badged(_drums_full(S), S, "mod")


def droptablespace(style, S):
    return _badged(_drums_full(S), S, "drop")


def readtablespace(style, S):
    return _badged(_drums_full(S), S, "read")


def writetablespace(style, S):
    return _badged(_drums_full(S), S, "write")


def storageextents(style, S):
    """Show extents: the drums of tostorage under a magnifier."""
    if S == 24:
        lens, lens_layers = _magnifier(16, 16, 5.5, 1.9, (21.8, 21.8), 2.8)
        base, gap = _drums(S, 1, 17, (1, 7.75, 14.5), 7.5, 5), 1.5
    else:
        lens, lens_layers = _magnifier(10.5, 10.5, 3.9, 1.4, (14.6, 14.6), 2)
        base, gap = _drums(S, 0.5, 12, (0.5, 5, 9.5), 5, 3.5), 1
    return _cut_layers(base, grow(lens, gap)) + lens_layers



# --- batch 6: debugger and remaining tools ---------------------------------------


def _dot(cx, cy, r):
    d = circ(cx, cy, r)
    shine = inter(d, circ(cx - r * 0.3, cy - r * 0.35, r * 0.55))
    return [(d, vgrad(RED_L, RED)), (shine, WHITE, 0.3), (ring(d), RED_D, 0.6)]


def breakpoint(style, S):
    return _dot(12, 12, 6.5) if S == 24 else _dot(8, 8, 4.5)


def disbreakpoint(style, S):
    """Disabled breakpoint: the dot, hollow."""
    cx, cy, r, t = (12, 12, 6.5, 2.4) if S == 24 else (8, 8, 4.5, 1.7)
    o = sub(circ(cx, cy, r), circ(cx, cy, r - t))
    return [(o, vgrad(RED_L, RED)), (ring(o, 0.75), RED_D, 0.6)]


def _bp_base(S):
    return _dot(9.5, 9.5, 7.5) if S == 24 else _dot(6.5, 6.5, 5.5)


def togglebreak(style, S):
    return _badged(_bp_base(S), S, "toggle")


def enablebreak(style, S):
    return _badged(_bp_base(S), S, "save")


def _step_box(S, x, y, w, h):
    return _card(rect(x, y, w, h, 1.5 if S == 24 else 1))


def _green(p):
    return [(p, vgrad(GREEN_L, GREEN)), (ring(p), GREEN_D, 0.5)]


def stepinto(style, S):
    """Step into: an arrow going down into the statement."""
    if S == 24:
        box = _step_box(S, 9, 15, 13, 8)
        a = union(polyline([(2.5, 13), (2.5, 6), (15.5, 6), (15.5, 9)], 2.6, Qt.FlatCap, Qt.RoundJoin),
                  poly((11, 8.5), (20, 8.5), (15.5, 13.5)))
    else:
        box = _step_box(S, 6, 10, 9, 5.5)
        a = union(polyline([(1.5, 9), (1.5, 3.5), (10.5, 3.5), (10.5, 5.5)], 1.8, Qt.FlatCap, Qt.RoundJoin),
                  poly((7.5, 5.2), (13.5, 5.2), (10.5, 9)))
    return box + _green(a)


def stepover(style, S):
    """Step over: an arrow arching over the statement."""
    if S == 24:
        box = _step_box(S, 5, 15, 12, 8)
        a = union(arc_stroke(11.5, 12, 7.5, 180, -180, 2.6), rect(2.7, 12, 2.6, 2),
                  poly((14.5, 11.5), (22.5, 11.5), (18.5, 16)))
    else:
        box = _step_box(S, 3, 10, 8, 5.5)
        a = union(arc_stroke(7.5, 8, 5, 180, -180, 1.8), rect(1.6, 8, 1.8, 1.5),
                  poly((9.7, 7.6), (15.3, 7.6), (12.5, 10.8)))
    return box + _green(a)


def returnfrom(style, S):
    """Return from: an arrow coming out of the statement."""
    if S == 24:
        box = _step_box(S, 1, 1, 12, 8)
        a = union(polyline([(6, 9), (6, 17.5), (16, 17.5)], 2.6, Qt.FlatCap, Qt.RoundJoin),
                  poly((22.5, 17.5), (16, 12.5), (16, 22.5)))
    else:
        box = _step_box(S, 0.5, 0.5, 8, 5.5)
        a = union(polyline([(4, 6), (4, 11.5), (10.5, 11.5)], 1.8, Qt.FlatCap, Qt.RoundJoin),
                  poly((15.5, 11.5), (10.5, 7.8), (10.5, 15.2)))
    return box + _green(a)


def _bug(S):
    if S == 24:
        body, head = ell(6, 7.5, 12, 15), ell(9, 3, 6, 5.5)
        legs = [((6.8, 10.5), (3, 8)), ((6.2, 14.5), (2, 14.5)), ((6.8, 18.5), (3, 21.5)),
                ((10.5, 4.5), (8.5, 1)), ((13.5, 4.5), (15.5, 1))]
        lw, split, spots = 1.6, rect(11.5, 8.5, 1, 13.5), [circ(9.3, 12.5, 1.2), circ(14.7, 12.5, 1.2), circ(9.5, 17.5, 1), circ(14.5, 17.5, 1)]
    else:
        body, head = ell(4, 5, 8, 10.5), ell(6, 2, 4, 3.5)
        legs = [((4.5, 7), (2, 5.5)), ((4.1, 10), (1.2, 10)), ((4.5, 13), (2, 14.8)),
                ((7, 2.8), (5.5, 0.5)), ((9, 2.8), (10.5, 0.5))]
        lw, split, spots = 1.1, rect(7.5, 5.5, 1, 9.5), [circ(6.2, 8.5, 0.8), circ(9.8, 8.5, 0.8)]
    allegs = QPainterPath()
    for (x0, y0), (x1, y1) in legs:
        allegs = union(allegs, polyline([(x0, y0), (x1, y1)], lw),
                       polyline([(S - x0, y0), (S - x1, y1)], lw) if x0 < S / 2 - 1.5 else QPainterPath())
    return [(allegs, "#E8545B"), (head, vgrad(RED_L, RED)), (ring(head), RED_D, 0.35), (body, vgrad(RED_L, RED)),
            (union(*spots), RED_D, 0.7), (split, RED_D, 0.6), (ring(body), RED_D, 0.35)]


def todebug(style, S):
    """Debugger: a beetle."""
    return _bug(S)


def _bug_small(S):
    """The beetle, up and left, for a badge."""
    tr = QTransform().scale(0.8, 0.8)
    return [(tr.map(l[0]),) + tuple(l[1:]) for l in _bug(S)]


def nextbug(style, S):
    return _badged(_bug_small(S), S, "down")


def prevbug(style, S):
    return _badged(_bug_small(S), S, "up")


def _watch_eye(S):
    if S == 24:
        cx, cy, R, d, ir, pr = 10.5, 9.5, 11.33, 5.33, 4, 1.8
    else:
        cx, cy, R, d, ir, pr = 7, 6.5, 7.89, 3.64, 2.8, 1.2
    almond = inter(circ(cx, cy + d, R), circ(cx, cy - d, R))
    iris = inter(circ(cx, cy, ir), almond)
    return [(almond, LIGHT_PAGE), (iris, vgrad(BLUE_L, BLUE_D)), (circ(cx, cy, pr), BLUE_D),
            (circ(cx - ir * 0.35, cy - ir * 0.35, pr * 0.55), WHITE, 0.8), (ring(almond), EDGE, 0.9)]


def addwatch(style, S):
    return _badged(_watch_eye(S), S, "add")


def delwatch(style, S):
    return _badged(_watch_eye(S), S, "minus")


def changewatch(style, S):
    return _badged(_watch_eye(S), S, "write")


def checkcode(style, S):
    return _badged(toworksheet(style, S), S, "save")


def compilewarning(style, S):
    """Compile with warnings: the bolt with a warning triangle."""
    if S == 24:
        b = _fit(_bolt(24), 2, 0.5, 0.78)
        tri = grow(poly((17, 11.5), (22.5, 21.5), (11.5, 21.5)), 1)
        bang = union(rect(16.2, 14.5, 1.6, 4), rect(16.2, 19.3, 1.6, 1.5))
        gap = 1.5
    else:
        b = _fit(_bolt(16), 0.5, 0.5, 0.72)
        tri = grow(poly((11.5, 7.5), (15, 14.5), (8, 14.5)), 0.75)
        bang = union(rect(11, 9.7, 1, 2.6), rect(11, 13, 1, 1))
        gap = 1
    return (_cut_layers(_bolt_layers(b), grow(tri, gap)) +
            [(tri, vgrad(AMBER_L, AMBER)), (ring(tri), AMBER_D, 0.7), (bang, "#6B4500")])


def scansource(style, S):
    """Scan source: the code page under the magnifier."""
    if S == 24:
        lens, lens_layers = _magnifier(15.5, 15.5, 5.5, 1.9, (21.8, 21.8), 2.8)
        gap = 1.5
    else:
        lens, lens_layers = _magnifier(10.5, 10.5, 3.9, 1.4, (14.6, 14.6), 2)
        gap = 1
    return _cut_layers(toworksheet(style, S), grow(lens, gap)) + lens_layers


def toalert(style, S):
    """Alerts (DBMS_ALERT): a database with a bell."""
    if S == 24:
        bell = union(inter(circ(17, 14.5, 4.6), rect(0, 0, 24, 14.5)),
                     poly((12.4, 14.5), (21.6, 14.5), (23, 20), (11, 20)))
        extra = union(circ(17, 21.4, 1.6), circ(17, 9.4, 1.1))
    else:
        bell = union(inter(circ(11.5, 10, 3.3), rect(0, 0, 16, 10)),
                     poly((8.2, 10), (14.8, 10), (15.8, 13.8), (7.2, 13.8)))
        extra = union(circ(11.5, 14.8, 1.1), circ(11.5, 6.5, 0.8))
    whole = union(bell, extra)
    return (_cyl_cut(S, whole) + [(extra, vgrad(AMBER, AMBER_D)), (bell, vgrad(AMBER_L, AMBER)),
                                  (ring(bell), AMBER_D, 0.7)])


def tolongops(style, S):
    """Long operations: progress bars at different stages."""
    if S == 24:
        bars = [(1, 2.5, 22, 5, 0.8), (1, 9.5, 22, 5, 0.5), (1, 16.5, 22, 5, 0.25)]
    else:
        bars = [(0, 1, 16, 4, 0.8), (0, 6, 16, 4, 0.5), (0, 11, 16, 4, 0.25)]
    fills = [(GREEN_L, GREEN), (TEAL_L, TEAL), (BLUE_L, BLUE)]
    layers = []
    for (x, y, w, h, f), (l, m) in zip(bars, fills):
        track = rect(x, y, w, h, 1.5 if S == 24 else 1)
        done = inter(track, rect(x, y, round(w * f), h))
        layers += [(track, LIGHT_PAGE), (done, vgrad(l, m)), (ring(track), EDGE, 0.8)]
    return layers


def scheduler(style, S):
    """Scheduler: a calendar page with a day marked."""
    if S == 24:
        card, head = rect(2, 3, 20, 19, 2), rect(2, 3, 20, 5)
        rings = union(rect(6.5, 1, 2, 4.5, 1), rect(15.5, 1, 2, 4.5, 1))
        cols, rows, x0, x1, y0, y1 = [7, 12, 17], [12, 16.5], 2, 22, 8, 22
        mark = rect(12.5, 12.5, 4.5, 4)
    else:
        card, head = rect(1, 2, 14, 13, 1.5), rect(1, 2, 14, 3.5)
        rings = union(rect(4, 0.5, 1.5, 3, 0.5), rect(10.5, 0.5, 1.5, 3, 0.5))
        cols, rows, x0, x1, y0, y1 = [5, 8, 11], [9, 12], 1, 15, 5.5, 15
        mark = rect(8, 9, 3, 3)
    grid_ = inter(union(*[rect(c, y0, 1 if S == 24 else 0.75, y1 - y0) for c in cols],
                        *[rect(x0, r, x1 - x0, 1 if S == 24 else 0.75) for r in rows]), card)
    return ([(card, LIGHT_PAGE), (mark, vgrad(ORANGE_L, ORANGE)), (grid_, BLUE_L, 0.8),
             (inter(card, head), vgrad(RED_L, RED)), (ring(card), EDGE, 0.75),
             (rings, vgrad(STEEL_L, STEEL_D))])



# --- batch 7: code outline, search bar, XML, docks, alias and column -------------


def _tile(S, l, m, d):
    t = rect(2, 2, 20, 20, 4) if S == 24 else rect(1, 1, 14, 14, 3)
    return [(t, vgrad(l, m)), (ring(t), d, 0.6)]


def _letter_f(S):
    p = QPainterPath()
    if S == 24:
        p.moveTo(16, 6.8)
        p.cubicTo(12.5, 5.6, 11.2, 7, 11.2, 9.8)
        p.lineTo(11.2, 18.5)
        return union(_stroke(p, 2.6, Qt.RoundJoin, Qt.FlatCap), rect(8, 10.2, 7.5, 2.4))
    p.moveTo(10.8, 4.2)
    p.cubicTo(8.4, 3.4, 7.4, 4.4, 7.4, 6.4)
    p.lineTo(7.4, 12.5)
    return union(_stroke(p, 1.8, Qt.RoundJoin, Qt.FlatCap), rect(5, 6.6, 5, 1.6))


def _letter_p(S):
    if S == 24:
        outer = union(rect(8, 6, 5, 8.5), ell(9, 6, 7.5, 8.5))
        inner = union(rect(10.6, 8.4, 2.4, 3.7), ell(10.2, 8.4, 3.4, 3.7))
        return union(sub(outer, inner), rect(8, 6, 2.6, 12.5))
    outer = union(rect(5, 3.5, 3.5, 6), ell(6, 3.5, 5, 6))
    inner = union(rect(6.8, 5.2, 1.7, 2.6), ell(6.6, 5.2, 2.6, 2.6))
    return union(sub(outer, inner), rect(5, 3.5, 1.8, 9))


def _letter_t(S):
    if S == 24:
        return union(rect(6.5, 6, 11, 2.6), rect(10.7, 6, 2.6, 12.5))
    return union(rect(4, 3.5, 8, 1.8), rect(7.1, 3.5, 1.8, 9))


def _cube(S):
    if S == 24:
        top = poly((12, 2), (21.5, 7), (12, 12), (2.5, 7))
        left = poly((2.5, 7), (12, 12), (12, 22.5), (2.5, 17.5))
        right = poly((12, 12), (21.5, 7), (21.5, 17.5), (12, 22.5))
    else:
        top = poly((8, 0.5), (14.5, 4), (8, 7.5), (1.5, 4))
        left = poly((1.5, 4), (8, 7.5), (8, 15.5), (1.5, 12))
        right = poly((8, 7.5), (14.5, 4), (14.5, 12), (8, 15.5))
    whole = union(top, left, right)
    return [(left, vgrad(AMBER_L, AMBER)), (right, vgrad(AMBER, AMBER_D)), (top, vgrad("#FFE7A6", AMBER_L)),
            (ring(whole), AMBER_D, 0.7)]


def _invalid(layers, S):
    """layers with a red warning triangle at the lower right: invalid."""
    if S == 24:
        tri = grow(poly((17, 11.5), (22.5, 21.5), (11.5, 21.5)), 1)
        bang = union(rect(16.2, 14.5, 1.6, 4), rect(16.2, 19.3, 1.6, 1.5))
        gap = 1.5
    else:
        tri = grow(poly((11.5, 7.5), (15, 14.5), (8, 14.5)), 0.75)
        bang = union(rect(11, 9.7, 1, 2.6), rect(11, 13, 1, 1))
        gap = 1
    return (_cut_layers(layers, grow(tri, gap)) +
            [(tri, vgrad(RED_L, RED)), (ring(tri), RED_D, 0.5), (bang, WHITE)])


def function(style, S):
    return _tile(S, BLUE_L, BLUE, BLUE_D) + [(_letter_f(S), WHITE)]


def functioninvalid(style, S):
    return _invalid(function(style, S), S)


def procedure(style, S):
    return _tile(S, GREEN_L, GREEN, GREEN_D) + [(_letter_p(S), WHITE)]


def procedureinvalid(style, S):
    return _invalid(procedure(style, S), S)


def type_(style, S):
    return _tile(S, PURPLE_L, PURPLE, PURPLE_D) + [(_letter_t(S), WHITE)]


def typeinvalid(style, S):
    return _invalid(type_(style, S), S)


def package(style, S):
    return _cube(S)


def packageinvalid(style, S):
    return _invalid(_cube(S), S)


def argument(style, S):
    if S == 24:
        parens = union(arc_stroke(11.5, 12, 8.5, 140, 80, 2.2, Qt.RoundCap), arc_stroke(12.5, 12, 8.5, -40, 80, 2.2, Qt.RoundCap))
        dots = union(circ(8.5, 12, 1.3), circ(12, 12, 1.3), circ(15.5, 12, 1.3))
    else:
        parens = union(arc_stroke(7.5, 8, 6, 140, 80, 1.6, Qt.RoundCap), arc_stroke(8.5, 8, 6, -40, 80, 1.6, Qt.RoundCap))
        dots = union(circ(5.5, 8, 0.9), circ(8, 8, 0.9), circ(10.5, 8, 0.9))
    return [(parens, vgrad(BLUE_L, BLUE)), (dots, ORANGE)]


def _chevron(S, down, dy=0):
    if S == 24:
        pts = [(4, 8 + dy), (12, 16 + dy), (20, 8 + dy)] if down else [(4, 16 + dy), (12, 8 + dy), (20, 16 + dy)]
        return polyline(pts, 4, Qt.RoundCap, Qt.RoundJoin)
    pts = [(3, 5.5 + dy), (8, 10.5 + dy), (13, 5.5 + dy)] if down else [(3, 10.5 + dy), (8, 5.5 + dy), (13, 10.5 + dy)]
    return polyline(pts, 2.8, Qt.RoundCap, Qt.RoundJoin)


def findnext(style, S):
    c = _chevron(S, True)
    return [(c, vgrad(GREEN_L, GREEN)), (ring(c), GREEN_D, 0.5)]


def findprevious(style, S):
    c = _chevron(S, False)
    return [(c, vgrad(GREEN_L, GREEN)), (ring(c), GREEN_D, 0.5)]


def replacenext(style, S):
    c = _chevron(S, True)
    return [(c, vgrad(ORANGE_L, ORANGE)), (ring(c), ORANGE_D, 0.5)]


def replaceall(style, S):
    """Replace all: two chevrons, one after another."""
    d = 4.5 if S == 24 else 3
    a, b = _chevron(S, True, -d), _chevron(S, True, d * 0.7)
    a = sub(a, grow(b, 1 if S == 24 else 0.75))
    return [(a, vgrad(ORANGE_L, ORANGE)), (ring(a), ORANGE_D, 0.5), (b, vgrad(ORANGE_L, ORANGE)), (ring(b), ORANGE_D, 0.5)]


def xmlwrap(style, S):
    """XML: a page with a markup tag."""
    if S == 24:
        layers = page("C", S, 3, 1, 18, 22, 5)
        w = 1.9
        tag = union(polyline([(10, 10.5), (7, 13.75), (10, 17)], w), polyline([(14, 10.5), (17, 13.75), (14, 17)], w),
                    polyline([(13.1, 9.8), (10.9, 17.7)], w * 0.8))
    else:
        layers = page("C", S, 2, 0, 12, 15, 4)
        w = 1.35
        tag = union(polyline([(6.4, 6.8), (4.4, 9), (6.4, 11.2)], w), polyline([(9.6, 6.8), (11.6, 9), (9.6, 11.2)], w),
                    polyline([(8.8, 6.3), (7.2, 11.7)], w * 0.8))
    return layers + [(tag, PURPLE)]


def connections(style, S):
    """Connections window: two connected databases."""
    if S == 24:
        back, front, gap = (1, 1, 12, 15, 4.5), (11, 7, 12, 16, 4.5), 1.5
    else:
        back, front, gap = (0.5, 0.5, 8, 10, 3), (7.5, 5, 8, 10.5, 3), 1
    fb, _ = cylinder(*front)
    return (cylinder_layers("C", S, *back, cut=grow(fb, gap), band=False) +
            cylinder_layers("C", S, *front, band=(S == 24)))


def directory(style, S):
    """Directory window: a closed folder."""
    if S == 24:
        back = poly((1, 3), (8, 3), (10, 5), (23, 5), (23, 21), (1, 21))
        front = rect(1, 8, 22, 13, 1.5)
    else:
        back = poly((0.5, 2), (5, 2), (6.5, 3.5), (15.5, 3.5), (15.5, 14), (0.5, 14))
        front = rect(0.5, 5.5, 15, 8.5, 1)
    back = sub(back, front)
    return [(back, vgrad("#E9A93A", WOOD_D)), (ring(back), WOOD_D, 0.6),
            (front, vgrad("#FFE08A", "#F0AE34")), (ring(front), WOOD_D, 0.7)]


def outline(style, S):
    """Code outline window: an indented list of symbols."""
    if S == 24:
        rows = [(2, 2.5, BLUE), (7, 8, GREEN), (7, 13.5, GREEN), (2, 19, AMBER)]
        b, lh = 3.5, 2
    else:
        rows = [(1, 1, BLUE), (5, 5, GREEN), (5, 9, GREEN), (1, 13, AMBER)]
        b, lh = 2.5, 1
    layers = []
    end = 22 if S == 24 else 15
    for x, y, c in rows:
        sq = rect(x, y, b, b, 0.5)
        layers += [(sq, c), (rect(x + b + (1.5 if S == 24 else 1), y + (b - lh) / 2, end - x - b - (1.5 if S == 24 else 1), lh), BLUE_L)]
    return layers


def querymodel(style, S):
    """Query model window: two tables joined."""
    if S == 24:
        a = _table(1, 2, 9, 15, 4, [], [10, 13.5])
        b = _table(14, 7, 9, 15, 4, [], [15, 18.5])
        link = union(rect(10, 12.5, 4, 2), circ(10, 13.5, 1.6), circ(14, 13.5, 1.6))
    else:
        a = _table(0, 1, 6, 11, 3, [], [7, 9])
        b = _table(10, 4, 6, 11, 3, [], [10, 12])
        link = rect(6, 8, 4, 1)
    return a + b + [(link, TEAL)]


def alias(style, S):
    """Table alias (code completion): a quiet name tag."""
    if S == 24:
        t, hole = _tag(1, 6, 22, 12), circ(15.5, 12, 1.5)
    else:
        t, hole = _tag(0, 4, 16, 8), circ(10.5, 8, 1)
    return _tag_layers(t, hole, STEEL_L, STEEL, STEEL_D)


def column(style, S):
    """Column (code completion): one column of a table."""
    if S == 24:
        return _table(7, 1, 10, 22, 5, [], [10, 14, 18])
    return _table(4, 0, 8, 16, 4, [], [7, 10, 13])



# Named as the classic icons they replace (src/icons/classic), so that a
# set can be chosen by directory alone.
ICONS = [
    # database actions
    ("execute", execute),
    ("executeall", run_script),
    ("commit", commit),
    ("rollback", rollback),
    ("explainplan", explain_plan),
    ("tobrowser", schema_browser),
    ("tosession", sessions),
    ("describe", describe),
    # generic actions
    ("new", new_file),
    ("fileopen", file_open),
    ("filesave", file_save),
    ("filesaveas", file_save_as),
    ("importdata", importdata),
    ("print", print_doc),
    ("undo", undo),
    ("redo", redo),
    ("cut", cut),
    ("copy", copy),
    ("paste", paste),
    ("search", find),
    # batch 2: the rest of the main and worksheet toolbars
    ("connect", connect),
    ("disconnect", disconnect),
    ("changeconnect", changeconnect),
    ("lockconnection", lockconnection),
    ("clock", clock),
    ("up", up),
    ("down", down),
    ("eraselog", eraselog),
    ("executestep", executestep),
    ("insertsaved", insertsaved),
    ("recall", recall),
    ("savelast", savelast),
    ("sqlid", sqlid),
    ("stop", stop),
    ("pause", pause),
    ("tooutput", tooutput),
    # batch 3: the Tools toolbar
    ("awrtool", awrtool),
    ("compile", compile_code),
    ("erschema", erschema),
    ("toanalyze", toanalyze),
    ("tobackup", tobackup),
    ("tocurrent", tocurrent),
    ("toinvalid", toinvalid),
    ("torollback", torollback),
    ("toscript", toscript),
    ("tosecurity", tosecurity),
    ("tosgatrace", tosgatrace),
    ("tosqledit", tosqledit),
    ("tostorage", tostorage),
    ("totemplate", totemplate),
    ("totemporary", totemporary),
    ("totuning", totuning),
    ("toworksheet", toworksheet),
    ("unittest", unittest),
    # batch 4: generic actions and result views
    ("add", add),
    ("axis", axis),
    ("background", background),
    ("chart", chart),
    ("coalesce", coalesce),
    ("deindent", deindent),
    ("filter", filter_),
    ("forward", forward),
    ("grid", grid),
    ("indent", indent),
    ("kill", kill),
    ("legend", legend),
    ("logging", logging),
    ("minus", minus),
    ("next", next_),
    ("noclock", noclock),
    ("nofilter", nofilter),
    ("offline", offline),
    ("online", online),
    ("previous", previous),
    ("return", return_),
    ("rewind", rewind),
    ("shrink", shrink),
    ("single", single),
    ("sql", sql),
    ("trash", trash),
    ("tree", tree),
    ("wordwrap", wordwrap),
    # batch 5: database objects, storage and security
    ("addfile", addfile),
    ("addindex", addindex),
    ("addproject", addproject),
    ("addrecord", addrecord),
    ("addrole", addrole),
    ("addrollback", addrollback),
    ("addtable", addtable),
    ("addtablespace", addtablespace),
    ("addtemplate", addtemplate),
    ("adduser", adduser),
    ("canceledit", canceledit),
    ("copyuser", copyuser),
    ("database", database),
    ("droptablespace", droptablespace),
    ("duplicaterecord", duplicaterecord),
    ("index", index),
    ("modconstraint", modconstraint),
    ("modfile", modfile),
    ("modindex", modindex),
    ("modtable", modtable),
    ("modtablespace", modtablespace),
    ("movefile", movefile),
    ("readtablespace", readtablespace),
    ("saverecord", saverecord),
    ("schema", schema),
    ("sequence", sequence),
    ("storageextents", storageextents),
    ("synonym", synonym),
    ("table", table),
    ("view", view),
    ("writetablespace", writetablespace),
    # batch 6: debugger and remaining tools
    ("addwatch", addwatch),
    ("breakpoint", breakpoint),
    ("changewatch", changewatch),
    ("checkcode", checkcode),
    ("compilewarning", compilewarning),
    ("delwatch", delwatch),
    ("disbreakpoint", disbreakpoint),
    ("enablebreak", enablebreak),
    ("nextbug", nextbug),
    ("prevbug", prevbug),
    ("returnfrom", returnfrom),
    ("scansource", scansource),
    ("scheduler", scheduler),
    ("stepinto", stepinto),
    ("stepover", stepover),
    ("toalert", toalert),
    ("todebug", todebug),
    ("togglebreak", togglebreak),
    ("tolongops", tolongops),
    # batch 7: code outline, search bar, XML, docks, alias and column
    ("argument", argument),
    ("connections", connections),
    ("directory", directory),
    ("findnext", findnext),
    ("findprevious", findprevious),
    ("function", function),
    ("functioninvalid", functioninvalid),
    ("outline", outline),
    ("package", package),
    ("packageinvalid", packageinvalid),
    ("procedure", procedure),
    ("procedureinvalid", procedureinvalid),
    ("querymodel", querymodel),
    ("replaceall", replaceall),
    ("replacenext", replacenext),
    ("type", type_),
    ("typeinvalid", typeinvalid),
    ("xmlwrap", xmlwrap),
    ("alias", alias),
    ("column", column),
]

STYLES = {"A": "A-flat", "B": "B-outline", "C": "C-gradient"}

# --- SVG output --------------------------------------------------------------


def fmt(v):
    s = f"{v:.3f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def path_d(p):
    out = []
    i, n = 0, p.elementCount()
    while i < n:
        e = p.elementAt(i)
        if e.isMoveTo():
            out.append(f"M{fmt(e.x)} {fmt(e.y)}")
            i += 1
        elif e.isLineTo():
            out.append(f"L{fmt(e.x)} {fmt(e.y)}")
            i += 1
        else:  # a curve: this element and the next two
            c2, end = p.elementAt(i + 1), p.elementAt(i + 2)
            out.append(f"C{fmt(e.x)} {fmt(e.y)} {fmt(c2.x)} {fmt(c2.y)} {fmt(end.x)} {fmt(end.y)}")
            i += 3
    return "".join(out) + "Z"


def svg(layers, S):
    defs, body = [], []
    for k, layer in enumerate(layers):
        p, paint = layer[0], layer[1]
        opacity = layer[2] if len(layer) > 2 else None
        if p.isEmpty():
            continue
        p = p.simplified()
        rule = "evenodd" if p.fillRule() == Qt.OddEvenFill else "nonzero"
        if isinstance(paint, tuple):
            _, x1, y1, x2, y2, stops = paint
            gid = f"g{k}"
            st = "".join(f'<stop offset="{fmt(o)}" stop-color="{c}"/>' for o, c in stops)
            defs.append(f'<linearGradient id="{gid}" x1="{fmt(x1)}" y1="{fmt(y1)}" x2="{fmt(x2)}" y2="{fmt(y2)}">{st}</linearGradient>')
            fill = f"url(#{gid})"
        else:
            fill = paint
        op = f' fill-opacity="{fmt(opacity)}"' if opacity is not None else ""
        body.append(f'<path fill="{fill}"{op} fill-rule="{rule}" d="{path_d(p)}"/>')
    d = f"<defs>{''.join(defs)}</defs>" if defs else ""
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{S}" height="{S}" viewBox="0 0 {S} {S}">'
            f"<!-- Original artwork, drawn for TOra. GPL-2.0-or-later, as TOra. -->{d}{''.join(body)}</svg>\n")


def main():
    """Writes the chosen style, C, as OUTDIR/<name>.svg (24 px) and OUTDIR/16/<name>.svg."""
    app = QGuiApplication.instance() or QGuiApplication(sys.argv[:1])
    outdir = sys.argv[1]
    style = sys.argv[2] if len(sys.argv) > 2 else "C"
    for S in (16, 24):
        d = os.path.join(outdir, "16") if S == 16 else outdir
        os.makedirs(d, exist_ok=True)
        for name, fn in ICONS:
            with open(os.path.join(d, name + ".svg"), "w") as f:
                f.write(svg(fn(style, S), S))
    del app


if __name__ == "__main__":
    main()
