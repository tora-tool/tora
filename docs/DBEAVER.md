# TOra and DBeaver's Oracle support

A comparison read from source, to choose enhancements. DBeaver Community's
Oracle plugins (`plugins/org.jkiss.dbeaver.ext.oracle` and `.ui`, commit
`803163c` of 2026-11-29, about 32,000 lines of Java, Apache-2.0) were read
next to TOra's code. DBeaver's code may be studied and adapted with
attribution under its license.

This covers what DBeaver does **for Oracle specifically**. Its general
features (ER diagrams, the data transfer wizard with CSV and Excel import,
SQL templates, query history, connection colors, SSH tunnels) are not in the
Oracle plugin and are left to a look at the running program. Data compare,
schema compare, the visual query builder and mock data are in DBeaver PRO
only, not in Community.

Written 2026-11-29. Status words as in `PARITY.md`.

## DBeaver has it, TOra does not

| Area | DBeaver | TOra | Effort |
|---|---|---|---|
| Import of Toad connections | Reads the XML file Toad exports its connections to (`ConnectionHierarchy`, Oracle entries: host, port, SID or service, user, alias, SYSDBA and the like) | Imports from SQL Developer, SQuirreL SQL and TOra 3; not from Toad | small |
| Scheduler | Jobs and programs in the tree with their arguments; run a job (`DBMS_SCHEDULER.RUN_JOB`); the job's run log; the job's DDL | None (Toad's Administer, Scheduler is listed as missing in `PARITY.md`) | medium |
| From a package spec to the body | From a procedure in the spec to its code in the body | None; the outline lists members of the file shown | small to medium (the parser knows both) |
| Recycle bin | `USER_RECYCLEBIN` or `DBA_RECYCLEBIN` listed in the tree; no restore or purge | None | small; TOra could go further: restore (`FLASHBACK TABLE ... TO BEFORE DROP`) and purge |
| Materialized views | Their own node; refresh as a task | Extracted as DDL; no tab of their own, no refresh | small |
| Table maintenance | Tasks on chosen tables: gather statistics (tables, indexes), truncate, validate structure, enable or disable all triggers, refresh materialized views | Analyze, truncate, enable or disable one constraint or trigger; no validate structure, no "all triggers" | small |
| OS authentication and wallets | OS authentication as a login method ("/" with no password) | trotl always logs in with a user and password (`OCI_CRED_RDBMS`). A "/" login, for OS authentication or for a wallet's password store, needs `OCI_CRED_EXT`, so neither can work today. `PARITY.md` says wallets "may work"; that is wrong | small |
| Language per connection | NLS language and territory chosen per connection | Only from `NLS_LANG` in the environment, for all connections | small |
| RAC | Sessions from `GV$SESSION` with the instance, long operations from `GV$SESSION_LONGOPS` | Sessions from `V$`: on RAC only the instance connected to; wait chains already use `GV$` | medium; matters only on RAC |
| Advanced queues | Queues in the tree, created from a dialog | None in the browser (trotl has AQ support) | small to medium; few users |
| Java in the database | Java classes in the tree | None | small; few users |
| Running a script in SQL*Plus | Hands a script to the client's `sqlplus` | Runs scripts itself by SQL*Plus's rules; no hand-over | small; useful for scripts with SQL*Plus commands TOra does not know |

## AI

Read from `plugins/org.jkiss.dbeaver.model.ai` (Community). DBeaver calls a
model service itself: OpenAI with a base URL of choice (so any
OpenAI-compatible server, such as llama.cpp's `llama-server`, vLLM or LM
Studio), Ollama, and a ChatGPT account (subscription) through the sign-in
Codex uses. Claude is reachable only with an API key; a Claude subscription
cannot be used. It is a chat about the schema; the model does not compile,
run or fix code by itself.

TOra runs the user's own agent program (Claude Code, Codex, Copilot CLI and
others) under the user's own login, and gives it TOra's tools, including the
write-compile-fix loop. A local model can be reached through an agent that
supports one; TOra has no direct model connection, by design (no API keys).

### DataDam MCP (DBeaver's MCP server)

In the Community source (`plugins/org.jkiss.dbeaver.model.datadam`), release
date 2026-12-21 in its manifest, so in the release after the one read here.
DBeaver keeps a WebSocket to its cloud service (`datadam.cloud`) open while
the user is signed in with a DBeaver account; AI clients connect to the
hosted MCP server, and requests are relayed to the desktop, which runs them.
Queries and results pass through DBeaver's servers. Each connection is opted
in by a check box ("Allow access to this connection via DataDam MCP"). Its
tools are generic: list projects, connections, catalogs, schemas, tables;
table details; connection info; execute DQL, DML, DDL, DCL.

TOra's MCP server is local (stdio, started per session), needs no account,
and sends nothing to a third party; its tools are Oracle's (compile with
errors on editor lines, plans, the local index, scripts with DBMS_OUTPUT,
TOra's own actions), with the connection type as the ceiling. Ideas taken
from DataDam, not built: offer TOra's tools to an agent run outside TOra
(a "copy MCP setup" item; the server already reaches the running TOra over a
local socket), and a per-connection switch that keeps the assistant away
from a connection entirely.

## Even

| Area | Note |
|---|---|
| DDL from `DBMS_METADATA` | Both set the same transform options (storage, tablespace, segment attributes, constraints, referential constraints, terminator). TOra also has generators of its own |
| Killing a session | Both offer disconnect (after the transaction or at once) and kill (at once or not). TOra also kills through a procedure for users without ALTER SYSTEM |
| Locks | DBeaver: waiting and holding sessions from `V$SESSION.BLOCKING_SESSION`. TOra: locked objects and wait chains (`GV$WAIT_CHAINS`), which also show chains longer than two |
| Compiling PL/SQL | Both compile and read `ALL_ERRORS` |
| Users, roles, profiles, privileges | DBeaver in the tree, TOra in the Security tool |
| Oracle data types in the grid | DBeaver has handlers for XMLType, BFILE, REF CURSOR, object types and time zones. trotl covers XML, LOBs and BFILE, REF CURSOR, collections, AnyData, spatial types, intervals and time zones. Neither knows the 23ai types (see `PARITY.md`) |

## TOra has it, DBeaver's Oracle support does not

- The plan a statement really ran with (`DBMS_XPLAN.DISPLAY_CURSOR` by SQL ID),
  plan history and the AWR report. DBeaver's planner runs `EXPLAIN PLAN`
  only; it uses `DISPLAY_CURSOR` only in the session view.
- DBA screens: Storage (create and alter tablespaces and files), Server
  Tuning, SGA Trace, Wait Events with charts, Rollback and Undo, the Backup
  Manager, Invalid Objects, Temporary Objects.
- The PL/SQL Profiler and the Unit Tester.
- Schema extract and compare (being proven).
- The formatter on a full PL/SQL grammar, checked on 72,610 statements.
- Completion from a local index of the schema, with join suggestions.
- The QueryModel join graph.
- Line numbers counted per statement, as Oracle counts them in its errors.
- Toad's keys and Toad's Data tab (post, commit, rollback per tab).
- The AI assistant that writes, compiles and fixes PL/SQL by itself.

## Suggested shortlist

In order of what they give an Oracle user for the work:

1. **Import of Toad connections.** Small, and every user coming from Toad
   needs it on day one.
2. **OS authentication and wallets.** Small, and it corrects a wrong entry
   in `PARITY.md`. Wallets are common where passwords may not be typed.
3. **From spec to body and back** in the PL/SQL editor. Daily work for a
   PL/SQL developer.
4. **The scheduler:** jobs, programs, run now, run log. Medium; Toad has it
   and a DBA uses it every week.
5. **Recycle bin with restore and purge.** Small, and better than DBeaver,
   which only lists.
6. **Materialized views and table maintenance:** refresh, validate structure,
   all triggers on or off. Small.
7. **Language per connection.** Small.
8. **RAC in the Sessions tool,** if RAC databases are in use.
