#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.
"""Measures how well icons stand out from the light and dark toolbars.

For each icon, size and theme it reports, over the icon's silhouette edge
(the pixels at least half covered that touch an uncovered one, so the
outline the eye uses to find the shape; pale interiors such as paper are
inside it and do not count):
  edge  - the mean WCAG contrast ratio of the edge against the toolbar
  weak  - the share of the edge whose contrast is below 1.5:1, where the
          shape blends into the toolbar

An icon passes when edge >= 2.0 and weak <= 20 %.

Usage: contrast.py ICONDIR [NAME ...]   (ICONDIR holds <name>.svg and 16/<name>.svg)
"""

import os
import sys

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

from PySide6.QtCore import QBuffer, QByteArray, QIODevice, QSize
from PySide6.QtGui import QGuiApplication, QImageReader, QImage

THEMES = {"light": ("#EFF0F1", "#232629"), "dark": ("#2A2E32", "#FCFCFC")}


def lum(r, g, b):
    def c(v):
        v /= 255
        return v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4
    return 0.2126 * c(r) + 0.7152 * c(g) + 0.0722 * c(b)


def hexrgb(h):
    return int(h[1:3], 16), int(h[3:5], 16), int(h[5:7], 16)


def measure(path, size, theme):
    bg, text = THEMES[theme]
    with open(path, "rb") as f:
        data = f.read().replace(b"currentColor", text.encode())
    ba = QByteArray(data)
    buf = QBuffer(ba)
    buf.open(QIODevice.ReadOnly)
    reader = QImageReader(buf, QByteArray(b"svg"))
    reader.setScaledSize(QSize(size, size))
    img = reader.read().convertToFormat(QImage.Format_ARGB32)
    br, bgg, bb = hexrgb(bg)
    lb = lum(br, bgg, bb)
    alpha = [[((img.pixel(x, y) >> 24) & 255) / 255 for x in range(size)] for y in range(size)]

    def covered(x, y):
        return 0 <= x < size and 0 <= y < size and alpha[y][x] >= 0.5

    total = weak = acc = 0.0
    for y in range(size):
        for x in range(size):
            if not covered(x, y):
                continue
            if all(covered(x + dx, y + dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                continue
            px = img.pixel(x, y)
            a = alpha[y][x]
            r, g, b = (px >> 16) & 255, (px >> 8) & 255, px & 255
            # composite over the toolbar
            r, g, b = (r * a + br * (1 - a), g * a + bgg * (1 - a), b * a + bb * (1 - a))
            l = lum(r, g, b)
            ratio = (max(l, lb) + 0.05) / (min(l, lb) + 0.05)
            total += 1
            acc += ratio
            if ratio < 1.5:
                weak += 1
    return acc / total, weak / total


def main():
    app = QGuiApplication(sys.argv[:1])
    d = sys.argv[1]
    names = sys.argv[2:] or sorted(f[:-4] for f in os.listdir(d) if f.endswith(".svg"))
    failed = 0
    print(f"{'icon':<16}" + "".join(f"{t + ' ' + str(s):>18}" for t in THEMES for s in (16, 24)))
    for n in names:
        cells = []
        for t in THEMES:
            for s in (16, 24):
                p = os.path.join(d, "16", n + ".svg") if s == 16 else os.path.join(d, n + ".svg")
                m, w = measure(p, s, t)
                bad = m < 2.0 or w > 0.20
                failed += bad
                cells.append(f"{m:5.2f} {w * 100:4.0f}%{' FAIL' if bad else '     '}")
        print(f"{n:<16}" + "".join(f"{c:>18}" for c in cells))
    print(f"{failed} failing cells")
    del app


if __name__ == "__main__":
    main()
