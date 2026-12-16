# PostgreSQL results fetched in the background

Design note. Nothing of it is built. It is to be reviewed before code is
written.

## The defect

Since every PostgreSQL statement runs in a transaction, a query's
transaction lasts until its last row has been read. TOra reads rows as the
grid asks for them, so a grid left on its first page keeps a transaction
open on the server:

- the tables it read stay locked against `ALTER TABLE`, `DROP`, `TRUNCATE`
  and `VACUUM FULL` from every other session;
- a server with `idle_in_transaction_session_timeout` closes the session;
- nothing else can run on that session: libpq sends the rows one by one, and
  a second command on the connection discards the rows not yet read.

A transaction that only read can be ended the moment the server has sent
its last row. What stands in the way is that the rows have to go somewhere.

## What is proposed

The rows of a query are read from the server as fast as they come, on the
thread that ran the statement, without waiting for the grid. They go into a
**result store**: memory up to a limit, a temporary file beyond it. The grid
reads from the store. When the last row is in the store the statement is
over on the server: TOra asks whether it wrote anything and ends the
transaction if it did not, exactly as it does today when the last row is
read.

```
server -> worker thread -> result store (memory, then file) -> grid
              |                                   |
              +- last row: end the transaction    +- rows on request, as today
```

### Where it sits

In `toEventQueryWorker`, which already owns the statement and its thread,
with the store as a class of its own in `src/core` (`toResultStore`). Not in
the PostgreSQL provider, and no new thread:

- the driver's statement object is used by one thread from start to end.
  A fetch thread inside the provider would hand a `QSqlQuery` from the
  thread that ran it to another one, which Qt does not promise to support;
- every grid, the Data tab and the export go through `toEventQuery`, so all
  of them get it at once;
- a query read synchronously (`toQuery`) is always read to its end or given
  up at once by the code that runs it, so it needs no store. That claim is
  to be checked for each caller as part of the work, and listed.

The provider says whether a statement wants it (`queryImpl::fetchAhead()`,
true for a PostgreSQL statement whose rows are streamed). For Oracle, MySQL
and MariaDB nothing changes: an Oracle cursor holds no transaction, and Qt's
MySQL driver reads a result whole when the statement runs.

All row-returning PostgreSQL statements are fetched this way, also inside a
transaction the user opened and for statements that wrote (`INSERT ...
RETURNING`, a query calling a function that writes). Their transaction
stays open, as it must, but the session is free: Commit and Rollback work
while the grid still shows page one, where today they would cut the result
short.

### The worker

After the statement ran, the worker sends the column headings and the first
page as today. Then it goes on reading in slices (a few hundred rows, or
about 50 ms) and returns to its event loop between slices, so that a
request for rows from the grid, a Stop or the end of the result's life is
handled within one slice. A request for rows is answered from the store; if
the store has fewer rows than asked for and the server has more to send,
the answer waits for them, as it waits for the server today.

The first rows reach the grid as early as they do now. A slow query shows
its first row when the server produces it.

### The store

One writer, one reader, first in, first out: the grid's model reads each row
once and keeps what it has read, as it does today.

- Up to 16 MiB of rows wait in memory.
- Beyond that the rows are appended to one temporary file and read back
  from it in order. When the reader has caught up, the file is cut back to
  nothing and memory is used again.
- Values are written in the kinds the PostgreSQL provider yields (null,
  text, number, boolean, date and time kinds, bytes). A unit test writes
  and reads back each kind the provider can return, taken from the smoke
  test's "values" table; a kind the store cannot write would make the
  store refuse the result at its first row (see "When it cannot be
  stored"), not write something else in its place.

"Bounded memory" is about the fetch. The grid's model holds every row the
user has scrolled to or read with Read All, as for every database today.
Changing that is outside this note.

### The limit on disk

A user who runs `select * from` a very large table to look at its first
rows must not have the table copied to the disk. So the file has a limit,
1 GiB for each result by default (a setting without a control in
Preferences: `Results/StoreLimitMB`).

At the limit the fetch **pauses**: nothing is lost and nothing has failed,
the rest is still on the server and the transaction stays open. The grid
says so: "Rows still being read; this keeps a transaction open on the
server", with two actions, **Read All** and **Close Result**. As the grid
reads rows the file is cut back and the fetch goes on.

### Temporary files

- Folder: `results` under TOra's cache folder
  (`QStandardPaths::CacheLocation`), not the system's temporary folder:
  on current Linux systems `/tmp` is memory, which would defeat the
  purpose. The folder is made with access for the user only (0700).
- One sub-folder for each running TOra, named by process id and start time,
  holding a lock file (`QLockFile`) for as long as the process lives.
- One file for each result that needed one, created with access for the
  user only (0600) before the first byte is written, deleted when the
  result closes: the grid runs another statement, the tab or the connection
  closes, Stop, Close Result, or TOra ends.
- At start TOra goes through `results` and removes every sub-folder whose
  lock nobody holds: what a crash or a power cut left. A sub-folder of
  another TOra that is running is not touched.
- The rows are on the disk as they came, not encrypted, for as long as the
  result is open. Question 2 below.

### When it cannot be stored

A write that fails, a disk that is full, less than 256 MiB left on the
volume, or a value of a kind the store cannot write:

1. the fetch stops and the statement is canceled on the server;
2. the transaction is settled as for a statement that failed (undone alone,
   or the transaction rolled back when it was TOra's own);
3. the file is deleted;
4. the result is marked failed with the reason and the number of rows
   received: "The result could not be kept: no space left in <folder>.
   12,400,000 rows were received before that; the result is not complete."

The rows the grid already shows stay. The message is the result's error,
shown where a statement's error is shown, and the model's existing failure
mark makes "all rows" exports refuse (below).

### What the grid shows

The worker reports, at most twice a second, how many rows the store has
received and the state: reading, complete, paused at the limit, stopped,
failed. `toEventQuery` passes it to the model and the grid. The SQL Editor
shows one line under its result:

- "2,000 rows shown; 418,000 received, still reading"
- "2,000 rows shown of 1,250,000" (complete: the count is now known)
- the pause text with Read All and Close Result
- the stop or failure text

Other grids (Data tab, Schema Browser lists) show the same text in the
main window's status line while they have the keyboard. They get no new
controls.

### Export

"All rows" exports read through the model, as today: the model asks for the
rest, which now comes from the store and from the server only for what the
store has not received yet. The export is written only when the model has
the complete result. It refuses, writing no file and leaving a file of that
name alone, when the result was stopped, failed, or could not be stored.
Those refusals exist (`toResultModel::failure()`); the store's failure is
one more reason feeding them.

The export still loads all rows into memory before it writes. An export
that writes straight from the store is not part of this.

### Stop, and the end of a result's life

Stop, Close Result, a new statement in the same grid, closing the tab,
closing the connection, ending TOra: the same path.

1. The worker is told between slices. A read that is blocked on the server
   is ended by the cancel request TOra already sends from another
   connection.
2. The statement is ended on the session and the transaction settled as for
   a statement given up: one that had only read leaves none open.
3. The store is closed and its file deleted.
4. Only then is the caller told that the statement is over, so the next
   statement on the session finds it free.

### Errors while fetching

- An error from the server after some rows (a division by zero in row
  5,000, a session closed by the server): the rows before it are given, then
  the error, as today. It is now known as soon as the server sends it, not
  when the grid scrolls there.
- The question whether the statement wrote, or the commit that ends a
  read-only transaction, fails: today that failure is not reported (review
  pass 25). Here it becomes the result's error: the rows are shown, the
  result ends with the error, and the session is given up when its state is
  not known.

### One statement on a session at a time

While rows are still to come from the server, the session takes no other
statement: the provider refuses it ("The rows of the statement before are
still being read on this session") in place of sending it and losing the
rows. With the background fetch this state lasts only as long as the server
is sending, or while the fetch is paused at the limit.

## Alternatives that were looked at

- **Reading up to 16 MiB when the statement runs** (the draft in the
  working tree). The first row waits for the whole result or 16 MiB, and a
  larger result still holds the transaction. Replaced by this.
- **A cursor declared WITH HOLD.** The size of a result is not known before
  it runs, so every query would have to be a cursor. At the commit the
  server writes the whole result to its own temporary storage before the
  first row can be fetched, the planner plans cursors differently, and a
  query that writes cannot be a holdable cursor. It moves the same storage
  to the server, where the user's quota is not ours to spend.
- **A fetch thread inside the provider.** See "Where it sits".

## Tests

Unit tests of `toResultStore` (no database):

- rows in and out in order, in memory only, across the spill, and across
  several spills with the reader catching up between;
- each kind of value written and read back unchanged;
- the file: in the process's sub-folder, access 0600, the folder 0700;
  gone after close;
- a write that fails at a chosen byte, and no space: the store reports it,
  the file is gone, nothing after the failure is given as a row;
- the sweep: a sub-folder without a held lock is removed, one with a held
  lock stays.

Smoke test, PostgreSQL:

- **ALTER TABLE below the old limit**: a result of a few megabytes left on
  its first page; another session's `ALTER TABLE` on its table does not
  wait; the reading session is idle on the server; the rest of the rows is
  still read afterwards, complete.
- **ALTER TABLE above the old limit**: the same with a result of about
  40 MiB: once the server has sent everything, the `ALTER TABLE` does not
  wait, with the grid still on page one. Run on the code before the change
  it fails as a step, with a bounded lock wait, not by a hang.
- **The limit on disk** (limit set to a few megabytes by a test switch):
  the fetch pauses, the line says so, the session is in a transaction,
  another statement on it is refused; Read All reads the complete result;
  in a second run Close Result leaves no transaction and no file.
- **Disk full** (the store's write made to fail after a chosen number of
  bytes by a test switch): the failure text, the rows shown stay, "all
  rows" exports to a workbook and to text refuse and write nothing, no
  file left, no transaction left, the next statement on the session works.
- **Crash cleanup**: a second TOra is started with the smoke test's switch
  to fetch a large result and is then ended without any cleanup; its file
  is there; the next start removes it, and does not remove the folder of a
  TOra that is still running.
- **Stop** while the server is sending (a query that sends slowly): ends
  within a second, "Cancelled.", no transaction, no file, the next
  statement runs.
- **Export of all rows** of a result that spilled: every row in the file,
  counted and with the first and last values checked.
- A query that writes, with unread rows: the transaction stays open, the
  change is not seen by another session, Rollback undoes it while the grid
  shows page one, and the grid then still reads its remaining rows.
- An error in a late row; the settle question failing (by a test switch);
  a session closed by the server during the fetch.
- Closing the tab, the connection and TOra during a fetch: no file left.

The five database suites, the unit tests and a sanitizer run of the
PostgreSQL suite before it is handed over. Windows and macOS: the store's
unit tests and the PostgreSQL suite, because permissions, the cache folder
and deleting an open file differ there.

## Questions

1. **The limit on disk for one result**: 1 GiB proposed. And a limit over
   all results of one TOra, or only the free-space reserve of 256 MiB?
2. **Rows on disk in the clear.** User-only access and deletion at close
   are the protection. An administrator may not want result rows on local
   disk at all: a policy switch (`DisableResultFiles`, with which a result
   above 16 MiB pauses as at the limit) is one more option to build and
   test. Wanted now, or noted for later?
3. **The line under the result** is new on screen. Is the SQL Editor
   enough, with the status line for other grids?
4. PostgreSQL DDL still commits what waits before it runs (review pass 25,
   "policy decision"). Not part of this note; it needs its own answer.
