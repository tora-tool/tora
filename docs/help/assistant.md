# AI Assistant

The **Assistant** panel (**View > Assistant**) runs an AI agent, such as
Claude Code, beside your work. The agent can read your schema, write SQL
into your editor, run queries and compile code through tools TOra gives it,
within limits you set for each connection.

TOra has no API key and asks for none: the agent runs on your computer
under your own login to it, and what its queries return goes to the
service the agent uses.

![The Assistant panel before the agent starts](images/assistant-dock.png)

Before the agent starts the panel shows one line and its buttons; **What is
this?** in that line shows what is said above, in the panel.

## Starting {#starting}
<!-- index: Claude Code; agents; assistant, starting -->

1. Choose the agent in the list at the top of the panel. **Claude Code**
   is the one TOra is tested with; Codex, GitHub Copilot CLI, Gemini CLI,
   Antigravity CLI and Grok are offered too, and **Another agent** runs a
   command you set up. Agents not found on your computer are marked
   "(not installed)".
2. Press **Start**. With Claude Code you can also **Continue the last
   chat**.

The agent runs in a terminal inside the panel, or in a chat window: switch
between them in the **⋯** menu. Where TOra has no terminal of its own, it
opens the agent in a terminal window of your desktop. **+** starts a new chat; the reload button
restarts the agent and continues the chat.

In the terminal, Ctrl+Shift+C copies the selected text and Ctrl+Shift+V
pastes; both are also in its right-click menu. Shift+Page Up and
Shift+Page Down go back through what has scrolled away. On Windows the
terminal in the panel needs Windows 10 version 1809 or later; before that
TOra opens Windows Terminal. When the panel or TOra closes, the agent that
ran in the terminal is ended with it.

In the chat window the agent asks before it uses a tool that needs your
yes: **Allow** or **Don't allow**. When it asks you a question with
choices, TOra shows the question with its choices and a field for an answer
in your own words; **Answer** sends what you chose, **Don't Answer** tells
the agent you did not answer.

## Connection types {#types}
<!-- index: DEV; TEST; PROD; connection type -->

The badge at the top shows the type of the current connection; click it to
change it. You can also choose it in the New Connection dialog, under
**This database is**. TOra keeps the type for each user and database.

| Type | What TOra asks you |
|---|---|
| **DEV** (development) | Before something that could lose data or code for good. For the rest the agent's own settings decide what it asks. |
| **TEST** | The same, and once for each object the agent compiles. |
| **PROD** (production) | Every statement, script, compile and action, before it runs. |
| **NOT SET** (you have not chosen) | The same as **PROD**. |

The first time you start the agent on a connection without a type, TOra
asks you what kind of database it is, in a strip under the panel's header.
Nothing waits for the answer: the agent starts, held to production's rules,
and the rest of TOra works as before. **Not Now** leaves it not set and
takes the question away; the badge sets the type at any time.

If you stop the agent, or its turn, while TOra asks you something for it,
the question goes away and nothing is run.

### What could be lost for good {#loss}
<!-- index: DROP, by the assistant; TRUNCATE, by the assistant; undo, assistant -->

On **DEV** and **TEST**, TOra asks before the agent runs something that
could lose data or code for good. TOra reads the statement, not what it
sets off: a procedure it calls, or a trigger on the table, can still delete
or commit data, and TOra cannot see that beforehand.

It asks about:

- `DROP`, `TRUNCATE`, and an `ALTER` that removes or can cut data, such as
  dropping a column or a partition. On PostgreSQL only when auto commit is
  on or the command runs outside a transaction: otherwise it waits for your
  Commit, and Rollback undoes it.
- A change of rows (`UPDATE`, `DELETE`, `MERGE`, `REPLACE`) that cannot be
  rolled back: auto commit is on, the session's own autocommit was switched
  on (MySQL, MariaDB), or the table has no transactions, as MyISAM tables
  have none.
- A PL/SQL block or a prepared statement that contains one of these, or
  that puts a statement together while it runs, which TOra cannot read
  beforehand. On Oracle also the text of a job (`DBMS_SCHEDULER`,
  `DBMS_JOB`): it runs later, in a session of its own, and is committed
  there.
- `FLASHBACK TABLE` to an earlier time on Oracle, and `RESET` of the binary
  logs or of a replica on MySQL and MariaDB.
- On PostgreSQL, `COPY` to a file of the server or through a program
  there: no rollback reaches either.
- Code that replaces a source TOra has no copy of.
- Ending a session.

A statement that would commit for you is not run at all, also where a
block runs it as dynamic SQL that is written out: `COMMIT`, `ROLLBACK`,
switching autocommit on, and on Oracle, MySQL and MariaDB a definition
(DDL) while the tab has uncommitted work.

A script is one question, with the statements that could lose something
listed by number. New objects, new rows, ordinary procedure calls and
compiles whose old source was saved are not asked about.

## What the agent can do {#tools}
<!-- index: assistant tools; MCP -->

TOra gives the agent these tools over MCP (Model Context Protocol), the
way agents reach outside tools, so any agent that supports MCP can use
them. They are there while an Assistant session runs in TOra: the agent
started from the Assistant panel is given them; a new session gives them
anew.

- **Read**: the connection and your editors, the schema's objects, tables
  and columns, code, dependencies, statistics, plans, the busiest
  statements, sessions and locks, the grid on screen, and screenshots of
  TOra.
- **Query**: run queries, one at a time, in a read-only transaction. On
  Oracle a function called by the query cannot commit or run DDL in a
  transaction of its own either, unless its code first switches that back
  on (`ALTER SESSION ENABLE COMMIT IN PROCEDURE`). On PostgreSQL, functions
  that end other sessions or act on the server (`pg_terminate_backend`,
  `pg_reload_conf` and their like) are not run when the query calls them. A
  function can still do what no transaction holds back: take a number from
  a sequence, write a file, send something over the network.
  The estimated plan of a statement is read under the same guard, since a
  server may run a function of the statement while it plans. MySQL and
  MariaDB give no plan of a statement that changes rows there: the agent
  is told to ask for the plan of a SELECT with the same conditions.
- **Write**: put text into an editor or a new tab, save an editor to a
  file, export a grid. The files go into the agent's working folder, never
  through a link that leads out of it, and never under a name that begins
  with a dot or into `CLAUDE.md`, `AGENTS.md` and their like: an agent
  takes settings, instructions and commands from such files when it starts.
  Before a file that is there already is replaced, TOra asks you; a file
  the agent wrote itself in this chat, unchanged since, it may write again.
  This holds for TOra's tools; what the agent writes with tools of its own
  is asked about by the agent.
- **Change**: run a statement or a script, compile an object, and use
  TOra's menus and dialogs (except commit, rollback, drop, kill and
  disconnect).
- **While you type**: nothing of the agent's that writes, changes or
  shows something starts while you are pressing keys in TOra. It waits
  until a second after your last key, and gives up after twenty seconds
  of typing, telling the agent so. What you type into the Assistant panel
  itself holds nothing up. While a cell of a Data tab is open, in the grid
  or in the single record view, it changes no row, triggers no action,
  sets no control and opens no tab: it is told that the row is being
  edited, and nothing moves under your hands.
- **Your text in the SQL Editor** is not ended for you. The agent's
  statement goes below your text when that text ends with a written end
  (`;` or `/`), or when you ran its last statement as it stands; only
  then does TOra write the missing end. Where the tab ends in a statement
  you have not finished, the agent's text goes into a new tab, and a
  statement it runs is not written into your tab: the line at the foot of
  the panel says what ran. With your cursor in the editor, a block added
  below leaves your cursor and selection alone, and the agent cannot
  replace your text or insert at your cursor.
- **The window**: choose the page of the column at the left, light or
  dark, a row of the connections tree and what its menu offers, and read
  the Query Model and the Files panel as text (the files only inside the
  project folder). It cannot hide the Assistant's own column.
- **The PL/SQL Debugger**: read what it shows (where the code is, the
  stack, the variables, the breakpoints, the output), set and take away
  breakpoints, and, by the type of the connection, run and step code:

  | Type | Running and stepping code in the debugger |
  |---|---|
  | **DEV** | The agent may. |
  | **TEST** | TOra asks you for each run it starts. |
  | **PROD** | Yours alone. |

  Commit and Rollback of what a debugged run changed are always yours.

The agent does not commit or roll back: TOra refuses `COMMIT` and
`ROLLBACK` from it, also inside PL/SQL blocks, and its changes wait for
you to commit them.

> **DDL commits.** The agent's statements run in the session of your SQL
> Editor. A DDL statement it runs (`CREATE`, `ALTER`, `DROP`, `TRUNCATE`)
> commits in Oracle, MySQL and MariaDB by its nature, and with it **your
> own uncommitted changes** in that session. TOra tells the agent when
> that happens. Commit or roll back your work before asking the agent for
> DDL.
>
> On PostgreSQL DDL is part of the transaction: it waits for your Commit
> and your Rollback undoes it, and until then it may hold locks that make
> others wait. The few commands PostgreSQL runs only outside a transaction
> (`VACUUM`, `CREATE INDEX CONCURRENTLY`, `CREATE DATABASE` and their
> like) take effect at once; TOra does not send one while changes wait in
> the session, and says so.
>
> With **Autocommit changes** on, TOra commits after the agent's
> statement as after yours, and tells the agent that it did.

**While a statement of yours runs.** The agent's reading tools use a
session of their own, so you can go on asking it things while your
statement runs in the SQL Editor. It can look at what your statement is
doing: whether it works or waits, on what, who blocks it, and on Oracle
its long operations and plan (from `V$SESSION`, `V$SESSION_LONGOPS` and
`V$SQL_PLAN`, which need no extra license; Oracle's SQL monitor, which
needs the Tuning Pack, is not read). It leaves the statement alone: it
cannot stop it, and what it would run in your session (a statement, a
script) is refused until yours is done.

Because that session is its own, the agent does not see rows you have
changed and not committed. Its queries show them as they were, and it is
told so whenever your tab holds uncommitted work.

What the database only warns about, the agent is told with the result: the
number of warnings a statement or a script's statement gave, as the SQL
Editor says it, and their texts for a query of its own, a row it changed in
the Data tab and a load of the import window. So a value MySQL or MariaDB
stored changed is not reported to you as the value that was given.

Before compiling an object, TOra saves its source, and **Undo last
compile** in the **⋯** menu puts it back. When TOra cannot save it, it says
why and asks you before it compiles; on a **PROD** or **NOT SET** connection
it does not compile.

A trigger that was disabled is disabled again after the assistant compiled
it: Oracle enables a trigger it replaces. **Undo last compile** puts a
trigger back enabled or disabled as it was, and when the source it puts
back does not compile, it says so.

**Undo last compile** reads what the database holds before it asks. When
somebody has compiled or dropped the unit after the assistant's compile,
the question says so, and No is the default: putting the old source back
would replace that newer version too.

Oracle drops the INSTEAD OF triggers of a view that is replaced. TOra
saves their source with the view's and creates them again after the
compile, and after **Undo last compile**; a trigger that does not fit the
new view is still there, and the assistant is told that it does not
compile. When a trigger's source cannot be saved, the compile is treated
like any other without a copy.

## Sending things to the assistant {#send}
<!-- index: send to the assistant -->

- In an editor: **Send the selection to the assistant** (right-click).
- In a grid: **Send to the assistant**.
- In the SQL Editor: **Ask the assistant about the last error**.
- In the PL/SQL Editor: **Ask the assistant to fix this** on an error.

The text goes into the chat for you to add to and send; nothing is sent by
itself.

## What the assistant did {#log}
<!-- index: activity log; assistant log -->

**What the assistant did** in the **⋯** menu lists every tool the agent
used in this run of TOra, with its result; **Only what did something**
hides the reading. TOra also writes a file for each day, in
`~/.local/share/TOra/TOra3/assistant-history`; the chats are kept there
too.

## Settings {#settings}

Under **Preferences > Global Settings**: **Assistant: allow web lookups**
and **Assistant: allow shell commands** (both off at first), and the font
of the chat. The **⋯** menu also sets the agent's working **Folder**, the
panel's position and a dark terminal.

The agent can open Preferences and show you a page. Before it changes a
setting there, TOra asks you, naming the setting and its new value, on
every type of connection. The two settings above it cannot change at all.
