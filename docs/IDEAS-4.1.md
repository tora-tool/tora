# Ideas for 4.1

Proposals that came up while 4.0 was being stabilized and were left out of
it. Nothing here is decided or scheduled; each entry says what it would
change and what makes it more than a small fix.

## Auto commit: ask when it is switched on, then commit after every statement

Today, with "Auto commit" on, TOra commits after a statement that changes
rows. To know which statements those are it reads the statement: its first
word, and for a `WITH` the statement after its queries and the beginning of
each query (`src/parsing/tosqlwrites`).

The proposal: when the option is switched on while changes wait for a
commit, ask first: **Commit**, **Roll back** or **Cancel**. From then on
nothing waits, so TOra can commit after every statement and need not read
statements at all for this.

What it takes:

- The option is one check box in Preferences, but the work that waits at
  that moment is spread over every open connection, each SQL Editor tab's
  own session and the Data tabs. The question has to find all of it, say
  where it is, and settle it; Cancel has to take the tick back.
- "After every statement" needs exceptions, or it breaks what users rely
  on: a transaction the user opened (`BEGIN`, `START TRANSACTION`, `SET
  TRANSACTION`), `SELECT ... FOR UPDATE` and `LOCK TABLE` (a commit gives
  the lock up at once), and savepoints. SQL*Plus with autocommit on commits
  after `INSERT`, `UPDATE`, `DELETE`, `MERGE` and PL/SQL blocks only.
- With the option on, work can still come to wait through the Data tab's
  Post, the assistant's statements and the debugger: each needs its rule.
- Tests for each of these on Oracle, MySQL, MariaDB and PostgreSQL.

Estimated at two to three days.

## Export from the server straight to a file

"All rows" exports write what a grid has received, and a PostgreSQL grid
keeps at most `Results/LimitMB` (1 GiB) of a result
(`docs/RESULT-STORE.md`). Writing a large table or query to a file is an
ordinary thing to want, and today it means raising the limit or leaving
TOra for the database's own tools.

The proposal: an export that runs the statement for the file alone. Rows go
from the driver to the writer and are never stored or shown; the file is
staged and moved into place only when the last row was written; Stop and
every failure leave no file. For PostgreSQL text formats the server can
write the rows itself (`COPY (query) TO STDOUT`), which is the fastest
path; the other databases and the workbook format read rows as usual.

What makes it more than a small fix: a new entry point and window (the
statement, the format, the file, progress, Stop), a writer that streams
for each format including the workbook's row limit, the transaction the
statement runs in while it is written, and tests on four databases.

## Linux packages: an AppImage, and the package builds in CI

Each Linux package is built on and for one system (`utils/linux/packages.sh`).
Two things left for later:

- An AppImage, which runs on any recent distribution. Once it works,
  decide whether the rolling systems (Debian sid, openSUSE Tumbleweed) keep
  native packages or are pointed to the AppImage; the native sid package
  can stop installing whenever sid renames a library. Debian testing gets
  no package of its own: the sid package is checked to install there.
- Running the package builds and their installed tests in CI, so that a
  release does not depend on one maintainer's machine. The builds are
  local today because they use an Oracle home for the OCI headers.

## Light or dark chosen in TOra

Today the whole window follows the desktop's color scheme; only the SQL
editor's colors (Editor Settings, Syntax, Color scheme) and the Assistant's
terminal can be dark on their own. An **Appearance** setting, *Follow the
system*, *Light* or *Dark*, would set the window's colors whatever the
desktop is, applied at once with no restart, with a quick switch in the View
menu. The editor's *Follow the desktop* would then follow that choice.

Most of it is there: the Modern look takes all its colors from the palette,
and the smoke test already draws TOra with a forced dark palette on Linux,
macOS and Windows. Qt 6.8 and newer switch light and dark themselves
(`QStyleHints::setColorScheme`); with Qt 6.4 to 6.7 TOra would set the dark
palette as the smoke test does. Parts drawn by a desktop theme (KDE's style)
may keep the desktop's colors: to be looked at on each system. About one to
two days.

The Theme list (Modern or System) is a different thing, the look of the
controls, and its name could say so better.
