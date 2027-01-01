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
- New default keys: F9 runs the statement, F5 the script, F4 describes,
  Ctrl+E explains. TOra's earlier keys remain a choice.
- The license is GPL version 3.

## Where it runs

- Linux: packages for Fedora 44 and 45 (rpm), Ubuntu 24.04 and 26.04,
  Debian 13 and sid (deb).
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

- **PL/SQL debugger**. TOra 3 had dropped it. Breakpoints, stepping, the
  call stack, variables, exceptions; started from the PL/SQL Editor, the
  Schema Browser or a block in the SQL Editor; through DBMS_DEBUG, or
  JDWP where the database can connect back to TOra.
- **Import Table Data** from CSV files and Excel workbooks, checked
  against the table before anything is loaded.
- **Export to Excel** (.xlsx) beside text, CSV, HTML and SQL; Copy As and
  Export in one window.
- **SQL formatter** for queries, DML, PL/SQL and DDL, in an aligned and a
  modern style.
- **Code completion** for columns, aliases, package members and
  parameters, answered from a local index of the schema's structure.
- **Run Script** with a Script Output tab, SQL*Plus substitution variables
  (`&name`) and `DEFINE`.
- **Data tab** with Post, Commit and Rollback, saved filters, a check for
  rows changed by others.
- **Saved passwords** in the system's keychain; connections can be
  exported and imported.
- **XMLTYPE, JSON, VECTOR** and object-type columns on Oracle; JSON laid
  out in the cell editor.
- **Session Manager** for Oracle cluster databases (not yet tested on a
  real cluster).
- **SQL Trace** on Oracle: record a SQL Editor's session or read a trace
  file, and see statements, calls, waits and row counts by plan step.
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

## 4.0.0-alpha.16 (2027-01-01)

Mostly corrections: the Data tab, Import Table Data and the assistant were
gone through for anything that could store or change what you did not
mean. One tool is new. Read **Known issues** at the end before you use this
alpha on data that matters.

### New

- **SQL Trace** on Oracle: **Session > SQL Trace** in a SQL Editor records
  the editor's session, finds the capture in the server's trace file, and
  shows the statements with their calls, waits and row counts by plan step.
  **Open local trace** reads a trace file of any size. Bind values are
  recorded only after a question, each time.
- Windows and macOS: Graphviz comes with TOra, so the Query Model, ER Schema
  and the diagrams draw with nothing to install. A Graphviz of your own is
  used when its folder is set in Preferences, Global Settings, GraphViz Path.
  Debian and Ubuntu: installing the package brings Graphviz along.
- What the server remarks on is shown. MySQL and MariaDB: a statement, a
  Post in the Data tab and a load of Import Table Data say how many warnings
  the server gave, and an error that ended the transaction says so. Oracle:
  an object created with compilation errors says so. The assistant's
  answers carry the same remarks.
- [How changes are tested](docs/HOW-CHANGES-ARE-TESTED.md), a page for
  those who want to know what stands behind a fix.

### Changed

- A connection's type is asked, not assumed. A database you have not called
  Development, Test or Production is **Not set** and has production's rules:
  TOra shows you every change the assistant wants to make there. It was taken
  for Development before, so connections you never set a type for ask more now.
  Choose the type in the New Connection dialog, under **This database is**, at
  the assistant's first start on the connection, or with the badge at the top
  of the Assistant panel.
- On Development and Test connections TOra asks before the assistant runs
  something that could lose data or code for good: `DROP`, `TRUNCATE`, a
  dropped column, a new column type that can cut values, rows changed while
  auto commit is on or in a table without transactions, a block with one of
  these or with dynamic SQL that TOra cannot read, and code replaced without
  a copy of the old source. On PostgreSQL it does not ask while the change
  still waits for your Commit. A script is one question that lists those
  statements. What a called procedure or a trigger does is not seen.
  Production asks before every change, as before. TOra also asks when it
  cannot read which schema the tab is in.
- Data tab, every database: before a row is changed or deleted it is
  locked, counted and compared with what the tab read. A change or a delete
  that would not meet exactly one row is not made, and the line at the
  bottom says why. The cells of a row go as one `UPDATE`, and the row is
  read back by its key.
- Data tab: a Post that waits for a row another session holds is given up
  after a few seconds and says so; nothing of that row is stored. A
  statement that was asked to stop has 15 seconds to do so; after that its
  session is given up, and TOra says what that cost.
- Data tab, Oracle: **Check Changes** compares the whole row, for a change
  and for a delete. On a table with CLOB, BLOB or object columns it goes by
  the database's own change mark; see Known issues for what that refuses.
- Data tab: **Duplicate** lets the database copy the row, so long values
  and XML come along whole, and it posts what is in edit first, as Add
  does. Delete and Duplicate act on marked rows only. Dragging over cells
  marks them and writes nothing. A new row nobody typed into is never sent.
- Data tab: the single record view is the grid's own row, shown sideways.
  It has no copy of the row that could go to another one.
- A statement runs in the schema its tab shows. On MySQL, MariaDB and
  PostgreSQL the tab's schema follows the session's (`USE`, `SET
  search_path`). The left column lists the tab's schema in every look and
  opens an object in the schema its row was listed for.
- TOra asks before a SQL Editor or a Schema Browser with work that waits is
  given another connection, and before Commit or Rollback of the main
  window end the work of another tab. A Describe window (F4) stays with the
  connection it was opened on.
- Schema Browser: Refresh reads all pages again, not only the one in front.
- PL/SQL Editor: **Compile** asks before it replaces a version of the
  object that the editor has not seen, when somebody else compiled or
  dropped it since it was read. The assistant's **Undo last compile** says
  when the unit was changed since.
- Oracle: a changed date format applies when TOra is started again, and
  Preferences says so next to the setting. Sessions opened before and after
  the change no longer differ.
- Questions: a key meant for the text you were typing, or a click that came
  as the question appeared, no longer answers it.
- The assistant does nothing of its own under your typing and does not
  move your cursor. A setting in Preferences, and a file that is there
  already, change only after your yes. A value it gives for a Data tab cell
  must be a text; a row is named by what it holds and by the table's key.
- Names on the screen: View > Reset Layout has **Classic**; the formatter
  style is **Aligned**; the key scheme is **Standard**; the editor's button
  in the status bar says **Highlighting: SQL**.
- Oracle 12.1: the Sessions window opens there, and 12.1 is among the
  versions tested with.
- Help, administrators: the page on `DisableAssistantRowData` lists what
  the policy covers and what it does not.

### Fixed: your data

Data tab:

- MySQL, MariaDB, Oracle: after a second Post before a Commit the grid
  goes on reading a table that has more rows than were read so far. It
  ended there, and nothing said that rows were missing.
- The single record view could write one row's values into another row,
  and its NULL box did not always store NULL or bring the value back.
- A long text was cut: one longer than a line editor holds, and one put
  over a short value. Bytes could be edited as a text.
- A row could be changed or deleted by a key the driver gave rounded: a
  FLOAT, a TIME(6) or a zoned TIMESTAMP key on MySQL and MariaDB, and keys
  whose type is not read exactly elsewhere. Such a key is no longer taken
  for the row's.
- **Add a new record** posted the new row empty; a new row sent every
  cell, also those nobody gave a value.
- Oracle: a duplicated row lost its XMLTYPE columns.
- MySQL, MariaDB: a number typed or imported into a BIT column is the
  number stored; a year of one or two digits is read as the server reads
  it; a text is written for the session that reads it, also with
  `NO_BACKSLASH_ESCAPES`.
- PostgreSQL: a session keeps its own time zone.
- Rollback in the closing question puts the grid back, as the tab's own
  Rollback does.
- A column's name is written between quote characters in every statement,
  so a table is changed whatever its columns are called.

Import Table Data:

- A file changed after it was read is not loaded, and the table's columns
  are read again at every check and before a load.
- Numbers and dates: a thousands sign counts only where one stands, `0,125`
  is not loaded as 125, a number with a fraction behind more than 15 digits
  is refused, and a format that two readings fit holds Load until you
  choose. A time with a zone offset or a `Z` is refused, not shifted.
- Workbooks: a formula without its result is not read as empty, a formula's
  result is taken only from a workbook whose writer calculates, and no day
  number is read as a date past the year 9999.
- Text files: one stray byte no longer turns a UTF-8 file into
  Windows-1252, a UTF-16 file without a byte order mark is read, the
  delimiter is found under a title line, and TOra says when another
  delimiter would fit as well.
- MySQL, MariaDB: Merge finds its row by the ticked key, not by any unique
  key of the table; a deadlock ends the load, and no file with a hole is
  committed; a table without transactions keeps what was stored, and the
  window says so.
- Update, Delete and Merge report the rows of the table they changed.

Other:

- Copy As SQL, Export as SQL and the schema extract, Oracle: a
  BINARY_DOUBLE or BINARY_FLOAT is written as one, an XMLTYPE document
  longer than a literal as `XMLTYPE(...)`, and the extract writes XMLTYPE
  columns and names each column as the table holds it.
- Storage Manager: a new data file is not written over one that is there,
  and **Modify file** sends only what was changed. Security Manager: a look
  at a tablespace leaves the user's quota as it is.
- MySQL, MariaDB: whether changes wait is taken from what the server
  sends with its answers. A change is no longer forgotten after `DROP
  PREPARE`, `ANALYZE` of a statement or `XA RECOVER`, and nothing is said
  to wait after a failed DDL statement or a deadlock.
- MySQL, MariaDB: a result lost on the way is an error, not an empty table.
- A session with autocommit switched on, or holding a lock of its own, is
  closed and not lent to another tab.
- SQL Editor: a statement with a password comes back from Messages as one
  that cannot be run again, and a statement with `&name` is remembered as
  it was written.

### Fixed: the assistant

- The assistant no longer compiles over an object without a word when the
  object's source could not be read or saved first. TOra says why and asks on
  Development and Test, and refuses on Production and when the type is not
  set. On Oracle, code goes through that check only, not through
  `execute_statement`. A view compiled keeps its INSTEAD OF triggers, and
  Undo last compile puts a trigger back so that it works.
- The assistant's queries could change data through a function that commits
  by itself. On Oracle such a function, and one that runs DDL, is now
  stopped and nothing of it stays; its `explain_plan` can change nothing
  through a function either. On PostgreSQL a query that ends another
  session or reloads the server's settings is not run. Not stopped on
  Oracle: a function whose own code first switches commits back on.
- The assistant's queries on PostgreSQL, MySQL and MariaDB could change data
  through a second statement hidden in the text of the first, on Production
  too. The server is now asked whether the text is one statement; if it is
  not, nothing of it is run. The same holds for its `explain_plan`, for
  `execute_statement`, for a script, and where it chooses Execute, Execute
  All or Re-execute in the SQL Editor. TOra's own Explain Plan asks the
  server too. What you execute yourself runs as before.
- `run_query` refuses SQL hidden in `ts_rewrite`, session locks and a
  commented `INTO OUTFILE`; a `SET` that sets autocommit is refused in
  every spelling; data lost for good in another spelling is asked about.
- Its tools write no file an agent takes settings or commands from.
- Its view of the Files panel names the files the panel lists and says how
  many its filter hides, not every file of the folder.
- With `DisableAssistantRowData`, what an import step measured comes as
  shapes and counts too.
- TOra no longer crashes when the agent is stopped, or ends, while TOra asks
  you something for it. The question goes away and nothing is run. Stop in
  the chat window takes the question back as well. New chat and a stop no
  longer destroy the terminal while its program runs.

### Fixed: other

- A GraphViz Path in Preferences that no longer holds Graphviz does not turn
  the drawings off; TOra takes the one it finds itself.
- Oracle 19.3 without patches: a query with an inline function and bind
  variables failed with ORA-00600 [15216] (the assistant's `get_ddl`, and any
  such query of your own). TOra now asks for a query's columns after its
  binds are supplied.
- Oracle: after a login that asked for a new password because the old one had
  expired, most tools failed with "Tried to get unknown SQL" until you
  connected again *(long-standing)*.
- Oracle: a password that expired while you were connected could crash TOra,
  when work in the background asked for the new one *(long-standing)*. Such
  work now stops and says so, rows you were editing stay as they are, and
  TOra asks once. The saved password in the keychain is replaced by the new
  one; it kept the old one before.
- Oracle, Data tab: a row that was duplicated, and a cell that was edited,
  lost the carriage returns in its text without a word *(long-standing)*.
  Text typed inside quotes in the SQL Editor still loses them on Oracle;
  write `CHR(13)` there.
- Oracle: a query with XML beside a CLOB or BLOB could end TOra. So could
  a key pressed while the Data tab read its rows again, and, on Linux and
  Windows, an error thrown while a click or a key was handled.
- Describe (F4): the name under the cursor is read as the database reads
  it, with quotes, inside code, and with a database link written apart
  from its name.
- Schema Browser: a page shows the object the title names, and the table
  chosen is the table shown and changed, whatever its name looks like.
- PostgreSQL: after Commit or Rollback nothing says that changes still wait.
  After Stop on MySQL, MariaDB and PostgreSQL the line no longer says that
  the stopped statement was undone when it was not.
- Storage Manager: while a server takes long over the list of tablespaces,
  the empty list says that it is being read.
- A failing query's own error is shown, not ORA-24338 in its place.
- Memory no longer lost for each Query Model drawing with subgraphs and for
  each connection's list of databases.
- Flow look: with many thousands of objects in a schema, the left column
  held the window for seconds each time its list was filled, most of all on
  Windows. Each icon is drawn once now.
- MySQL, MariaDB on Ubuntu: TOra uses the client library that Qt's driver
  is linked with, whatever other client library is installed.
- The README names the check for a newer version in its privacy statement,
  says which agents TOra is tested with, and describes how changes are
  tested. No other product is named in the documents and on the screen.

### Known issues

Each is planned for the next alpha unless it says otherwise. The first
list is what is new, or worse, since alpha.15; the second was in alpha.15
as well.

**New or worse since alpha.15**

Can end TOra:

- Oracle: with XML rows still loading and the assistant asking, TOra may
  freeze, crash, or close without a message, nearly every time. In alpha.15
  it did so in about four runs of ten.

Data tab:

- MySQL, MariaDB, Oracle: when the rows were read again (Refresh) while
  posted changes waited, and the table has more rows than the grid has
  read, the grid reads no further rows after the next Post or Commit. It
  ends there and nothing says that rows are missing; Copy and Export refuse
  ("Not all rows could be read"). Refresh reads the table again.
- A Post that waits for a row another session holds is given up after a
  few seconds. A stop that the server does not confirm within 15 seconds
  costs the tab its earlier posts that were not committed, and TOra says
  so. Over a very slow line the same can happen when a row takes more than
  about a minute to read back, or a typed value more than 5 seconds to
  send.
- MySQL, MariaDB with `innodb_rollback_on_timeout` set: a row somebody else
  holds for 5 seconds can cost what the tab posted before.
- Two corrections of this release were tested by the session that wrote
  them and not by the independent one: the 15 seconds a statement that was
  asked to stop is given, and the correction for MySQL and MariaDB where a
  lock wait ends the transaction.
- Oracle, Check Changes on: a LONG, XMLTYPE, JSON or VECTOR value that is
  longer than the part TOra shows (the cell ends with a note that says so)
  is compared by that part only. When somebody else changed such a value
  only beyond it, the row can still be deleted or changed without a word.
- Oracle, a table with CLOB, NCLOB, BLOB or object columns, Check Changes
  on: after the tab's own Commit, a change typed into such a cell, or a
  Delete of a row, is refused until the rows are read again (Refresh). The
  same happens to a row stored next to one that somebody else changed.
  Nothing is lost: the line says to Refresh and do it again. On a table
  kept in its index a second such write before a Commit is refused too.
- After a refused Post the line at the bottom can be imprecise in two
  cases: an empty bracket on Oracle, and "another session holds this row"
  for a new row on a locked table.
- PostgreSQL: a table with a rule that writes several rows for one change
  takes no change or delete in the Data tab. The line at the bottom says
  so; use a statement in the SQL Editor. A login that may delete rows but
  not update them cannot delete in the Data tab.

The assistant:

- It cannot change a row of a Data tab whose key is bytes; it is refused
  and says why. It gives every value as a text; a number, a list or an
  object is refused.
- It is shown the first 2,000 characters of a longer value and is told so.
  It cannot change a cell of a Data tab that holds more than that, or name
  a row by a text of exactly that length. It can write an `UPDATE` for you
  to run instead.
- Oracle: when it reads the rows of a result that holds CLOBs or BLOBs over
  a slow line, the window stands still until they are read.
- It cannot read, picture or close a Describe window (F4). That window now
  stays open when its tab is closed, so one the assistant opened is left
  for you to close.
- macOS: after it answers the question whether to save a tab, the keyboard
  is in the tab that comes to the front, not in its panel. Look where you
  type next.

Other:

- Oracle, F4: with the cursor in the domain of a database link that has
  one (`T@far_away.example.com`), the parts of the domain are read as owner
  and table.
- MySQL: after a statement that ends with a warning the line says "SHOW
  WARNINGS lists it", and `SHOW WARNINGS` then lists nothing. Nothing is
  written wrongly.
- MySQL, MariaDB: the year 0000 in a file TOra exported is read as the
  year 2000 when TOra imports it; an import that updates by key then writes
  over the row of the year 2000. Rare: a YEAR or date column that holds the
  year 0000.
- Oracle, schema extract with "Include content of tables": a TIMESTAMP WITH
  LOCAL TIME ZONE is written without its zone, so the script stores another
  moment when it is run in another time zone (alpha.15 refused such a
  row); an empty BLOB is written as NULL; a RAW of more than 2,000 bytes is
  NULL with a comment that says so.

MySQL and MariaDB from the Ubuntu packages:

- On Ubuntu 24.04 and 26.04, Qt's MySQL driver is built on MySQL's own
  client library. That library has no call for what the server tells with
  each answer: whether a transaction is open, the autocommit mode, the
  schema. TOra then goes the careful way, and what this release brings for
  MySQL and MariaDB on top of that state is missing there:
  - a tab's schema box does not follow a `USE`, in a statement or a script,
    and after a lost session the tab's new session is in the schema the
    box names;
  - MySQL: after a statement the server has committed by itself (a failed
    `ALTER`, a `CALL` of a procedure that commits) TOra still says that
    changes wait, and `SHOW WARNINGS` after a `SET` or a `CALL` lists
    nothing;
  - MySQL, import with **good rows only**: the load stops at the first row
    the server refuses and says so, where alpha.15 went on with the next
    row. Nothing is stored wrongly;
  - MariaDB: after a statement that failed, `FOUND_ROWS()` answers for a
    question of TOra's.

  The Fedora and Debian packages, Windows and the Mac are built on
  MariaDB's library and are not affected.

**Also in alpha.15**

Can store or change something you did not mean:

- Sessions are shared between tabs. What a statement sets in its session
  (a role, a package variable, an `ALTER SESSION`, an application context)
  stays behind when the tab gives the session back, and a later tab can
  work with it: its statements can read or change other rows than they
  would in a fresh session. Oracle, PostgreSQL, MariaDB. **Lock
  connection** on a tab keeps its session to itself.
- The assistant acts on the table or tab that is in front when its change
  arrives, which may no longer be the one it read. It reads a table in the
  login's own schema and writes in the tab's schema: with two tables of the
  same name, another table is changed.
- You are asked about one statement and another one runs: Re-execute, and
  a change of tab while the question is open.
- After a Refresh the assistant can replace a text that someone else has
  rewritten meanwhile with its copy of the old one. Without a Refresh it is
  refused. Look at what it posted before you commit.
- MySQL, MariaDB, PostgreSQL: Check Changes does not compare long values
  and bytes (JSON, BLOB and bytes on MySQL and MariaDB; bytea on
  PostgreSQL): what somebody else stored there since the row was read is
  written over without a word.
- Oracle, the large editor: **Next column** into a CLOB stores "Datatype:
  ..." in front of the text.
- Oracle: a geometry (SDO_GEOMETRY) is shown as {null}, and an ANYDATA that
  holds a RAW or a TIMESTAMP as an empty cell. The schema extract with
  contents and Copy As SQL write NULL for them: the script runs without an
  error, and the copied rows have no geometry.
- Oracle, PL/SQL Editor: Compile of a disabled trigger leaves it enabled,
  without a word: Oracle enables a trigger it replaces. Disable it again
  after the compile. The assistant's compile puts the state back.
- Oracle, Test tab: after the script was changed by hand and the
  parameters were reordered, values go to the wrong parameters.
- Oracle, Security Manager: a refresh can change the default tablespace
  shown for a user, and Save would write it; after the tool is given
  another connection, Save would send the first connection's user to the
  second.
- Oracle, schema extract: "Generated schema" has no effect, the INSERTs
  name the original table.
- Copy As and Export lose fractions of a second (MySQL, MariaDB), and the
  year before Christ and a time zone's name (Oracle).
- Oracle, rare: a carriage return that stands alone inside a text is taken
  out of every statement before it is sent, so a text is stored without it,
  and a `WHERE` on such a text can name another row.
- Oracle, rare: a name with an accent written as a character of its own is
  cut at the accent; the assistant's compile then saves and undoes another
  object.
- Data tab: Tab out of the last cell of a row whose Post the database
  refuses (or Shift+Tab out of the first one) leaves cursor and mark on
  that row, but opens the cell editor in the next row. What is typed there
  and confirmed is a change of that other row.
- "Delete rows" is asked about one row; if the assistant's edit moves the
  mark while the question is open, Yes deletes the other row.
- The assistant names a row of a Data tab by what the row holds. A row
  that was deleted and replaced by another with the same values could be
  changed in its place.

Can end TOra:

- macOS: an internal error thrown while a click or a key is handled still
  ends TOra. On Linux and Windows it is said in the status line and TOra
  goes on.

Can freeze TOra:

- Oracle: closing a tab, Stop, or running the next statement while rows
  with long XML documents are still being read can freeze the window for
  good, mostly over a slow line. Rarer than in alpha.15.

Other:

- SQL Editor: after Execute All in a new tab, Commit and Rollback stay
  gray although changes wait, unless the script ends with a query; the
  next statement lights them.
- MariaDB: after the assistant runs `ANALYZE DELETE` or `ANALYZE UPDATE` it
  is told that the change was committed. It is not: it waits for Commit or
  Rollback as usual, and TOra's buttons show that correctly.
- Oracle: a Describe window opened with F4 before any Schema Browser has
  been open on the connection cannot post a changed cell ("This table has
  no key"). Cancel the edit, open a Schema Browser once, and it works.
- Names that need quote characters: the Data tab, the Schema Browser's
  choice of a table, Describe and the Oracle extract's rows write a stored
  name exactly. Other places still decide by the look of a name whether it
  needs quotes, the object menu's Drop and Truncate and Import Table Data
  among them. A table whose name holds the quote character, or differs from
  another only by case or quotes, can be refused or mistaken there.
  The PL/SQL Editor's question before Compile is not asked for a unit in a
  schema whose name has small letters.
- MySQL, MariaDB: on a MyISAM table (no transactions) a Post that is
  stopped or refused midway cannot be undone by TOra, and the line at the
  bottom says what was stored. MariaDB: a table `WITH SYSTEM VERSIONING`
  takes no change in the Data tab.
- Bytes (PostgreSQL bytea, MySQL and MariaDB BINARY, VARBINARY, BLOB) are
  shown as hexadecimal digits, but the same digits typed into an empty cell
  of such a column are stored as characters.
- The assistant is given the first 4,000 characters of a longer selection
  in the editor and is not told so. It explains some database errors by
  words found in their text, so an error whose text happens to hold such a
  word can be explained wrongly.
- The join graph of the Query Model can cut a long table name in the
  middle.

## 4.0.0-alpha.15 (2026-12-26)

Storage Manager:

- The view below the list is new. For the chosen tablespace it shows what
  kinds of segment take its space, how full each data file is, the largest
  segments, and for one file where its free space lies and how much of it
  is at the end of the file. It reads sums, so it is there at once; the map
  of every extent it replaces read the whole list of extents, which could
  take minutes and fill the temporary tablespace. Which segment is last in
  a file is asked only by its button, and can be stopped. The view is open
  when the tool opens; its toolbar button hides it.
- **Modify file** and **Move file** act on the file the view shows.

Themes:

- A theme chosen in Preferences shows when TOra is started again, and TOra
  offers to restart at once. Changing it in the running window could leave
  the window half in one theme, on macOS until a restart. Light or Dark
  still changes at once.
- The theme "System" is named **Classic**.
- **View > Reset Layout > Classic** keeps the left column and an open
  Assistant; Compact docks a floating Assistant again.

The Classic and Modern looks:

- The connections, the Query Model, the files and the outline are pages of
  one column at the left, as in the Flow workspace, in the window's own
  colors and with the icon set's icons. **View > Left Column** hides it;
  **View > Separate Panels** brings back the panels as they were.
- The classic icons are readable on a dark window: their black and navy
  lines are made light there, and an icon that is switched off stays visible.
- KDE's Union style is used only with the system's own colors. With TOra's
  Light or Dark half the window had stayed in the desktop's colors.
- The assistant's field to type in takes the panel's whole width, with its
  controls in a row below it, as under Flow; its hint is no longer cut.
- Dark and Light: the platform is told the choice, so native parts follow
  it on macOS; grids, the empty result pane and the Query Model follow a
  switch made while TOra runs.

Schema Browser:

- **Extents** is drawn anew and opens at once. It no longer reads every
  extent of the tablespace (minutes on a large one) for a map of blocks
  in which the table could hardly be found. It shows what the table's own
  extents add up to: one extent as a mark in its file, extents in one file
  as the stretches of blocks they take, extents in several files as a bar
  for each file with the sizes it holds. A row of the list marks its extent
  in the drawing, and a press on an extent shows its row.

Other:

- Import Table Data: closing the window while a statement of its load gets
  no answer from the database no longer freezes TOra. The window closes
  after five seconds; the load ends by itself when the call comes back,
  and commits nothing.
- Statistics of a session (Session Manager, Current Session, the SQL
  Editor's Statistics): the change of a statistic was counted from another
  statistic's earlier value, and statistics numbered above 500 were left
  out. Each is now counted from its own value, all are listed, and the
  three session I/O figures are named apart from the statistics of the
  same name.
- macOS: code is in a fixed-width font again where an earlier version had
  saved the system's interface font as the code font.
- Server Tuning, Overview: the used and the free file space could change
  places.
- Charts in the Classic and Modern looks no longer draw on white in Dark.
- Windows: Graphviz is found where its installer puts it, so the Query
  Model and the diagrams work without a change to PATH.
- Schema Browser, Diagram: drawn again in the new colors after a change
  between Light and Dark.
- SQL Editor, Output: in the code font, so that columns of output line up.
- Preferences, Sessions: the two boxes of the kill procedure are enabled
  only when they apply.
- Import Table Data: Cancel no longer makes the window wait while the
  database answers.
- A list whose first rows do not fill its page reads on until the page is
  full; it could stay at its first 50 rows with no scroll bar to ask for
  more.
- Status line: Row and Col go when a tool without an editor comes to the
  front, and follow the editor that takes the keyboard.
- Storage Manager: the Coalesced column shows only when its option is on.
- Lists read from TOra's kept list of a schema are headed like the others
  ("Table Name"); the heading's tip says where the list came from.
- PL/SQL Profiler: the result lists have their headings before a run is
  chosen.
- Preferences: "Include test versions" has a row of its own; the debugger's
  port and address fields show their words whole. Log: its check box is no
  longer cut. Output and Log: line numbers readable in Dark.
- SGA Trace: the list of statements gets the larger part of the window.
- Assistant: what a tool did leaves the foot of the panel after a few
  seconds; it no longer stays until the next message.
- Flow: View, Reset Layout no longer brings the classic toolbars back
  into the window.

Known limitations:

- Oracle, rarely: a Cancel or Stop that reaches the server just as the
  statement ends can leave that session waiting. Closing the import window
  then no longer stops TOra; elsewhere a Stop without an answer can hold a
  window for some seconds.
- The Query Model and the diagrams need Graphviz, which the Windows and
  macOS files do not bring.

## 4.0.0-alpha.14 (2026-12-24)

### New

- **The Flow workspace** (Preferences, Global Settings, Theme: Flow; Light
  or Dark beside it). A new arrangement of the window: the connections with
  the objects of each under them as one tree at the left, the tools as tabs
  with a "+" for a new SQL Editor, the Assistant at the right, outline
  pictures on every toolbar and menu. A table in the tree opens to its
  columns; a right-click on an object describes it, counts its rows, gives
  its DDL, opens, compiles, tests or debugs code, and renames, copies,
  comments, truncates or drops a table or changes its columns, constraints,
  indexes and triggers. The window works down to 1024 pixels wide. A new
  profile starts with Flow in Dark. A profile from an earlier release keeps
  the look it has: choose Flow, and Light or Dark, in Preferences. Modern
  and System remain.
- **Test tab**: run one procedure or function with its parameters in a
  grid, with or without the debugger; **Test** stands beside **Debug** in
  the Schema Browser, the PL/SQL Editor and the connections tree.
- **Chart** page in the SQL Editor: the rows of a result as a chart,
  compared with another query's.
- Sessions: the sessions that block and wait are drawn above the lock list.
- A connection can be given a **name** of your own in the connection
  dialog. It is shown in place of the user and database; saved passwords
  and settings stay under the address. Exported connection files carry it.
- Connection dialog: **Save** changes the saved connection you picked from
  the list, its address too, and its saved password goes with it; **Save as
  New** adds the changed details beside it. Before, a changed host was
  saved as a second connection.
- Data tab: a double click on a long value (a CLOB, text of several lines)
  opens it in the Memo editor. There, Return is a new line, and closing
  with a change asks before it is dropped.
- Schema Browser on MySQL and MariaDB: a **Views** page with the statement
  of each view as the server writes it; views are no longer listed among
  the tables.
- Windows: the assistant's terminal is inside the panel, as on Linux.
  Needs Windows 10 version 1809 or later.
- Assistant: `edit_grid_row` types into a row of the Data tab and posts it;
  committing stays yours. The assistant reads and uses the window outside
  the tools, the PL/SQL Editor and the PL/SQL Debugger; a message typed
  while it works is queued; the model is chosen under the input. On a Test
  connection TOra asks before the assistant creates code with a statement.
- PL/SQL Debugger and SQL Editor: a **Log** tab; the Logging panel docks
  under the tools.

### Changed

- Commit and Rollback of the main window follow the connection of the tab
  in front, and say which other tab still holds uncommitted work.
- The assistant's connection type (Development, Test, Production) belongs
  to the login on one server; before, two servers with the same user and
  database name shared it.
- Run Script: the question at an error has the buttons Stop and Continue.
- Lists and grids: numbers stand at the right, a heading on the side of
  its figures, columns as wide as what they hold.
- Storage Manager: the bar is of the allocated size, in blue, amber from 85
  percent used and red from 95.
- The DDL header and window titles write Oracle's version as 23.0.
- `read_results` and `run_query` give a NULL as null, an empty text as "".
- Removed: statements and checks for Oracle before 19c, and code that was
  never built.

### Fixed

- Data tab: a row that another session holds no longer freezes the window
  while Post waits, and the wait can be given up. Posting no longer turns
  a NULL into an empty text on PostgreSQL and MySQL.
- A commit that failed, or whose Post failed, is no longer reported as done.
- Oracle: a stored date that is no date no longer makes its table
  unreadable.
- PostgreSQL, MySQL, MariaDB with Qt 6.8 or older: a statement with a bind
  variable runs on a session set to another schema.
- Copying from a long package body no longer holds TOra for seconds
  (issue #173), and a long package no longer freezes the Schema Browser.
- Many smaller fixes across the Schema Browser, exports, the debugger,
  Storage Manager, Server Tuning, Preferences and the assistant's tools.

### Known limitations

- Current Session, Statistics: the Delta column can show a wrong figure at
  first, and Refresh may not change the list.
- Right after a quick change of connection the Schema box in the top row
  can show the schema of the connection before, for a few seconds.
- A saved connection's settings other than its password (the assistant's
  connection type, the debugger's own callback address) stay under the old
  address when its host is changed.

## 4.0.0-alpha.13 (2026-12-19)

Where a statement ends is now decided as psql and the mysql client decide
it, PostgreSQL results no longer hold a transaction open, and the PL/SQL
debugger is on by default and can be started from the SQL Editor. Linux
packages now cover six systems. The three known issues of alpha.12 are
fixed.

### Changed

- **The statement at the cursor ends only at `;` or at a line holding
  only `/`**, as in psql and the mysql client: a blank line is part of the
  statement it stands in. Before, every blank line ended the statement,
  so an `UPDATE` or `DELETE` with a blank line before its `WHERE` could be
  sent without it. This applies to every profile in which the choice was
  never changed. A forgotten `;` joins two statements; the database
  refuses them and Messages names the lines sent together. The
  preference is now two choices under Editor Settings, Syntax: **Only ;
  and / end a statement** (the default) and **Blank lines can end a
  statement**, which ends a statement at a blank line only when a
  complete statement stands above it and another begins below; when TOra
  cannot tell, the text stays together.
- Oracle: the statement at the cursor, when it is a PL/SQL block or a
  `CREATE` of a package, procedure, function, trigger or type, runs to the
  line holding only `/`, as in SQL*Plus, whatever blank lines and `END;`
  it holds. Without such a line it runs to the end of the text. Before,
  TOra counted the block's `BEGIN` and `END` to find its end, and could
  miss it (`$END`, a nested block).
- Oracle: `SET SQLBLANKLINES ON` in the text keeps blank lines inside the
  statements below it for Execute, Step, Explain and Format;
  `SET SQLBLANKLINES OFF` returns to the preference.
- The statements of the text are found on a thread of their own, and the
  margin's numbers and Execute use the same result. Execute pressed
  before they are found waits for them (the status line says so); Stop
  ends the wait, and nothing is run when the connection, the schema or
  the text has changed meanwhile.
- **The PL/SQL debugger is on from the start** and no longer called
  experimental. Its engine is DBMS_DEBUG unless you choose JDWP in
  Preferences, PL/SQL Debugger (it was JDWP first, with DBMS_DEBUG where
  the database could not connect back): DBMS_DEBUG needs no network path
  from the database to your computer and no firewall rule. A profile in
  which the engine was never chosen changes with this.
- **PostgreSQL: a query's result is read to its end in the background** as
  soon as it runs, so the statement and its transaction end on the server
  while the grid still shows its first rows. Before, a result left part
  read held a transaction open until it was scrolled to the end or
  closed, which kept other sessions from changing the table and the
  server from cleaning up. A small result stays in memory; a larger one
  goes to a temporary file only your user can read, deleted when the
  result closes (or at the next start, after a crash). Four new settings
  in Preferences, Database Settings, **Result rows**, set how much memory
  and disk space results may use. A line under the result in the SQL
  Editor says how the reading stands: still reading, all rows, stopped,
  or failed. A query that only reads and meets **Disk space for one
  result** is canceled there, and one you stop is canceled at once; in
  both cases the rows received can still be scrolled to and read, and
  Read All reads them all. A statement that may have changed data
  (`INSERT ... RETURNING`, a query calling a function that writes, or one
  run after earlier changes in its transaction) is never canceled
  silently at a limit: it pauses, and the line offers **Read Remaining
  Rows**, **Keep Changes, Skip Remaining Rows** (the statement finishes
  and its changes stand; the rows still to come are not kept) or
  **Cancel and Undo**. Stop while rows are skipped pauses the skipping
  and cancels nothing. While a choice waits, nothing else runs in that
  SQL Editor. With Auto commit on, the commit waits until the statement
  has run to its end. Commit or Rollback pressed while the rows are still
  read waits on the line, with Cancel, and runs once when the statement
  has finished; before, it was sent to the busy session at once. While
  the rows of a statement that changes data are read, a new statement in
  that SQL Editor is refused instead of canceling and undoing it. **Close
  Result** on the line empties the grid and gives back the disk space its
  rows took.
- PostgreSQL: Export and Copy As of **All rows** read the rows TOra kept
  for the result instead of first reading them all into the grid, so the
  grid keeps only what it showed. The file is written as the rows are
  read and replaces a file of that name only when every row was read and
  checked; Cancel, a full disk or a row that cannot be read leaves the
  old file as it was. An Excel workbook of all rows is not written when a
  value would have to be cut or changed to fit a cell (a CSV file keeps
  every value). A copy to the clipboard stops at 256 MiB of text and
  leaves the clipboard as it was. A sorted or filtered grid and the Data
  tab are exported from the grid, as before.

### New

- **PL/SQL Debugger from the SQL Editor**: **Debug** (F11, on the toolbar
  after Execute and on the context menu) runs the PL/SQL block or `CALL`
  at the cursor in the debugger and halts on entry to each stored
  procedure, function or package routine it calls, before that routine's
  declarations run. Units without debug information are offered for
  compiling; binds are asked for as with F9; the block runs in the tab's
  schema; when no routine can be halted in, or the run ends without a
  stop, TOra says so. The Schema Browser's code list has Debug on its
  right-click menu too.
- Linux packages for Ubuntu 24.04 and 26.04, Debian 13, Debian sid (best
  effort: sid changes from day to day), Fedora 44 and 45. Each file names
  the system it is for and installs only there.
- Assistant chat window: when Claude Code asks you a question with
  choices, TOra shows the question and its choices, and sends back what
  you chose. Before, it showed only "AskUserQuestion" with Allow, and the
  agent was told you had not answered.

### Fixed: statements run that should not have been

- A PL/SQL block, or a routine, behind a blank line whose statement above
  it lacks its `;` now stays whole, and the text above it is not run:
  Execute says which line needs its `;`, and Run Script runs nothing.
  Before, the text above ran on into the block to its first `;`, and the
  statements inside the block were sent one by one: by Run Script, and by
  Execute where blank lines did not end statements, a `DELETE` or
  `COMMIT` inside an `IF` that was never true among them.
- MySQL and MariaDB: a routine or `BEGIN NOT ATOMIC` block written without
  `DELIMITER` ends at the `;` behind the `END` that closes its body, also
  when the body is an `IF`, `CASE`, `LOOP`, `WHILE` or `REPEAT`. Before, it
  took in the statements below it, and Execute or Run Script sent them
  with it. A routine whose end TOra cannot find is not run; written
  between `DELIMITER` lines it runs.
- MySQL and MariaDB: a `DELIMITER` line below a statement with no `;` is
  read as the client's command; the statement above it is not run, as
  above a block. Before, the routine below was cut at its own semicolons.
- Run Script on MySQL or MariaDB stops before anything runs when a
  statement with no written end stands above a routine, also when an
  `sql_mode` set by an expression changes how the rest of the script
  reads. It refuses a script that changes `sql_mode` by expressions too
  often, or too far above a large rest, to read ahead how the rest is
  cut; run it in parts.
- PostgreSQL, MySQL, MariaDB: a column or a column's label spelled `end`
  inside a routine's body (`select 1 as end`, `t.end`) no longer ends the
  body there, which left the statements below it in the body to be run
  alone: on PostgreSQL by Execute and by Run Script, on MySQL and MariaDB
  by Execute where a blank line followed.
- A blank line among the first words of a routine or unit (`create or
  replace`, a blank line, `procedure ...`), before `BEGIN ATOMIC` or
  inside the brackets of a PostgreSQL rule no longer leaves a statement
  of its body to be run alone by Execute.
- PostgreSQL: a bracket left open takes the text below it into its
  statement for Execute too, as it does for Run Script and in psql. No
  blank line below it is taken for an end, so nothing of a routine's body
  or a rule's actions can be run alone while something further down is
  half typed.
- PostgreSQL: a rule written `DO ALSO (statement; statement)` and a
  function or procedure whose body is `BEGIN ATOMIC ... END` are one
  statement, as in psql. They were cut at their first semicolon.
- MariaDB: `BEGIN NOT ATOMIC ... END` without a `DELIMITER` is one
  statement.
- Oracle, with "blank lines can end a statement": an `UPDATE` whose `SET`
  stands on its own line behind a blank line is no longer cut there as an
  SQL*Plus `SET` command.

### Fixed: other

- Connection dialog: choosing a saved PostgreSQL connection and then one
  of another kind no longer closes TOra.
- Linux: an Oracle Instant Client loads on Debian 13, sid and Ubuntu 24.04
  without a link made by hand. The client asks for `libaio.so.1`, which
  these systems now call `libaio.so.1t64`; TOra links the old name in its
  own folder. Unpacked into `~/oracle` or `/opt/oracle`, the client is
  found with nothing more to set up. Without libaio installed, TOra says
  which package to install.
- Debian and Ubuntu packages require Qt's SQLite driver, which the local
  index uses. Before, apt could leave it out, and the local index could
  not be opened.
- SQL Editor: a statement that returns rows, such as `INSERT ...
  RETURNING` on PostgreSQL, shows them in the Result tab. Before, the
  Messages tab came to the front and the rows were out of sight.
  *(long-standing)*
- Oracle: a bind written `:name<char[n],inout>` is passed in and read
  back. Before, the statement was refused with "invalid BindPar".
- Oracle: `SET DEFINE`, `DEFINE` and the other commands of the client run
  from Execute with Native highlighting or none; they were answered with
  "only comments or blank lines".
- With Native (Oracle) highlighting the statement at the cursor is the
  same as with the other highlighters. Of two statements on one line it
  took the first wherever the cursor stood.
- A long text whose statements are being found no longer holds up the
  editor: closing the window, or changing the text, gives the work up at
  once (closing could take half a minute on a text of a megabyte with
  blank lines throughout). A long MySQL or MariaDB routine with many
  blank lines is read once, not again at each of them.
- Excel workbooks: a row whose cells are all empty is a row of the sheet.
  Before, it was left out, so a sheet read back had fewer rows, and an
  empty last row was lost.
- Excel workbook export: a binary value longer than a cell can hold is
  named among the values changed to fit. Before, it was cut without a
  word.
- Preferences, Global Settings: the Theme list (Modern or System) can be
  changed. It was always greyed out.

## 4.0.0-alpha.12 (2026-12-17)

A release of fixes. No new tools or screens. The list names what someone
coming from alpha.11 would notice; each line stands for several
corrections of the same behavior.

### Changed

- A SQL Editor tab keeps its session after a statement that changes the
  session's state (`ALTER SESSION`, `SET`, `USE`, an anonymous PL/SQL
  block), and says so beside the lock button.
- Import: the rows that were loaded can be saved as a cleaned copy of the
  file, in the original's format and encoding. A load reads from its own
  copy of the file, taken and compared with what was checked before the
  table is touched: a file changed afterwards changes nothing of the load.
- Exit waits for work that is still running and, after five seconds, asks
  whether to wait or quit now.
- The Assistant's chat stays usable while Run Script runs and while a
  question of TOra's is open. Its export of a grid says when the grid does
  not hold the whole result, with the number of rows written.
- MySQL, MariaDB, PostgreSQL: each login has its own local index file. An
  index built by an earlier version is removed and offered again.
- Oracle: a JSON column shows its text through a client older than 21.
- Rollback Segments is off the menus until it works again.
- SQL Editor: the statement at the cursor (Execute, Step, Explain, Format,
  the statement numbers in the margin) is cut as Run Script cuts a script,
  for every database and by the tab's MySQL `sql_mode`. A PL/SQL block
  with blank lines inside runs whole; where no statement is, Execute sends
  nothing and says so; Step goes to the next statement on the same line
  too; Format keeps the statement's `;` or delimiter.

### Fixed: your data

- Import: a commit that fails, a Cancel, a row the table's trigger leaves
  out, a file changed after its check, and a load after TRUNCATE are each
  reported as what happened; no rows are sent twice, counted when they
  were not stored, or committed after Cancel. Files the import writes
  replace an older file only when they are whole.
- Data tab: the row changed or deleted is the row you chose, also for
  binary keys, after a key was changed, and for rows added or duplicated
  and deleted again before a Post. A Post or Commit that fails says so and
  leaves nothing half done. Duplicating an Oracle row keeps its LOBs as
  they are, NULL ones included. *(partly long-standing)*
- SQL Editor, auto commit: a commit that fails is the statement's result.
  With several statements selected, or Run Script, each statement is
  committed for what it is, a WITH that writes included. A commit that
  fails ends a run of selected statements; Run Script asks whether to
  stop, as it does after any statement that fails.
  *(long-standing)*
- PostgreSQL: DDL is part of the transaction, as the server has it. A
  `CREATE`, `ALTER`, `DROP` or `TRUNCATE` waits for Commit, Rollback
  undoes it, and it no longer commits the changes that waited before it.
  (Earlier 4.0 alphas committed before and after each DDL statement.)
  With "Autocommit changes" on it is committed at once. Commands the
  server runs only outside a transaction (`VACUUM`,
  `CREATE INDEX CONCURRENTLY`, `CREATE DATABASE` ...) are not sent while
  changes wait: TOra says to commit or roll back first, and the changes
  stay. In the import window TRUNCATE is taken back with a load that
  fails.
- PostgreSQL: Commit in a transaction that had failed said nothing though
  the server had rolled everything back; TOra now says that nothing was
  committed, for the Commit button and for a typed `COMMIT`.
- PostgreSQL: the statistics that Statistics Manager gathered with
  ANALYZE could be lost again when the tool's session went back to the
  pool; the tool commits what it ran.
- Assistant: `execute_statement` tells the agent when "Autocommit
  changes" committed its statement (it said "not committed").
- PostgreSQL: every statement runs in a transaction, as in psql with
  AUTOCOMMIT off, so a change can be rolled back whatever made it (a
  function called from a query, too); a query that changed nothing leaves
  no transaction open once its rows are read; a query stopped or ended by
  an error no longer costs the transaction's earlier changes; a session
  stays on the schema chosen for it across rollbacks. *(partly
  long-standing)*
- MySQL, MariaDB: `ROLLBACK TO SAVEPOINT`, temporary tables and comments
  inside a statement no longer mislead TOra about an open transaction.
- MySQL, MariaDB: where a text ends is read as the session's `sql_mode`
  has it (`NO_BACKSLASH_ESCAPES`, `ANSI_QUOTES`), in Run Script, for auto
  commit and by the assistant, which before could take two statements for
  one. *(long-standing)*
- When the session is lost while a commit is sent, TOra says that the
  outcome is not known. It said that nothing was committed.
- Sessions are not lent on after a failed rollback, and do not carry a
  schema or changed settings to their next user. *(long-standing)*

### Fixed: exports and files

- Export of all rows writes nothing when the rows could not all be read:
  after Stop, after an error part way, or when a LOB cannot be read. A
  workbook, a file of SQL or a DB Extraction that fails leaves the file it
  was to replace as it was. *(long-standing)*
- Export as SQL refuses a value it cannot write exactly, an Oracle CLOB
  that could not be read among them; MySQL `TIME` values keep their
  fraction of a second.
- Export as CSV and as an XML spreadsheet: text delimiters, headings and
  the encoding are written as chosen. *(long-standing)*
- A result whose number of rows is a multiple of the fetch size no longer
  leaves Export of all rows waiting at "Fetching All Data".
  *(long-standing)*
- PL/SQL Editor: closing a changed tab asks first (Save, Discard, Cancel);
  code opened from the database gets a tab of its own and no longer takes
  over a sheet saved to a file; a specification and body kept in one .pls
  file are saved or discarded together, for types as for packages; tabs
  that only share a file name are each asked about. *(long-standing)*
- SQL Editor: a file changed by another program is always asked about; a
  recent file opened over changed text does what was answered; line ends
  chosen in Preferences no longer damage a UTF-16 file. *(long-standing)*
- Memo editor: Save to file writes the whole of a CLOB with letters of
  more than one byte, and a save that fails leaves the old file.
  *(long-standing)*

### Fixed: stability

- Closing a connection while something still uses it, an Oracle LOB cell
  shown after its session was closed, stopping a PostgreSQL query and
  running the next statement at once: none of these can end the program
  any more. *(long-standing)*
- Search and replace: "Replace all" changes each match once and ends, a
  regular expression that matches nothing of a length (`^`) no longer
  hangs the editor, Replace changes the match that Find went to, Find Previous
  goes back a match at a time, and matches in text with letters of more
  than one byte are marked.
  *(long-standing)*

### Fixed: other

- Run Script: a PostgreSQL nested comment by itself is no statement; a
  comment after an Oracle `EXEC` is no part of the block, and a `q'[...]'`
  text in its arguments is read whole; MySQL reads
  `5--2` as arithmetic, not as a comment.
- Sorting a grid puts numbers in order by value, also beside text and
  beyond 64 bits, and keeps the selected row. *(long-standing)*
- Sessions menu of a connection: "Cancel" acts only on the statement it
  was chosen for. *(long-standing)*
- An error of a query is told once; on PostgreSQL an error that ends the
  rows part way is told at all. *(long-standing)*
- ER Schema draws again, and on macOS finds Graphviz installed with
  Homebrew or MacPorts; a PostgreSQL sequence shows its Info tab; MySQL's
  Access tab gives no error. *(long-standing)*
- Assistant: a query of its own stops reading at its row limit, is not
  sent when its read-only transaction could not be started, and
  `running_statement` answers for the moment it is asked.
- Windows: the local index of a connection with long database, service or
  schema names opens where its path would have passed the 260 characters
  Windows allows.
- Various smaller corrections in the import window, the local index, the
  Data tab and the export dialogs.

### Known issues

- SQL Editor: with **A blank line ends the statement at the cursor** on (the
  default), a statement with a blank line inside it is cut at that line, so
  an `UPDATE` or `DELETE` with a blank line before its `WHERE` is sent
  without the `WHERE`. To avoid it, select the whole statement before
  Execute, or switch the option off under **Edit > Preferences > Editor
  Settings**, **Syntax** tab. With it off, only `;` or `/` ends a
  statement. *(as in alpha.11)*
- PostgreSQL: the transaction of a query that only reads stays open until
  its last row has been read. A large result left partly read (a grid on
  its first rows) keeps the tables it read locked against `ALTER TABLE`,
  `DROP`, `TRUNCATE` and `VACUUM FULL` from other sessions, and a server
  with `idle_in_transaction_session_timeout` may close the session.
  Reading the result to its end, running the next statement in that tab
  or closing the tab ends it.
- `SET SQLBLANKLINES ON` in a script is passed over; it does not change
  how blank lines are read.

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
