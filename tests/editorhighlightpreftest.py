#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Regression check for issue 29: a new SQL editor must take its syntax
# highlighter from the "Syntax highlighting" preference, not from a fixed
# default. The editor needs Qt and QScintilla to build, so this test reads the
# constructor of toSqlText and checks its highlighterType initializer.
#
# Usage: python3 tests/editorhighlightpreftest.py [path/to/tosqltext.cpp]

import re
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "src/editor/tosqltext.cpp"
with open(path, encoding="utf-8") as f:
    src = f.read()

ctor = re.search(r"toSqlText::toSqlText\s*\(.*?\)\s*:(.*?)\{", src, re.S)
if ctor is None:
    print("FAIL: toSqlText constructor not found in " + path)
    sys.exit(1)

# Drop // comments so that commented-out initializers do not count.
init = re.sub(r"//[^\n]*", "", ctor.group(1))

if "SyntaxHighlightingInt" not in init or re.search(r"highlighterType\(\s*QsciSql\s*\)", init):
    print("FAIL: toSqlText constructor does not initialize highlighterType from "
          "ToConfiguration::Editor::SyntaxHighlightingInt")
    sys.exit(1)

print("OK: toSqlText constructor reads the syntax highlighting preference")
sys.exit(0)
