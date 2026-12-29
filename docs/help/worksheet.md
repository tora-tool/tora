# SQL Editor

The SQL Editor is where you write and run SQL. It opens by itself when you
connect; open more with **Database > SQL Editor** or the **SQL Editor**
button on the toolbar. Each SQL Editor has its own text and works with the
connection it was opened for.

The editor fills the top of the tool; the result area is below it, at the
size you last gave it. **View > Results Pane** hides it and shows it again.

![The SQL Editor with a query and its rows](images/sql-editor.png)

## Running statements {#running}
<!-- index: run statement; execute; F9; Ctrl+Enter -->

| To | Keys (as in Toad) | Keys (TOra) |
|---|---|---|
| Run the statement under the cursor, or the selection | **F9** or **Ctrl+Enter** | **Ctrl+Enter** |
| Run the whole text as a script | **F5** or **F8** | **F8** |
| Show the execution plan | **Ctrl+E** or **F6** | **F6** |
| Describe the object under the cursor | **F4** | **F4** |
| Show the SQL ID of the statement | **Shift+F4** | **Shift+F4** |
| Run the statement under the cursor, then move to the next (step) | **Shift+F9** | **F9** |
| Run the last statement again | **Shift+F5** | **F5** |

The keys of Toad are the default; choose the others with **Keys** in the
[SQL Editor's preferences](#preferences). They apply to SQL Editors opened
after the change. The same actions are on the toolbar, in the **Editor**
menu and in the editor's right-click menu. **Stop execution** stops a
running statement.

### Where a statement ends {#statement}
<!-- index: statement, where it ends; blank lines; slash; SQLBLANKLINES -->

Running a statement runs the selection if there is one, exactly as
selected; otherwise the statement the cursor is in. Comments directly
above a statement belong to it; a comment behind a statement on the same
line belongs to that line. A trailing `;` or `/` is removed before the
statement is sent. The numbers in the margin show how far each statement
reaches before you run it.

A statement ends at a semicolon. On Oracle, PL/SQL (a block, or the
`CREATE` of a procedure, function, package, trigger or type) holds
semicolons of its own, so it ends at a line holding only `/`:

```
begin
  null;
end;
/
select 1 from dual;
```

Without the `/` line, the block and everything below it are sent
together. For a block the database reports an error and runs nothing; a
procedure, function, package, trigger or type is stored with compilation
errors.

**Blank lines.** By default (**Only ; and / end a statement**) a blank
line is part of the statement it stands in, as in psql and the mysql
client: end each statement with `;`, and PL/SQL with a line holding only
`/`. A forgotten `;` makes the statement run on into the next one; the
database refuses the joined text, and Messages names the lines that were
sent together and the blank line between them. A forgotten `;` above PL/SQL is
caught before anything runs: a block or a routine that begins behind a
blank line stays whole, and the text above it, with nothing written to
end it, is not run, neither at the cursor nor by **Execute all
statements**, which then runs nothing at all. The status line names the
line that needs its `;`. (SQL*Plus, too, leaves such text unrun.) On
MySQL and MariaDB a `DELIMITER` line below such text is treated the same
way.

On MySQL and MariaDB a routine written without `DELIMITER` ends at the
`;` behind the `END` that closes its body, whether the body is a `BEGIN`
block, an `IF`, a `CASE`, a loop or one plain statement. When TOra cannot
find that end, it does not run the routine, and says so: write the
routine between `DELIMITER` lines (`DELIMITER //`, the routine ended with
`//`, then `DELIMITER ;`).

With **Blank lines can end a statement** you can write statements one
after another with blank lines between them and no semicolons:

```
select * from departments

select * from employees
```

TOra ends a statement at a blank line only when the text before it is a
complete statement and the text after it begins a new one. A blank line
in the middle of a statement does not cut it:

```
update employees set salary = salary * 1.1

where department_id = 30
```

is one statement. When TOra cannot tell, it keeps the text together and
sends it as one statement, which the database then refuses with an error;
nothing is skipped silently. A text with a blank line after almost every
word is beyond what TOra can sort out. End the first statement with a
semicolon to say where it ends.

The choice is under **Edit > Preferences > Editor Settings**, Syntax tab,
**Where the statement at the cursor ends**.

On PostgreSQL, as in psql, nothing ends a statement inside brackets or
inside a routine body written `BEGIN ATOMIC ... END`: no semicolon and no
blank line. A bracket that is opened and not closed therefore takes the
text below it into the same statement, to the end of the text; the numbers
in the margin show it. Close the bracket and the statements below are
their own again.

On Oracle a line `SET SQLBLANKLINES ON` in the text does the same for the
statements from that line down, and `SET SQLBLANKLINES OFF` returns to
your preference.

**Execute all statements (Run Script)** does not use blank lines at all:
in a script only `;`, a `/` line or the delimiter ends a statement.
Statements kept apart by blank lines alone are sent together; Script
Output shows what was sent and what the database answered. End each with
a semicolon to have them run one by one. The numbers in the margin show
what running the statement at the cursor takes.

Right after a change to a long text TOra may still be finding its
statements; the status line says so, and the statement runs as soon as
they are found. Changing the text or moving the cursor meanwhile calls
the run off.

Two statements on one line are two statements: the one the cursor is in
runs, and a cursor in the space between them belongs to the first. **Step
through statements** runs the statement at the cursor and moves to the next
one, on the same line or further down.

On MySQL and MariaDB, where a statement ends can depend on the session's
`sql_mode` (a backslash before a closing quote). When TOra could not read
the mode and the text reads differently by it, nothing is run and the
status line says so; run `SET SESSION sql_mode = '...'` on a line of its
own first.

### Line numbers of each statement {#linenumbers}
<!-- index: line numbers; error line -->

A second margin numbers the lines of each statement from 1, in
alternating colors. Those are the line numbers Oracle gives in its error
messages, so "line 3" of an error is the line marked 3. Turn it off with
**Number the lines of each statement in the SQL Editor** under
**Preferences > Editor Settings**, Syntax tab.

## Run Script {#script}
<!-- index: Run Script; script; SQL*Plus commands; execute all -->

**Execute all statements** (F5 in Toad keys) runs the whole text as a
script, from the top, one statement after the other in the SQL Editor's own
session. Session settings (`ALTER SESSION`), package state and temporary
tables carry from one statement to the next, and changes wait for
**Commit** or **Rollback** as they do when you run statements one by one.
The text is split as SQL*Plus splits it:

- A semicolon ends a SQL statement. Blank lines do not.
- A PL/SQL block (`BEGIN`, `DECLARE`, `CREATE PROCEDURE`, `PACKAGE`,
  `FUNCTION`, `TRIGGER`, `TYPE`) ends at a line holding only `/`.
- Comments and quoted text, also `q'[...]'`, are respected.
- `EXEC procedure` runs as `BEGIN procedure; END;`.

SQL*Plus commands such as `SET`, `PROMPT`, `SPOOL`, `COLUMN`,
`WHENEVER`, `@file` and `CONNECT` are recognized and skipped, with the
message "Ignoring SQL*Plus command" in the log. The commands for
[substitution variables](#substitution) (`SET DEFINE`, `DEFINE`,
`UNDEFINE`, `ACCEPT`) are carried out.

What each statement gave is written to the **Script Output** tab, which
comes to the front when the script ends: the rows of a query as a table
of text, the count of a change ("3 rows inserted."), or the error with
the line of the statement. The first 500 rows of a query are written;
a line says so when there are more. Each statement also gets its line in
the **Messages** tab.

When the last statement of the script is a query, its rows are also in
the grid of the **Result** tab, all of them, as **Execute** shows them.

A progress window lets you cancel; on an error TOra asks whether to
stop. A script does not start while a query of the same SQL Editor is
still being executed; one that only has rows left to read gives way to
the script.

Unlike Toad's Script Output, a row is written on one line however wide
it is, and there is no grid for each query of the script, only for the
last.

## Substitution variables {#substitution}
<!-- index: substitution variables; &name; DEFINE; SET DEFINE; ACCEPT; ampersand -->

On an Oracle connection, a statement that holds `&name` asks for a value
before it is sent, as in SQL*Plus and Toad. One window lists every name of
the statement; what you type replaces the variable in the text as it is,
so a text value needs its quotes in the statement (`'&name'`) or in what
you type. **Cancel** runs nothing, and ends a script. **Turn Off
Substitution** is for an `&` that is part of the text, such as `&amp;` in
XML or HTML or a web address: the statement runs as it is written and the
tab asks no more, as after `SET DEFINE OFF`; `SET DEFINE ON` turns the
variables on again.

- `&name` asks each time the statement runs, and offers what you typed
  last. A name that stands several times in one statement is asked for
  once.
- `&&name` keeps its value for the SQL Editor tab; later statements use it
  without asking.
- A period ends a name and is taken away: `&owner..emp` becomes
  `SCOTT.emp`.
- Variables inside strings and quoted names are replaced too: `'AT&T'`
  asks for `T`. Nothing inside a comment is replaced.

These commands steer it. Each is a line of its own, run with the
statement key or as part of a script, and answers in the status bar and
the log:

| Command | Does |
|---|---|
| `DEFINE name = value` | Gives the variable a value; it is not asked for any more. |
| `DEFINE name`, `DEFINE` | Shows one value, or all of them. |
| `UNDEFINE name ...` | Takes values away. |
| `ACCEPT name PROMPT 'text'` | Asks with your text and keeps the answer. `DEFAULT value` and `HIDE` are read. |
| `SET DEFINE OFF`, `SET DEFINE ON` | Switches the variables off and on for the tab. |
| `SET DEFINE c` | Makes another character the mark instead of `&`. |

The values belong to the SQL Editor tab and are gone when it closes.
**Preferences > SQL Editor > Ask for the values of substitution
variables** switches the feature off for every tab; `&` is then sent as it
is written. MySQL, MariaDB and PostgreSQL have `&` as an operator: nothing
is asked there.

Different from SQL*Plus: variables in comments are left alone, a name
used several times in a statement is asked for once, and `SET ESCAPE`,
`SET CONCAT` and `SET VERIFY` are not read.

## The result area {#results}
<!-- index: result grid; Messages tab; Logging tab; Information tab; Statistics tab; Results Pane -->

| Tab | Shows |
|---|---|
| **Result** | The rows of the last query, in a grid. See [Using lists](lists.html). |
| **Flow** | In the Flow theme, compares a numeric column with the average of the rows on the chart. |
| **Columns** | The columns of an object you described, when descriptions don't open in their own window. |
| **Execution plan** | The plan of the last statement; see [Explain plan](explainplan.html). |
| **Information** | Oracle's figures for the last statement (from `V$SQLAREA`) and its long operations. |
| **Statistics** | Session statistics of each run, while **Gather session statistic of execution** is on. |
| **Messages** | Every statement run: its SQL, what it did or its error, time and duration. |
| **SQL Trace** | On Oracle, record the session of this editor or read a local trace file. |
| **Output** | `DBMS_OUTPUT` of PL/SQL; see [SQL Output](output.html). |

To use **Flow**, choose **Preferences > Global Settings > Theme > Flow**.
The SQL Editor toolbar shows the current shortcuts for **Run**, **Run script**
and **Explain**. After running a query, open **Flow** beside **Result**.
Choose a **Label** and a numeric **Value**. Use the arrows to page through
the rows already loaded in the grid. Opening the chart leaves the query and
the grid alone.

Choose **Focus** to see the [last plan](explainplan.html) beside the SQL.
Drag the divider to adjust the width. The result grid keeps its full width
below the editor. Choose **Focus** again to return to the full-width editor.

**Page average** covers up to six rows on the current page. Empty and
nonnumeric values are excluded. The signed percentage shows the difference
from the page average divided by its absolute value. A dash appears when
the value is missing or the average is zero. The chart rounds values for
display. For precise values or wider results, switch back to **Result**.

TOra fetches the first 50 rows of a query (**Initial rows to fetch in
query** under Preferences, Database Settings) and more as you scroll down.
**Read All Items** in the Edit menu, or **Read All** in the grid's menu,
fetches the rest. While a query runs, the toolbar shows the time it takes;
the status bar and the Messages tab show its duration afterwards.

On PostgreSQL TOra reads the whole result in the background as soon as the
query runs, so the statement ends on the server even while the grid shows
its first rows (see [Result rows](database.html#resultrows)). A line under
the rows says how that stands:

| The line says | Meaning |
|---|---|
| 50 rows shown; 41,800 received, still reading | Rows still come; scroll, or Read All, to see those received. |
| 1,250,000 rows; 50 shown | The whole result has come; the grid shows what you scrolled to. |
| Stopped: 41,800 rows received; not complete | You pressed Stop on a query that only reads: it was canceled. The rows received can still be scrolled to and read. (Stop on a statement that may have changed data works as **Cancel and Undo**.) |
| Stopped at 1,024 MiB of stored rows: ... | The result met **Disk space for one result**: a query that only reads is canceled there. The rows received can still be scrolled to and read; the line says how to read more. |
| Paused at 1,024 MiB of stored rows: ... | The statement may have changed data, so TOra does not cancel it without you. The line says why it thinks so and offers the choices below. While it waits, the statement's transaction stays open on the server. |
| Canceled and undone at your choice: ... | You chose **Cancel and Undo**: the statement was canceled and what it had changed is undone; changes made before it in the transaction are kept. |
| Skipping: 41,800 rows kept; 120,000 read and not kept | You chose **Keep Changes, Skip Remaining Rows**: the statement runs on to its end and the rows still to come are read and dropped. Stop pauses the skipping. |
| Skipping paused: ... | You pressed Stop while rows were skipped. Nothing was sent to the server: the statement still runs there, and its transaction stays open, until you choose. |
| 41,800 rows kept; 1,158,200 rows read and not kept ... | The statement ran to its end and its changes stand; the result holds only the rows kept. |
| Canceled at your choice, but the statement could not be undone ... | The undo did not go through (for example the session was lost, or another statement ran on it). What the statement changed may still wait in the transaction: roll back before you commit. |
| Failed after 41,800 rows: ... | The server or TOra could not go on; the error follows. |

A statement *may have changed data* when it is an `INSERT`, `UPDATE`,
`DELETE` or `MERGE` with `RETURNING`, a `WITH` holding one of those, a
query that calls a function which writes (the server says its transaction
holds a change), or any statement run after earlier changes in the same
transaction. When TOra cannot ask the server, it assumes the statement
may have written. What takes effect only at the commit is not seen this
way: a query that calls `pg_notify` counts as one that only reads. It is
canceled at a limit like any query, and when it completes with nothing
else waiting in its transaction, TOra commits that transaction, so the
notification goes out.

A statement that may have changed data and meets a limit pauses with:

- **Read Remaining Rows**: reads on past **Disk space for one result**, up
  to **Disk space for all results** (offered only at the limit for one
  result).
- **Keep Changes, Skip Remaining Rows**: lets the statement run to its
  end, so what it changed stands (uncommitted, as any change); the rows
  still to come are read and not kept, so the result stays incomplete.
  Stop pauses the skipping without canceling anything; the line then
  offers **Continue Skipping** and **Cancel and Undo**. Read Remaining
  Rows is not offered again once rows were dropped: they cannot come back.
- **Cancel and Undo**: cancels the statement and undoes what it changed;
  changes made before it in the transaction are kept. TOra says "undone"
  only when the server confirmed the undo; otherwise the line says it
  could not be undone.

Stop, and closing the SQL Editor, end the reading of a statement that may
have changed data the same way. Closing first undoes the statement, then
asks about any earlier changes in the transaction, and says so in that
question if the undo did not go through. While rows are being skipped the
SQL Editor does not close: wait for the end, or press Stop and choose.

While the line waits for a choice, while rows are skipped, and while the
rows of a statement that changes data are read, nothing else runs in that
SQL Editor: Execute says why in the status line. A query that only reads
gives way: the next statement stops it. **Stop All Queries**
leaves a waiting choice alone and pauses a skip. The assistant's tools that
use the SQL Editor's session are refused meanwhile.

With **Auto commit** on, the commit of such a statement runs when the
statement has run to its end: all rows read, or the rest skipped. If it does
not get there, the commit does not run, and the status line says so.

**Commit** or **Rollback** pressed while the rows of the last statement are
still being read waits for the statement's end: the line under the rows
says so, with **Cancel** beside it. It then runs once. A Rollback that waits
goes before Auto commit. If the statement does not complete (you stop it,
or it fails), what waited is not run, and the Messages tab says so: choose
again. Pressed while a choice waits on the line, Commit or Rollback asks
which choice comes first. After **Cancel and Undo** the Commit or Rollback
runs only if the undo was confirmed.

A result that is not complete is not exported as "all rows".

A query, or a statement that returns rows such as `INSERT ... RETURNING`,
brings the Result tab to the front. A statement that returns no
rows brings the **Messages** tab to the front, which says what it did in
the words of SQL*Plus, such as "1320 rows deleted.", "1 row updated." or
"PL/SQL procedure successfully completed." A PL/SQL block run with output
on keeps the **Output** tab in front instead.

### The log {#log}
<!-- index: history of statements; log -->

The **Messages** tab (called Logging in earlier versions of TOra) is the
history of what you ran. Click an entry to select that statement in the
editor, or to insert it if it is no longer there. **Previous log entry** and **Next log entry** step through it;
**Clear execution log** empties it.

A password in a statement is not kept: the entry shows `********` in its
place, without quotes, and that is what a click, a copy or a drag gives.
No database takes it for a value, so the statement has to be completed
before it runs again; **Execute directly when selecting in log** does not
send such an entry.

On MySQL and MariaDB a statement can work and still be answered with
warnings, for example a value cut to fit its column in a session without
strict mode. The entry and the status bar then say how many, as in
`1 row inserted. 2 warnings: SHOW WARNINGS lists them.` TOra does not read
the warnings itself, because any statement sent in between would change what
`ROW_COUNT()` gives you next: run `SHOW WARNINGS` as your next statement to
read them.

On Oracle a trigger, a procedure, a package or a `FORCE` view that is
created with compilation errors is answered with a notice, not an error.
The entry and the status bar give it, as in
`Statement executed. 1 warning: ORA-24344: success with compilation error`,
and the object is there but invalid: open it in the PL/SQL Editor to see
its errors on their lines.

On MySQL and MariaDB an error can take more than its statement with it. The
victim of a deadlock loses its whole transaction, and a statement that
defines an object commits before it runs, also when it then fails. When the
server had a transaction open for the tab before the error and has none
after it, the message says so, and the tab no longer shows work waiting for
a commit.

The **Log** tab, the last of the group, shows the program's own log: which
Oracle client was loaded, how the schema lists were read, and the PL/SQL
debugger's lines when **Log the PL/SQL debugger** is checked there. The
**Logging** panel (**View | Logging**) shows the same.

## SQL Trace on Oracle {#sqltrace}

Choose **Session > SQL Trace** in an idle SQL Editor. Review **Wait events**
and **Row source statistics**. Choose **Start trace**, run the statements
you want to measure, then choose **Stop trace**. Starting leaves the editor
text alone. SQL text may contain private values. **Bind values** also
records actual parameters on the server and requires confirmation each time.

The trace follows one session, including TOra's own calls. If TOra cannot
check its trace state in `V$SESSION`, it uses a fresh session for the tab.
If the tab already has a session to keep, open another SQL Editor instead.
An existing trace is left alone.

**Stop trace** is on the page while you are looking at it and on the
worksheet toolbar otherwise. It waits for the current operation, including
fetching rows. Finish or close a paused result first. Stopping a trace
leaves your transaction and any manual session lock in place.

TOra looks for this capture in the server trace file. If the file cannot be
read or the capture cannot be verified, use **Copy details** to request the
file from the administrator. **Open local trace** reads the whole file.
It can include earlier activity. Treat it as sensitive.

Select a statement to inspect its SQL, calls, recorded row counts, times
and waits. A statement is listed once, with its executions and parses added
up, however often it ran. The same SQL ID appears more than once when it
ran with different plans, or both directly and from within PL/SQL; the
tooltip of the SQL ID gives the plan's hash value. The summary compares
elapsed time for top-level calls. Idle and unclassified waits, and LOB
calls and waits that belong to no statement, are listed as excluded from it.
A statement Oracle could not parse shows its ORA- number and has no times.
A partial report flags skipped lines or a detected cutoff and omits the
ranking. A file ending cleanly between records can still be incomplete.
A missing plan or time means the trace did not supply it. Of SQL text
longer than 4,000 bytes Oracle returns only parts: the report marks each
gap with …, and a local trace file has the whole text.

## Debugging a block {#debug}
<!-- index: Debug, SQL Editor; F11, SQL Editor -->

With the [PL/SQL Debugger](debugger.html) switched on (Preferences, Global
settings), **Debug** (F11, on the toolbar after **Execute** and on the
context menu) runs the PL/SQL block or `CALL` at the cursor, or the
selection, in the debugger and halts in the stored code it calls. It is
offered on Oracle connections only and is grey on other statements. How it
works and what it does before the run: [A block from the SQL
Editor](debugger.html#block).

## Errors {#errors}
<!-- index: errors; ORA- errors; Ask the assistant -->

An error shows in the **Messages** tab, which comes to the front, and in
the status bar; no window opens for it. TOra moves the cursor to the place
of the error in the statement, unless you turned off **Move cursor to
error**.

**Ask the assistant about the last error** in the Editor menu puts the
statement and the error into the [AI Assistant](window.html#assistant)'s
chat, ready to send.

## Describing objects {#describe}
<!-- index: describe; DESC; F4 -->

**F4** describes the table, view or other object under the cursor: its
columns and their types, in a window of its own (or in the Columns tab, if
you turn off **Display column descriptions in own toplevel window**). A
statement starting with `DESC` or `DESCRIBE` does the same.

## Completion {#completion}
<!-- index: completion; code completion; Ctrl+Space; local index -->

- **Ctrl+Space** completes the name you are typing: tables, views, columns
  (also of a table alias), and, failing those, words of the text.
- Typing `.` after a table or alias lists its columns after a moment.
- Typing `(` after a procedure or function shows its parameters.
- In a join, completion offers the join condition, from the foreign keys.

Completion uses what TOra knows of the schema, and the
[local index](gettingstarted.html#localindex) when there is one. Turn it
off with **Code completion** under Preferences, Editor Settings.

## Transactions {#transactions}
<!-- index: commit; rollback; transactions; uncommitted changes; autocommit -->

Changes you make with INSERT, UPDATE or DELETE, one by one or in a script,
are not committed until you
press **Commit** (or roll them back with **Rollback**). The buttons are
lit while the SQL Editor's session has changes, and the status bar shows
**Uncommitted changes**. Closing a SQL Editor with changes asks whether to
commit or roll them back.

To commit after every statement instead, turn on **Autocommit changes**
under Preferences, Database Settings.

**Lock connection to this worksheet** keeps the SQL Editor on one database
session even without pending changes, so session settings (such as
`ALTER SESSION`) and package state last from one statement to the next.

## Saved statements {#saved}
<!-- index: saved SQL -->

**Save last SQL** keeps the last statement you ran. **Insert current saved
SQL** puts a kept statement into the editor and **Run current saved SQL**
runs one; both list the kept statements by their first words. To remove
one, choose it in the list with **Delete**.

## Formatting {#formatting}
<!-- index: format SQL; indent -->

**Indent** in the editor's right-click menu (**Ctrl+Alt+\\**) lays out the
statement under the cursor anew: line width, indentation, style and the
case of keywords and names as set under Preferences, Editor Settings,
Layout tab.

## Preferences {#preferences}
<!-- index: SQL Editor preferences; keys, Toad -->

Under **Preferences > SQL Editor**:

![Preferences, SQL Editor](images/preferences-sql_editor.png)

| Setting | At first | Does |
|---|---|---|
| **Keys** | As in Toad | The key scheme; see [Running statements](#running). |
| **Auto save** | off | Saves the editor's file automatically. |
| **Ask about saving changes** | on | Asks before closing an editor with unsaved text. |
| **Add log entries at end** | on | New log entries go at the end, not the top. |
| **Multiple lines in log** | on | Shows statements in the log on several lines. |
| **Enable statistics** | off | Gathers session statistics for each run. |
| **Display number column** | on | Numbers the rows of the result grid. |
| **Move cursor to error** | on | Moves to the place of an error. |
| **Save previous results** | off | Keeps the result grids of earlier statements. |
| **Execute directly when selecting in log** | off | Runs a statement when you click it in the log. |
| **Display column descriptions in own toplevel window** | on | Where F4 shows a description. |
| **Ask for the values of substitution variables (&name)** | on | Oracle: see [Substitution variables](#substitution). |
| **Default file** | none | A file to open in new SQL Editors. |

## Checking syntax {#checksyntax}
<!-- index: check syntax; Ctrl+F9 -->

**Check syntax of buffer** (Ctrl+F9) asks an Oracle database to read the
statement at the cursor without running it. The status bar shows the
error and the cursor goes to it, or says that none was found. Only queries
and `INSERT`, `UPDATE`, `DELETE` and `MERGE` statements are checked; other
statements cannot be read by the server without being run.
