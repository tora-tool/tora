# Changelog

Two parts: what TOra 4.0 is for someone coming from 3.2, then what changed
in each release of 4.0, newest first. The release pages on GitHub have the
downloads.

TOra 4.0 is an alpha. Use it against test and development databases.

# TOra 4.0 compared with 3.2

## The program

- Built on Qt 6 and C++20. The bundled libraries of 3.x are gone or come
  from the system.
- Everything that reads SQL (editor coloring, statement boundaries, the
  formatter, the outline, completion) is on a new parser.
- Scalable icons, a compact toolbar layout and a Modern theme, light or
  dark with the system. The classic layout and icons remain a choice.
- Keys as in Toad by default: F9 runs the statement, F5 the script, F4
  describes, Ctrl+E explains.
- The license is GPL version 3.

## Where it runs

- Linux: packages for Fedora (rpm) and Ubuntu (deb).
- Windows 11, 64-bit: two installers (all users, or the current
  user without administrator rights) and a zip. They are not signed yet.
- macOS on Apple silicon: a signed and notarized application.
- An Oracle client from 19c on is found where it is installed, an Instant
  Client included; the folder can be set in Preferences.

## Databases

- Oracle remains the primary target, tested against 19c and 26ai servers.
- MySQL, MariaDB and PostgreSQL are supported throughout: transactions with
  Commit and Rollback, Stop, editing rows by primary key, explain plan,
  completion, a formatter for each dialect, and their own Sessions, Server
  Tuning, Statistics and Security screens. The Schema Browser shows less
  about an object for them than for Oracle.

## New tools and functions

- **PL/SQL debugger** (experimental, switched on in Preferences). TOra 3
  had dropped it. Breakpoints, stepping, the call stack, variables,
  exceptions; through JDWP where the database can connect back to TOra and
  through DBMS_DEBUG otherwise.
- **Import Table Data** from CSV files and Excel workbooks, checked
  against the table before anything is loaded.
- **Export to Excel** (.xlsx) beside text, CSV, HTML and SQL; Copy As and
  Export in one window.
- **SQL formatter** for queries, DML, PL/SQL and DDL, in a Toad and a
  modern style.
- **Code completion** for columns, aliases, package members and
  parameters, answered from a local index of the schema's structure.
- **Run Script** with a Script Output tab, SQL*Plus substitution variables
  (`&name`) and `DEFINE`.
- **Data tab** in Toad's manner: Post, Commit and Rollback, saved filters,
  a check for rows changed by others.
- **Saved passwords** in the system's keychain; connections can be
  exported and imported.
- **XMLTYPE, JSON, VECTOR** and object-type columns on Oracle; JSON laid
  out in the cell editor.
- **Session Manager** for Oracle cluster databases (not yet tested on a
  real cluster).
- **Help > Check for Updates** and **Report a Bug**.

## The AI assistant (optional)

TOra works whole without it. Switched on, it runs your own agent (Claude
Code and others) in a panel and gives it TOra's tools: it reads the
schema, runs queries in a session of its own, writes to the editor,
compiles and reads the errors. It never commits; on a connection marked
Production every change is shown to you first. Assisted import lets it
propose repairs to messy files, which apply only when you approve them in
TOra.

## Long-standing issues fixed

Behavior TOra had before 4.0, corrected in 4.0:

- Closing a connection, or the Schema Browser, while something was still
  being read could end the program.
- A LOB that could not be read, or an NCLOB column, ended the program.
- About one saved password in a hundred was stored damaged; the settings
  file with the passwords was readable by everyone on the machine; a
  password could show in the status bar and the log.
- Export of all rows wrote a file even when the rows could not all be
  read; Export as SQL wrote values the database could not read back.
- A session whose rollback had failed was lent to the next statement; a
  session could carry another schema over to its next user.
- A query whose rows ended in an error simply stopped (MySQL, PostgreSQL).
- Running a selection ran whole lines, not the selection.
- A login with `SELECT_CATALOG_ROLE` did not see other schemas' objects in
  the Schema Browser.
- Statements with names outside ASCII, `&` or `{` ended in "Parsing
  failed".
- Preferences that were never saved: tools switched off, the default tool,
  connection colors, Server Tuning settings and others.
- Lists that stopped at their first 50 rows (Pending Locks, Wait Chains,
  the session list).
- Session Manager on Oracle: Disconnect Session, Filter, Previous
  Statement, Open Cursors and the timed refresh.
- File > Stop All Queries was never enabled; ER Schema did not draw.
- Two connections of different databases open together broke each other
  ("Driver not loaded").
- Saving a file emptied it when the write failed.

# Releases

Fixes marked *(long-standing)* correct behavior older than 4.0.

## Unreleased (4.0.0-alpha.12)

A release of fixes only. No new tools, screens or options.

### Data safety

- Import: a commit that fails stops the load and says which rows are
  uncertain. Rows were sent again, or reported as committed when they were
  not.
- Import: a batch ends at the commit interval you set.
- Import: a file that was changed after its check is not loaded. The load
  reads it through first and compares it with what the check read, before
  the table is emptied or a row is sent; a file replaced while the load
  runs is caught before the last commit. A table could be emptied, or
  given other rows than the ones checked.
- Import: a row the database takes without an error and does not store (a
  trigger or rule of the table) is not counted, committed or copied as
  loaded. All or nothing: the load fails. Good rows only: it goes to the
  reject file.
- Import: after TRUNCATE, a load that fails or is rolled back no longer
  says the table is as it was; it says the table is empty and why.
- Import: the question before Commit or Rollback names the table the rows
  went into, not what the Table field says by then.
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
- PostgreSQL: a session put on a schema after its transaction had begun
  went back to the login's schema at a rollback, while TOra still took it
  to be on the chosen one; names without a schema were then looked up in
  the wrong place. The session is put back on its schema after every
  rollback, after a commit the server refuses, and after a rollback to a
  savepoint set before the change. A search path you set yourself is left
  as PostgreSQL leaves it.
- PostgreSQL: a query that is stopped, or whose rows end in an error, while
  earlier changes of the transaction wait for a commit no longer leaves the
  transaction refused by the server: the query is undone alone and the
  earlier changes can still be committed. *(long-standing)*
- Data tab: a row whose key is binary is found by its bytes. Two rows with
  different binary keys could be taken for one, and the wrong row changed.
- Data tab: a Post that fails is never left half done; a posted copy of a
  row is changed as itself; two adjacent deleted rows both go.
- Data tab, MySQL, MariaDB, PostgreSQL: after the key of a row was changed
  and posted, the next change or delete of that row could reach another row
  that had meanwhile taken the old key. The row is now followed by its new
  key at once, also within one Post. *(long-standing)*
- Data tab: a commit that fails ends what waited there, says so, and reads
  the table again. The tab went on showing the edits, and a second Commit
  said it had committed them. *(long-standing)*
- Data tab: when no session can be opened for a Post, the edit stays and
  the tab does not close over it. *(long-standing)*
- Data tab: a new row that a trigger or rule of the table leaves out is
  reported and stays in edit; it was counted as posted. *(long-standing)*
- Data tab: a value the database refused and that you then correct in its
  cell is posted as corrected. The refused value was sent again first, so
  the correction never got through. *(long-standing)*
- Export of all rows writes nothing when the rows could not all be read.
  *(long-standing)*
- Export as SQL refuses a value it cannot write exactly.
- DB Extraction: a run in which objects failed does not replace the file.
  *(long-standing)*
- A session whose rollback failed is closed, not lent to the next
  statement. *(long-standing)*
- A session lent for work on another schema no longer leaves that schema to
  the next borrower. *(long-standing)*
- Data tab: deleting a row that was only added, a duplicate or a new one,
  before leaving it sends nothing to the database. The row was posted as
  the cursor left it, and for a duplicate the row it was made from was
  deleted in its place.
- Data tab: when added rows and rows of the table are selected and deleted
  together, the rows that go are the ones selected.
- Data tab, Oracle: the duplicate of a row with a CLOB or BLOB holds what
  they hold. A CLOB was written as the text "deleted value(clone)", and the
  row it came from lost its value in the grid. A row whose BLOB is larger
  than a new row can be given (2,000 bytes) is not duplicated, and TOra
  says so.
- Import: Cancel, once it has returned, holds for what was not yet sent:
  the table is not emptied and nothing more is committed. A Cancel pressed
  as the load began could be followed by the TRUNCATE, and one pressed
  before a commit by that commit.
- Memo editor, Oracle: Save to file writes the whole of a CLOB that holds
  letters of more than one byte; characters were left out. *(long-standing)*
- Memo editor: a Save to file that fails leaves the file that was there
  and says what went wrong; Cancel in the file dialog writes nothing.
  *(long-standing)*
- SQL Editor, auto commit: a commit that fails after a statement is that
  statement's result, in the status line, in Messages and for the
  assistant. The statement was reported as done ("1 row updated") though
  the database had refused the commit. *(long-standing)*
- MySQL, MariaDB, PostgreSQL: when the session is lost while a commit is
  sent, TOra says that the outcome is not known and to look at the data.
  It said that nothing was committed.
- Export to a workbook (.xlsx): the workbook is made beside the file,
  checked, and only then put in its place. A write that failed (a full
  disk) could leave a damaged workbook where a good one was and say
  "Exported". *(new in 4.0)*
- Export to a workbook: a LOB that cannot be read ends the export with its
  error, and no file is written. The error's text went into the cell.
- Export to a workbook: a name such as "report.v2" becomes
  "report.v2.xlsx", and TOra asks before it replaces a file of that name.
- Export of all rows, or a copy of all rows, after Stop: the rows read
  before the stop are not the result, and nothing is written. They were
  written as if they were all of it. The rows shown, or selected, can
  still be exported. *(long-standing)*
- Result grid: a result whose number of rows is a multiple of the fetch
  size (50 by default) could stay "not read to its end": Export of all
  rows then waited at "Fetching All Data" until Abort. *(long-standing)*
- Export as CSV: the text delimiter you chose is doubled inside a value
  (the double quote was doubled whatever the choice), and a column heading
  that holds "%1" is written as it is. *(long-standing)*
- Export as an XML spreadsheet: the file is written as UTF-8, as it says,
  whatever encoding files are saved in; a character XML cannot hold ends
  the export with the row and column named. *(long-standing)*
- PL/SQL Editor: Close, Close All and closing the tool ask about a tab
  whose text was changed: Save (to a file; nothing is compiled), Discard
  or Cancel. The text was dropped without a word. *(long-standing)*
- PL/SQL Editor: code opened from the database gets a tab of its own. It
  took over a sheet that had been saved to a file, and Save then wrote the
  code over that file. A tab already open for the object is shown as it
  is, with what was typed in it. *(long-standing)*
- PL/SQL Editor: a package without a body gets no empty second tab, and
  its .pls file holds the specification alone. *(long-standing)*
- SQL Editor: closing a tab with "Discard" for its text and then "Cancel"
  at the question about the transaction leaves the text marked as
  changed. *(long-standing)*
- SQL Editor: a file changed by another program is asked about every
  time, also after a canceled Save As, an Open that failed, or a program
  that replaces the file instead of writing into it. *(long-standing)*
- SQL Editor: opening a recent file over a changed text does what was
  answered: Save saves first, Discard opens the file. Both did nothing.
  *(long-standing)*
- Save: Windows, Linux or Mac line ends, when chosen in Preferences, are
  set in the text before it is encoded. A file saved as UTF-16 was
  damaged. *(long-standing)*
- Assistant: export_results refuses an execution plan or another tree; it
  wrote a workbook with headings only.

### Stability

- Closing a connection while something still uses it (a running query, a
  background read, a debugger session) no longer risks ending the program:
  the connection is kept until its last user is done. *(long-standing)*
- Exit waits for work that is still running and, after five seconds, asks
  whether to wait or quit now.
- A login that fails while its connection is being closed no longer keeps
  TOra from exiting.
- A statement that could not be started right after its session was put
  on another schema could end the program. *(long-standing)*
- Oracle: freeing a LOB can no longer end the program, and waits for a busy
  session are bounded. *(long-standing)*
- Oracle: a CLOB or BLOB cell of a grid could end the program when it was
  shown, opened or dropped after the session that read it had been closed (a
  tab that gave its own session back, more sessions than the pool keeps).
  The session at the database now stays until the last such value of it is
  gone. *(long-standing)*
- An error of a query is told once, and after the failed statement is off
  its session. It reached its window twice. *(long-standing)*
- PostgreSQL: an error that ends the rows of a query partway is said. The
  rows simply stopped. *(long-standing)*
- PostgreSQL: stopping a query that still had rows to give, and running
  the next statement at once, could end the program. The stopped statement
  is now ended on the server, and off the session, before anything else
  runs there. *(long-standing)*
- Oracle: a LOB or collection value that could not be made ready for the
  grid no longer keeps its session open at the database.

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
- Sessions menu of a connection: an entry acts only on the session, and
  "Cancel" only on the statement, that it was made for. "Cancel" chosen
  for a session that had finished since closed that session instead, and
  chosen late it could stop the session's next statement.
  *(long-standing)*
- Sorting a grid: a column that holds numbers and other text ("2", "10",
  "1A") came out in an order that depended on how its rows had arrived.
  Empty values now come first, then numbers by value, then other text. The
  selected row stays selected when the rows move, and rows read after a sort
  are sorted too when the same sort is asked for again. *(long-standing)*
- Sorting a grid: whole numbers too long for 64 bits are put in order by
  their digits. Neighbors such as 18446744073709551614 and
  18446744073709551615 counted as equal.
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
- An index file that cannot be marked as the login's own, or replaced, is
  not used; a long login or database name no longer gives a file name the
  system refuses.

### Assistant

- `running_statement` gives the seconds and the state of the moment it
  answers.
- A query of the assistant's is not sent when its read-only transaction
  could not be started.
- A query of the assistant's stops reading at its limit of rows, or at 16
  million characters, and the statement is ended there. Every row was read
  first, so a large table could use up memory. An error of the query that
  comes while it is being stopped there is reported, not passed over.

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

## 4.0.0-alpha.4 (2026-12-03)

- Windows installers (MSI): one for all users, one for the current user.
- MySQL: the port is honored, sessions run with autocommit off, values are
  shown as MySQL writes them; the Schema Browser has a DDL tab.
- SQL Editor: a Messages tab says what each statement did.
- An Oracle client is found where it is installed, without `ORACLE_HOME`.
- A statement that was stopped leaves its session ready for the next one
  and reports no stale error.
- Run Script: SQL*Plus commands after comments are recognized.
- More PL/SQL is understood by the parser: `ALTER SYSTEM`, session
  settings, `IF [NOT] EXISTS`.
- The formatter lays out object type bodies.
- A new application icon; on Wayland the window shows it.
- The license is GPL version 3.

## Earlier

4.0.0-alpha.1 to alpha.3 brought TOra to Qt 6, C++20 and the new parser,
with the new icons, the SQL formatter, code completion, the local index,
the Data tab, the AI assistant and the macOS build. See the git history
for those.
