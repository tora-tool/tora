#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.
"""Renders SVG icons to PNG tiles the way TOra draws them.

As toIcons does (src/core/toicons.cpp), "currentColor" is replaced with the
palette's text color and the SVG is read through Qt's SVG image plugin at
the exact pixel size, so the tiles show the pixels TOra would show.

Usage: render.py SIZE TEXTCOLOR IN.svg OUT.png [IN.svg OUT.png ...]
"""

import os
import sys

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

from PySide6.QtCore import QBuffer, QByteArray, QIODevice, QSize
from PySide6.QtGui import QGuiApplication, QImageReader


def render(svg_path, size, color, out_path):
    with open(svg_path, "rb") as f:
        data = f.read().replace(b"currentColor", color.encode())
    ba = QByteArray(data)
    buf = QBuffer(ba)
    buf.open(QIODevice.ReadOnly)
    reader = QImageReader(buf, QByteArray(b"svg"))
    reader.setScaledSize(QSize(size, size))
    image = reader.read()
    if image.isNull():
        sys.exit(f"cannot render {svg_path}: {reader.errorString()}")
    image.save(out_path)


def main():
    app = QGuiApplication(sys.argv[:1])
    size, color = int(sys.argv[1]), sys.argv[2]
    args = sys.argv[3:]
    for i in range(0, len(args), 2):
        render(args[i], size, color, args[i + 1])
    del app


if __name__ == "__main__":
    main()
