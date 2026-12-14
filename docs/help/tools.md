# Available tools

TOra's tools are in the **Database** and **Utilities** menus, and each has a
button on the **Tools** toolbar. A tool opens for the connection chosen in
the connection selector; most work with Oracle only.

Under **Preferences > Tools** you choose which tools are offered at all,
and which one opens when you connect (the SQL Editor at first).

## Database {#database}

| Tool | For |
|---|---|
| [Schema Browser](browser.html) | Looking at a schema's objects and editing table data. |
| [SQL Editor](worksheet.html) | Writing and running SQL. |
| [PL/SQL Editor](plsqleditor.html) | Stored code: packages, procedures, functions. |
| [PL/SQL Debugger](debugger.html) | Running stored code a line at a time: breakpoints, stepping, variables. Switched on in Preferences. |

## Database > Administer {#administer}

| Tool | For |
|---|---|
| [Security Manager](security.html) | Users, roles, privileges and quotas. |
| [Storage Manager](storage.html) | Tablespaces and data files. |
| [Rollback Segments](rollback.html) | Rollback segments. Not on the menus: the tool is not offered in this version. |
| [Backup Manager](backup.html) | Log switches, archived logs and backups. |

## Database > Compare, Diagnose {#compare}

| Tool | For |
|---|---|
| [DB Extraction/Compare/Search](script.html) | Writing a schema's DDL; comparing schemas. |
| [Invalid Objects](invalid.html) | Finding and recompiling invalid objects. |
| [Temporary Objects](temporary.html) | Who uses temporary space, and for what. |

## Database > Monitor {#monitor}

| Tool | For |
|---|---|
| [Sessions](session.html) | The database's sessions, what they run and wait for. |
| [Current Session](current.html) | Your own session: privileges, version, parameters. |
| [Server Tuning](tuning.html) | The database's load, waits and ratios, with charts. |
| [SGA Trace](trace.html) | The statements in the shared pool, and the costliest ones. |
| [AWR Report](simplequery.html#awr) | Oracle's AWR reports (with the Diagnostics Pack setting). |

## Database > Optimize, Report {#optimize}

| Tool | For |
|---|---|
| [Statistics Manager](analyze.html) | Gathering optimizer statistics. |
| [PL/SQL Profiler](toprofiler.html) | Where PL/SQL code spends its time. |
| [ER Schema](simplequery.html#er) | A diagram of a schema's tables and their foreign keys. |

## Database > Import {#import}

| Tool | For |
|---|---|
| [Import Table Data](importdata.html) | Loading a CSV file, an Excel workbook or the clipboard into a table. |

## Utilities {#utilities}

| Tool | For |
|---|---|
| [Project Manager](template.html) | The Template panels: hints, functions, your own texts. |
| [SQL Dictionary Editor](sqledit.html) | The queries TOra uses to read the database. |
| [PL/SQL Unit Tester](unittest.html) | Writing a block to try a procedure or function. |
