# TOra

TOra is a fast, native IDE for Oracle developers and DBAs: a SQL editor,
a schema browser, a PL/SQL editor, and tools for sessions, storage,
security and tuning. It runs on Linux, Windows and macOS, and it is open
source.

**TOra 4 is built with AI.** The move to Qt 6 and the new features in this
version were written with Claude Code, an AI coding agent, under a
maintainer's direction, on top of the code TOra's contributors wrote over
many years. Commits the AI wrote end with a `Co-Authored-By` line; those from
December 15 to 25, 2026 were written the same way, but the line was left out
of them. The AI assistant inside TOra is separate and optional.

**Testers wanted:** see [Help test TOra 4.0](https://github.com/tora-tool/tora/issues/172).

![TOra's Flow workspace in Dark: a query, its rows and its join graph](docs/images/flow-dark.png)

**The new Flow workspace is the default**: a new installation opens in it,
in Dark. To change it, open **Preferences → Global Settings → Theme and
style**: choose **Flow**, **Modern** or **System** (TOra's classic look) in
the first box, and **Light**, **Dark** or **System** in the second. An
upgrade from an earlier TOra keeps the look you had.

## What's new in 4.0

- **The Flow workspace.** A new arrangement of the window: your
  connections with their objects as one tree at the left, the tools as
  tabs, the assistant at the right, in Light or Dark. A right-click on an
  object in the tree describes it, gives its DDL, counts its rows, opens,
  compiles, tests or debugs code, and changes tables. A new profile starts
  with it; the classic look stays one choice away (Preferences, Global
  Settings, Theme).
- **Test a routine.** The Test tab runs one procedure or function with
  its parameters in a grid, with or without the debugger.
- **Qt 6.** Rebuilt on Qt 6 and C++20, with sharp icons at any size and
  light and dark editor schemes.
- **New PL/SQL parser and formatter.** SQL and PL/SQL are parsed by an
  ANTLR 4 grammar. The formatter (Ctrl+Alt+\\) lays out queries, DML,
  PL/SQL and DDL in an aligned or a modern style, and changes nothing but
  white space and case.
- **Code completion from a local metadata index.** TOra can keep the
  structure of your schemas (objects, columns, keys, parameters; no data)
  in a file on your computer. Completion then offers columns, aliases,
  package members, parameters and join conditions without querying the
  database while you type.
- **AI assistant.** The assistant dock hosts an agent you already use,
  such as Claude Code, Codex, GitHub Copilot CLI or Gemini CLI, under your
  own login. TOra gives the agent tools to look up the schema, run
  queries, write and compile code, read the errors and fix them. TOra
  takes no API key. TOra refuses COMMIT and ROLLBACK from the agent, so the
  rows it changes wait for you. DDL does not wait on Oracle, MySQL and
  MariaDB. On a connection you mark as production, TOra asks you before
  every change.
- **PL/SQL debugger.** Breakpoints, stepping in, over and out, running to
  a line, the call stack, variables with their record and collection
  parts, watches, changing a value, and halting on exceptions, for stored
  procedures, functions and packages. It works through DBMS_DEBUG, which
  needs one privilege and nothing of the network, or through JDWP when
  you choose it in Preferences; Test Debugging names any grant a DBA has
  to give. Both engines are tested against Oracle 19c and 26ai on Linux,
  Windows and macOS.
- **Import from CSV and Excel.** Import Table Data loads a CSV file, an
  Excel workbook or the clipboard into a table: insert, update, merge or
  delete, columns matched by name, every row checked against the table
  before loading, failed rows written to a reject file, rows sent many to
  a statement. With the assistant, an untidy file can be worked into shape
  first; this is a first stage (see [Assisted import](#assisted-import)).
- **Excel workbooks.** Result grids export to real `.xlsx` files on Linux,
  Windows and macOS.
- **Oracle 19c.** Tested against Oracle 19c as well as 26ai, servers and
  clients; statements are sent in the form 19c accepts.
- **Long-standing issues fixed.** Among them: running exactly the
  selected text, invalid public synonyms recompiled, table and column
  comments in the DDL, a query with an XMLTYPE or object column no longer
  failing, Open Cursors showing the chosen cursor, a new tablespace
  created, connection colors kept.
- **Display fixes** by Ivan Březina: result grids follow the program's
  font (they were held at a small size, blurred on Retina displays), and
  tab and dock titles read clearly on macOS.
- **Refreshed icons.** TOra's classic icons redrawn as SVG, with a choice
  of toolbar sizes.
- **Join graph.** The QueryModel panel draws the tables of a query and
  the joins between them.

## The AI assistant

**Not a chatbot. A closed-loop agentic workbench for Oracle, with a human
in the loop.**

Your own AI agent writes, compiles, reads the database's errors, fixes
and retests, inside TOra. It is a full agent: it reads your database,
writes code and runs statements under your login, and you are the human
in the loop. Built for Oracle; works with MySQL, MariaDB and PostgreSQL.

### The AI assistant is optional

TOra 4 includes an optional AI assistant that can help with tasks like
mapping an import, explaining a query, or working through a debugging
session. We know that bringing an AI agent into your database tools is a
big step, and plenty of experienced people would rather not take it.
That's a reasonable choice.

TOra works fully without the assistant. Every feature, from the SQL
editor and schema browser to the PL/SQL debugger and the import tool, is
built to be used on its own, the way TOra always has been. The assistant
is a helper you can add, not something you need.

If you do turn it on, you stay in control, and what the assistant does
under your login is your responsibility. It works through the same
screens and checks you do, and it shows every step it takes. On a
production connection, and on one whose type you have not set, TOra shows
you every statement, script and compile and waits for a yes before it
runs. On development and test connections it asks before something that
could lose data or code for good; for the rest, your agent's own settings
decide what it asks you.

The assistant is a force multiplier with HIL (Human In the Loop), not a
teacher. It is built for people who already know their database and can
read what it proposes and tell when it is wrong. AI models make mistakes.
TOra checks what the assistant does, but no set of checks will ever catch
everything. An experienced person notices when it drifts. Someone still
learning likely will not, and we do not recommend giving it to them
unsupervised. If a less experienced person does use it, set the
connection type to Production, even on a development database, or leave
it not set.

The assistant cannot run COMMIT or ROLLBACK. Rows it changes wait until
you commit or roll back, with three exceptions: DDL, a stored routine
that commits in its own code, and TOra's auto commit setting if you
turned it on.

**DDL commits by itself on Oracle, MySQL and MariaDB.** CREATE TABLE,
ALTER TABLE, DROP and TRUNCATE take effect at once and cannot be rolled
back, whether you, a script or the assistant runs them. They also commit
anything uncommitted in the same session. On PostgreSQL, most DDL waits
for your commit.

TOra gives the agent its tools over MCP (Model Context Protocol), so any
agent that supports MCP can use them: schema lookups, queries, compiling,
the editor. The tools are there while an Assistant session runs in TOra.

**Which agents are tested.** TOra is tested with Claude Code, and each
release is checked with it. Codex, GitHub Copilot CLI, Gemini CLI and the
other agents the Assistant panel offers are started the way their makers
document and are expected to work, but they are not tested with each
release. If one of them does not work for you, please report it.

Use it, ignore it, or try it later. TOra is yours either way.

### Assisted import (first stage)

Real spreadsheets are rarely ready to load: a title row above the
headings, dates written three ways in one column, "N/A" in a number
column, invisible spaces, account numbers Excel has cut to fifteen digits,
customers and orders on separate sheets. Import tools have expected the
file to fit the table. With the assistant, TOra works the file into shape
with you.

- **Your file is never changed.** TOra reads it, checks that it stays the
  same, and works on its own copy.
- **A profile of the file.** TOra reads every column for the agent: the
  kinds of values, the date formats, numbers written as text, near-duplicate
  names, values Excel may have cut short, invisible characters shown as
  [NBSP].
- **The agent proposes, you approve.** The agent reads the file through
  TOra's tools and proposes each correction with its evidence: how many
  rows, which ones, examples, and what TOra measured when it tried the
  correction on its copy. Each proposal waits in the **Pending Changes**
  tab of the import window. Nothing is applied until you approve it there,
  one by one, or as a group for mechanical fixes; TOra never takes the
  agent's word that you said yes.
- **No guessing.** The agent is instructed to flag a value it cannot
  read, never to fill it with a plausible guess, and to report only the
  numbers TOra measured. After each change TOra counts again itself.
- **Sheets combined.** Sheets and files can be joined on a key in a
  scratch database on your computer.
- **A rehearsal before the real thing.** The corrected rows load into the
  table without a commit, and TOra tells you how long the rows have been
  waiting. Commit and Rollback stay yours.
- **A recipe to keep.** The corrections are saved as a readable recipe
  beside the files, to read and keep.

Planned for the later stages: a corrected copy of the workbook, a file
of only the rows that need fixing by hand, and replaying a recipe on next
month's file with a report of what changed.

## Status

TOra 4.0 is an **alpha**. Use it against test and development databases,
not production.

Oracle is the primary, complete target. MySQL, MariaDB and PostgreSQL
support is new in 4.0: querying, editing, plans, completion and the DBA
screens work, the Schema Browser shows less about an object for them than
for Oracle, and they have had automated tests and test rounds, not long use.

| | Oracle | MySQL | MariaDB | PostgreSQL |
|---|---|---|---|---|
| Versions | 12.1 or later; client 19c or later | 8.0.22 or later | 10.11 or later | 15 or later |
| Tested with | 12.1, 19c, 26ai | 8.4 | 10.11, 12.3 | 15, 16, 17, 18, 19 |
| SQL Editor: run, Run Script, Stop, commit and rollback | yes | yes | yes | yes |
| Explain plan | yes | yes | yes | yes |
| Code completion, formatter | yes | yes | yes | yes |
| Schema Browser | yes | tables (views are listed among them), indexes, code; fewer tabs for each than for Oracle | as MySQL | tables, views, indexes, sequences, code; fewer tabs for each than for Oracle |
| Editing rows on the Data tab | yes | tables with a primary key | tables with a primary key | tables with a primary key |
| Editing and compiling stored code | yes (PL/SQL Editor) | no | no | no |
| PL/SQL debugger | yes | does not apply | does not apply | does not apply |
| Export of result grids: text, CSV, HTML, SQL, Excel workbook (.xlsx) | yes | yes | yes | yes |
| Import of table data from CSV and Excel | yes | yes | yes | yes |
| Assisted import with the AI assistant | first stage | first stage | first stage | first stage |
| Sessions, Statistics Manager, Security Manager | yes | yes | yes | yes |
| Server Tuning | yes | yes | yes, less with performance_schema off (its default) | yes |
| Storage Manager, AWR, other Oracle tools | yes | does not apply | does not apply | does not apply |
| Assistant tools | yes | yes | yes | yes |
| Packages | Linux, Windows, macOS | Linux; Windows and macOS from 4.0.0-alpha.6 | as MySQL | as MySQL |

The PL/SQL debugger works through DBMS_DEBUG, which needs only the
privilege DEBUG CONNECT SESSION. JDWP, where the database connects back to
TOra, is a choice in Preferences, PL/SQL Debugger; Test Debugging in the
debugger's window says which works for a connection and what a DBA has to
grant.

Known limits: MySQL and MariaDB show a DATETIME(6) to the millisecond;
after a CALL on MySQL TOra cannot tell whether the procedure committed.
Import Table Data is under Database > Import, and on a table's page in
the Schema Browser.

### Large PostgreSQL results: designed around how PostgreSQL works

TOra's handling of large results starts from how PostgreSQL runs a
statement. A statement keeps running until the server has sent its last
row. If a client reads only the first rows and leaves the rest waiting,
the statement and its transaction stay open on the server. Other
sessions' ALTER TABLE, DROP, TRUNCATE and VACUUM FULL on the tables it
reads must wait, and vacuum cannot clean up rows changed since the
statement began.

TOra therefore reads every result to its end in the background, through
libpq's single-row mode, while you look at the first rows. Up to 16 MiB
of rows stay in memory; the rest go to a temporary file that only your
user account can read, deleted when you close the result. When the last
row has arrived, TOra ends the transaction it opened for the statement,
unless the statement changed data or you began the transaction yourself.
Locks are held for as long as the server takes to send the result, not
for as long as you spend looking at it.

One result may use up to 1 GiB of disk; the limit is in Preferences,
Database. A query that only reads is stopped at that limit and keeps the
rows it received, marked as incomplete. A statement that may have changed
data is never canceled without asking. TOra pauses it and offers to read
the remaining rows (at the limit for one result), keep the changes and
skip the rest, or cancel the statement and undo what it did.

The design and the reasons for it are in
[docs/RESULT-STORE.md](docs/RESULT-STORE.md).

## Saved passwords

With "Remember passwords" ticked in the connection dialog, TOra keeps the
passwords of your saved connections in the keychain of the system:
Credential Manager on Windows, the login keychain on macOS, and on Linux
GNOME Keyring, KWallet or any other Secret Service provider (KeePassXC
among them). They are never written to TOra's settings.

- Passwords that an earlier version kept in the settings are moved into
  the keychain at the first start and removed from the settings. An older
  TOra started afterwards finds none: type them once there.
- Where no keychain is running (a session over ssh, a container), TOra
  does not save passwords and the connection dialog says why. It never
  falls back to a file.
- "Export Connections..." in the File menu and in the connection dialog
  writes the saved connections to a file for another computer; "Import
  Connections...", "TOra connections file" reads it. The file holds
  passwords only if you give a primary password, which encrypts them
  (AES-256-GCM, key by PBKDF2-HMAC-SHA-256). TOra does not keep the primary
  password.
- macOS: the keychain asks once for each saved password whether TOra may
  read it ("Always Allow"). The released application is signed with a
  Developer ID from 4.0.0-alpha.7 and is the same program
  to the keychain from one version to the next; a TOra you build yourself,
  or an earlier release, is a new program with each version and is asked
  about again.

**For administrators.** Saving passwords can be switched off for everyone
on a computer. Users cannot override it; passwords still in the settings
from an earlier version are removed at the next start.

| System | Where | Value |
|---|---|---|
| Windows | `HKEY_LOCAL_MACHINE\Software\Policies\TOra` | `DisablePasswordSaving` = 1 (DWORD) |
| Linux | `/etc/tora/policy.conf` | `DisablePasswordSaving=true` |
| macOS | `/Library/Managed Preferences/io.github.tora-tool.tora.plist`, else `/Library/Preferences/io.github.tora-tool.tora.plist` | `DisablePasswordSaving` = true |

## Report bugs

Use the [bug report form](https://github.com/tora-tool/tora/issues/new?template=bug_report.yml).
Help > Report a Bug in TOra opens it in your browser with the versions of
TOra, the operating system, Qt and the Oracle client filled in; nothing is
sent before you submit the form there. Ideas go in a
[feature request](https://github.com/tora-tool/tora/issues/new?template=feature_request.yml).

A security problem is reported privately, not as an issue: see
[SECURITY.md](SECURITY.md).

## Getting it

TOra needs an Oracle client of release 19c or later: Instant Client
(Basic or Basic Light) or a full client. It is not part of TOra.

On Windows there are two installers. `TOra-<version>-windows-x64.msi`
installs for all users into Program Files and needs an administrator;
`TOra-<version>-windows-x64-user.msi` installs for you alone into
`%LOCALAPPDATA%\Programs\TOra` and needs no administrator. A newer
installer replaces an older TOra installed the same way. The installers
are not signed yet, so Windows SmartScreen may warn before the first start.

On macOS (Apple silicon) unpack `TOra-<version>-macos-arm64.zip` and move
TOra to Applications. From 4.0.0-alpha.7 the application
is signed with an Apple Developer ID and notarized by Apple, so it opens
like any other downloaded application. Oracle connections need
[Oracle Instant
Client](https://www.oracle.com/database/technologies/instant-client/macos-arm64-downloads.html)
(Basic or Basic Light); TOra finds it in `~/oracle/instantclient*` and
other usual places, or in the folder set under Preferences.

On Linux there is a package for each of these systems. Each takes Qt and
the other libraries from its system, so it installs only there, and the
package manager installs what is missing:

| System | File |
|---|---|
| Ubuntu 24.04 LTS | `tora_<version>_ubuntu24.04_amd64.deb` |
| Ubuntu 26.04 LTS | `tora_<version>_ubuntu26.04_amd64.deb` |
| Debian 13 | `tora_<version>_debian13_amd64.deb` |
| Debian sid | `tora_<version>_debian-sid_amd64.deb` (best effort: sid changes from day to day) |
| Fedora 44 | `tora-<version>.fc44.x86_64.rpm` |
| Fedora 45 | `tora-<version>.fc45.x86_64.rpm` |

```sh
sudo apt install ./tora_*_debian13_amd64.deb    # Ubuntu and Debian: the file for your system
sudo dnf install ./tora-*.fc45.x86_64.rpm       # Fedora
```

TOra then appears in the applications menu. It starts without an Oracle
client, and MySQL, MariaDB and PostgreSQL connections work without one; Oracle
connections need [Oracle Instant
Client](https://www.oracle.com/database/technologies/instant-client/linux-x86-64-downloads.html)
(Basic or Basic Light), or a full client found through `ORACLE_HOME`.

- Fedora: install Oracle's Instant Client rpm with `sudo dnf install`; TOra
  finds it under `/usr/lib/oracle`.
- Ubuntu and Debian: Oracle ships no `.deb`. Unpack the zip into `oracle`
  in your home folder (or into `/opt/oracle`); TOra finds it there:

  ```sh
  mkdir -p ~/oracle && unzip instantclient-basic*-linux.x64-*.zip -d ~/oracle
  ```

  The client needs libaio, which TOra's package brings along (`libaio1t64`).
  The client asks for it as `libaio.so.1`, a name these systems no longer
  have; TOra links that name for it in its own folder.

### Code signing policy

The Windows installers are not signed yet. Signing is being set up with
SignPath Foundation, which signs open-source projects free of charge. Once
it is in place, signed releases carry: free code signing provided by
[SignPath.io](https://about.signpath.io), certificate by
[SignPath Foundation](https://signpath.org).

Only installers built by this repository's GitHub Actions workflow from a
tagged commit are signed, and each signing request is approved by hand.

The macOS application is signed with an Apple Developer ID and notarized
from 4.0.0-alpha.7. It is built by the same workflow
from the tagged commit and signed on a maintainer's Mac; the signing key is
not stored on GitHub. [RELEASING.md](RELEASING.md) describes the steps for
both platforms.

Team roles:

- Committers and reviewers: [Mark Williams](https://github.com/mark97753)
- Approvers, who approve each signing request: [Mark Williams](https://github.com/mark97753)

Changes proposed by anyone else are reviewed by a committer before they go
in. Every change, a committer's own included, is tested before a release:
each fix has a test that fails without it, an independent session rechecks
the commits, and the full suites run on four databases.
[docs/HOW-CHANGES-ARE-TESTED.md](docs/HOW-CHANGES-ARE-TESTED.md) describes it.

Privacy: this program will not transfer any information to other networked
systems unless specifically requested by the user or the person installing
or operating it, with one exception that is on from the start: the check
for a newer version. Once a day, when it starts, TOra asks GitHub for the
list of TOra's releases and tells you in the status bar when there is a
newer one. The request carries TOra's version and nothing about you, your
connections or your data; it downloads and installs nothing. **Preferences >
Global Settings > Check for a newer version at start** switches it off.

### Licensing

TOra is free software, licensed under the GNU General Public License
version 3 (see [COPYING](COPYING)).

### Building from source

To build, every platform needs an Oracle client with its headers: a full
client or database home (set `ORACLE_HOME`), or an Instant Client with its
SDK (set `OCI_ROOT`). Nothing from Oracle is part of this repository.

**Linux (Fedora)**

```sh
sudo dnf install git gcc-c++ cmake ninja-build \
    qt6-qtbase-devel qt6-qtsvg qt6-qttools-devel qscintilla-qt6-devel qtkeychain-qt6-devel openssl-devel zlib-devel sqlite-devel \
    antlr4 antlr4-cpp-runtime-devel graphviz libpq-devel \
    qtermwidget-devel libxlsxwriter-devel     # the last two are optional
git clone -b tora4 https://github.com/tora-tool/tora.git
cd tora
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build
(cd build && ctest -j 8)
build/bin/tora
```

To install under your home directory: `cmake --install build --prefix
~/.local/tora`.

**macOS (Apple silicon)**

```sh
brew install cmake ninja qt qt-mariadb qt-postgresql qscintilla2 qtkeychain openssl antlr antlr4-cpp-runtime graphviz
git clone -b tora4 https://github.com/tora-tool/tora.git
cd tora
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build
ninja -C build macdeploy        # makes build/bin/TOra.app
```

TOra finds an Instant Client in `~/oracle/instantclient*` and other usual
places, or in the folder set under Preferences.

**Windows**

Visual Studio 2022, Qt 6 and an Oracle client are needed.
[`utils/windows/build.ps1`](utils/windows/build.ps1) builds and packages
TOra, and with the WiX Toolset 6 also the installers
([`utils/windows/msi.ps1`](utils/windows/msi.ps1)); the comment at its
top lists what to install first. The Windows job
in [`.github/workflows/build.yml`](.github/workflows/build.yml) shows the
same steps. [TESTING.md](TESTING.md) explains how to run a build and
connect it to Oracle.

## Screenshots

The Flow workspace in Dark, with a query, its rows and the join graph of
the query at the left:

![The Flow workspace in Dark with a query and its results](docs/images/flow-dark.png)

The Flow workspace in Light, with the Schema Browser showing a table's
rows:

![The Flow workspace in Light with the Schema Browser](docs/images/flow-light-browser.png)

The classic look (Preferences, Global Settings, Theme: System), as TOra
looked before 4.0; a profile from an earlier release keeps the look it had:

![The classic look with a query and its results](docs/images/classic.png)

## Credits and history

Henrik Johnson started TOra in December 2000. Version 1.0 came out in
September 2001, and Quest Software later supported its development. TOra
then became a community project, first on SourceForge and later on GitHub
as tora-tool/tora. Its maintainers over the years included Nathan
Neulinger, Petr Vaněk and Ivan Březina. TOra 4.x is maintained by Mark
Williams and Ivan Březina. The
full list of authors is in [AUTHORS](AUTHORS).

More detail:

- [docs/PARITY.md](docs/PARITY.md): what TOra covers and what comes next.
- [LICENSING-NOTES.md](LICENSING-NOTES.md): licenses of TOra and its parts.
- [TESTING.md](TESTING.md): how to run a test build.
- [docs/HOW-CHANGES-ARE-TESTED.md](docs/HOW-CHANGES-ARE-TESTED.md): how
  changes are tested before they are released.
- The manual, under Help in TOra.
