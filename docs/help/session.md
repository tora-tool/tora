# Sessions

**Database > Monitor > Sessions** lists the sessions of the database: who
is connected, from where, running what, and waiting for what. It works with
Oracle, MySQL, MariaDB and PostgreSQL. With Oracle you need to read `V$`
views such as `V$SESSION`; see [What privileges TOra needs](whatprivileges.html).
For the others see [MySQL, MariaDB and PostgreSQL](#others).

## The session list {#list}
<!-- index: sessions; V$SESSION; active sessions -->

Each row is a session: SID, serial number, user and schema, status, the
machine and program it comes from, module and action, what it waits for,
how long since its last call, its current statement and that statement's
SQL ID. The total above the list counts all, active and system sessions.

**Sessions to show** chooses which: **Only active users** (at first; no
background and no inactive sessions), **All**, **No background**, **No
system** (not SYS or SYSTEM), or the sessions of one schema. A second
login of your own that is doing nothing is idle: choose **All** to see it.
The first toolbar button (F5) reads the list again, and the **Refresh**
list repeats that, with the tabs below, every few seconds. The **Filter**
box keeps only the rows that hold its text in any column; `*` and `?` are
wildcards.

## Disconnecting a session (Oracle) {#disconnect}
<!-- index: kill session; disconnect session; ALTER SYSTEM KILL SESSION -->

Select one or more sessions and press **Disconnect selected session**
(labeled **Kill** when the toolbar shows labels). A window shows the
statements that will run, one per session, and lets you choose:

| Choice | Statement |
|---|---|
| **Kill immediate** | `ALTER SYSTEM KILL SESSION 'sid,serial#' IMMEDIATE` |
| **Kill normal** | `ALTER SYSTEM KILL SESSION 'sid,serial#'` |
| **Disconnect** | `ALTER SYSTEM DISCONNECT SESSION 'sid,serial#' IMMEDIATE` |

You can change the statements before running them. **Disconnect** runs
them; **Copy** puts them on the clipboard instead. What the sessions have
not committed is rolled back. You need the `ALTER SYSTEM` privilege, or a
procedure of your site that ends sessions, named under **Preferences >
Sessions**.

## The selected session {#details}
<!-- index: current statement; open cursors; locks; long operations -->

The tabs below show the session chosen in the list:

| Tab | Shows |
|---|---|
| **Current Statement**, **Previous Statement** | The statement, its plan and figures; see [SGA Statement](sgastatement.html). |
| **Transaction** | Its open transaction. |
| **Long ops** | Its long-running operations and their progress. |
| **Statistics** | Its session statistics. |
| **Wait events** | What it has waited for, and how long. |
| **Connect Info** | How it is connected. |
| **Pending Locks**, **Locked Objects** | Locks it waits for, and objects it has locked. |
| **Accessing** | The objects it is using. |
| **Open Cursors** | Its open cursors, one row each, with their SQL ID; choose one to see its statement and plan beside the list. |

TOra finds a statement in the shared pool by the address of its cursor as
well as by SQL ID and child number, because the last two alone can name
more than one cursor. The SQL ID is what you see, and what the plan
history and the SQL monitoring data are read by.

## Cluster databases (Oracle RAC) {#rac}
<!-- index: RAC; Real Application Clusters; GV$SESSION; instance -->

When the database has more than one open instance, the list shows the
sessions of every instance, with an **Inst** column, and the tabs read
the chosen session on its own instance. Three things differ:

- **Statistics**, **Wait events**, **Pending Locks** and **Long ops**
  show sessions of the instance TOra is connected to only. For a session
  of another instance they stay as they are, and the status bar says so.
- Sessions are ended with `ALTER SYSTEM KILL SESSION 'sid,serial#,@inst'`.
  **Disconnect** uses `KILL SESSION ... IMMEDIATE` too, because
  `DISCONNECT SESSION` cannot name an instance.
- The plan text of a cursor of another instance comes from
  `DBMS_XPLAN.DISPLAY` over `GV$SQL_PLAN_STATISTICS_ALL`.

The cluster statements have been run against the GV$ views of
single-instance databases (19c and 26ai). They have not been run on a
cluster: if you have one, please report what you see.

If the login cannot read the GV$ views, or one of these statements fails,
TOra goes back to the V$ views of the instance it is connected to, for the
rest of the connection. Nothing is shown; the Logging pane says what
happened (**View | Logging**).

## MySQL, MariaDB and PostgreSQL {#others}
<!-- index: MySQL sessions; PostgreSQL sessions; KILL QUERY; pg_cancel_backend; pg_terminate_backend -->

The same menu entry opens the sessions of a MySQL, MariaDB or PostgreSQL
server. Two buttons act on the sessions selected in the list, and both ask
first:

| Button | Does |
|---|---|
| **Stop the statement of the selected sessions** | Cancels what they are running (`KILL QUERY`, or `pg_cancel_backend`). The sessions stay connected. |
| **Disconnect the selected sessions** | Ends them (`KILL CONNECTION`, or `pg_terminate_backend`). What they have not committed is rolled back. |

The tabs for the selected session:

| Server | Tabs |
|---|---|
| MySQL, MariaDB | **Current Statement**, **Plan**, **Transaction**, **Locked Rows**, **Lock Waits**, **Metadata Locks**, **History**, **Statistics**, **Connect Info** |
| PostgreSQL | **Current Statement**, **Transaction**, **Locks**, **Lock Waits**, **Connect Info** |

In the **Flow** theme, **Lock Waits** draws the direct relationships
in the rows already loaded. Follow the ribbons from the blocking session
in orange to the waiting sessions in amber. A session can be doing both.
The table below keeps the details of each lock. Drag the divider to give
it more room. The diagram disappears when there are no relationships
to show. Changing themes does not request new data.

With PostgreSQL, **Sessions to show** offers **Only active sessions**,
**All client sessions**, **Also the server's own processes** and
**Sessions of this database**.

How much you see depends on what your login may read. Without the
`PROCESS` privilege a MySQL login sees only its own sessions; several tabs
read `performance_schema`, which MariaDB has switched off unless the server
was started with it; a PostgreSQL login that is not a superuser and not in
`pg_read_all_stats` sees other users' sessions without their statements.
When something cannot be read, a **Privileges** tab says what is missing
and what to grant.
