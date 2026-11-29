#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.
"""Prints original bitmaps as a character grid with their palette, to trace them.

    trace.py <name>...

An original is read from git, from src/icons/<name>.xpm as it was before
commit 932b7499 removed it. Run from the repository. Each row is printed
between bars; a pixel is the XPM's own character (or characters) for it.
"""
import re
import subprocess
import sys

ORIGINALS = '932b7499^'


def original(name):
    return subprocess.run(['git', 'show', '%s:src/icons/%s.xpm' % (ORIGINALS, name)],
                          check=True, capture_output=True, text=True).stdout


def main():
    for name in sys.argv[1:]:
        strings = re.findall(r'"([^"]*)"', original(name))
        width, height, ncolors, cpp = map(int, strings[0].split()[:4])
        palette = []
        for line in strings[1:1 + ncolors]:
            key, words = line[:cpp], line[cpp:].split()
            palette.append('%r=%s' % (key, words[words.index('c') + 1] if 'c' in words else words[-1]))
        print('== %s %dx%d %s' % (name, width, height, ' '.join(palette)))
        for row in strings[1 + ncolors:1 + ncolors + height]:
            print('  |%s|' % row)


if __name__ == '__main__':
    main()
