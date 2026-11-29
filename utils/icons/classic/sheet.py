#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.
"""Draws contact sheets that compare TOra's original bitmaps with the classic icons.

    sheet.py [--zoom] <iconrender> <out.png> <title> <name>...

<iconrender> is the helper built from this directory (see README.md). Run
from the repository; the originals are read from git, as trace.py does.

A sheet has a row per icon: the original at 16, 24, 32 and 48 pixels,
enlarged pixel for pixel, then the icon as TOra draws it at those sizes
(the original bitmap at 16 where there is one, the SVG above). A name
written "new=old" is an icon with no original of its own that used to
show the original "old".

With --zoom it draws, for tracing, each original enlarged eight times
next to its SVG at 128 pixels.

Needs Python's PIL (Pillow).
"""
import os
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFont

ORIGINALS = '932b7499^'
# The icons whose originals were PNG files, until commit 1f84e00a, and those files' names
PNG_ORIGINALS = '1f84e00a^'
PNG_NAMES = {'function': 'function', 'functioninvalid': 'function-invalid', 'package': 'package',
             'packageinvalid': 'package-invalid', 'procedure': 'procedure', 'procedureinvalid': 'procedure-invalid',
             'type': 'type', 'typeinvalid': 'type-invalid', 'argument': 'argument', 'findnext': 'find_next',
             'findprevious': 'find_prev', 'replacenext': 'replace_next', 'replaceall': 'replace_all',
             'xmlwrap': 'xmlwrap'}
SIZES = [16, 24, 32, 48]


def font(bold=False, size=13):
    for path in ['/usr/share/fonts/google-noto/NotoSans-%s.ttf' % ('Bold' if bold else 'Regular'),
                 '/usr/share/fonts/dejavu-sans-fonts/DejaVuSans%s.ttf' % ('-Bold' if bold else '')]:
        if os.path.exists(path):
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()


def original(render, tmp, name):
    """The original bitmap as an RGBA image in a square of at least 16, or None if there is none"""
    xpm = os.path.join(tmp, name + '.orig')
    if name in PNG_NAMES:
        shown = subprocess.run(['git', 'show', '%s:src/icons/%s.png' % (PNG_ORIGINALS, PNG_NAMES[name])], capture_output=True)
    else:
        shown = subprocess.run(['git', 'show', '%s:src/icons/%s.xpm' % (ORIGINALS, name)], capture_output=True)
    if shown.returncode:
        return None
    open(xpm, 'wb').write(shown.stdout)
    png = os.path.join(tmp, 'orig_' + name + '.png')
    subprocess.run([render, 'xpm', png, xpm], check=True)
    return Image.open(png).convert('RGBA')


def rendered(render, tmp, mode, size, names):
    subprocess.run([render, mode, tmp, str(size)] + names, check=True)
    return {n: Image.open(os.path.join(tmp, '%s_%d.png' % (n, size))).convert('RGBA') for n in names}


def enlarge(image, size):
    """An original at a size: pixel for pixel where it divides, smoothly where it is bigger"""
    if image.width > size:
        return image.resize((size, size), Image.LANCZOS)
    return image.resize((size, size), Image.NEAREST)


def sheet(render, out, title, entries):
    names = [e.partition('=')[0] for e in entries]
    with tempfile.TemporaryDirectory() as tmp:
        icons = {s: rendered(render, tmp, 'icon', s, names) for s in SIZES}
        regular, bold = font(), font(True, 14)
        NAMEW, CELL, GAP, ROWH, TOP = 130, 56, 24, 60, 52
        width = NAMEW + 2 * len(SIZES) * CELL + GAP + 10
        img = Image.new('RGB', (width, TOP + ROWH * len(entries) + 8), '#ffffff')
        d = ImageDraw.Draw(img)
        d.text((8, 6), title, font=bold, fill='#000')
        x0, x1 = NAMEW, NAMEW + len(SIZES) * CELL + GAP
        d.text((x0, 26), 'original bitmap', font=regular, fill='#444')
        d.text((x1, 26), 'TOra (16: bitmap, larger: SVG)', font=regular, fill='#444')
        for i, s in enumerate(SIZES):
            d.text((x0 + i * CELL + 4, 38), str(s), font=regular, fill='#888')
            d.text((x1 + i * CELL + 4, 38), str(s), font=regular, fill='#888')
        for r, entry in enumerate(entries):
            name, _, was = entry.partition('=')
            y = TOP + r * ROWH
            d.rectangle([0, y, width, y + ROWH - 2], fill='#ececec' if r % 2 else '#f6f6f6')
            d.text((8, y + (12 if was else 20)), name, font=regular, fill='#000')
            if was:
                d.text((8, y + 30), 'no own original;', font=regular, fill='#777')
                d.text((8, y + 44), 'it used ' + was, font=regular, fill='#777')
            orig = original(render, tmp, was or name)
            for i, s in enumerate(SIZES):
                top = y + (ROWH - s) // 2
                if orig:
                    o = enlarge(orig, s)
                    img.paste(o, (x0 + i * CELL, top), o)
                icon = icons[s][name]
                img.paste(icon, (x1 + i * CELL, top), icon)
        img.save(out)


def zoom(render, out, entries):
    names = [e.partition('=')[0] for e in entries]
    with tempfile.TemporaryDirectory() as tmp:
        svgs = rendered(render, tmp, 'svg', 128, names)
        regular, cols = font(), 4
        pair_w, pair_h = 2 * 128 + 4, 128 + 18
        img = Image.new('RGB', (cols * (pair_w + 12), ((len(entries) + cols - 1) // cols) * (pair_h + 12)), '#ffffff')
        d = ImageDraw.Draw(img)
        for k, entry in enumerate(entries):
            name, _, was = entry.partition('=')
            x, y = (k % cols) * (pair_w + 12) + 6, (k // cols) * (pair_h + 12) + 6
            d.rectangle([x, y, x + pair_w, y + 128], fill='#d8d8d8')
            orig = original(render, tmp, was or name)
            if orig:
                o = orig.resize((orig.width * 128 // max(orig.size),) * 2, Image.NEAREST)
                img.paste(o, (x + (128 - o.width) // 2, y + (128 - o.height) // 2), o)
            img.paste(svgs[name], (x + 132, y), svgs[name])
            d.text((x + 4, y + 130), name, font=regular, fill='#000')
        img.save(out)


def main():
    args = sys.argv[1:]
    if args and args[0] == '--zoom':
        zoom(args[1], args[2], args[3:])
    elif len(args) >= 4:
        sheet(args[0], args[1], args[2], args[3:])
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
