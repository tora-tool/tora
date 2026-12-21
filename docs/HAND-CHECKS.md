# Hand checks

What the automated suites cannot show: that a person finds a control, reads
it and gets what they expect. Each item here has a smoke test behind its
logic; what is left is the eye and the hand. Run the list on the installed
build, in the look the release ships (the checks name menu entries and
actions, which are the same in every look).

## How to run it with the assistant

The checks are written so that TOra's assistant can lead them:

- Before each item, the assistant opens the place in TOra itself (a tool, a
  tab, a Preferences page) and names the exact control to use.
- The person does what the item says and says what they saw. The assistant
  compares it with **Expect** and records PASS, FAIL (with what was seen
  instead) or SKIPPED (with why).
- Use a test schema of your own and its tables (for example HR on Oracle
  Database Free). Nothing here needs an application schema.
- Never commit, drop or grant for an item unless the item says so.
- Results go to a file per round, one line per item, with the build
  (`Help > About`) at the top.

Items marked *(Windows)* or *(macOS)* are for those systems only.

## 1. SQL Editor

1.1 **Where a statement ends.** Preferences, Editor Settings, the page with
the statement options: two choices, **Only ; and / end a statement**
(default) and **Blank lines can end a statement**, with a link to the
help. Expect: the link opens the help section; with the default, two
statements separated only by a blank line run as one when the cursor is in
either.

1.2 **Execute marks what it runs.** Three statements in a tab, the cursor
in the middle one, Execute (F9). Expect: exactly that statement is
selected and run.

1.3 **A missing slash.** A PL/SQL block without its closing `/`, then a
query, Execute on the block. Expect: the error's first line, in the status
line and in Messages, says the block needs a `/` on a line of its own.

1.4 **The tab keeps its session.** Run `alter session set
nls_date_format = 'YYYY'`. Expect: the label "This tab keeps its session"
beside the lock button, and a later `select to_char(sysdate) from dual` in the same
tab shows the year only. (Not `select sysdate`: the grid writes a date
in its own format whatever the session's.)

1.5 **Run Script.** A script of three queries, Run Script (F5). Expect: the
Script Output tab in front, each query's rows as text, the last query's
rows also in the Result grid.

1.6 **The chat while a script runs.** With the assistant panel open, run a
script whose first statement waits (Oracle: `begin dbms_session.sleep(20);
end;` then `/`). Expect: you can type in the chat while the script's window
shows; the editor does not take keys.

1.7 **Substitution.** `select '&name' from dual`, Execute. Expect: a
question for `name`, not covered by any other window; **Turn Off
Substitution** runs the text as written and says so in Messages.

1.8 **Paused result** (PostgreSQL). Preferences, **Disk space for one
result** at its smallest; then an `INSERT ... SELECT ... RETURNING *` of
many rows. Expect: the status line says "INSERT paused · Awaiting your
choice"; under the grid the message on its own line, and **Read Remaining
Rows**, **Keep Changes, Skip Remaining Rows**, **Cancel and Undo** below
it, none cut off, also with the window narrow. Each choice once: Messages
ends with the rows inserted, or "Changes undone", or the result
incomplete. Roll back at the end and set the limit back.

1.9 **Cell viewers.** Double-click a JSON value (a VARCHAR2 holding JSON,
or a JSON column on 21c and later). Expect: laid out and folded, with a
switch back to plain text. An XMLTYPE value shows as XML text.

1.10 **Copy from a long text.** In the Schema Browser, the Body of a large
package, select a word and press Ctrl+C. Expect: no pause; pasted into
another program it keeps its colors where that program takes them.

## 2. PL/SQL Debugger

2.1 **Debug from the SQL Editor.** A block that calls a stored procedure
compiled with debug information, a breakpoint in the procedure, Debug
(F11) in the SQL Editor. Expect: the run halts at the breakpoint; Resume
ends it; the stack and variables are cleared at the end.

2.2 **Pause and Test Debugging.** In the debugger window: Pause (Shift+F11)
during a long run halts it; **Test Debugging** shows which engine works for
the connection and why, in words a DBA can act on.

2.3 **The debugger's log.** View, Logging; tick **Log the PL/SQL
debugger**, run a debug session. Expect: its lines appear, with times.

2.4 **Output on JDWP.** With the JDWP engine, a procedure that writes with
`dbms_output`. Expect: at the first halt the Output tab says the text comes
when the run ends; it does.

2.5 *(macOS)* **Firewall prompt.** The first JDWP run of a newly installed
TOra. Expect: macOS asks to allow incoming connections for TOra; after
Allow the run works. If Deny: Test Debugging names the setting to change.

2.6 *(Windows)* **The installer's debugger page.** The all-users installer.
Expect: a page about the PL/SQL debugger's firewall rule between the
folder page and the summary, its box ticked; unticked, no rule is made.

## 3. PL/SQL Editor

3.1 **Compile with errors.** Load a procedure, break a line, Compile.
Expect: each error listed with its line, a click goes to the line; fixed
and compiled again, the list empties.

3.2 **Save a pair.** A package's specification and body to one `.pls`
file, then reopened. Expect: both parts back, each in its tab.

## 4. Import Table Data

4.1 **A plain import.** A small CSV or workbook into a scratch table.
Expect: the mapping by heading, the check's line colored by outcome, rows
loaded; Commit and Rollback each ask before acting.

4.2 **The cleaned copy.** After a load with rows left out: **Save Cleaned
Copy...** Expect: a file next to the original with `_cleaned` in its name,
the original untouched; replacing an existing copy asks first.

4.3 **Assisted import.** Ask the assistant to prepare a messy workbook.
Expect: its proposals in **Pending Changes**, nothing applied until you
approve; Decline and Take Back do what they say.

## 5. MySQL, MariaDB and PostgreSQL screens

For each database, as a login that may read the server's views:

5.1 **Session Manager.** The sessions listed; the filter narrows the list;
ending a session of your own (a second TOra tab) works and says so.

5.2 **Server Tuning.** Settings listed; **Apply to session** changes a
harmless setting in your SQL Editor tabs only.

5.3 **Statistics Manager.** ANALYZE (and on PostgreSQL VACUUM) of a table
of your own; a table you do not own is named as skipped.

5.4 **Security Manager.** Users or roles listed with their privileges; a
new test role made, granted a privilege, then dropped.

## 6. The look

6.1 **Connections panel.** The filter narrows by host, port, database,
user or schema; no match offers **Clear Filter**; with no connections,
**New Connection...**.

6.2 **Reset Layout.** View, Reset Layout, each layout. Expect: toolbars
and panels as the layout has them.

6.3 **Light and dark.** Switch the system between light and dark. Expect:
TOra follows; every text readable, the editor's colors included.

6.4 **A narrow window.** Make the window narrow. Expect: toolbar buttons
that do not fit are in the row's overflow menu, none lost; the SQL
Editor's Commit and Rollback among them.

6.5 **Query model.** With Graphviz installed, a query joining three
tables. Expect: the query model opens with the joins drawn; closed by
hand, it stays closed for that tab.
