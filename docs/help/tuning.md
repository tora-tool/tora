# Server Tuning

**Database > Monitor > Server Tuning** shows how the database is doing:
its load, what it waits for, its I/O and its key ratios. With Oracle it
needs to read `V$` views; the tabs below are Oracle's. For the other
servers see [MySQL, MariaDB and PostgreSQL](#others).

## The tabs {#tabs}
<!-- index: server tuning; wait events; blocking locks; hit ratios -->

| Tab | Shows |
|---|---|
| **Overview** | The main figures at a glance, with charts. |
| **Charts** | Physical and logical I/O, waits, clients, cache misses, executions and redo over time. See [Using charts](charts.html). |
| **Wait events** | What the database waits for, and how long. |
| **File I/O** | Reads and writes per data file. |
| **Indicators** | Key ratios, and contention of shared servers, rollback and redo. |
| **Statistics** | The system statistics. |
| **Parameters** | The parameters; they can be changed, as in [Current Session](current.html#parameters). |
| **Blocking locks** | Who blocks whom. |
| **Library Cache**, **Control Files**, **Options**, **Licenses** | What their names say. |

Only the tab in front is read, when you switch to it, and again with
**Refresh** (F5) or the **Refresh** list.

The **Overview**, **Charts**, **Wait events** and **File I/O** tabs gather
their figures in the background, and are off at first: turn them on with
**Enable and disable tuning tabs** on the toolbar.

## MySQL, MariaDB and PostgreSQL {#others}
<!-- index: MySQL status; MySQL variables; InnoDB; PostgreSQL settings; ALTER SYSTEM; pg_reload_conf -->

The same menu entry opens a screen for a MySQL, MariaDB or PostgreSQL
server:

| Server | Tabs |
|---|---|
| MySQL, MariaDB | **Overview**, **Status** (the status counters), **Variables**, **InnoDB**, **Reports** |
| PostgreSQL | **Overview**, **Statistics**, **Settings**, **Reports** |

On **Variables** and **Settings** you can change a value. **Apply changes
to session** sets it in every SQL Editor tab of this connection. **Apply
changes to system** sets it for the server with `SET GLOBAL` (MySQL and
MariaDB); with PostgreSQL the button is **Apply changes to the server**,
which runs `ALTER SYSTEM` and reloads the configuration, after a question
that names the settings that take effect only when the server is
restarted. Both need the privileges the server asks for.

The screen first finds out what your login may read, and says what is
missing rather than showing empty tabs. MariaDB has `performance_schema`
switched off unless the server was started with it; the screen says so
where a tab depends on it.

## Preferences {#preferences}

**Preferences > Server Tuning**, **Enabled background views**, lists the
tabs that gather figures in the background.

## Known problems in this alpha {#knownproblems}

- Choosing tabs under **Preferences > Server Tuning** has no effect; turn
  the tabs on from the toolbar instead.
- **File I/O** is read once when it opens and not again, so its charts,
  which need two readings to draw a line, stay empty.
