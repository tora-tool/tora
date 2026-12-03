# Sessions

**Database > Monitor > Sessions** lists the sessions of the database: who
is connected, from where, running what, and waiting for what. It works with
Oracle, and in a simpler form with PostgreSQL and MySQL. You need to read
`V$` views such as `V$SESSION`; see [What privileges TOra needs](whatprivileges.html).

## The session list {#list}
<!-- index: sessions; V$SESSION; active sessions -->

Each row is a session: SID, serial number, user and schema, status, the
machine and program it comes from, module and action, what it waits for,
how long since its last call, and its current statement. The total above
the list counts all, active and system sessions.

**Sessions to show** chooses which: **Only active users** (at first; no
background and no inactive sessions), **All**, **No background**, **No
system** (not SYS or SYSTEM), or the sessions of one schema. **Refresh**
(F5) reads the list again; the **Refresh** list repeats it every few
seconds.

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

With PostgreSQL and MySQL only Current Statement and Locked Objects are
shown; **Cancel selected backend** cancels the chosen session's query
right away, without asking.

## Known problems in this alpha {#knownproblems}
<!-- index: kill session; disconnect session -->

- **Disconnect selected session** does nothing yet. To end a session, run
  `ALTER SYSTEM KILL SESSION 'sid,serial#' IMMEDIATE` in a SQL Editor.
- The **Filter** box does nothing yet.
- **Previous Statement** shows the current statement.
- The **Refresh** list repeats only the tabs below, not the session list.
