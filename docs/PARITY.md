# Where TOra stands, and what comes first

TOra does not try to be the broadest database client. Its aim is to be the
better tool **for Oracle**: for the developer who lives in PL/SQL and the DBA
who looks after instances. Work is chosen in that order: first what an Oracle
user needs and a general-purpose client covers thinly or not
at all (the first table), then parity with the commercial Oracle tools (the
second).

Status as of 2026-12-26: version 4.0.0-alpha.15. This file is updated in
the same commit as any change it describes.

What the status words mean:

| Status | Meaning |
|---|---|
| works | Used against a real database since the Qt 6 port, by the maintainer. |
| tested | Driven by the smoke test (`tora --smoke-test`) against a live database for every release, on Linux, Windows and macOS. Not the same as daily use: what the test does not press is not covered. |
| untested | In the build and it compiles, but nobody has used it since the port. It may work as it did in TOra 3, or not. |
| partial | Part of it is there; what is missing is named. |
| missing | No code for it. |

Effort is for getting the item to "works" at the quality of the rest:
small (a day or two, mostly checking and fixing), medium (about a week),
large (several weeks).

## The Oracle advantage

| Area | What an Oracle user needs | TOra today | Status | Effort |
|---|---|---|---|---|
| PL/SQL compile errors in place | Compile from the editor; errors and warnings from `ALL_ERRORS` marked on their lines, with the text at hand | The PL/SQL editor compiles (F9) and reads `ALL_ERRORS`, and hands the result to the editor to mark the lines; Check Syntax lists the messages. The assistant compiles through the same path and gets the errors by editor line | tested; the marks on the lines not looked at since the port | small |
| Invalid objects and recompile | List what is invalid, see why, recompile one or all | The Invalid Objects tool: list, errors, recompile; a public synonym is recompiled as one | tested: the list and a recompile; the error pane is untested | small |
| Dependencies | What an object uses and what uses it | A tab in the schema browser, from `ALL_DEPENDENCIES`, one level | untested | small; medium for a tree over several levels |
| Sessions | Who is connected, what they run, kill a session | The Sessions tool: statement, open cursors, locked objects, long operations, previous statement (found by the cursor's address), a filter over the list, kill and disconnect (also through a procedure for users without ALTER SYSTEM). On a cluster database the sessions of every instance are listed | works; the cluster part is not tested on a real cluster | none |
| SQL Trace | Read a session trace, identify expensive SQL and inspect calls, waits and row sources | SQL Editor captures its Oracle session, reads the marked trace or a local file, and shows SQL, calls, waits and row counts by plan step. Sessions tool integration is pending | partial | medium |
| Locks and waits | Who blocks whom; what sessions wait on | Locked objects, Pending Locks and Wait Chains in the Sessions tool, each list whole; a Wait Events view with charts | tested: the lists; the Wait Events view is untested | small |
| Tablespaces and files | Space used and free, files, extents; add and resize | The Storage tool: tablespaces, data files, extents, with dialogs to create and alter | tested: the lists, a tablespace made by the dialog and its file resized; the other dialogs that create and alter are untested | small |
| Undo | Undo usage and who holds it | None on the menus. The Rollback Segments tool, written for rollback segments, has opened for no connection since 2013 and is off the menus since alpha.12; its source is kept. Nothing reads automatic undo (`V$UNDOSTAT`, undo retention) | missing | medium |
| Users, roles, grants | See and change privileges, copy a user | The Security tool, and a grants tab in the browser | tested: accounts, roles, their definition as SQL and their grants; changing them is untested | small |
| Plans | The estimated plan, and the plan a statement really ran with, with row counts | Explain plan in the worksheet (Ctrl+E), of the statement under the cursor, without running it; `DBMS_XPLAN.DISPLAY_CURSOR` for a statement by SQL ID and child, from the Sessions tool's statement pane; a statement the database cannot explain shows the database's error. The assistant's `running_statement` marks the plan steps a running statement is at. The AWR report and the plan history are shown only when "Licensed for Oracle Diagnostics Pack" is ticked in Preferences | explain plan works; the plan by SQL ID is tested | none |
| Optimizer statistics | When tables were analyzed, what is stale; gather | The Statistics tool, on `DBMS_STATS` and ANALYZE; statistics of a statement's run in the worksheet | tested | none |
| Schema compare and extract | DDL as Oracle itself writes it (`DBMS_METADATA`), compared between two schemas or databases | The DB Extraction/Compare/Search tool. It has its own DDL generators and can use `DBMS_METADATA` to extract; a table's DDL includes its comments; an extraction that fails leaves the file it was to replace. The report mode is not built and Compare writes no script. The comparison is to read the data dictionary: `DBMS_METADATA_DIFF` needs the Change Management Pack and is not to be used | tested: extraction to the tab and to a file; Compare and Search are untested | medium |
| Data Pump | Export and import from a dialog; watch a running job | None | missing | medium |
| SQL*Loader | Build a control file for a table and a data file, run it, show the log | None; TOra only looks for the program in the Oracle home | missing | medium |
| Multitenant (CDB/PDB) | Know which container the session is in; switch; `CDB_` views and `CON_ID` in the DBA screens | None: the DBA screens use `DBA_` and `V$` views as on a non-container database | missing | medium |
| Types of 23ai and 26ai | BOOLEAN and VECTOR columns, JSON as a type, annotations, domains: shown in grids, in the browser and in extracted DDL | BOOLEAN, VECTOR and the other types 23ai added are read and shown in result grids, and a BOOLEAN column is edited on the Data tab. JSON and VECTOR values come whole, JSON also through a client older than 21, and JSON opens laid out in the cell editor. XMLTYPE shows its text; other object-type columns show a placeholder naming the type. Annotations and domains are not shown in the browser or in extracted DDL | partial | medium |
| Connecting | `tnsnames.ora` aliases, SYSDBA and its like, wallets (password store and TCPS), proxy users (`user[schema]`) | Aliases are read from `tnsnames.ora` in the Oracle home or `TNS_ADMIN`; a client from 19c on is found where it is installed (on Windows: the folder in Preferences, `ORACLE_HOME`, registered clients, `PATH`); SYSDBA, SYSOPER and SYSASM are offered. A wallet's password store and OS authentication log in as "/", which needs external credentials (`OCI_CRED_EXT`); trotl always logs in with a user and password, so neither can work today. Proxy users (`user[schema]`) are untested | works for a direct and an alias connection; wallet and OS login missing; proxy untested | small for wallet and OS login; medium if the dialog needs a wallet or proxy field |

### Order of work on this list

1. **A pass over everything "untested".** Each of these screens exists; what
   is not known is whether it survived the port. Trying each against a
   database turns the status into "works" or into a named defect, and most
   defects are expected to be small. Begun: the smoke test now opens most
   of these screens, and the rounds with a tester turned up and closed a
   list of defects in Sessions, Server Tuning, the profiler and the PL/SQL
   editor; for alpha.12 every tool on the menus was opened against 19c,
   26ai, MySQL, MariaDB and PostgreSQL. Left are the parts above that
   still say "untested".
2. **Types of 23ai and 26ai**: what is left of it, annotations and domains
   in the browser and in extracted DDL.
3. **Multitenant awareness** in the connection, the status bar and the DBA
   screens.
4. **Undo**: a screen for automatic undo management; Rollback Segments
   revived or retired.
5. **Schema compare** with `DBMS_METADATA` as the source of DDL, and the
   report mode.
6. **Data Pump and SQL*Loader** front ends.
7. **Wallet and proxy** fields in the connection dialog, if the check under 1
   shows they are needed.

## Parity with the commercial Oracle tools

These come after the list above.

| Area | TOra today | Status |
|---|---|---|
| Formatter for SQL, PL/SQL and DDL | Two styles, options in Preferences. MySQL and PostgreSQL have formatters of their own, chosen by the connection | works on a corpus of 72,610 Oracle statements, and on the corpora of the other two; not yet used daily |
| Code completion | Columns, tables, package members, parameters with call tips, join conditions; types and keys in the popup | columns, members, parameters and joins work; the rest untested |
| Keys as in Toad | F9, F5, Ctrl+E, F4; selectable. The debugger has Toad's keys too, listed in its Preferences page | works |
| PL/SQL debugger | Built new for 4.x on two engines, JDWP and DBMS_DEBUG (`docs/DEBUGGER-PLAN.md`); on from the start, DBMS_DEBUG unless JDWP is chosen in Preferences: breakpoints, stepping, the call stack, variables with their parts, watches, changing a value, running to a line, breaking on exceptions, a test of the connection with the DBA's grants named; Debug (F11) in the SQL Editor runs the block or CALL at the cursor and halts on entry to the stored routines it calls. Over JDWP, DBMS_OUTPUT shows at the end of a run only and a CLOB shows its first 127 characters: the database gives no more | done; tested on Linux, Windows and macOS against 19c and 26ai |
| Test window for one routine | Test on a procedure, function or package (the connections tree, the Schema Browser's code page, the PL/SQL Editor for the routine under the cursor) opens a Test tab: the routine's parameters in a grid (a value, NULL or the default for each), the generated call (editable), Run, Debug with the same values, Stop, the return value and OUT values, DBMS_OUTPUT. The tab has its own session with Commit and Rollback. Oracle only. No Test entry in the editor's outline or on a routine's name in the SQL Editor | done, bar those two entries |
| Results of a test run | After a run, OUT values and the return value of every kind: rows of a REF CURSOR, records, collections, objects. Today such values can be declared and edited in the call block only, and BOOLEAN, RECORD, TABLE OF and SYS_REFCURSOR parameters need wrapper code written by hand | missing; planned with the Test window |
| Statistics and profile of one run | Tabs of the Test window: the session's statistics before and after the run, and a DBMS_PROFILER run of it. The SQL Editor shows session statistics, and the PL/SQL Profiler is a tool of its own, neither tied to one run | missing; planned after the Test window |
| Trace of one run | DBMS_TRACE output of a run in the Test window, then DBMS_HPROF | missing; planned after the Test window |
| Actions on an object, from the list of objects | A right click on an object in the connections tree of the Flow workspace: open it in the Schema Browser, Describe, a query written into a new editor tab, Count Rows, Import Data, the name copied. On Oracle also its DDL to the clipboard, a new editor tab or a file, and for a package, procedure, function or type Compile, Open in PL/SQL Editor and Debug | Oracle entries tried on 26ai through the menu, except Compile, Debug and the file; submenus change the table (rename, copy, comment, truncate, drop; on Oracle parallel degree and logging), its columns (add, rename, comment, required or not, drop), its constraints (add primary key, unique, foreign key, check; drop; on Oracle enable and disable, one or all) its indexes (create, rebuild, drop), its triggers (a new one written into an editor tab; on Oracle one that fills a key from a sequence; enable and disable, one or all; drop) and its statistics (gather optimizer statistics; on Oracle validate structure). MySQL and PostgreSQL get the entries their statements exist for. Each opens a window that names the connection and the object, shows the statements before they are sent, and keeps an error or a stopped statement in view; tried on Oracle 26ai and PostgreSQL 18, not on MySQL |
| Documentation of PL/SQL | HTML pages made from packages and their comments | missing |
| PL/SQL refactoring | Rename a variable, extract a procedure and the like in the PL/SQL Editor | missing |
| Import and export | Result grids export and copy through one window (Copy or Export): text, CSV, HTML, SQL, an Excel-readable XML file and real .xlsx workbooks, on all three platforms. Import Table Data loads CSV, .xlsx and the clipboard into a table (Insert, Update, Merge, Delete; check before load; reject file; inserts sent many rows to a statement). The assisted import: the assistant works out the corrections to a messy file and the user approves each one in Pending Changes; originals never changed; sheets combined in a scratch database; rehearsal load; a saved recipe (`docs/ASSISTED-IMPORT-PLAN.md`, `docs/RECIPE-FORMAT.md`). The rows that were loaded can be saved as a cleaned copy of the file, in the original's format. Not yet: direct-path load, saved mappings, Data Pump or SQL*Loader front ends; for the assisted import the fix-it file and recipe replay | done; the import window and the assisted import are smoke-tested on Linux, Windows and macOS against all four databases |
| Substitution variables | On Oracle, `&name` and `&&name` ask for a value before the statement is sent, in the SQL Editor and in Run Script; `DEFINE`, `UNDEFINE`, `ACCEPT` and `SET DEFINE` are read; a preference and a button in the prompt switch it off ([help, "Substitution variables"](help/worksheet.md)). Not in the PL/SQL Editor | present since alpha.10; tested |
| Run Script | F5 runs the editor's text as a script in the background, with a progress window and Cancel; SQL\*Plus commands are passed over or obeyed. A Script Output tab shows what each statement gave, in order; a query that ends the script also fills the grid | tested |
| Visual query builder | The QueryModel panel draws an existing query; it does not edit one. Graphviz, which draws it, comes with the Windows and macOS packages after alpha.15 | missing |
| Tuning advice | Plans and statistics are shown; no advice. Planned through the AI assistant, without the Tuning Pack | missing |
| Local index | The structure of chosen schemas (no data) in a SQLite file for each database and user: objects, columns, keys, indexes, parameters, comments, with search over names and comments. Built in the background on request, refreshed by `LAST_DDL_TIME` on connecting. Completion and the assistant read from it. File, Local Index. For MySQL, MariaDB and PostgreSQL it is built from their own catalogs | works |
| AI assistant | No API and no key. A dock runs the user's own agent program in a terminal, under their own login, with TOra's tools as an MCP server: lookups from the local index, queries (read only), writing code into editor tabs, compiling it with the errors mapped to editor lines so that the agent fixes and recompiles by itself, scripts with DBMS_OUTPUT, plans, a look at the statement the user is running (which it never stops), the import tools. Whether the agent asks first is its own permission mode; on a connection marked production TOra shows every change, on Development and Test it asks before a statement, script or block that could lose data or code for good. Nothing is committed for the user. A chooser for the agent (Claude Code, Codex, Copilot CLI, Gemini CLI, Antigravity, Grok, or a command of the user's own) and a chat window in place of the terminal: for Claude Code through its line protocol, for others through the Agent Client Protocol. On Windows the terminal in the dock is TOra's own, on the system's pseudo console. The chat stays usable while Run Script runs and while a question of TOra's is open | Claude Code seen running in the terminal, with the compile loop; its chat window checked off screen against the real program; the other agents untried; the terminal on Windows tested by its unit tests and, from the packaged program on Windows 11, by smoke steps in the dock with Claude Code, and seen running there |

## Other databases

Since alpha.4 TOra also aims to work well with MySQL 8.0.22 and later,
MariaDB 10.11 and later and PostgreSQL. Each has: the SQL editor with
transactions as on Oracle (nothing committed for the user), the Schema
Browser with the Data tab edited by primary key, completion from the
catalog, explain plan, a grammar and a formatter of its own, the
assistant's tools, Import Table Data, and its own Sessions, Server Tuning,
Statistics Manager and Security Manager behind the same menu entries.
Status: tested, on all three platforms, from the installed packages.

## Around the tools

| Area | TOra today | Status |
|---|---|---|
| Workspace and looks | Three looks, chosen in Preferences, Global Settings, Theme and style: the Flow workspace (the default for a new installation since alpha.14: a connections tree with the schema's objects and a menu on each, panels stacked at the left, Light or Dark), Modern (the classic layout, restyled) and Classic (TOra's classic look, named System before alpha.15). Classic and Modern have Flow's left column since alpha.15 (connections, Query Model, files, outline; View > Separate Panels brings the panels back). Light, Dark or the system's choice in every look. An upgrade keeps the look it had. A theme chosen in Preferences shows at the next start, and TOra offers to restart | Every look runs the same smoke suites for a release. Dark under Classic and Modern on macOS: corrected in alpha.15. A screen-by-screen pass of the classic look is under way |
| Saved passwords | In the system's keychain (Credential Manager, Keychain, KWallet or GNOME Keyring), moved there from the settings file at the first start; replaced when an expired Oracle password is changed; export and import of connections with an optional primary password; a policy file to switch saving off | works |
| Packages | Windows installers per machine and per user and a Windows zip (not signed yet), a signed and notarized Mac app, Linux packages for Ubuntu 24.04 and 26.04, Debian 13 and sid, Fedora 44 and 45 | every release is installed from its package on each platform and smoke-tested from there before it is published |
| Updates | Help, Check for Updates, and a daily check at start, against the project's releases | works |
| Help | Rewritten for 4.x page by page; the pictures still show older screens | partial |

### Menus

The menu bar follows Toad's: File, Edit, the menu of the tool in front,
Session, Database, View, Utilities, Window, Help. A menu holds only what
works; an entry of Toad's that TOra has no tool for is listed here instead
of being shown disabled.

| Menu | TOra has | Toad has, TOra lacks |
|---|---|---|
| Session | New Connection (with Test in its dialog), Close Connection, End All Connections, Commit, Rollback, a list to go to a connection, a list to disconnect one, the database sessions of the connection | Test All Connections, Reconnect, Change Password, Restrict session, Explain Plan and trace switches for the session |
| Database | Schema Browser, SQL Editor, PL/SQL Editor, PL/SQL Debugger | |
| Database, Administer | Security Manager, Storage Manager (with what takes the space of a tablespace: segments by kind, files, largest segments, free space of a file and at its end), Backup Manager (Rollback Segments is in the source but not on the menu: it has opened for no connection since 2013) | Audit, parameters, redo logs, control files, pipes, the scheduler |
| Database, Compare | DB Extraction/Compare/Search (schema compare; to be proven) | Data compare, database compare, sync scripts |
| Database, Diagnose | Invalid Objects, Temporary Objects | Health check, alert log viewer, extents, tablespace map, trace file browser |
| Database, Monitor | Sessions, Current Session, Server Tuning, SGA Trace, AWR Report | Database browser, top session finder, index monitoring |
| Database, Optimize | Statistics Manager, PL/SQL Profiler | Rebuild objects, repair chained rows, the tuning advisors (Tuning Pack) |
| Database, Report | ER Schema | HTML schema documentation, the report manager |
| Database, Create | | A dialog for each object type (the Schema Browser creates tables and indexes) |
| Database, Export | Result grids export to files, .xlsx among them | Data Pump export, export DDL, generate schema script, table data as a file or as inserts |
| Database, Import | Import Table Data (CSV, Excel, the clipboard) | Data Pump import, SQL*Loader front end, source files |
| Debug | The PL/SQL Debugger is a tool window of its own (Database menu) with its actions on its toolbar and Toad's keys; Debug in the SQL Editor hands the block at the cursor to it | A Debug menu in the menu bar; the debugger inside the editor |
| Utilities | Project Manager, PL/SQL Unit Tester | Compare files, TNSNames editor, ER diagram, code snippets, script manager, task scheduler |
