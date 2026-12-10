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
how long since its last call, and its current statement. The total above
the list counts all, active and system sessions.

**Sessions to show** chooses which: **Only active users** (at first; no
background and no inactive sessions), **All**, **No background**, **No
system** (not SYS or SYSTEM), or the sessions of one schema. The first
toolbar button (F5) reads the list again.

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
| **Open Cursors** | Its open cursors and their statements. |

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

## Known problems in this alpha {#knownproblems}
<!-- index: kill session; disconnect session -->

- With Oracle, **Disconnect selected session** (labeled **Kill** when the
  toolbar shows labels) does nothing yet. To end a
  session, run `ALTER SYSTEM KILL SESSION 'sid,serial#' IMMEDIATE` in a
  SQL Editor.
- The **Filter** box does nothing yet.
- With Oracle, the **Previous Statement** tab stays empty.
- The **Refresh** list repeats only the tabs below, not the session list;
  press F5 for the list.
