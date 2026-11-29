# Licensing notes for the Qt 6 port

These are findings from reading license headers and package metadata on the
build machine (Fedora 45) on 2026-11-27. They are not legal advice. Their
purpose is to say what is known before anyone distributes binaries of this
port or proposes it upstream.

## Summary

TOra's own sources are licensed under the GNU GPL **version 2 only**. Three
things the port links or contains are under licenses that the Free Software
Foundation's compatibility guidance does not allow to be combined with
GPL-2.0-only code:

| # | Component | License | New in this port? |
|---|---|---|---|
| 1 | QScintilla 2.14.1 (editor widget) | GPL-3.0-only | No. The copy bundled in `extlibs/qscintilla2` is under GPL 3 as well. |
| 2 | Qt 6.11 (all linked modules) | LGPL-3.0-only or GPL-3.0-only | Yes. Qt 5 also offered GPL 2. |
| 3 | PL/SQL and lexer grammars | Apache-2.0 | No. The ANTLR 3 grammars carried the same license. |

None of this affects building and using TOra privately. It matters for
distributing binaries, and it is a question for the upstream project, which
is in the same position for items 1 and 3 today.

The usual way out is for the copyright holders to relicense TOra as "GPL
version 2 or, at your option, any later version". The combined work would
then be distributed under GPL 3, with which all three items are compatible.
TOra's copyright is held by many contributors, so that is their decision.

## TOra itself

Every source file that comes from upstream TOra carries this notice:

> This program is free software; you can redistribute it and/or modify it
> under the terms of the GNU General Public License as published by the Free
> Software Foundation; only version 2 of the License is valid for this
> program.

followed by a special exception that permits linking with the Oracle client
libraries. There is no "or any later version" clause and no exception for
other libraries. `README.LICENSE` says that an earlier exception for
closed-source Qt builds no longer applies.

## New files of the 4.x fork

The files of this fork fall into two groups.

**Upstream files**, modified or not, keep the header they came with: GPL
version 2 only, with the exception for the Oracle client libraries. That
header is not changed here, since only the people who hold the copyright can
change those terms. Files that were ported or copied from an upstream file
count as upstream files even where their name or place is new:
`src/sources.cmake`, `cmake/Info.plist.in`, `src/parsing/tsqllexermysql.cpp`,
`src/parsing/tsqllexerpostgresql.cpp`, `src/parsing/tsqlparseoracle.cpp` and
`src/parsing/toantlrlexer.h`. Where such a file also holds code written for
4.x, a line `Copyright (C) 2026 Mark Williams` follows the upstream header.

**Files written from scratch for 4.x** start with

    SPDX-License-Identifier: GPL-2.0-or-later
    Copyright (C) 2026 Mark Williams

followed by upstream's exception for linking with the Oracle client
libraries, in upstream's words. That is GPL version 2 or, at the choice of
whoever receives them, any later version, with the same permission for the
Oracle libraries that the upstream files give. To list them:

    git grep -l "SPDX-License-Identifier: GPL-2.0-or-later"

Documentation, test data and icons written for 4.x carry no header (a header
would change what the tests compare, and Markdown shows it). They are under
the same terms as the new source files, except the icons in
`src/icons/classic`, which are redrawn from upstream's pictures and stay
under upstream's terms.

What this means for the program as a whole: it combines both groups, so it
can only be distributed under the terms both allow, which is GPL version 2.
The "or later" on the new files changes nothing today. It means these files
will not stand in the way if upstream moves to "GPL 2 or later" (open
question 2 below), and that they can be reused in a GPL 3 program.

`extlibs/trotl/src/trotl_factory.h` was written for this fork inside trotl
and carries trotl's BSD license, so that the library stays under one license.

How the two groups were told apart: every file added since the upstream
commit `ba20ba52` was compared with the whole upstream tree at that commit,
by git's copy detection with the common header removed and by counting the
lines it shares with any upstream file. `toantlrlexer.h` holds the statement
boundary code of upstream's lexers and went back to the upstream header. The
other files share with upstream only what any code written against TOra's
and Qt's classes shares: names of enumerators, declarations, short idioms.

## 1. QScintilla

- Linked: `libqscintilla2_qt6.so.15`, Fedora package `qscintilla-qt6`
  2.14.1, license tag `GPL-3.0-only`.
- Riverbank Computing publishes QScintilla under GPL 3 or a commercial
  license.
- `extlibs/qscintilla2` holds an older copy that this build does not use. Its
  `LICENSE` file is the GPL 3 text. It also contains Riverbank's "GPL
  Exception version 1.1", which grants extra rights under listed open source
  licenses; whether that exception covers GPL-2.0-only programs, and whether
  it still applies to current QScintilla releases, has not been checked.

GPL 3 and GPL 2 only are not compatible with each other.

## 2. Qt 6

- Linked by `tora`: Qt6 Core, Gui, Widgets, Network, PrintSupport, Sql, Xml
  and DBus (pulled in by Gui). Linked by the Oracle plugin: Core, Gui,
  Widgets, DBus.
- Loaded at run time: the SVG image plugin of the Qt SVG module, for the
  icons.
- Fedora packages `qt6-qtbase` 6.11.2 and `qt6-qtsvg` 6.11.2, license tag
  `LGPL-3.0-only OR GPL-3.0-only WITH Qt-GPL-exception-1.0`.

No linked Qt module is GPL-3-only: each is also available under LGPL 3. But
Qt 6 no longer offers GPL 2, which Qt 5 did. The FSF's compatibility table
lists using an LGPL 3 library from GPL-2.0-only code as not permitted; the Qt
Company's own guidance treats dynamic linking against LGPL 3 libraries as
allowed for programs under any license. The two positions differ, and this
note does not settle which applies.

## 3. Grammars

- `extlibs/plsql-grammar`: the PL/SQL grammar of the ANTLR project's
  grammars-v4 collection, Apache-2.0, unmodified. The parser generated from
  it is compiled into `tora`.
- `src/parsing/grammar/PLSQLGuiLexer.g4`: TOra's editor lexer for Oracle,
  Apache-2.0 according to its header. It was ported from the ANTLR 3 grammar
  `PLSQLGuiLexer.g`, which carried the same header and has been part of TOra
  for years.
- The MySQL and PostgreSQL lexer grammars carry no license header of their
  own and are taken to be under TOra's license.

Apache-2.0 is compatible with GPL 3 but, by the FSF's and the Apache
Software Foundation's reading, not with GPL 2. The port did not introduce
this: the ANTLR 3 parser it replaces was generated from Apache-2.0 grammars
by the same original author.

## Components without an issue

| Component | License | Use |
|---|---|---|
| ANTLR 4 C++ runtime 4.13.2 | BSD-3-Clause | linked |
| QTermWidget 2.4 (Linux and macOS, optional) | GPL-2.0-or-later | linked; the terminal of the assistant dock |
| trotl (`extlibs/trotl`) | BSD-style | built and loaded by the Oracle plugin |
| libermodel (`extlibs/libermodel`, from KGraphViewer) | GPL version 2 | compiled in |
| Oracle client libraries | proprietary | loaded at run time, covered by TOra's exception |
| Graphviz `dot` | EPL and others | run as a separate program by the QueryModel panel |

Loki, dtl, Boost, the ANTLR 3 runtime and the ANTLR 3 grammars are no longer used or in the tree.

## Open questions

1. Does Riverbank's GPL exception in `extlibs/qscintilla2` extend to current
   QScintilla releases and to GPL-2.0-only programs?
2. Is upstream willing to move to "GPL 2 or later"? That one change would
   resolve all three items.
3. Until then, should distributed builds be avoided, or made only by people
   who have taken their own advice on the Qt 6 question?
