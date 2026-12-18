# Database settings

**Preferences > Database Settings** has the settings for all connections;
each database provider has a page of its own after it.

![Preferences, Database Settings](images/preferences-database_settings.png)

## All databases {#all}
<!-- index: autocommit; rows to fetch; object cache; NULL display -->

At the top, how TOra reads the list of database objects it uses for
completion and the Schema Browser: when it is first needed, on connect (at
first), only when it must, or never (some features then don't work).

| Setting | At first | Does |
|---|---|---|
| **Autocommit changes** | off | Commits after every statement in the SQL Editor that changes rows; on PostgreSQL, where DDL waits for a commit like any change, after DDL too. |
| **Keep idle sessions open (Firewall Mode)** | off | Sends a small request on every idle session, so that neither the server nor a firewall closes it; see below. |
| **Keep-alive interval** | 900 s | How often; 60 seconds at least. |
| **Cached Connections** | 4 | How many database sessions TOra keeps open per connection for its tools. |
| **Initial rows to fetch in query** | 50 | Rows a grid fetches at first; **All** fetches every row. |
| **Initially read in content editor** | 100 | Rows read into the Data tab at first. |
| **Maximum size display** | 300 | The widest a column of results is made at first. |
| **Indicate empty values as '' instead of NULL as {null}** | on | How NULL is shown; **NULL text color** sets its color. |
| **Number format**, **Decimals** | Default, 2 | How numbers are shown. |

**Extractor options** set what the DDL TOra writes includes: a header,
prompts, code specifications and parallel settings.

### Result rows {#resultrows}
<!-- index: result rows; temporary files; disk space for results; memory for one result -->

On PostgreSQL, TOra reads the whole result of a query in the background as
soon as it runs, so that the statement ends on the server even while the
grid shows only its first rows. A small result stays in memory; a larger
one goes to a temporary file on disk that only your user can read. TOra
deletes the file when the result closes, and at the next start for a TOra
that ended without closing its results.

| Setting | At first | Does |
|---|---|---|
| **Memory for one result** | 16 MiB | What one result holds in memory before its rows go to disk (4 to 256). |
| **Disk space for one result** | 1024 MiB | A query that only reads is stopped there and keeps the rows it has. |
| **Disk space for all results** | 4096 MiB | For all results of this TOra together; never less than the space for one result. Lowering it also stops results still being read, at their next step to disk. |
| **Free disk space to leave** | 2048 MiB | No result writes into the last of the disk; 0 for none. |

A change holds for results started afterwards, apart from the lowered total
above. The grid itself still holds the rows it has shown, beside these
limits.

### Idle sessions {#keepalive}
<!-- index: Firewall Mode; keep-alive; idle sessions; wait_timeout -->

Servers and firewalls close sessions that stay idle: MySQL after
`wait_timeout` (eight hours unless changed), PostgreSQL after its idle
timeouts, Oracle when a profile sets `IDLE_TIME`. With **Keep idle
sessions open** TOra sends a request that changes nothing and opens no
transaction on each idle session, at the interval set. It works with
Oracle, MySQL, MariaDB and PostgreSQL. It is off at first because it
overrides what the database's administrator set.

When a session was closed anyway, the next statement says so ("The server
closed this session...") and asks you to run it again: TOra opens a new
session for it.

## Oracle {#oracle}
<!-- index: date format; plan table; DBMS_METADATA; LOB length -->

![Preferences, the Oracle page](images/preferences-oracle.png)

| Setting | At first | Does |
|---|---|---|
| **Default date format** | `YYYY-MM-DD HH24:MI:SS` | How dates are shown and read. |
| **Default timestamp format** | `YYYY-MM-DD HH24:MI:SSXFF` | The same for timestamps. |
| **Max long and LOB data length** | 30000 | How much of a LONG or LOB value is read; or **Unlimited**. A LONG that is longer ends with `{cut: the first 30,000 characters}` in its cell, and in a copy or an export of it. XMLTYPE, JSON and VECTOR values are read whole whatever this is set to. |
| **Explain plan table** | PLAN_TABLE | See [The plan table](explainplan.html#plantable); **Create Table** creates it. |
| **Use DBMS_METADATA** | on | Writes DDL with Oracle's `DBMS_METADATA` instead of TOra's own code. |

The other **Extractor options** choose what the DDL includes: segment
attributes, storage, tablespace, constraints and foreign keys (or
constraints as separate `ALTER` statements), partitions.

Changed date formats apply to connections opened afterwards.

## MySQL {#qsql}

- **When calling create routine statement in worksheet**: what to do when
  you run `CREATE PROCEDURE` for a routine that exists: nothing, drop it
  first, or ask.
- **Use bind variables**: send bind variables to MySQL as such.

## PostgreSQL {#QPSQL}

**PgSQL home** is where the PostgreSQL client is (Windows only).
