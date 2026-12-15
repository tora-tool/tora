# 4.0 beta: test plan

How the beta is tested, layer by layer. For each layer: what runs by
itself, what a person does, on which machines, and what is missing today.
"Missing" is the work this plan asks for; none of it is built yet.

Written 2026-12-14, with the freeze of [BETA-CHECKLIST.md](BETA-CHECKLIST.md).
The checklist says what must be fixed; this plan says how we know.

## What exists today

| Tool | What it does |
|---|---|
| Unit tests (`ctest`, about 200) | Lexers, parsers, formatters, script splitting, statement classification, import readers and checks, the cleaned copy, password storage, the debugger's wire protocol, with a fake debug target |
| Smoke test (`tora --smoke-test`) | Drives the real program against a real database, off screen: about 350 steps on Oracle, 230 on MySQL, MariaDB and PostgreSQL. Each fix adds a step that failed before it |
| Tool audit (`TORA_SMOKE_ONLY=audit`) | Opens every tool and every tab on a database and reports what each showed or said |
| Sanitizer build | Address and undefined-behavior checks under the unit tests and the smoke test |
| Package tests | Each release: the actual packages installed on each platform, the smoke test run from the installed copy, upgrade from the release before |
| A tester session and hand use | An assistant that operates the installed program through its own tools, with a person for what needs eyes |

Machines: a Linux workstation (Fedora 45) with Oracle 26ai, and containers
for MySQL 8.4, MariaDB 12 and PostgreSQL 18; a second Linux host (Fedora
46) with an Oracle 19c database; a Windows 11 machine; an Apple silicon
Mac on the current macOS. Ubuntu 24.04 and Fedora 45 package tests run in
fresh containers.

## 1. Matrix

What is combined with what.

| Axis | Covered today | Not covered |
|---|---|---|
| Oracle server | 19c and 26ai, full suite on each | 21c, 23ai as such; a cluster (RAC); a container database seen from the root |
| Oracle client | Linux: the 26ai client, Instant Client 19 (one run). Windows: a full 19c client and Instant Client 23. macOS: Instant Client 23 | Instant Client 21 anywhere; Instant Client 19 on macOS; a 19c client against 19c on Linux as a routine run |
| MySQL | 8.4 | 8.0 (the documented minimum is 8.0.22); 9.x |
| MariaDB | 12 (10.11 once) | 10.11 and 11.4 as routine runs |
| PostgreSQL | 18 | 14 to 17; the documented minimum is not pinned by a run |
| Windows | 11 | **10: no machine** |
| macOS | current, Apple silicon | **the previous release; Intel. The app as built needs the current release** |
| Linux | Fedora 45 (rpm), Ubuntu 24.04 (deb), a build on Fedora 46 | Debian: no package (its ANTLR is too old); other desktops than KDE; X11 |
| Install | fresh install and upgrade for both Windows installers, zip, Mac app, deb, rpm | uninstall checked on Windows only; a downgrade; an install beside a 3.x |

- **Automated:** the suites and package tests above, started by hand per
  machine.
- **Manual:** none beyond starting them and reading the result.
- **Missing, proposed:**
  1. One runner that takes a row of the matrix (server, client, platform)
     and files its result in one table, so a gap shows as an empty cell.
  2. Containers for the minimum versions: MySQL 8.0, MariaDB 10.11,
     PostgreSQL 14 (or whichever we declare).
  3. Instant Client 21 on Linux and Windows.
  4. Uninstall checks for deb, rpm and the Mac app (nothing left but the
     user's settings).
  5. Windows 10 is not tested and not named: Microsoft's support for it
     has ended (decided 2026-12-15). **Decisions for Mark:** the previous
     macOS (set a deployment target
     and build against it, or state the minimum); Debian (stays out).

## 2. Workflows

Two scripted days, each a fixed list of steps with an expected result,
run by hand on the installed program on each platform, and by the tester
session where it can.

**Developer day (Oracle, then repeated on PostgreSQL where it applies):**
connect from a saved login; find a table in the Schema Browser; write a
join with completion; run it, sort and filter the grid; edit two rows in
the Data tab, post, commit; explain the query; format it; write a package
with one error, compile, fix from the marked line, compile; debug one
procedure with a breakpoint and a watch; run a script of several
statements with a substitution variable; export the result to .xlsx;
import a CSV with two bad rows and save the cleaned copy; ask the
assistant to describe a table and to explain the plan; close with
uncommitted work and answer the question.

**DBA day (Oracle; the session, tuning and security parts on MySQL,
MariaDB and PostgreSQL):** open Sessions, find a session by user, read
its statement and plan; create a lock from a second connection, find the
blocker, end it; Storage Manager: create a tablespace, resize a file,
drop it; Security Manager: create a user with a role and a quota, copy
its definition as SQL, drop it; Statistics Manager on one schema; Server
Tuning: read the parameters, change one for the session; Invalid Objects:
recompile; extract the DDL of a schema's tables to a file; stop a query
that runs for minutes.

- **Automated today:** most single steps have a smoke step; none is run
  as a day, in order, in one session.
- **Manual today:** ad hoc.
- **Missing, proposed:** the two scripts written out as checklists
  (expected result per step, a column per platform); a smoke mode that
  runs each day as one sequence in one session, so that state left by one
  step meets the next.

## 3. Scale

| Case | Today | Proposed |
|---|---|---|
| A large application schema (about 9,000 objects, tables of over a gigabyte) | Local index timed once (2.7 s); browsed by hand daily | Timed opening of each browser page, completion delay, DDL extraction of the schema |
| A table of 10 million rows | none | Generated in the test schema: scroll to the end, sort, filter, count, export to CSV and .xlsx (Excel's row limit said), cancel a fetch; memory watched |
| A table of 1,000 columns | none | Grid, Data tab editing, describe, export, import mapping |
| Large LOBs | CLOB and JSON to 400,000 characters; the 64 MB display limit untested | CLOB and BLOB of 100 MB and 1 GB: cell, editor, save to file, export; what is cut is said |
| A script of thousands of statements | Corpora through the splitter and formatter (tens of thousands); Run Script with a handful | Run Script with 5,000 statements: time, memory, Script Output, stop in the middle |
| A query running many minutes | a sleep of under a minute | 15 minutes: window stays live, keep-alive does not disturb it, Stop works, the assistant reports on it |
| Import | 20,000 rows timed | 1 and 5 million rows, each database, with rejects |

- **Automated:** the timed import; nothing else.
- **Missing:** a generator for the big tables (in the test schema,
  dropped by the run that made it); a timing mode of the smoke test that
  records seconds and peak memory per case into a file, compared release
  to release. A few of these take an hour: they run before a release, not
  per change.

## 4. Failures

Expected in every case: a clear message that names what happened, the
window stays usable, the connection recovers or says it is gone, no hang,
no crash, and nothing is reported as done that was not.

| Failure | Today | How it would be provoked |
|---|---|---|
| Network drops in mid-query | none | A proxy between TOra and the database that the test can cut and stall (cut, stall without closing, cut during commit) |
| Session killed from outside | MySQL and PostgreSQL: a step; Oracle: Disconnect of another session only | Kill the editor's own session from a second connection: idle, in a fetch, in a transaction, during an import |
| Database restart | none | Containers restarted under an open TOra; Oracle on a test instance only |
| Expired password, locked account | none | A test login expired and locked on each database: connect, and reconnect of an open session |
| Wrong client | Client search order tested; a client that fails to load not | A folder with a client of the wrong architecture, an incomplete one, one older than the minimum |
| Cancel in mid-fetch | Steps on all four | Add: cancel during a LOB read, during export, during Run Script, twice in a row |
| Disk full during export | none | A small private file system (a loop device or a quota) as the target: export, statement file, cleaned copy, reject file |
| Commit whose answer is lost | Simulated before the commit is sent | A test switch that commits and then reports failure: nothing is replayed, the rows are reported as uncertain |
| Closing TOra or a tab in the middle of each of these | partly | Added to each case |

- **Automated today:** cancel; server-closed sessions on MySQL and
  PostgreSQL; forced failures of commit, rollback and the read-only setup
  by test switches.
- **Manual today:** none.
- **Missing:** the cutting proxy, the small file system, the test logins,
  and a step per row. The reviewer contributes adversarial cases here:
  its first list (pass 1, 2026-12-14) is entered in the checklist.

## 5. Data round trips

Every type through the three paths, compared byte for byte by an
independent client (the database's own command-line tool), not by TOra:

1. shown in the grid and copied out;
2. edited in the Data tab and read back;
3. exported (CSV, .xlsx, SQL statements) and imported into an empty copy
   of the table.

Types per database: every numeric type at its limits (38 digits,
negative scale, binary float and double, NaN and infinity where they
exist), dates and timestamps with time zone and fractional seconds to the
type's precision, intervals, character types with multi-byte text,
combining characters and characters outside the basic plane, empty string
against NULL (they differ per database), CHAR padding, RAW and BLOB with
every byte value, CLOB and NCLOB, BOOLEAN, JSON, XMLTYPE, VECTOR, ROWID,
UUID, arrays, enumerations, bit strings, spatial types. For a type that
cannot make the trip the expected result is a refusal or a warning before
anything is lost, and the type is named in the notes.

File encodings: UTF-8 with and without a byte-order mark, UTF-16,
Windows-1252, line ends, delimiters inside values, embedded line breaks.

- **Automated today:** "edit types" steps for a dozen types per database;
  import steps with dates, numbers, long digits; the cleaned copy's bytes.
- **Missing:** one table per database holding every type at its limits
  (a file in the repository); a round-trip mode of the smoke test that
  walks it through the three paths and compares with the command-line
  tool; a table in the help of what does not round-trip. The reviewer
  contributes values that break things.

## 6. Endurance

One night: three connections (two databases), six tabs, a loop of the
developer day's statements, a Sessions screen refreshing, the keep-alive
on, the assistant asked something every few minutes, one connection
dropped and reconnected each hour.

Recorded every minute: resident memory, threads, open files, sessions of
TOra on each server, cursors open per session on Oracle. Expected: each
flat after the first hour; no session left behind after disconnect.

- **Automated today:** none. A step counts sessions after one disconnect.
- **Missing:** the loop (a mode of the smoke test with a duration), the
  recorder (a shell script beside it), and a pass rule (growth per hour
  below a stated figure). Run on Linux; a shorter run on Windows and macOS
  before the beta.

## 7. People

A manual checklist for outside testers, kept in the pinned "Help test
TOra 4.0" issue and in the repository: install; connect to their own
database; twenty tasks drawn from the two days, each with what they
should see; what to report and how (the issue template, versions of TOra,
client and server, the log). It asks for exactly the things we cannot
see: other client setups, Windows without administrator rights, other
desktops, large and odd schemas, slow networks.

- **Today:** the pinned issue with a short list.
- **Missing:** the checklist itself; a "Copy diagnostics" text testers
  can paste (versions and client path; **a small new function, so under
  the freeze it needs Mark's yes**).

## Order proposed

1. Data round trips (5) and failures (4): they find the defects that lose
   data, and the reviewer is already feeding them.
2. Matrix gaps that cost little (1: minimum-version containers, Instant
   Client 21, uninstall checks).
3. Scale (3), then endurance (6).
4. Workflows (2) and the testers' checklist (7), which are documents
   first.

Each item is test code or a document; none changes what TOra does. Where
a test finds a defect, the defect goes on the checklist before it is
fixed.
