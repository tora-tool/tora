# 4.0 beta: checklist

What stands between the tree and the first beta. Since 2026-12-14 the tree
is **frozen for new features**: until the beta is out, work is limited to
the lists below. The decisions are Mark's; where a line says "proposed",
it is a proposal.

Rewritten 2026-12-14 at version 4.0.0-alpha.11 plus the local work that
follows it. The tables further down ("The Oracle advantage" and after)
are the feature status of 2026-12-09, brought up to date where it changed.

## The freeze

Allowed until the beta:

- fixes for the defects listed here, one commit per defect, each with a
  smoke step or unit test that fails without the fix;
- tests for what has none, and runs on the platforms and database
  versions that are owed;
- help pages, release notes, packaging and signing.

Not allowed: new tools, new screens, new assistant tools, new options,
redesigns. A new idea goes to "After the beta" at the end of this file.
A defect found on the way is added to list A, B or C before it is fixed.

Interruptions (Mark, 2026-12-18): a crash, data loss or a wrong result
found while other work is under way is fixed at once. Anything else gets
one line in list B or in `docs/IDEAS-4.1.md`, and the work in hand goes on.

Out of the beta altogether: Top Activity (local branch, for Ivan to take
further), the second stage of the assisted import, and everything under
"After the beta".

## Agreed work before the beta

Three pieces of work were agreed after the freeze (Mark, 2026-12-16,
2026-12-17 and 2026-12-19), each to a design note reviewed before code:

| Work | Status | What is left |
|---|---|---|
| Statement splitting on the grammars' lexers (F9, Step, Format, the margin; `docs/STATEMENT-SPLITTING.md`) | done, frozen 2026-12-18 after two clean reviews | nothing; a new case is a defect like any other |
| Result store, stage 1: PostgreSQL results read to their end in the background, kept in memory or a temporary file (`docs/RESULT-STORE.md`) | done, accepted by the reviewer 2026-12-19 (pass 56); in alpha.13; built: the store, rows read through libpq, the background reading and its four limits in Preferences, the line under the result, rows kept after Stop, the pause of a statement that may have written (Read Remaining Rows, Keep Changes / Skip Remaining Rows, Cancel and Undo; Stop pauses a skip), Commit and Rollback while rows are read (one waiting request with Cancel, a waiting Rollback before auto commit), new statements refused while a choice waits, rows are skipped or a changing statement's rows are read, a commit refused at the end said as the outcome, Close Result, the `pg_notify` limit in the help; sanitizer runs clean on PostgreSQL, MySQL and Oracle | nothing |
| PL/SQL Debugger from the SQL Editor: debug the PL/SQL block or CALL at the cursor (toolbar, right-click, one key), handed to the debugger window halted at its first line; plus easier ways in (a Debug entry on a routine's right-click menu in the Schema Browser, hints in the SQL Editor and the empty debugger window). Asked for after a tester's report (#172, B20) | done, accepted by the reviewer 2026-12-19 (pass 59); design note `docs/DEBUG-FROM-EDITOR.md`; smoke steps on 26ai and 19c | nothing; in alpha.13 |
| Result store, stage 2: exports read from the store | done, accepted by the reviewer 2026-12-19 (pass 62, after the fixes of passes 60 and 61); "Stage 2 as built" in `docs/RESULT-STORE.md`; ctest `exportsink`, smoke `TORA_SMOKE_ONLY=storeexport` (PostgreSQL) | nothing; in alpha.13 |

## Alpha.14: the workspace

Alpha.14 is the release of the new workspace (the "Flow" look: one top
row, a left column with the connections tree, the Query Model and the
files, the tools as tabs, the assistant at the right) and of what was
built with it: the Test tab for one routine, the table menus of the
connections tree, the Log tab, the assistant's tools for the window and
the debugger. It is published when every line below is done or written
into its notes as a known limit.

### Screens

Each screen is agreed from pictures of the running program, one at a
time, before any suite is run on it.

| Screen | State |
|---|---|
| Top rows, left column, tabs, SQL Editor with its row and result tabs | built, in daily use |
| Connections tree (objects, columns, menus), Query Model, Files | built, in daily use |
| Light and dark | built; the switch while running needs a look on each platform |
| Schema Browser | built, to be reviewed |
| Grids in every tool | built, to be reviewed |
| PL/SQL Editor row, PL/SQL Debugger row and its Log tab | built, to be reviewed |
| Test tab for a routine | built, to be reviewed; open: its own session or the editor's |
| Toolbars inside the tools | built, to be reviewed |
| Import Table Data | built, to be reviewed |
| Preferences | fits a window 1024 wide; no pass over its looks |
| Server Tuning's pages | built, to be reviewed |
| Storage Manager and Security Manager dialogs | built, to be reviewed |
| Connection dialog | built, to be reviewed |
| Assistant panel's header | built, to be reviewed |
| SQL Editor: the line under the result, the Chart page | built, to be reviewed |

### Before the tag

1. The tester's rounds on the installed build closed: each finding fixed,
   or left with its reason.
2. The screens above reviewed and the open decisions taken.
3. The reviewer's adversarial pass over the finished screens: sizes down
   to 1024 by 768, light and dark, long names, empty and failing states.
4. The smoke test's look steps brought up to the workspace (four still
   expect the layout before it), and the steps that read the SQL
   Editor's tabs run with the Log tab there.
5. Full suites on Linux under each look: Oracle 26ai and 19c, MySQL,
   MariaDB, PostgreSQL. Identical results under every look.
6. Windows and macOS: a first build and the look steps early, before the
   last screens, since the workspace has never run there; the full
   suites before the tag.
7. Help pages read against the new screens; the changelog brought to
   what a user of the last release needs to know.
8. The release test rule, on the installed files.

### Known, to fix or to write into the notes

- After the assistant compiles a unit, the PL/SQL Editor's own list of
  errors is not read again.
- The administrator's policy that keeps row data from the assistant
  stops `sample_rows` and the import tools; `run_query` does not look
  at it.
- A statement margin 0 pixels wide in one step under the workspace: not
  looked into.
- No terminal tab: asked about, left for after the tester's rounds.

## The baseline

- Branch `tora4`, and one release that is the baseline: everything built
  up to the freeze, tested on Linux, Windows and macOS and published as
  an alpha (alpha.12, published 2026-12-17).
- After it, only lists A to D change the code. The beta is tagged when
  list A is empty, list D is done, and each line of list B is either
  fixed or written into the release notes as a known limit.
- A release candidate goes to Ivan first (RELEASING.md, step 7).

## A. Must be fixed before the beta

Defects that can lose or change data, give a wrong result without saying
so, or end the program. "Review" means the code review of 2026-12-14.

None is open as of 2026-12-16 (local commits, not yet reviewed or run on
Windows and macOS).

Fixed since alpha.11 and waiting for the baseline release (each with its
test): the import that sent a batch again after a failed commit; MySQL
sessions pooled with rows pending after `ROLLBACK TO SAVEPOINT`; a session
pooled again after its rollback failed; the assistant's query running
although its read-only transaction could not start; sessions returned to
the pool with a borrower's settings or schema; MySQL temporary tables read
as a commit; PostgreSQL statements read as "only reads" and so committed at
once (`EXPLAIN (ANALYZE) UPDATE ...`, a `WITH` with `--` in a string before
its `UPDATE`: the statement is now read by its tokens); a cleaned copy that
could not be made removing the file it was to replace; MySQL and MariaDB
statements with a comment inside (`ROLLBACK /* */ TO SAVEPOINT`, `CREATE /* */
TEMPORARY TABLE`, and the same inside `/*! ... */`) read as the end of the
transaction; a cleaned copy made after the source file changed, or holding
the rows of an Update whose key matched nothing; "commit every N" overrun
by a batch of more rows; an export of all rows that the user stopped, or
whose reading failed part way, written as if it were the result (a read
that fails after the first rows is now said, not passed over); the import's
file of statements emptied at the start and deleted at a failure.

Fixed on 2026-12-16 from the reviewer's passes 9 to 15 (each with its test;
local commits, the reviewer's reading of them owed): the Data tab writing
to another row after a key was changed, deleting the source of a draft
duplicate, and posting a row that was only added and then deleted; a failed
commit or auto commit reported as done; the import loading a file other
than the one checked, and emptying the table or committing after Cancel; an
Oracle session kept by a value whose conversion failed; LOB cells in a
duplicated row, in the memo editor's Save to file and in a workbook; a
workbook write that failed replacing a good workbook and saying "Exported";
all rows exported after Stop; a result of a multiple of the fetch size
never counted as read to its end; CSV headings and delimiters, the XML
spreadsheet's encoding; changed tabs of the PL/SQL Editor closed unasked,
code opened over a saved sheet or a draft; the SQL Editor's file watch,
recent file over changed text, line ends in UTF-16, and a close canceled
after "Discard".

Fixed on 2026-12-16 from the reviewer's passes 17 to 21 (each with its
test): an import that committed other rows than the ones checked when the
file was changed while the load ran (the load now reads from its own copy,
taken and compared before the table is touched: a later change of the file
changes nothing, and the checked rows are the rows loaded); auto commit in
a selection or a script decided by the statement Execute ran last, and a
refused commit that did not end the run; the duplicate of an Oracle row
turning NULL LOBs into empty ones; a specification and body kept in one
.pls file saved with edits that had been discarded, and a new sheet saved
as .pls; "Replace all" going over its own replacements without end, a
regular expression matching nothing of a length hanging Find, Replace
changing the match after the current one, matches behind letters of more
than one byte not marked; an Oracle CLOB that could not be read written
into a SQL export as the failure's words; MySQL TIME fractions (the driver
in use hands TIME over as text, so the corrected branch was not reached by
a test); the assistant's export of a grid that does not hold the whole
result, now named with its count; in scripts, PostgreSQL nested comments
alone or before a statement, a comment after an Oracle EXEC, and MySQL's
"5--2".

Fixed on 2026-12-18 (local, each with its test): the connection dialog
ending TOra when it went from a PostgreSQL connection to one of another
kind (in alpha.12; fixed in the next alpha, as decided); PostgreSQL rows
given up after the statement had ended on the server (an INSERT ...
RETURNING) left in place though the line said they were undone; auto commit
running at the first rows of a statement still being read; a statement
that returns rows shown behind the Messages tab; the Theme list in
Preferences always greyed out; Claude Code's questions in the chat window
shown as a tool to allow, and answered as not answered.

Fixed on 2026-12-16 from the reviewer's pass 22 (each with its test): Close
All taking a tab that only had the same file name as another for its other
part, and losing its text; a Save that wrote a part with a file of its own
into the other part's file (now refused, the file named); a type's
specification and body not saved as a pair; a PostgreSQL WITH that writes
rows not committed under auto commit; Find Previous staying on one match, a
match without length not left behind, the same text as replacement not
setting its case; an Oracle EXEC cut inside a q'[...]' text; the runner of
all suites passing a run whose process failed after its summary.

Fixed on 2026-12-16 from the reviewer's pass 23 (each with its test): a
WITH that only reads committing what waited when a column or query in it
was called MERGE, UPDATE and the like (the WITH is read by its structure
now); the close of one tab of a pair kept in one file saying that it saves
that tab alone; Oracle nq'[...]' texts cut at a quote or semicolon inside.

Fixed on 2026-12-16 from the reviewer's pass 24 and a decision of the
maintainer (each with its test): PostgreSQL opens a transaction before
every statement, as psql does with AUTOCOMMIT off, where it had opened one
only for what its own scan of the text took for a change (a function that
writes, called from a query, was committed at once and could not be rolled
back); a transaction opened for a query is ended when the server says that
nothing was written in it. Whether a WITH writes, for auto commit, is read
from the tokens of the MySQL and PostgreSQL grammars: a "#" comment, an
Oracle q'...' text and a WITH inside a WITH had been misread.

## B. Fix, or ship with a line in the notes

Wrong or awkward, but nothing is lost. Each is fixed if it is small, else
named under "Known limits" in the beta's notes.

| # | Item | Where from |
|---|---|---|
| B1 | Stop can hold the window up to eleven seconds for one statement that does not answer | 1 s inherited, 10 s 4.x (review M2) |
| B2 | The pool's lock is held while a session logs in or rolls back, so one slow login holds every other statement of the connection | inherited (review M1) |
| B3 | Export builds the whole output as one string and waits in a busy loop | inherited (review M5) |
| B4 | An error in the status line disappears with the next click; it does not stand out | 4.x |
| B5 | The assistant's `running_statement` names a "blocker" for waits that are not lock waits | 4.x |
| B6 | Oracle: a commit or rollback that fails marks the session "ask again"; no test provokes it | 4.x fix, untested path |
| B7 | A VECTOR column through an Oracle client older than 21 opens as a CLOB; binary JSON (OSON) has no test | 4.x |
| B8 | Cluster databases (GV$ views, kill by instance): written, never run on a real cluster | 4.x |
| B9 | Debugger over JDWP: DBMS_OUTPUT is shown at the end of the run only; a CLOB shows its first 127 characters | Oracle's limits |
| B10 | MySQL: DATETIME(6) shown to the millisecond; a CALL cannot say whether it committed | Qt's driver; MySQL |
| B11 | Data tab: some databases give no ORA_ROWSCN for many tables; TOra falls back, the cause is not known | 4.x, fallback built |
| B12 | The local indexer holds whole result sets while it builds | 4.x (review M4) |
| B13 | Smoke test steps that have failed once under load and passed on a rerun are to be made to wait on their condition, not rerun | tests |
| B15 | Local index: when a schema fails in a refresh the message says the index is as it was, though schemas before it were already written | 4.x (reviewer M2) |
| B16 | Local index on Oracle: an object that turns INVALID with the same LAST_DDL_TIME is not seen as changed by a refresh | 4.x (reviewer M3) |
| B17 | Local index: "Local index deleted." is said without looking at whether the file could be removed | 4.x (reviewer M4) |
| B18 | Assistant chat: four questions from Claude Code make a dialog taller than a 1080-pixel screen; the choices should scroll with the buttons fixed below | 4.x (reviewer, pass 53) |
| B19 | Assistant chat: two questions with the same wording share one answer, since Claude Code keys answers by the question's text; TOra should say so and send the agent a request for distinct wording | 4.x (reviewer, pass 53) |
| B20 | PL/SQL Debugger: a tester (issue #172) found starting it "not straightforward" and wants to start from the PL/SQL Editor or the Schema Browser, which already have a Debug button (alpha.12: only after the Preferences switch and a restart); see what got in the way before changing anything; offered to the tester: a right-click entry and a hint in the empty debugger window; asked which engine and Oracle version. In alpha.13 (published 2026-12-19, tester told on #172): Debug from the SQL Editor (F11) and on the Schema Browser's right-click menu, the debugger on by default. The tester answered: DBMS_DEBUG on Oracle 19, and sent pictures of the way of working they want: a Test entry on one routine, a window with the call, a grid of parameters, a run with or without the debugger and DBMS_OUTPUT beside it. That is the Test window in `docs/PARITY.md` (with run results, per-run statistics, profile and trace), planned for alpha.14 or alpha.15, designed by the reviewer | tester, 2026-12-19 |

## C. Recorded, after the beta

Structural concerns. Each is real; none is to be started before the beta,
because each touches much inherited code and would itself need a full
round of testing.

| # | Concern | Note |
|---|---|---|
| C1 | One thread per database session, owned by the session: login, statements, keep-alive, cancel and close all run there | review H1, H4, M1, M2; plan in writing for Ivan before any code |
| C1a | Qt's MySQL and PostgreSQL drivers ask that a session be used only by the thread that opened it. TOra's pooled sessions are opened by whichever thread borrows first and used by a thread per statement, as they always were; C1 is the fix. See [CONNECTION-OWNERSHIP.md](CONNECTION-OWNERSHIP.md) | reviewer, A5 rounds 2 and 3 |
| C1b | Ending idle sessions of an unreachable server holds Disconnect, and the exit question, for the driver's network timeout; closing the import window waits for its worker | inherited; with C1 |
| C2 | Run Script and export as operations the window observes, in place of loops on the interface thread with nested event loops. Includes preparing a script once on a worker thread: cancelable, values passed in, the checked list reused, stale results dropped, tested with a barrier (a script that sets sql_mode by an expression costs about 7 s per MB on the interface thread today) | review N3, F9 pass 50 |
| C3 | One statement classifier per dialect on the existing lexers, used by the providers, the assistant and session pinning (A1 is its first part) | review Step 1 |
| C4 | The worksheet's second parser thread, whose result nothing uses | review M6; upstream code: on the list for Ivan |
| C5 | Errors reported from worker threads during pool cleanup: the path to the message window is not traced | review N2, a question |
| C6 | The debugger's two sessions on the same mechanism as C1 | |

## D. Testing owed before the beta

| # | What | State |
|---|---|---|
| D1 | Windows and macOS: full suites of everything since alpha.11 (session pinning, questions that no longer block the chat, JSON through an old client, the cleaned copy, the fixes above) | not run |
| D2 | Oracle 19c server with a 19c client, on Linux and Windows | Linux run for the JSON change only |
| D3 | Sanitizer build (address, undefined behavior): all suites at the baseline | last full run 2026-12-06 |
| D4 | Tools with no test of what they do: DB Extraction (a real extraction), Project Manager (create, save, reopen), PL/SQL Profiler and PL/SQL Unit Tester (need a test schema of their own) | Profiler and Unit Tester wait for the test login |
| D5 | Tests the review asked for and that are not written yet: A1's two statements, an aborted export leaves no file, a disconnect under a statement that does not return (under the sanitizer): done with the connection-ownership steps | with A1, A2 |
| D5a | Tests the reviewer found too weak: the failed-commit case with a commit that reached the database and whose answer was lost; the failed-rollback case with a row really pending; steps that wait a fixed time where they should wait for a result; import fixtures dropped by a fixed name before the run has made them | open |
| D5b | Paths of the 2026-12-15 fixes that no step provokes: a PostgreSQL session that cannot be put back on its schema, other than before a definition (there a step makes it fail); a PostgreSQL session lent again from the pool after one of the transaction cases (the test discards them); RELEASE of a savepoint by the other spelling of its name (nothing a user sees depends on it); a second statement registered while a Session-menu cancel is on its way, and another loan going on meanwhile; an error of an assistant query that arrives between the limit and the stop; a worker's error with the driver's statement still on the session; an index file of another identity that cannot be deleted; two logins of one database, live; an error after the first rows on MySQL or MariaDB (measured 2026-12-16: a statement that fails after 3,000 rows in the mysql client fails as a whole when TOra runs it, with a bound value or without, since Qt's driver reads the result at execution; the error is said and no row is shown, so the provider's handling of a late error stays unreached); Oracle LOB values still held when TOra exits, or held by a memo editor after their grid is gone (the step keeps them in a list); an Oracle session kept at the database by values read on another thread than the one that drops them; the Stop button on a large PostgreSQL grid with a change waiting (covered through a query given up, not through the button) | open; the reviewer's isolated checks cover the first five |
| D5c | Paths of the 2026-12-16 fixes that no step provokes: the import's own copy that cannot be made (a full disk), or is changed by another program while the load reads it; a refused auto commit inside Run Script (F5: the selection is the path tested) and a real deferred constraint there; the two parts of a TYPE in one .pls file, parts first saved to separate files, and a pair save whose write fails; Replace through its shortcut, backward search, and whole-word or regular-expression replacement beyond `^`; a CLOB read that really fails on a live database during a SQL export (test points stand in), the file a refused export leaves alone (the refusal is tested, the file by the export dialog's other steps); a QTime with milliseconds from a MySQL driver that delivers one; the assistant's partial export through the MCP tool itself (the function under it is tested) and as an XML spreadsheet; an Oracle LOB that cannot be read during a workbook export on a live database (a stand-in in the unit test); the Data tab's Delete key (the toolbar's function is the one tested); a memo Save whose read fails after the first piece, or whose write comes up short; a batch that stores fewer rows than sent on Oracle, MySQL and MariaDB; a commit whose answer is really lost; Disconnect and Quit with changed tabs in the PL/SQL Editor; the XML spreadsheet written with a file encoding other than UTF-8 set (two lines, read; the formatter is tested); replacing a file and the file watch on Windows and macOS; of pass 22: three or more tabs with one file name, a pair whose specification has the file of its own, Save As of a pair over that; a WITH that writes under Run Script (F5); Previous through the search bar's button; the other bracket kinds of q' in an EXEC; the suites' runner with a real suite that fails after its summary; of pass 23: a WITH inside EXPLAIN ANALYZE, WITH ... DELETE on MySQL live, the single close of a TYPE pair and one whose save fails; of pass 24: MySQL with ANSI_QUOTES set in the session and versioned comments of an older server (the newest version is assumed), PostgreSQL through PgBouncer in transaction mode, a session lost between a query's rows and the question whether it wrote, pg_advisory_xact_lock and set_config(..., true) from a plain query (given up when the query ends, as before) | open |
| D5d | MySQL `sql_mode`, what no step provokes or the code does not cover: a session whose `sql_mode` cannot be read (the assistant then reads a text every way and refuses what any reading refuses; auto commit commits a WITH only when it writes in every reading), tested by unit tests only; a script whose rest cannot be cut before a statement has run is stopped there by Run Script only when the mode is then unknown too (unit tests and one step with a mode set by an expression; the stop itself is not provoked through the window); the statement at the cursor and the margin's numbers are cut by the script splitter for every database, with a blank line ending a statement only between statements (steps on all databases for Execute, Step and Format; a block counts as finished when it ends in `END;`, so a blank line right behind an inner `END;` still cuts it there and the server refuses the part; Step past a refused statement, Explain and Describe at a refused statement, text with CR LF line ends and the margin's numbers for these cases have no step) and by the tab's mode (one step for the statement; the margin is numbered again only when the text changes, so after a mode change it shows the old cut until then); the refusals where the mode is unknown and a statement's end depends on it (Execute, a selection, Run Script from its first statement) have unit tests of the cut only; the script step for a mode set in an executable comment passes with the old code too, since the driver sends a merged pair as it is, and the unit tests are its control; a mode changed inside a stored routine or by a trigger is read again after every statement that is no plain INSERT, UPDATE, DELETE or REPLACE, so one changed by a trigger of such a statement is not seen | open |
| D5e | PostgreSQL definitions inside the transaction, what no step provokes: the backend ids of a tool's session and the observer's are not compared (a pool session is rolled back when given back, and the look is repeated after the connection is quiet); a concurrent index build depends on no grid of TOra holding unread rows (the steps read them to the end first; the result store ends that); a failing auto commit after a definition is provoked for a row change only; Server Tuning's ALTER SYSTEM and the Schema Browser's drop actions are covered by the provider's refusal and commit rules, not by a step each | open |
| D6 | Every tool opened on every database (`TORA_SMOKE_ONLY=audit`): rerun at the baseline, differences from 2026-12-14 looked at | run once |
| D7 | Installed-package tests of the baseline and of the beta, by the release test rule below | every release |
| D8 | By hand, by Mark, with the assistant leading: the list in [HAND-CHECKS.md](HAND-CHECKS.md), on the installed build in the look that ships | after the alpha.14 look settles |
| D9 | A tester round on the installed baseline, from a written brief | open |
| D10 | Agents other than Claude Code (Codex, Copilot CLI, Gemini CLI, Antigravity, Grok): untried; said so in the notes unless someone has one | open |

## The release test rule

Decided 2026-12-20. Every file to be published is installed the way a
user installs it (a fresh container of its system for a Linux package)
and run from the installed copy, never from a build tree. Each one gets
one of two checks:

- **Full suites:** the whole smoke test against Oracle, MySQL, MariaDB and
  PostgreSQL. A package gets them when its Qt version, or a database
  client library it links (libpq, the MariaDB or MySQL client), differs
  from every package already given the full suites in this release. The
  all-users Windows installer and the Mac download always get them.
- **Packaging check:** TOra starts, connects to each database, runs a
  query, exports a result, logs in with a saved password, and is installed
  as an upgrade over the release before. Every other file gets this.

Rotation: a file that got only the packaging check in one release gets
the full suites in the next.

Each release adds its row below: which files got which check, and the
versions that decided it.

| Release | Full suites | Packaging check | Deciding versions |
|---|---|---|---|
| alpha.13 | every file: six Linux packages (MySQL, MariaDB and PostgreSQL in full, Oracle with the debugger steps), both Windows installers and the zip, the Mac download | none (the rule came after) | |

## E. Release tasks for the beta

| # | Task | State |
|---|---|---|
| E1 | Windows signing with the production certificate | waits for the certificate; the beta does not wait for it |
| E2 | Help pages for everything changed since alpha.8; pictures retaken on a neutral sample database | partial |
| E3 | Release notes with "Known limits" from list B | open |
| E4 | README status table and PARITY.md brought to the baseline | open |
| E5 | First start without an Oracle client: today TOra starts and fails on connecting. A one-sentence dialog with a link was planned | **decision for Mark**: it is a small new screen, so under the freeze it moves after the beta unless he keeps it |
| E6 | The PL/SQL debugger is on by default with DBMS_DEBUG as its engine; JDWP is a choice in Preferences | decided |
| E7 | The jdwp entries on the development test databases removed when the debugger work is over | open |
| E8 | Release candidate to Ivan, a few days, then publish | RELEASING.md step 7 |

Status words:

| Status | Meaning |
|---|---|
| done | Built, and exercised against a database: by the smoke test (`tora --smoke-test`, on Linux, Windows and macOS) or by hand. "Unseen" means nobody has used it in the running program yet. |
| partial | Part of it is there; what is missing is named. |
| missing | No code for it. |

Effort, as in PARITY.md: small (a day or two), medium (about a week),
large (several weeks).

## The Oracle advantage

| Item | Status | What is there, what is not | Effort left | Beta or 4.1 |
|---|---|---|---|---|
| PL/SQL compile errors in place | done | The PL/SQL Editor compiles and marks errors from `ALL_ERRORS` (fixed 2026-11-30: it compiled nothing); the assistant's compile loop used by Mark. The editor's own Compile button is unseen | small (a look) | beta |
| Invalid objects and recompile | partial | The tool opens on every Oracle smoke run; listing and recompiling never checked | small | beta |
| Dependencies | partial | Browser tab, one level; never checked against a database | small; a tree over levels: medium | beta (one level); tree 4.1 |
| Sessions | partial | Oracle Sessions tool opens; kill and the detail tabs unchecked. MySQL, MariaDB and PostgreSQL Sessions screens built and smoke-tested, unseen | small | beta |
| Locks and waits | partial | Locked objects, wait chains, Wait Events: open, unchecked | small | beta |
| Tablespaces and files | partial | Storage Manager: three smoke steps; the create/alter dialogs need DBA rights and were never run | small | beta |
| Undo | missing | The Rollback Segments tool is in the source but on no menu (it has opened for no connection since 2013) | medium | 4.1 |
| Users, roles, grants | done | Security Manager on all four databases, five smoke steps each; GRANT owner fixed in the audit. Unseen | small (a look) | beta |
| Plans | partial | Explain plan smoke-tested on MySQL and PostgreSQL (EXPLAIN FORMAT=JSON, EXPLAIN (FORMAT JSON)); Oracle explain and `DISPLAY_CURSOR` by SQL ID unchecked since the port | small | beta |
| Optimizer statistics | done | Statistics Manager, five smoke steps per database | none | beta |
| Schema compare and extract | partial | The tool exists, "to be proven"; report mode not built; must not use `DBMS_METADATA_DIFF` (Change Management Pack) | medium | 4.1; until then label it or leave it out of the menu |
| Data Pump | missing | | medium | 4.1 |
| SQL*Loader | missing | | medium | 4.1 |
| Multitenant (CDB/PDB) | missing | Container not shown; DBA screens use `DBA_` and `V$` | small for the container name in the status bar; medium for the screens | after the beta (freeze) |
| Types of 23ai and 26ai | partial | NUMBER, timestamp and 23ai type fixes in trotl (2026-11-30); smoke "edit types" steps; VECTOR gave ORA-24822 with the macOS client; BOOLEAN, JSON, domains, annotations in the browser and in DDL unchecked | medium | beta: every type at least shown in a grid without an error; the rest 4.1 |
| Connecting | partial | Direct and alias logins, SYSDBA and its like work; TNS_ADMIN search order; wallet password store and OS login missing (trotl always logs in with a password); proxy users unchecked | small for wallet and OS login | 4.1, unless a beta tester needs a wallet |

## Parity with the commercial Oracle tools

| Item | Status | What is there, what is not | Effort left | Beta or 4.1 |
|---|---|---|---|---|
| Formatter (SQL, PL/SQL, DDL) | done | Oracle, MySQL and PostgreSQL formatters checked on large corpora (none changed in meaning, none unstable). Unseen in daily use | small (a look) | beta |
| Code completion | done | Mark tested columns, aliases, members, parameters, joins (2026-11-28). PL/SQL scope, snippets and lookups off the UI thread are not built | medium for the rest | beta as is; the rest 4.1 |
| Keys as in Toad | done | F9, F5, F4, Ctrl+E, Ctrl+Enter; selectable. Unseen | small (a look) | beta |
| PL/SQL debugger | done | DBMS_DEBUG and JDWP engines, fallback, window, keys, Test Debugging; smoke steps on all three platforms. On by default, engine DBMS_DEBUG unless JDWP is chosen in Preferences | none for the beta | beta |
| Export | done | Text, CSV, HTML, SQL, Excel XML, real .xlsx on all three platforms (libxlsxwriter: vcpkg, Homebrew, the distribution): headings optional, long numbers as text, control characters left out and texts past 32,767 characters cut (both said), binary data as hexadecimal, LOBs as their text, hidden columns left out | - | - |
| Import (CSV, .xlsx) | done | Import Table Data and the assisted import (first stage) built; smoke steps on all four databases and three platforms. A cleaned copy of what was loaded can be saved. Fix-it file and recipe replay are stage 2 | none | beta |
| Visual query builder | missing | QueryModel draws a query, does not edit one | large | 4.1 |
| Tuning advice | missing | Planned through the assistant, without the Tuning Pack | medium | 4.1 |
| Local index | done | Built against a schema of 9,275 objects (2.7 s); smoke step; completion and the assistant read it | none | beta |
| AI assistant | partial | Claude Code in the terminal (Mark's demo) and in the chat window; Codex, Copilot CLI, Gemini CLI, Antigravity, Grok untried (none installed here) | small per agent, if someone has one | beta, with the untried agents said to be untried |
| Menus beyond Toad's (table in PARITY.md) | partial | Each missing entry is a feature of its own | varies | 4.1 |

## MySQL, MariaDB, PostgreSQL

| Item | Status | What is there, what is not | Effort left | Beta or 4.1 |
|---|---|---|---|---|
| Steps 1-7 of the plan (basics, Data tab editing, completion, explain, assistant tools, grammar and formatter, DBA screens) | done | Smoke on all three databases on Linux, Windows and macOS, from installed packages at each release; tester rounds passed. The DBA screens (Sessions, Server Tuning, Statistics, Security) are unseen by Mark | small (a look) | beta |
| Known limits | partial | DATETIME(6) shown to the millisecond (Qt's driver); a MySQL CALL cannot report whether it committed | | named in the notes |

## After the beta

Undo for automatic undo management; schema compare and its report mode;
Data Pump and SQL*Loader front ends; multitenant DBA screens and the
container name in the status bar; 23ai/26ai types beyond display (browser,
DDL); wallet, OS and proxy logins; the rest of code completion; visual
query builder; tuning advice; the menu entries of Toad's that TOra lacks;
translations; the second stage of the assisted import; Top Activity;
running a script in SQL*Plus; search in the extraction tool; an SSH
tunnel; an expandable view of object types and collections; the concerns
of list C.
