# Licensing notes

These are findings from reading license headers and package metadata on the
build machine (Fedora 45), first written on 2026-11-27, brought up to date
when TOra moved to "GPL version 2 or later" on 2026-11-29, and again when it
moved to GPL version 3. They are not legal advice.

## Summary

TOra is licensed under the GNU GPL **version 3**, with an exception that
permits linking the Oracle client libraries. The move to version 3 is
complete: Ivan Březina, the last maintainer of upstream TOra, confirmed it
in writing (see "The move to GPL version 3"). Until 2026-11-29 upstream's
files said "only version 2"; from then until the move to version 3 they said
"version 2 or later".

Files written from scratch for 4.x stay under "version 2 or later", which is
compatible with version 3. The files of `extlibs/libermodel` that come from
KGraphViewer are under version 2 only; that is the one open question (see
"libermodel").

The license files:

- `COPYING`: a short preface, then the text of version 3.
- `COPYING.ORACLE-EXCEPTION`: the exception for the Oracle client libraries,
  in upstream's words.
- `COPYING.GPL2`: the text of version 2, for the files under version 2 or
  later and version 2 only.

The About dialog shows both texts.

Under version 3, the three components that GPL-2.0-only code could not be
combined with are no longer a problem:

| # | Component | License | Under version 3 |
|---|---|---|---|
| 1 | QScintilla 2.14.1 (editor widget) | GPL-3.0-only | Compatible: the whole is distributed under GPL 3. |
| 2 | Qt 6.11 (all linked modules) | LGPL-3.0-only or GPL-3.0-only | Compatible. |
| 3 | PL/SQL and lexer grammars | Apache-2.0 | Compatible with GPL 3. |

One part is still under "GPL version 2" only and is not covered by the move:
most of `extlibs/libermodel` (see "libermodel" below).

## The move to "GPL version 2 or later"

This was the first step, of 2026-11-29; the move to version 3 followed (see
"The move to GPL version 3").

Ivan Březina, the last maintainer of upstream TOra (tora-tool/tora), agreed
in an email to Mark Williams in November 2026:

> Regarding licensing, I do not mind advancing to GPLv3.
> I am the last maintainer of Tora, and I think others won't mind.

TOra's copyright notices name Underscore AB (2000-2001), Quest Software
(2003-2005) and "Numerous Other Contributors" (2004-2013). The project has
had no other active maintainer or contributor for years, and most of the
earlier holders are no longer involved or reachable, so consent from each of
them cannot realistically be obtained. Mark Williams decided on 2026-11-29 to
make the move on the agreement of the last maintainer, who carries the
weight of the project, and not to seek separate consent from the earlier
holders.

The wording chosen is "version 2 of the License, or (at your option) any
later version" rather than "version 3": it is the smaller step from
upstream's "only version 2" (it widens the terms and takes nothing away),
it includes the version 3 that Ivan agreed to, it matches the files written
for 4.x, and it keeps the code usable in GPL 2 programs. Ivan is to be told
the exact wording.

What changed on 2026-11-29: in every upstream header (568 files, including
`README`, `copyright.txt` and `obsolete/`) "only version 2 of the License is
valid for this program" became "either version 2 of the License, or (at
your option) any later version", and the link to the version 2 text became
`https://www.gnu.org/licenses/`. The exception for the Oracle client
libraries is unchanged. The README, the About dialog and its first-start
notice, the macOS bundle and `debian/copyright` say the same.

## The move to GPL version 3

Ivan Březina, the last maintainer of upstream TOra, confirmed in writing
to Mark Williams, in his email of 2026-11-29, that TOra moves to GPL
version 3; the exception for the Oracle client libraries is kept:

> Regarding licensing, I do not mind advancing to GPLv3. I am the last
> maintainer of Tora, and I think others won't mind.

The move is complete.

What changed: in every upstream header (444 files, including `README`,
`copyright.txt` and `obsolete/debug`) "either version 2 of the License, or
(at your option) any later version" became "only version 3 of the License
is valid for this program", upstream's own sentence with 3 in place of 2.
Every copyright line and the exception for the Oracle client libraries are
unchanged. `COPYING` now holds version 3, with the exception in its own
file. The README, the About dialog and its first-start notice, the macOS
bundle, `rpm/tora.spec` and `debian/copyright` say the same.

Not changed: files written for 4.x (`SPDX-License-Identifier:
GPL-2.0-or-later`), trotl (BSD), the PL/SQL grammar (Apache-2.0) and
`extlibs/libermodel`, whose files carry their authors' own terms.

## Files of the 4.x fork

**Upstream files**, modified or not, keep upstream's header, now "only
version 3". Files that were ported or copied from an upstream file count as
upstream files even where their name or place is new: `src/sources.cmake`,
`cmake/Info.plist.in`, `src/parsing/tsqllexermysql.cpp`,
`src/parsing/tsqllexerpostgresql.cpp`, `src/parsing/tsqlparseoracle.cpp` and
`src/parsing/toantlrlexer.h`. Where such a file also holds code written for
4.x, a line `Copyright (C) 2026 Mark Williams` follows the upstream header.

**Files written from scratch for 4.x** start with

    SPDX-License-Identifier: GPL-2.0-or-later
    Copyright (C) 2026 Mark Williams

followed by upstream's exception for linking with the Oracle client
libraries, in upstream's words. They stay under "version 2 or later", which
is compatible with version 3. To list them:

    git grep -l "SPDX-License-Identifier: GPL-2.0-or-later"

Documentation, test data and icons written for 4.x carry no header (a header
would change what the tests compare, and Markdown shows it). They are under
the same terms as the new source files. The icons in `src/icons/classic` are
redrawn from upstream's pictures and are under upstream's terms, which are
now the same.

`extlibs/trotl/src/trotl_factory.h` was written for this fork inside trotl
and carries trotl's BSD license, so that the library stays under one license.

How the two groups were told apart: every file added since the upstream
commit `ba20ba52` was compared with the whole upstream tree at that commit,
by git's copy detection with the common header removed and by counting the
lines it shares with any upstream file. `toantlrlexer.h` holds the statement
boundary code of upstream's lexers and went back to the upstream header. The
other files share with upstream only what any code written against TOra's
and Qt's classes shares: names of enumerators, declarations, short idioms.

## libermodel

`extlibs/libermodel` draws the QueryModel join graph. 33 of its files come
from KGraphViewer, "Copyright (C) 2005-2007 Gael de Chalendar", and say
"GNU General Public License as published by the Free Software Foundation,
version 2", with no "or later": GPL 2 only. Ivan's agreement does not cover
them, since the copyright is Gael de Chalendar's. Combined with TOra's
version 3 code and QScintilla (GPL 3 only) in one program, they have the
problem the rest of TOra had before the moves. The other files there are
"version 2 or later" (6) or LGPL 2.1 (1), which are fine.

Sixteen of the 33 also say "This file was callgraphview.cpp" (or `.h`),
"part of KCachegrind", "Copyright (C) 2003 Josef Weidendorfer", under GPL
version 2 only as well. The Graphviz reader `dotgrammar.cpp` was rewritten by
hand for 4.x but kept its original header.

Mark Williams wrote to the KGraphViewer authors on 2026-11-29 asking whether
their code in TOra may be distributed under "GPL version 2 or any later
version". Replies:

- Jarosław Staniek <staniek@kde.org>, 2026-11-29:

  > Yes, I agree that my KGraphViewer code used in TOra may be distributed
  > under GPL version 2 or any later version.

  In KGraphViewer's own repository (invent.kde.org/graphics/kgraphviewer,
  checked 2026-11-29) his notice, "Copyright (C) 2005 Jarosław Staniek", is
  on 28 files, all page layout and printing code: `KgvGlobal`,
  `KgvPageLayout*`, `KgvUnit*` and `simpleprinting*`. TOra copied none of
  them; its `dotgraphview.cpp` has the include of the printing command and
  the three places that created it commented out. No file in
  `extlibs/libermodel` names him. His agreement is on record, but none of
  TOra's files needs it.
- Gaël de Chalendar (named in all 33 files): no reply yet.
- Josef Weidendorfer (named in 16, from KCachegrind), reply recorded
  2026-12-05:

  > KGraphViewer obviously used code from my GPL2 licensed code of
  > KCachegrind I wrote in 2003. I myself never contributed to KGraphViewer
  > directly. Nevertheless, I am completely fine that any code which
  > originally came from KCachegrind and is used now in TOra can be
  > relicensed to GPLv2+ for allowing the license change of Tora to GPLv3.
  >
  > Thus I agree that my KCachegrind code that was used in KGraphViewer and
  > later in TOra may be distributed under GPL version 2 or any later
  > version.
  >
  > However, I cannot talk for any modifications/changes done by Gael de
  > Chalendar for KGraphViewer.

  His part of the 16 files is agreed. They stay "pending" in the table for
  Gaël de Chalendar, who is named in each of them too.

A file is cleared when every holder named in it has agreed.

| File | Copyright holders named in it | Status |
|---|---|---|
| `DotGraphParsingHelper.cpp` | Gaël de Chalendar | pending |
| `DotGraphParsingHelper.h` | Gaël de Chalendar | pending |
| `FontsCache.cpp` | Gaël de Chalendar | pending |
| `FontsCache.h` | Gaël de Chalendar | pending |
| `Singleton.h` | Gaël de Chalendar | pending |
| `canvasedge.cpp` | Gaël de Chalendar, Josef Weidendorfer (from KCachegrind) | pending |
| `canvasedge.h` | Gaël de Chalendar, Josef Weidendorfer (from KCachegrind) | pending |
| `canvaselement.cpp` | Gaël de Chalendar | pending |
| `canvaselement.h` | Gaël de Chalendar | pending |
| `canvasnode.cpp` | Gaël de Chalendar, Josef Weidendorfer (from KCachegrind) | pending |
| `canvasnode.h` | Gaël de Chalendar, Josef Weidendorfer (from KCachegrind) | pending |
| `canvassubgraph.cpp` | Gaël de Chalendar | pending |
| `canvassubgraph.h` | Gaël de Chalendar | pending |
| `dotdefaults.h` | Gaël de Chalendar | pending |
| `dotgrammar.cpp` | Gaël de Chalendar | pending |
| `dotgrammar.h` | Gaël de Chalendar | pending |
| `dotgraph.cpp` | Gaël de Chalendar | pending |
| `dotgraph.h` | Gaël de Chalendar | pending |
| `dotgraphview.cpp` | Gaël de Chalendar, Josef Weidendorfer (from KCachegrind) | pending |
| `dotgraphview.h` | Gaël de Chalendar, Josef Weidendorfer (from KCachegrind) | pending |
| `dotrenderop.h` | Gaël de Chalendar | pending |
| `graphedge.cpp` | Gaël de Chalendar, Josef Weidendorfer (from KCachegrind) | pending |
| `graphedge.h` | Gaël de Chalendar, Josef Weidendorfer (from KCachegrind) | pending |
| `graphelement.cpp` | Gaël de Chalendar | pending |
| `graphelement.h` | Gaël de Chalendar | pending |
| `graphexporter.cpp` | Gaël de Chalendar, Josef Weidendorfer (from KCachegrind) | pending |
| `graphexporter.h` | Gaël de Chalendar, Josef Weidendorfer (from KCachegrind) | pending |
| `graphnode.cpp` | Gaël de Chalendar, Josef Weidendorfer (from KCachegrind) | pending |
| `graphnode.h` | Gaël de Chalendar, Josef Weidendorfer (from KCachegrind) | pending |
| `graphsubgraph.cpp` | Gaël de Chalendar | pending |
| `graphsubgraph.h` | Gaël de Chalendar | pending |
| `pannerview.cpp` | Gaël de Chalendar, Josef Weidendorfer (from KCachegrind) | pending |
| `pannerview.h` | Gaël de Chalendar, Josef Weidendorfer (from KCachegrind) | pending |

## 1. QScintilla

- Linked: `libqscintilla2_qt6.so.15`, Fedora package `qscintilla-qt6`
  2.14.1, license tag `GPL-3.0-only`.
- Riverbank Computing publishes QScintilla under GPL 3 or a commercial
  license.
- An older copy that the build did not use, `extlibs/qscintilla2`, was
  removed on 2026-11-30 with the other unused trees (`extlibs/stack`,
  `extlibs/extras`, and all of `obsolete/` but `obsolete/debug`). The build
  uses the system's QScintilla.

GPL 3 and GPL 2 only are not compatible with each other; GPL 3 and "GPL 2 or
later" are, the whole being distributed under GPL 3.

## 2. Qt 6

- Linked by `tora`: Qt6 Core, Gui, Widgets, Network, PrintSupport, Sql, Xml
  and DBus (pulled in by Gui). Linked by the Oracle plugin: Core, Gui,
  Widgets, DBus.
- Loaded at run time: the SVG image plugin of the Qt SVG module, for the
  icons.
- Fedora packages `qt6-qtbase` 6.11.2 and `qt6-qtsvg` 6.11.2, license tag
  `LGPL-3.0-only OR GPL-3.0-only WITH Qt-GPL-exception-1.0`.

No linked Qt module is GPL-3-only: each is also available under LGPL 3. Qt 6
no longer offers GPL 2, which Qt 5 did. The FSF's compatibility table lists
using an LGPL 3 library from GPL-2.0-only code as not permitted; under
version 3 the question does not arise.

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
Software Foundation's reading, not with GPL 2; TOra is under GPL 3.

The copyright notices of `PlSqlParser.g4` and `PlSqlLexer.g4` name Alexandre
Porcelli <alexandre.porcelli@gmail.com> (2009-2011), Ivan Kochurkin
<kvanttt@gmail.com> (2015-2019) and Mark Adams <madams51703@gmail.com>
(2017-2018). Ivan Březina says he wrote the original grammar with Alexandre
Porcelli; the files do not name him.

Mark Williams asked the three on 2026-11-29 whether their grammar may also
be used under the MIT license in TOra, which would leave no question of
Apache-2.0 and the GPL at all. Replies:

- Mark Adams <madams51703@gmail.com>, 2026-11-29:

  > Yes, I agree that my contributions to the grammars-v4 PL/SQL grammar
  > may also be used under the MIT license, for TOra

- Alexandre Porcelli <alexandre.porcelli@gmail.com>, 2026-11-30, in reply
  to the request "Permission to use the grammars-v4 PL/SQL grammar under
  MIT in TOra" (Mark Adams and Ivan Kochurkin copied):

  > It's ok from my side.
- Ivan Kochurkin <kvanttt@gmail.com>, 2026-12-01, in the same thread:

  > It's ok from my side, but I was working on the grammar (porting it
  > from ANTLR 3 to ANTLR 4) while I was working for an employer. The
  > original author is Alex Porcelli.

  His port was done in an employment, so the copyright in it may be his
  employer's of that time, which his agreement alone does not cover.

So the grammar stays under Apache-2.0 here, as it came, which is compatible
with TOra's GPL 3. The MIT question is not pursued further.

## Components without an issue

| Component | License | Use |
|---|---|---|
| ANTLR 4 C++ runtime 4.13.2 | BSD-3-Clause | linked |
| QTermWidget 2.4 (Linux and macOS, optional) | GPL-2.0-or-later | linked; the terminal of the assistant dock |
| trotl (`extlibs/trotl`) | BSD-style | built and loaded by the Oracle plugin |
| Oracle client libraries | proprietary | loaded at run time, covered by TOra's exception |
| Graphviz `dot` | EPL-2.0 | run as a separate program, never linked; see "Graphviz" below |

Loki, dtl, Boost, the ANTLR 3 runtime and the ANTLR 3 grammars are no longer used or in the tree.

## Graphviz

TOra starts Graphviz's `dot` as a program of its own to lay out the Query
Model and the diagrams. The Linux packages use the distribution's. The Windows
packages and `TOra.app` carry `dot` with the libraries and plugins it needs, in
the folder `graphviz`, unchanged except that on macOS the paths by which the
files find each other are relative.

| Component | License | From |
|---|---|---|
| Graphviz (`dot`, its libraries, the core, dot layout and GDI+ or Quartz plugins) | EPL-2.0 | Windows: Graphviz's own release, pinned in `utils/windows/graphviz.ps1`. macOS: Homebrew `graphviz`. Source: https://gitlab.com/graphviz/graphviz, the tag of the version `dot -V` prints |
| Expat (Windows) | MIT | with Graphviz's release |
| zlib (Windows) | Zlib | with Graphviz's release |
| libltdl (macOS) | LGPL-2.0-or-later | Homebrew `libtool`; source: https://ftp.gnu.org/gnu/libtool/ |

Their texts are in the `licenses` folder of the Windows packages and in
`TOra.app/Contents/Resources/licenses`.

## Saved passwords: QtKeychain and OpenSSL

TOra keeps saved passwords in the keychain of the system through
QtKeychain, and encrypts the passwords in an exported connections file
with OpenSSL's `libcrypto`. Both are linked by TOra itself on every
platform.

| Component | License | From |
|---|---|---|
| QtKeychain 0.14 or later | BSD-3-Clause | Linux: the distribution's package. macOS: Homebrew `qtkeychain`, copied into the app. Windows: built from its source (0.18.0) as a static library by `utils/windows/qtkeychain.ps1`. |
| OpenSSL 3 or later (`libcrypto`) | Apache-2.0 | Linux: the distribution's package. macOS: Homebrew `openssl`. Windows: vcpkg `openssl`. |

Both may be combined with and distributed beside a GPL 3 program. Their
license texts are in the `licenses` folder of the Windows packages and in
`TOra.app/Contents/Resources/licenses`.

## Reading Excel workbooks and delimited text

The import of table data reads `.xlsx` workbooks and CSV files with TOra's
own code (`src/core/tozipreader`, `toxlsxreader`, `tocsvreader`), written
for 4.x. A workbook is a zip file: its parts are inflated with zlib, which
TOra links (Zlib license; the distribution's on Linux, the system's on
macOS, vcpkg `zlib` on Windows, its text in the `licenses` folder there).

## Excel workbooks: libxlsxwriter

The export of a result grid writes Excel workbooks (.xlsx) with
libxlsxwriter, linked by TOra itself where it is found (optional when
building: without it the export offers its other formats).

| Component | License | From |
|---|---|---|
| libxlsxwriter 1.1 or later | BSD-2-Clause | Linux: the distribution's package. macOS: Homebrew `libxlsxwriter`, copied into the app. Windows: vcpkg `libxlsxwriter`. |
| minizip (inside libxlsxwriter on Linux and macOS; on Windows vcpkg `minizip`) | Zlib | as above |
| zlib (the system's on macOS) | Zlib | as above |
| inside libxlsxwriter: `tmpfileplus`, FreeBSD's `queue.h`/`tree.h`, `md5` | MPL-2.0, BSD-2-Clause, public domain | as above |

All of these may be combined with and distributed beside a GPL 3 program
(MPL 2.0 names the GPL as a compatible secondary license); libxlsxwriter's
`License.txt` holds every text.
Their license texts are in the `licenses` folder of the Windows packages
and in `TOra.app/Contents/Resources/licenses`.

## Database drivers in the Windows and macOS packages

The Windows installers and zip and the macOS application carry what TOra
needs to reach MySQL, MariaDB and PostgreSQL, so that all four databases
work as installed. (The Linux packages depend on the distribution's Qt
drivers instead; an Oracle client is never part of a release package.)

| Component | License | In the package from |
|---|---|---|
| Qt's MySQL driver (`qsqlmysql`) | as Qt: LGPL-3.0-only or GPL-3.0-only | Windows: built from the sources of the same Qt by `utils/windows/sqldrivers.ps1` (Qt's own Windows packages do not carry it). macOS: Homebrew `qt-mariadb`. |
| MariaDB Connector/C 3.4 (`libmariadb` and its plugins for logging in) | LGPL-2.1-or-later | Windows: vcpkg `libmariadb`. macOS: Homebrew `mariadb-connector-c`. |
| Qt's PostgreSQL driver (`qsqlpsql`) | as Qt | Windows: Qt's own package. macOS: Homebrew `qt-postgresql`. |
| libpq, PostgreSQL's client library | PostgreSQL License (BSD-like) | Windows: vcpkg `libpq`. macOS: Homebrew `libpq`. |
| OpenSSL (used by libpq; on macOS by Connector/C too) | Apache-2.0 | vcpkg `openssl`, Homebrew `openssl` |
| zlib (Windows) and Zstandard (macOS): compression, used by the two libraries | Zlib, BSD-3-Clause | vcpkg, Homebrew |
| MIT Kerberos (macOS only, used by libpq) | MIT | Homebrew `krb5` |

All of these may be combined with and distributed beside a GPL 3 program.

The MySQL driver is built on MariaDB Connector/C on purpose, not on
Oracle's MySQL client library (`libmysqlclient`, GPL-2.0-only with a FOSS
exception): Connector/C is LGPL, speaks to MySQL and MariaDB servers
alike, and is a separate library that the user may replace, as the LGPL
asks. Homebrew's other MySQL driver for Qt, `qt-mysql`, is built on
Oracle's library; a build of one's own may use it, the released
application does not.

The libraries are unmodified. On Windows their license texts are in the
package's `licenses` folder, as vcpkg keeps them; on macOS in
`TOra.app/Contents/Resources/licenses`.

## Open questions

1. libermodel: may Gael de Chalendar's KGraphViewer code be used under "GPL
   version 2 or later" (see "libermodel")? Mark Williams asked by email on
   2026-11-29. Jarosław Staniek agreed the same day and Josef Weidendorfer
   since (for his KCachegrind code); Gaël de Chalendar has not answered yet. If no answer comes, Mark
   accepts the remaining risk: the code is about 20 years old and its use in
   TOra goes back many years.
