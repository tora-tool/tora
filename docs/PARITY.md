# Where TOra stands, and what comes first

TOra does not try to be the broadest database client. Its aim is to be the
better tool **for Oracle**: for the developer who lives in PL/SQL and the DBA
who looks after instances. Work is chosen in that order: first what an Oracle
user needs and a general-purpose client such as DBeaver covers thinly or not
at all (the first table), then parity with the commercial Oracle tools (the
second).

Status as of 2026-11-29, version 4.0.0-alpha.2.

What the status words mean:

| Status | Meaning |
|---|---|
| works | Used against a real database since the Qt 6 port, by the maintainer. |
| untested | In the build and it compiles, but nobody has used it since the port. It may work as it did in TOra 3, or not. |
| partial | Part of it is there; what is missing is named. |
| missing | No code for it. |

Effort is for getting the item to "works" at the quality of the rest:
small (a day or two, mostly checking and fixing), medium (about a week),
large (several weeks).

## The Oracle advantage

| Area | What an Oracle user needs | TOra today | Status | Effort |
|---|---|---|---|---|
| PL/SQL compile errors in place | Compile from the editor; errors and warnings from `ALL_ERRORS` marked on their lines, with the text at hand | The PL/SQL editor compiles (F9) and reads `ALL_ERRORS`, and hands the result to the editor to mark the lines | untested | small |
| Invalid objects and recompile | List what is invalid, see why, recompile one or all | The Invalid Objects tool: list, errors, recompile | untested | small |
| Dependencies | What an object uses and what uses it | A tab in the schema browser, from `ALL_DEPENDENCIES`, one level | untested | small; medium for a tree over several levels |
| Sessions | Who is connected, what they run, kill a session | The Sessions tool: statement, open cursors, locked objects, long operations, kill (also through a procedure for users without ALTER SYSTEM) | untested | small |
| Locks and waits | Who blocks whom; what sessions wait on | Locked objects and wait chains in the Sessions tool; a Wait Events view with charts | untested | small |
| Tablespaces and files | Space used and free, files, extents; add and resize | The Storage tool: tablespaces, data files, extents, with dialogs to create and alter | untested | small |
| Undo | Undo usage and who holds it | The Rollback tool, written for rollback segments; it knows little of automatic undo (`V$UNDOSTAT`, undo retention) | partial | medium |
| Users, roles, grants | See and change privileges, copy a user | The Security tool, and a grants tab in the browser | untested | small |
| Plans | The estimated plan, and the plan a statement really ran with, with row counts | Explain plan in the worksheet (Ctrl+E); `DBMS_XPLAN.DISPLAY_CURSOR` for a statement by SQL ID | untested | small |
| Optimizer statistics | When tables were analyzed, what is stale; gather | The Statistics tool, on `DBMS_STATS` and ANALYZE; statistics of a statement's run in the worksheet | untested | small |
| Schema compare and extract | DDL as Oracle itself writes it (`DBMS_METADATA`), compared between two schemas or databases | The Schema Extract and Compare tool. It has its own DDL generators and can use `DBMS_METADATA`; the report mode is not built | untested | medium |
| Data Pump | Export and import from a dialog; watch a running job | None | missing | medium |
| SQL*Loader | Build a control file for a table and a data file, run it, show the log | None; TOra only looks for the program in the Oracle home | missing | medium |
| Multitenant (CDB/PDB) | Know which container the session is in; switch; `CDB_` views and `CON_ID` in the DBA screens | None: the DBA screens use `DBA_` and `V$` views as on a non-container database | missing | medium |
| Types of 23ai and 26ai | BOOLEAN and VECTOR columns, JSON as a type, annotations, domains: shown in grids, in the browser and in extracted DDL | Nothing specific; the client layer (trotl) predates them, so a query that returns one probably fails | missing | medium to large |
| Connecting | `tnsnames.ora` aliases, SYSDBA and its like, wallets (password store and TCPS), proxy users (`user[schema]`) | Aliases are read from `tnsnames.ora` in the Oracle home or `TNS_ADMIN`; SYSDBA, SYSOPER and SYSASM are offered. A wallet's password store and OS authentication log in as "/", which needs external credentials (`OCI_CRED_EXT`); trotl always logs in with a user and password, so neither can work today. Proxy users (`user[schema]`) are untested | works for a direct and an alias connection; wallet and OS login missing; proxy untested | small for wallet and OS login; medium if the dialog needs a wallet or proxy field |

### Order of work on this list

1. **A pass over everything "untested".** Each of these screens exists; what
   is not known is whether it survived the port. Trying each against a
   database turns the status into "works" or into a named defect, and most
   defects are expected to be small. This is the cheapest gain on the page.
2. **Types of 23ai and 26ai.** A client that fails on a BOOLEAN column of a
   current database is not an Oracle client to be recommended.
3. **Multitenant awareness** in the connection, the status bar and the DBA
   screens.
4. **Undo** brought up to automatic undo management.
5. **Schema compare** with `DBMS_METADATA` as the source of DDL, and the
   report mode.
6. **Data Pump and SQL*Loader** front ends.
7. **Wallet and proxy** fields in the connection dialog, if the check under 1
   shows they are needed.

## Parity with the commercial Oracle tools

These come after the list above.

| Area | TOra today | Status |
|---|---|---|
| Formatter for SQL, PL/SQL and DDL | Two styles, options in Preferences | works on a corpus of 72,610 statements; not yet used daily |
| Code completion | Columns, tables, package members, parameters with call tips, join conditions; types and keys in the popup | columns, members, parameters and joins work; the rest untested |
| Keys as in Toad | F9, F5, Ctrl+E, F4; selectable | untested |
| PL/SQL debugger | Built new for 4.x on two engines, JDWP and DBMS_DEBUG (`docs/DEBUGGER-PLAN.md`); behind a switch in Preferences while it is experimental | done, experimental |
| Import and export | Result grids export to text, CSV, HTML, SQL, an Excel-readable XML file and real .xlsx workbooks. Import Table Data loads CSV, .xlsx and the clipboard into a table (Insert, Update, Merge, Delete; check before load; reject file). No bulk path, saved mappings, Data Pump or SQL*Loader front end yet | partial |
| Visual query builder | The QueryModel panel draws an existing query; it does not edit one | missing |
| Tuning advice | Plans and statistics are shown; no advice. Planned through the AI assistant, without the Tuning Pack | missing |
| Local index | The structure of chosen schemas (no data) in a SQLite file for each database and user: objects, columns, keys, indexes, parameters, comments, with search over names and comments. Built in the background on request, refreshed by `LAST_DDL_TIME` on connecting. Completion and the assistant read from it. File, Local Index | untested against a database |
| AI assistant | No API and no key. A dock runs the user's own agent program in a terminal, under their own login, with TOra's tools as an MCP server: lookups from the local index, queries (read only), writing code into editor tabs, compiling it with the errors mapped to editor lines so that the agent fixes and recompiles by itself, scripts with DBMS_OUTPUT, plans. Whether the agent asks first is its own permission mode; on a connection marked production TOra shows every change. Nothing is committed for the user. A chooser for the agent (Claude Code, Codex, Copilot CLI, Gemini CLI, Antigravity, Grok, or a command of the user's own) and a chat window in place of the terminal: for Claude Code through its line protocol, for others through the Agent Client Protocol. Windows opens the terminal in Windows Terminal | Claude Code seen running in the terminal, with the compile loop; its chat window checked off screen against the real program; the other agents untried |

### Menus

The menu bar follows Toad's: File, Edit, the menu of the tool in front,
Session, Database, View, Utilities, Window, Help. A menu holds only what
works; an entry of Toad's that TOra has no tool for is listed here instead
of being shown disabled.

| Menu | TOra has | Toad has, TOra lacks |
|---|---|---|
| Session | New Connection, Close Connection, End All Connections, Commit, Rollback, a list to go to a connection, a list to disconnect one, the database sessions of the connection | Test Connection, Test All Connections, Reconnect, Change Password, Restrict session, Explain Plan and trace switches for the session |
| Database | Schema Browser, SQL Editor, PL/SQL Editor | |
| Database, Administer | Security Manager, Storage Manager, Rollback Segments, Backup Manager | Audit, parameters, redo logs, control files, pipes, the scheduler |
| Database, Compare | DB Extraction/Compare/Search (schema compare; to be proven) | Data compare, database compare, sync scripts |
| Database, Diagnose | Invalid Objects, Temporary Objects | Health check, alert log viewer, extents, tablespace map, trace file browser |
| Database, Monitor | Sessions, Current Session, Server Tuning, SGA Trace, AWR Report | Database browser, top session finder, index monitoring |
| Database, Optimize | Statistics Manager, PL/SQL Profiler | Rebuild objects, repair chained rows, the tuning advisors (Tuning Pack) |
| Database, Report | ER Schema | HTML schema documentation, the report manager |
| Database, Create | | A dialog for each object type (the Schema Browser creates tables and indexes) |
| Database, Export | Result grids export to files | Data Pump export, export DDL, generate schema script, table data as a file or as inserts |
| Database, Import | | Data Pump import, import table data (CSV, Excel), SQL*Loader front end, source files |
| Debug | | The whole menu: see the debugger above |
| Utilities | Project Manager, PL/SQL Unit Tester | Compare files, TNSNames editor, ER diagram, code snippets, script manager, task scheduler |
