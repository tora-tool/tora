# TOra, modernized

> **Alpha (4.0.0-alpha.2):** works for daily SQL editing on Linux; some
> features are unfinished. Don't use it against production databases yet.

TOra is a toolkit for Oracle developers and DBAs: a SQL worksheet, a schema
browser, a PL/SQL editor, and session, storage and security tools. See
[README](README) for the feature list of the original project.

This repository is a fork of [tora-tool/tora](https://github.com/tora-tool/tora)
(upstream master of 2024-03-03, commit `ba20ba52`) on the branch `modernize`.
Its aim is a native Linux Oracle client that builds on a current distribution
with current tools and no compatibility layers.

The version is 4.0.0-alpha.2: moving to Qt 6 with a new parser is a break
from the 3.x line, which stays the old one. It builds on Fedora 45 and
Fedora 46 and runs against Oracle 26ai.
It also builds on Windows. Only the Oracle provider has been run, and only on Linux.

**No binaries are published.** TOra is licensed under GPL version 2 only,
and some of what it links is not compatible with that; see
[LICENSING-NOTES.md](LICENSING-NOTES.md). Building it yourself for your own
use is not affected.

## What changed compared with upstream

| Area | Upstream | Here |
|---|---|---|
| GUI toolkit | Qt 5 (Qt 4 remnants) | Qt 6 only, no Core5Compat |
| Language and build | C++11, CMake 2.8 style with its own find modules | C++20, CMake 3.25+ with imported targets, Ninja |
| Libraries | bundled QScintilla, ANTLR 3 runtime, Loki, dtl | system QScintilla and ANTLR 4 runtime; Loki, dtl and Boost removed |
| SQL lexers and parser | ANTLR 3 grammars | ANTLR 4. The editor lexers are ported grammars; the statement parser uses the PL/SQL grammar of [antlr/grammars-v4](https://github.com/antlr/grammars-v4), vendored unmodified in `extlibs/plsql-grammar` |
| Icons | 16 pixel bitmaps, toolbars fixed at 16 pixels | the original icons redrawn as SVG, sharp at any size, the original bitmaps kept for 16 pixels; toolbar icons 24 pixels by default, Small, Medium or Large under Preferences, Global |
| Tests | none run by the build | `ctest` runs token, parse tree, query graph, outline, diff, Graphviz output and layout comparisons |

Changes you see when using it:

- **Editor.** Syntax colors that work, with distinct colors for bind
  variables and quoted identifiers; a monospace font; line spacing; a tint on
  the current line; matching parentheses; a light and a dark scheme that
  follow the desktop. All adjustable under Preferences, Editor.
- **Commit and Rollback.** Labeled buttons with their own icons in the main
  toolbar and in the worksheet toolbar. While the session has uncommitted
  changes the Commit button is highlighted and the status bar says so.
  Changes made by a PL/SQL block are noticed too. Closing a worksheet,
  disconnecting or quitting with changes pending asks whether to commit,
  roll back or cancel.
- **Layout of SQL (Ctrl+Alt+\\).** A new formatter for queries, DML, PL/SQL
  and DDL, in two styles: "Toad", with the keywords of the clauses ending in
  one column, and "Modern". Keyword case, the case of names, line width and
  indent width are options under Preferences, Editor, Layout. It changes
  white space and, if asked, case, and nothing else: the result is compared
  with the original token by token and refused if anything else differs.
- **Keys.** The worksheet uses the keys of Toad by default (F9 statement,
  F5 script, Ctrl+E explain plan, F4 describe); TOra's own are a choice in
  the worksheet preferences.
- **Run Script (F5).** A script is cut into its statements the way
  SQL\*Plus does it: a PL/SQL block or a CREATE of a package, procedure,
  function, trigger or type runs to a line with `/` alone, blank lines and
  semicolons included; any other statement ends at its semicolon. Before,
  it was cut at blank lines, which broke a package body with a blank line
  between two procedures. Lines of SQL\*Plus such as `SET SERVEROUTPUT ON`
  are passed over, and `EXEC name(...)` is run as a block. Executing the
  statement at the cursor (F9, Ctrl+Enter) still goes by blank lines, as in
  Toad.
- **Local index.** On request TOra keeps the structure of your schema
  (objects, columns, keys, indexes, parameters, comments; no data) in a
  file on your computer, so that completion answers without asking the
  database. It is read in the background and brought up to date on each
  connect. File, Local Index builds, rebuilds or deletes it and adds other
  schemas.
- **Result grids.** NULL is shown as dimmed italic text instead of a colored
  cell.
- **QueryModel panel.** Draws the joins of a query, written as ANSI joins or
  as a comma list with conditions.
- **Outline panel.** Lists the procedures, functions, cursors, types and
  exceptions of the PL/SQL in the focused editor; double-click goes to the
  declaration.
- **Layout.** A new profile starts with the side panels closed; the View
  menu opens them. Every toolbar control has a tooltip.

Loki's singletons and factories are replaced by two small headers,
`src/core/tosingleton.h` and `src/core/tofactory.h`.

## Building on Fedora

A clone built with exactly these steps passes its tests on Fedora 45 (GCC 16,
Qt 6.11, CMake 4.3), also in a container with nothing else installed, and on
Fedora 46 (Qt 6.12, CMake 4.4).

### 1. Packages

```sh
sudo dnf install git gcc-c++ cmake ninja-build \
    qt6-qtbase-devel qt6-qtsvg qt6-qttools-devel qscintilla-qt6-devel \
    qtermwidget-devel libxlsxwriter-devel \
    antlr4 antlr4-cpp-runtime-devel graphviz
```

`graphviz` is needed at run time only, by the QueryModel panel.
`qtermwidget-devel` is optional: without it the assistant dock has no
terminal of its own.
`libxlsxwriter-devel` is optional too: with it result grids export to Excel
workbooks (.xlsx); without it to the other formats, among them an XML
spreadsheet that Excel opens.

### 2. Oracle client

The Oracle provider is built against the Oracle Call Interface (OCI). Any of
these will do:

- a database or full client home: set `ORACLE_HOME`;
- an Instant Client with its SDK package: set `OCI_ROOT` to its directory.

Nothing from Oracle is part of this repository; the build reads the headers
where they are.

To build without the Oracle provider, add `-DTORA_ENABLE_ORACLE=OFF` to the
`cmake` line below. What is left are the MySQL and PostgreSQL providers,
which go through Qt's SQL drivers and have not been run since the port.

### 3. Build, test, run

```sh
git clone -b modernize https://github.com/mark97753/tora.git tora
cd tora
export ORACLE_HOME=/path/to/oracle/home      # or OCI_ROOT=/path/to/instantclient
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build
(cd build && ctest)
build/bin/tora
```

TOra runs from the build directory. At run time the Oracle client libraries
must be found, as for any OCI program: through `ORACLE_HOME`, or
`LD_LIBRARY_PATH` for an Instant Client. Set `TNS_ADMIN` if you connect
through `tnsnames.ora`.

To install under your home directory:

```sh
cmake --install build --prefix ~/.local/tora
```

## Building on Windows

`.github/workflows/build.yml` is the reference: it builds with Visual Studio
2022, Qt from the Qt installer, the ANTLR runtime from vcpkg,
QScintilla from its source and the SDK of an Oracle Instant Client, runs
the tests, and packages the program with the Qt libraries it needs. The same workflow builds and tests on Fedora.

The workflow keeps each Windows build for 14 days as the artifact
`tora-windows-x64` of its run, for testers; [TESTING.md](TESTING.md) says how
to use it.

## Building on macOS

Built and tested on an Apple silicon Mac with macOS 26, natively for arm64.
`.github/workflows/build.yml` has the same steps as a job.

```sh
brew install cmake ninja qt qscintilla2 antlr antlr4-cpp-runtime graphviz
git clone -b modernize https://github.com/mark97753/tora.git tora
cd tora
export OCI_ROOT=~/oracle/instantclient_23_26     # an Instant Client with its SDK
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build
(cd build && ctest)
ninja -C build macdeploy                         # completes build/bin/TOra.app
open build/bin/TOra.app
```

The Instant Client for macOS on Apple silicon is version 23; Oracle offers
it as disk images (Basic or Basic Light, and the SDK for building). TOra
does not contain it. At start it looks for one in the folder set under
Preferences (Oracle home), in `ORACLE_HOME`, and in `~/oracle/instantclient*`,
`~/Downloads/instantclient*` (where Oracle's own script unpacks it),
`~/instantclient*`, `/opt/oracle/instantclient*` and `/opt/instantclient*`,
and loads it by its full path. No `DYLD_LIBRARY_PATH` is needed, which
macOS would not pass on anyway.

The application is signed ad hoc, not with a developer certificate: a copy
downloaded from elsewhere has to be let through Gatekeeper once (right
click, Open).

The terminal of the assistant dock is QTermWidget, which Homebrew does not
have. Without it the dock still has its chat window, and starts an agent's
terminal in a Terminal window. To have the terminal inside TOra, build
QTermWidget first and tell CMake where it is:

```sh
git clone --depth 1 https://github.com/lxqt/lxqt-build-tools.git
cmake -S lxqt-build-tools -B lxqt-build-tools/build -G Ninja -DCMAKE_INSTALL_PREFIX=$HOME/deps
ninja -C lxqt-build-tools/build install
git clone --depth 1 --branch 2.4.0 https://github.com/lxqt/qtermwidget.git
cmake -S qtermwidget -B qtermwidget/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=$HOME/deps -DCMAKE_PREFIX_PATH=$HOME/deps
ninja -C qtermwidget/build install
# then configure TOra with -DCMAKE_PREFIX_PATH=$HOME/deps
```

## Known issues

Checked so far by tests and by rendering off screen, not yet confirmed in
daily use:

- **Outline panel.** It was empty in upstream. The rewritten panel is
  confirmed in the worksheet, for an anonymous block against a real
  database. Still to be checked: the PL/SQL editor, and a package body from
  a database. Packages that use syntax the grammar lacks
  (`CHARACTER SET any_cs`, `PRAGMA interface`) are outlined only in part,
  and the panel says so.
- **QueryModel edges for ANSI joins.** Covered by a test; seen on screen only
  for the comma form.
- Alias completion, the dark editor scheme.
- The local index (File, Local Index): written and tested without a
  database; not yet built against one.
- The layout of SQL (Ctrl+Alt+\\) and its Preferences tab; the keys of Toad
  in the worksheet.

Known gaps:

- The formatter lays out CREATE TABLE and views with rules of their own;
  other DDL gets the general rules, which fill lines. It does not align
  the columns of declarations. Text the grammar does not parse (about one
  statement in thirty of Oracle's own scripts) is left as it is, with a
  message.
- The Oracle highlighter colors a one-letter alias `a` as a keyword.
- The MySQL and PostgreSQL providers are compiled but untested.
- Windows: built and tested by the workflow, and the packaged program
  starts; nobody has worked with it yet. It needs an Oracle Instant Client
  on the PATH.
- The Teradata and DB2 providers, translations and packaging (RPM, DEB,
  CPack, a disk image for macOS) are not carried over to the new build
  system. The old files for them are still in the tree and do not work as
  they are.
- macOS: built, tested and started on Apple silicon; nobody has worked
  with it yet.
- The schema extraction, comparison and search tool is back in the build
  but has not been run against a database since the port. Its report mode
  is not built.
- Code that is not built yet (the extended MySQL screens, some menus of the
  old browser) still has Qt 5 era signal connections and will need the same
  work as the rest when it is brought back.
- Three deprecation warnings remain (`QSqlField::typeID` in the MySQL and
  PostgreSQL providers).

## Roadmap

What is there, what is missing and what comes first is kept in
[docs/PARITY.md](docs/PARITY.md): TOra aims to be the better tool for Oracle
specifically, and work on what an Oracle developer or DBA needs comes before
general parity with other tools.

Planned:

- **An AI assistant dock** beside the editor (View, Assistant). TOra does
  not talk to a model itself and takes no API key: it runs the agent
  program you have, under your own login, in a terminal, and gives it
  TOra's tools as an [MCP](https://modelcontextprotocol.io) server. With
  them the agent looks up the schema, runs queries, writes code into your
  editor, compiles it, reads the errors and fixes them, and runs scripts.
  Whether it asks you first is the agent's own setting; on a connection
  you mark as production TOra shows you every change. It never commits.
  The dock has a chooser for the agent: Claude Code, Codex, GitHub Copilot
  CLI, Gemini CLI, Antigravity CLI, Grok, or a command of your own. Agents
  can also be shown in a chat window in place of the terminal: Claude
  Code through its own line protocol, others through the Agent Client
  Protocol. There TOra passes on what you type, shows the answer as it is
  written, and puts the agent's questions of permission to you in a
  dialog. Only Claude Code has been run with TOra so far: the others are
  set up from their documentation. TOra never reads or stores the login of
  an agent; it only starts the program you have installed and signed in to.
- **The PL/SQL debugger.** TOra 2 had one (breakpoints, stepping, stack,
  watches); it was left out of TOra 3 and its code is in `obsolete/debug`.
  It is to be ported to the current code.
- **Closing the gap to commercial tools**: code completion for columns,
  package members and parameters; import
  and export (Excel, CSV, Data Pump, SQL*Loader, data comparison); a visual
  query builder; tuning advice and plan comparison.
- **Releases for Windows and macOS.** Both already build, see above.
- **Packaging**: RPM and DEB, once the license question is settled.

Before those: the remaining items under Known issues.

## Layout

- `src/`: TOra. `src/parsing/` holds the lexers and the parser adapter,
  `src/icons/classic/` the icons and where each comes from; the tools to
  redraw one are in `utils/icons/classic/`.
- `extlibs/trotl`: C++ wrapper over OCI, used by the Oracle provider.
- `extlibs/plsql-grammar`: the vendored PL/SQL grammar; its README names the
  pinned commit and how to update.
- `extlibs/libermodel`: the graph widget of the QueryModel panel.
- `tests/`: the test tools and their cases.
- `cmake/`: `FindOCI.cmake`, `FindQScintilla.cmake`, the version header.

## License

TOra is free software under the GNU General Public License, version 2 or
(at your option) any later version, with an exception that permits linking
the Oracle client libraries; see [COPYING](COPYING) and the notice at the
top of each source file. The program as built includes QScintilla, which is
under version 3 only, so builds are distributed under version 3
([COPYING.GPL3](COPYING.GPL3)). Bundled
third-party parts keep their own licenses, listed in
[LICENSING-NOTES.md](LICENSING-NOTES.md).

Credit for TOra belongs to its authors; see [AUTHORS](AUTHORS).

The 4.x line is developed with extensive AI assistance (Claude), directed
and tested by the maintainer.
