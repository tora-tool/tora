# Changelog

What changed for users in each release of TOra 4, newest first. The release
pages on GitHub have the downloads; `docs/` has the design notes.

Fixes marked *(long-standing)* correct behavior that TOra has had since
before 4.0.

## Unreleased (4.0.0-alpha.12)

A release of fixes only. No new tools, screens or options.

### Data safety

- Import: a commit that fails stops the load and says which rows are
  uncertain. Rows were sent again, or reported as committed when they were
  not.
- Import: a batch ends at the commit interval you set.
- Import: the reject file, the file of statements and the cleaned copy are
  written under a temporary name and put in place only when whole. A run
  that fails leaves the file it was to replace as it was.
- Import: text that is not valid in the file's encoding is reported on its
  own record instead of being loaded changed.
- MySQL, MariaDB: `ROLLBACK TO SAVEPOINT`, temporary tables, and comments
  inside a statement no longer mislead TOra about whether a transaction is
  open. A session always goes back to the pool rolled back.
- PostgreSQL: a statement that changes rows never runs outside a
  transaction, whatever its text looks like (a `--` inside a string, a
  `WITH` before the change, `EXPLAIN ANALYZE` of an update).
- Data tab: a row whose key is binary is found by its bytes. Two rows with
  different binary keys could be taken for one, and the wrong row changed.
- Data tab: a Post that fails is never left half done; a posted copy of a
  row is changed as itself; two adjacent deleted rows both go.
- Export of all rows writes nothing when the rows could not all be read.
  *(long-standing)*
- Export as SQL refuses a value it cannot write exactly.
- DB Extraction: a run in which objects failed does not replace the file.
  *(long-standing)*
- A session whose rollback failed is closed, not lent to the next
  statement. *(long-standing)*
- A session lent for work on another schema no longer leaves that schema to
  the next borrower. *(long-standing)*

### Stability

- Closing a connection while something still uses it (a running query, a
  background read, a debugger session) no longer risks ending the program:
  the connection is kept until its last user is done. *(long-standing)*
- Exit waits for work that is still running and, after five seconds, asks
  whether to wait or quit now.
- A login that fails while its connection is being closed no longer keeps
  TOra from exiting.
- Oracle: freeing a LOB can no longer end the program, and waits for a busy
  session are bounded. *(long-standing)*
- MySQL, MariaDB, PostgreSQL: an error that ends the rows of a query partway
  is said. The rows simply stopped. *(long-standing)*

### SQL Editor and tools

- A tab keeps its session after a statement that changes the session's
  state (`ALTER SESSION`, `SET`, `USE`, an anonymous PL/SQL block); the tab
  says so beside the lock button. Such a session is closed, not pooled, when
  the tab gives it back.
- Run Script: Script Output stays in front when the query that ends the
  script fails.
- The Assistant's chat stays usable while Run Script runs and while a
  question of TOra's is open.
- Oracle: a JSON column shows its text through a client older than 21.
- ER Schema draws again; a PostgreSQL sequence shows its Info tab; MySQL's
  Access tab gives no error. *(long-standing)*
- Rollback Segments is taken off the menus until it works again. It was
  greyed for every connection.

### Import

- The rows that were loaded can be saved as a cleaned copy of the file,
  next to the original, in the original's format and encoding.

### Local index

- MySQL, MariaDB, PostgreSQL: each login has its own index file. Every login
  of a database shared one, so completion and the assistant could show one
  login names that only another could read. An index built by an earlier
  version is removed and offered again.
- A schema whose writing failed is not kept and not marked as indexed.

### Assistant

- `running_statement` gives the seconds and the state of the moment it
  answers.
- A query of the assistant's is not sent when its read-only transaction
  could not be started.

## 4.0.0-alpha.11 (2026-12-14)

### New

- Run Script (F5) has a Script Output tab: what each statement gave, in
  order. A script that ends in a query also shows its rows in the grid.
- Assistant: `running_statement` looks at the statement you are running:
  how long, whether it works or waits and on what, its plan where the
  database gives one.

### Fixed

- Oracle, Data tab: a table for which the database gives no `ORA_ROWSCN`
  showed ORA-00904 and no rows (#161).
- The assistant leaves a running statement of yours alone; it used to stop
  it. Asking it something while a statement ran could freeze the window.
- The assistant is told when your tab holds uncommitted rows that its own
  session cannot see.
- Oracle: a query whose only column is an object type ran into ORA-24374.
- Connections panel: the port, and a column for the kind of database.

## 4.0.0-alpha.10 (2026-12-13)

### New

- A new look for a new profile: one toolbar row, side panels, a Modern
  theme. A profile in use keeps its own; View > Reset Layout switches.
- Oracle: substitution variables (`&name`, `&&name`, `DEFINE`,
  `SET DEFINE`), as in SQL*Plus.
- Oracle: XMLTYPE shows its text; JSON and VECTOR values come whole.
- JSON opens laid out, with folding, in the cell editor on all four
  databases.
- Session Manager on Oracle cluster databases: sessions of every instance.
  Not tested on a real cluster.

### Fixed

- Schema Browser on Oracle: a login with `SELECT_CATALOG_ROLE` sees every
  object of a schema (#62). *(long-standing)*
- Session Manager links a session to its statement by the cursor's address
  (#41). *(long-standing)*
- Oracle: statements with names outside ASCII, `&`, `{` or an unclosed
  string no longer end in "Parsing failed". *(long-standing)*
- Closing the Schema Browser while a list was being read could end the
  program. *(long-standing)*
- Preferences that were never saved are saved: tools switched off, the
  default tool, template and help files, and others. *(long-standing)*
- Windows: `ORACLE_HOME` goes before the clients in the registry.

### Changed

- CSV export separates values by commas; it was a semicolon.

## 4.0.0-alpha.9 (2026-12-12)

- Windows: TOra loads its own OpenSSL libraries by full path from its
  install folder, and no longer searches the folder it was started from.
  Windows users should upgrade.
- File > Stop All Queries works. *(long-standing)*
- Pending Locks, Wait Chains and other lists show every row; they stopped
  at 50. *(long-standing)*
- MySQL, MariaDB scripts: under a `DELIMITER` of its own, plain statements
  still end at their semicolon.
- Explain plan shows the database's error for a statement it cannot
  explain.

## 4.0.0-alpha.8 (2026-12-11)

### New

- Import Table Data: load a CSV file or an Excel workbook into a table,
  checked against the table first. Insert, Update, Merge, Delete.
- Assisted import, first stage: the assistant proposes repairs to messy
  files; the originals are never changed and nothing is applied without
  your approval in TOra.
- Excel export on Windows and macOS as on Linux.
- Copy As and Export in one window.
- Result grids follow the program's font (Ivan Březina).
- Help > Check for Updates.
- Oracle 19c servers are part of the test runs.

### Fixed

- Explain Plan could end the program while a cursor's plan was read.
- An NCLOB column, or a LOB that cannot be read, ended the program.
  *(long-standing)*
- A selection runs exactly as selected (#32). *(long-standing)*
- Oracle before 23ai: Disconnect in Session Manager ended no session.
- A table's DDL includes its comments (#81); F4 on a public synonym
  describes the table behind it (#118); text the file encoding cannot hold
  is saved as UTF-8 (#61). *(long-standing)*
- Session Manager on Oracle: Disconnect Session, Filter, Previous Statement
  and the timed refresh work. *(long-standing)*

## 4.0.0-alpha.7 (2026-12-08)

- PL/SQL debugger for Oracle (experimental): breakpoints, stepping, the
  call stack, variables, exceptions; two engines, JDWP and DBMS_DEBUG.
- Saved passwords are kept in the system's keychain; connections can be
  exported and imported.
- PostgreSQL: `sslmode` is a choice in the connection dialog.
- macOS: the application is signed and notarized.

## 4.0.0-alpha.6 (2026-12-06)

- Windows and macOS downloads connect to MySQL, MariaDB and PostgreSQL as
  well as Oracle.
- Windows: TOra could not connect to Oracle at all.
- Saved passwords: about one in a hundred was saved damaged.
  *(long-standing)*
- The settings file is readable by its owner alone. *(long-standing)*
- A password no longer shows in the status bar or the log when a statement
  that holds one fails. *(long-standing)*
- Export as SQL writes every value as a literal the database reads back.
  *(long-standing)*
- MySQL, MariaDB: text outside Latin-1 typed into a cell was stored as NUL
  bytes. *(long-standing)*

## 4.0.0-alpha.5 (2026-12-05)

- PostgreSQL works as Oracle and MySQL do: transactions, Stop, Data tab
  editing, completion, explain plan, formatter, the DBA screens.
- MySQL and MariaDB: Stop cancels a running statement; `BEGIN` starts a
  transaction.
- Run Script runs in the background and can be canceled.
- Help > Report a Bug.

## Earlier

4.0.0-alpha.1 to alpha.4 brought TOra to Qt 6, C++20 and ANTLR 4, with new
icons, a SQL formatter, code completion, the local index, the AI assistant
and MySQL support. See the git history for those.
