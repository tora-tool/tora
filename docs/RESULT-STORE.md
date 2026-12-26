# PostgreSQL results fetched in the background

Design note, third draft, with the decisions listed at its end. Stages 1 and
2 are built and in TOra since 4.0.0-alpha.13: the store, the reading in the
background with its limits, and exports from the store. Stage 3, a grid that
reads from the store, is not built. Most of the note was written before the
code; the parts marked "as built" say what was made of it, and count where
the two differ.

What changed from the first draft: the store keeps the whole result until
the result closes (it was a queue that forgot what was read); at the limit
for one result a statement that only read is canceled and its rows kept,
and only a statement that may have written waits for the user; the stored
result lives on without the statement and its session; the end of a fetch is one ordered sequence with one outcome;
"all rows" exports read the store directly; Commit and Rollback pressed
during a fetch wait for it, visibly; the work is cut into stages.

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

**The rule this design keeps: a transaction that only read does not wait
for the user to scroll.** It ends when the server has sent the last row, or
when the fetch is stopped or fails, whichever comes first.

A read-only transaction is never left open for the user's sake, at a limit
either. The only statement that waits at a limit is one that wrote: its
transaction is open in any case, and canceling it would undo the user's
change (see "Limits").

## Overview

```
server -> worker thread -> result store (memory, then files) -> grid
              |                    |                         -> export
              |                    +- kept whole until the result closes
              +- last row: seal the store, settle the transaction,
                 release the session, publish the outcome once
```

Three parts, each with one job:

- **the fetch** (in `toEventQueryWorker`): reads rows from the driver on the
  thread that ran the statement and appends them to the store;
- **the store** (`toResultStore`, `src/core`): keeps every row of one
  result, small results in memory, larger ones in files, and gives any
  number of readers rows by number;
- **the handle** the model holds: a shared reference to the store with no
  statement, no worker and no session behind it. The grid scrolls and
  exports from it after the worker has gone and the session runs something
  else.

## The fetch

- On the existing worker thread, in slices, returning to the event loop
  between them. No new thread, nothing handed between threads: the driver's
  statement object is made, read and released by one thread.
- **Asked for, not automatic.** A result that is to be kept asks for it
  when it starts (`toEventQuery::setKept()`), and only the result grids do
  (`toResultTableView` and what derives from it). The assistant's
  `run_query`, which stops at its row limit on purpose, and the local
  index's reads keep today's behavior and are never fetched whole behind
  their back. The provider says whether it applies at all
  (`queryImpl::streams()`: true for a PostgreSQL statement with rows). For
  Oracle, MySQL and MariaDB nothing changes.
- **Synchronous readers** (`toQuery`) are not part of this. One of them
  keeps a partly read result: `toResultView::QueryWrapper`
  (`src/tools/toresultview.cpp`). Its known use is Oracle SQL; as part of
  stage 1 every use of it and of `toQuery` that can run on PostgreSQL and
  stop early is listed, and each is either shown to read to the end at once
  or moved to the kept path. The note does not claim more than that list
  will show.
- A slice does not bound a read that blocks in the driver. Stop therefore
  does not rely on the worker's event loop: the cancel request goes out at
  once from another connection (it exists), aimed at the statement that
  owns the fetch by its backend id and statement number, so that it cannot
  reach a statement that started later.
- **One reader, libpq's own.** Qt's driver gives rows one at a time only
  for a statement without binds. With binds it prepares and executes, and
  the whole result is in the client's memory before the first row is
  given (measured: 128 MiB of rows, 131 MiB of memory and 396 ms to the
  first row, against 0.5 MiB and 1 ms). No preference of the store bounds
  that. A kept result is therefore read by the provider itself, with and
  without binds alike, so that there is one path, one conversion of values
  and one set of tests:
  - sent with `PQsendQueryParams` on the connection Qt holds
    (`QSqlDriver::handle()`), binds as text parameters of no stated type
    (the server infers them as it does today), a NULL as a null pointer,
    placeholders numbered as the provider numbers them today;
  - `PQsetSingleRowMode` at once after the send, and its answer checked;
  - one reader until the terminal result and the null that follows it: an
    error that arrives late is taken there, and the session is free only
    after that null;
  - values converted by the column's type as the Qt path gives them today.
    A fixture of every type the provider knows, NULLs, empty texts and
    values at their limits is read both ways and compared; a difference
    fails the test.
  A statement is never sent a second time. Where the path is not there, it
  is known before anything is sent: a connection whose handle is no
  `PGconn*` keeps no results (today's behavior), and the user is told so
  before a statement runs there: once in the line under the first result
  of that connection, and in the log.
  If the mode is refused after the send, the result is not read: reading
  it would put all of it into the client's memory, which no limit of the
  store bounds, and a cancel does not bound what the server has sent
  meanwhile. As the last resort, and only here, the session is given up at
  once without a read and its connection closed. This is neither a Stop
  nor the missing path that is known before a statement runs, and it is
  reported as what it is: "The session was lost: its rows could not be
  read within the memory limit. The uncommitted work of its transaction
  is rolled back by the server. Whether the statement ran to its end is
  not known, and what a rollback does not undo (a sequence's values, a
  notification already delivered, changes outside the database) may have
  happened." Nothing is promised beyond the transaction's own changes.
  The session is never used again and never returned to the pool, and the
  statement is not sent again. The refusal can only come from a defect in
  the order of calls; the test injects it with earlier work waiting and a
  second session looking, and checks: no second send, no reuse of the
  session, the earlier work gone as said, and the memory of the whole
  process from before the send to the outcome.
  Results that are not kept (`toQuery`, the assistant, the index) stay on
  Qt's path.
- The worker's deliveries to the user interface are bounded: progress is
  coalesced (at most twice a second), and rows are no longer pushed in
  batches for a kept result; the model asks the store for the rows it
  shows.

## The store

### What it keeps

Every row, from the first to the last, until the result closes. Readers are
independent: the grid, an export, a second export. Reading never removes
anything.

- Up to 16 MiB: in memory only. Most results never touch the disk.
- Beyond: everything goes to disk, the rows already shown included, and
  memory keeps a bounded cache of pages (16 MiB for each result).
- Two files for a result on disk: **rows** (records, appended) and
  **index** (one fixed-width entry for each row: 64-bit offset and length).
  The index is on disk too: a hundred million rows must not cost 1.6 GiB of
  memory.
- A record: the row number, then each value as a type tag, a length and the
  bytes; then a checksum (CRC-32C) of the record. A reader checks the
  number, the length against the index and the checksum. A row that does
  not check is a **store failure** for that reader: the read says so, and
  nothing is ever fetched again from the database to mend it.
- Only complete rows count: the row count readers see moves after the
  record and its index entry are written. A reader never sees half a row.
- A large single value: the driver has the whole row in memory anyway, and
  that is outside TOra's reach. The store writes it straight through
  (no second copy in a staging buffer) and the page cache holds such a
  record alone, released when its reader moves on.
- Sealing: when the driver has given its last row the store flushes, checks
  the size of both files against what it wrote, records the final count and
  becomes read-only. A flush or close that fails at this point is a store
  failure like any other, and it comes **before** the transaction is
  settled (see "The end of a fetch").
- A result with no rows is a complete result.

### Values

Each value is stored as the provider received it, with its kind, and reads
back equal: `NULL` and the empty text are different, `NUMERIC` stays exact
decimal text with its type (30 digits and more, trailing zeros of the
fraction), `bytea` keeps zero bytes, arrays with `NULL` elements, ranges,
intervals, JSON and JSONB stay the text the server sent. The unit test and
a smoke step compare, value by value, what the provider received with what
comes back after spill, eviction from the cache and a second read. A kind
the store does not know fails the result at that row; nothing is ever
written as something else.

### Limits

- for one result: 1 GiB on disk, rows and index together
  (`Database/ResultDiskInt`);
- for all results of one running TOra: 4 GiB (`Database/AllResultsDiskInt`);
- free space left on the volume: 2 GiB (`Database/ResultReserveInt`), a fixed
  amount and not a share of the volume. A small volume can be given a
  smaller reserve by the setting.

All of these are the user's to choose, in Preferences, Database, in
megabytes, with these defaults:

- "Memory for one result" (16; from 4 to 256; `Database/ResultMemoryInt`): what a
  result holds in memory before its rows go to disk;
- "Disk space for one result" (1024);
- "Disk space for all results" (4096; never less than the one above);
- "Free disk space to leave" (2048; may be 0).

Sizes are shown and named in MiB everywhere: the page, the messages, the
help.

"Memory for one result" is one number for both states of a result: what it
holds before it goes to disk, and the size of its page cache after. It
bounds the store. Through stages 1 and 2 the grid's model still holds the
rows it has shown, as today, outside that number; the help says so, and
stage 3 ends it.

A change holds for results started after it. A value out of range is put
back into it when the page is saved, and said. Messages name the preference
as the user finds it, not the key.

What is reserved stays charged to its result until that result closes,
whatever the preferences become. A total set below what is in use takes
nothing away: results that exist stay readable to their last row. A result
still being fetched gets no further step from the total, so it meets the
total limit at its next reservation and ends as that limit says below.
Tested: two grids, one complete and one fetching, the total lowered under
their sum; the first is read to its end and exported, the second ends by
the rule, and a third started then is refused at its first step to disk.

Space is reserved from the total before it is written, in steps, under one
lock for all stores of the process, so that many grids cannot each pass the
check and together overrun it. Other programs can fill the disk at any
time: a short write or `ENOSPC` is handled as a write failure.

#### Reaching a limit: did the statement write?

Canceling a statement undoes what it changed. So before TOra cancels
anything at a limit it decides whether the statement **may have written**.
It is taken to have written when any of these holds:

- its text is not a plain query: `INSERT`, `UPDATE`, `DELETE`, `MERGE`
  (with `RETURNING`), `CALL`, `DO`, or a `WITH` that contains one of them,
  read by the grammar's lexer as for auto commit;
- its transaction has a transaction id. The session is busy sending rows
  and cannot be asked, so the question goes over the connection TOra
  already uses for cancel requests: `pg_stat_activity.backend_xid` for the
  session's backend id. It is asked twice, when the limit is reached and
  again immediately before the cancel request is sent;
- that question fails or is not answered;
- earlier work waits in the same transaction (it has an id for that reason,
  and from outside the two cannot be told apart).

**What this cannot see, said plainly.** A query that has written nothing
so far can still write after the second look and before the cancel takes
effect (a function that inserts, called for a later row), and an effect
that takes no transaction id until the commit (`pg_notify`) is never seen.
The window is one round trip, not zero, and nothing outside the session
can close it. Therefore every outcome of a cancel at a limit says what a
cancel does: "... The statement was canceled; anything it had changed is
undone." It is never reported as a plain end of reading. Tested with a
function that writes at a chosen row, held at a barrier between the look
and the cancel.

#### A statement that only read

Canceled, at any limit and at a write failure, without a question:

1. the cancel request is sent, and TOra waits until the session reports
   the statement over and checks the session's state; a cancel or rollback
   that is not confirmed is the fourth row of the table under "The end of
   a fetch", not a success;
2. the transaction is ended;
3. the rows stored and verified stay and can be scrolled;
4. the result is published once as **incomplete**: "Stopped at 1 GiB of
   stored rows: 4,812,000 rows received; the result is not complete. The
   statement was canceled; anything it had changed is undone. To read more,
   raise "Disk space for one result" in Preferences, Database, and run
   the statement again." or "The result
   could not be kept: no space left in <folder>. ...";
5. "all rows" exports refuse.

Nothing is left locked and nothing waits.

#### A statement that may have written

Never canceled without the user. TOra stops storing, leaves the remaining
rows on the server, and the fetch pauses (state `Paused`). The line says
"Rows still being read; this keeps a transaction open on the server" with
the reason, and the choices stay on the line until one is taken:

| Choice | What it does | Offered |
| --- | --- | --- |
| **Read Remaining Rows** | the fetch goes on and stores, past the limit for this result, up to the total limit and the reserve | at the limit for one result only |
| **Keep Changes, Skip Remaining Rows** | the remaining rows are read from the server and dropped, so the statement finishes and its changes stand, uncommitted as before; the result is incomplete | always |
| **Cancel and Undo** | the statement is canceled and undone alone; earlier work in the transaction is kept; the rows received stay, marked "undone, not complete" | always |

**Skipping can be paused, and is never a cancel.** While the remaining rows
are read and dropped the line shows the progress ("Skipping: 1,480,000 rows
read and not kept"), and the Stop control pauses TOra's reading; it sends
nothing to the server. The choices are then offered again: **Continue
Skipping** and **Cancel and Undo**. Read Remaining Rows is not offered
once a row was dropped (decision 12): the rows kept are always the first
ones and the only gap is at the end.

From the first row dropped the result is incomplete for good: no choice
can bring a dropped row back, the statement is never run again for it, and
"all rows" exports stay refused. The store records the gap (after which
row, how many rows), and the line under the result names how many rows
were not kept.

The session stays reserved for as long as a choice is open and while a
choice is carried out. It is released by the end of the fetch, like any
other.

At the total limit, the reserve, a full disk or a write failure, reading on
into the store is not possible and is not offered. The transaction that
waits here is open because the statement wrote, not because of its rows:
it would be open with every row read as well.

The price, to be said plainly: `select * from` a very large table, run to
look at its first rows, now reads up to 1 GiB from the server and writes it
to disk in the background, where today it reads one page, and is then
canceled with its rows kept.
Stop, Close Result or the next statement in that grid ends it at once.

### Temporary files

- Root: `results` under `QStandardPaths::CacheLocation`, made 0700, with a
  `CACHEDIR.TAG`. (Not the system's temporary folder, which may be memory.
  Nothing assumes that either way: the limits and the free-space check use
  the volume the folder is really on.)
- One folder for each running TOra, with a random name, made 0700, holding
  a lifetime lock file (`QLockFile`, stale time 0 so that age never frees
  it). Making that folder and taking its lock happen under a short **root
  lock**, and so does the cleanup at start, so that a cleanup cannot fall
  between a new TOra's `mkdir` and its lock.
- Files are created 0600 at creation (`open` with the mode, not changed
  afterwards), index files as well. On Windows the folder is in the user's
  profile; a test reads the folder's access list and fails if anyone but
  the user, SYSTEM and Administrators is on it.
- A result's files are deleted when the last reader lets go: the grid
  showing another result, the tab or the connection closing, TOra ending.
  An export that is running holds a reader, so a result closed under it
  finishes or fails cleanly, and the files go when it has.
- Cleanup at start, under the root lock: only entries that are folders
  (not links), named as TOra names them, owned by the user, whose lifetime
  lock can be taken, are removed. Anything else is left and logged. A
  folder that cannot be deleted is reported in the log and tried again at
  the next start. A reused process id cannot mislead it: the lock is the
  test, not the id.
- **The rows are on disk in the clear** while the result is open, and after
  a crash until the next start. Access for the user only is the protection
  in 4.0, and the help says so. Encrypting the files (a key for each
  result, held in memory only, authenticated pages) is sound and is more
  than half a day with its tests: proposed for 4.1. No policy switch in
  4.0.

## The end of a fetch

One sequence, on the worker thread, and one state that only moves forward:

`Reading` (<-> `Paused`, `Skipping`) -> `Finishing` -> `Complete` | `Partial` | `Stopped` | `Failed`

The four ends say two different things, and the line, the Messages list and
the assistant's answers keep them apart:

| End | The statement | The rows |
| --- | --- | --- |
| `Complete` | ran to its end | all kept |
| `Partial` | ran to its end; its changes stand | not all kept (rows were skipped) |
| `Stopped` | was canceled (by the user, or at a limit); its changes are undone | those received before, not complete |
| `Failed` | ended with an error, or TOra could not keep or settle it | those verified before, not complete |

A `Partial` end is a statement that worked: it is listed as executed, auto
commit applies to it as to any statement that changed rows, and only its
result is marked incomplete.

1. The driver gives its last row, or an error. A late error from the server
   (a row that could not be computed, a session closed) ends in `Failed`
   with the rows before it kept.
2. The driver's statement is released. The session is no longer busy.
3. The store is sealed (flush, sizes, count). A failure here is `Failed`.
4. The transaction is **classified, not ended**: alone in a transaction
   TOra opened for it and without a transaction id; or with changes, the
   user's own transaction or earlier work. After a failure or a Stop there
   is nothing to choose: the statement is undone alone (TOra's savepoint)
   when earlier work or the user's transaction is there, else the
   transaction is rolled back. Earlier work is never lost to a Stop.
5. For a statement that worked (`Complete`, `Partial`) **one action is
   chosen, once, and then carried out**, still on the reserved session, so
   that nothing can come between the statement and its end:
   1. a Rollback that waits: the transaction is rolled back. This goes
      before everything below, the plain ending of a read-only transaction
      included: that ending is a commit, and a commit delivers what a
      query may have queued without a transaction id (`pg_notify`);
   2. a Commit that waits: committed;
   3. a statement that changed rows, with auto commit on: committed;
   4. a transaction TOra opened for the statement alone, without an id:
      ended (a commit);
   5. else: left open.
   The choice is fixed in one step under the session's lock. From that
   moment the line shows "Finishing", Cancel beside a waiting request is
   gone, and a Commit or Rollback pressed later is refused ("The statement
   is being finished") and not remembered: it cannot change, or follow
   unseen, an action already on its way. Never before the last row is
   safely stored. An action that fails is the outcome: a refused commit is
   the result of the statement, not a message after it.
6. The session's reservation ends.
7. The outcome is published, once, with what step 5 did.

**Stop and the end compete for one transition.** Stop is accepted while the
state is `Reading`; from then on the result cannot become `Complete` and no
auto commit follows. When the state is already `Finishing`, Stop is too
late: the line shows "Finishing" and then the real outcome.

Failures of steps 4 and 5 are outcomes of their own, each with its own text and
none reported as success (this closes the review's pass 25 finding):

| What failed | Outcome |
| --- | --- |
| the question whether the statement wrote | rows complete and shown; the transaction is left open and shown as open; the error is said |
| the commit of a read-only transaction is refused | rows complete; the server has rolled it back; said |
| the reply to that commit is lost | rows complete; the session is given up; said: the statement changed no rows, and whether the commit reached the server is not known (what it would have delivered, a notification, may or may not have gone out) |
| the rollback or savepoint after Stop or a failure fails | the session is given up; said, with what earlier work was on it |

The limit of the transaction-id question stays as the review described it:
no id proves that nothing was inserted, updated, deleted or locked row by
row; an effect that needs no id until the commit (`pg_notify` in a query)
is sent by the commit. Documented, with a test that shows it.

## One statement on a session at a time

From the moment a statement starts until step 6, the session is reserved.
Under the session lock, before anything is counted or changed, the provider
refuses whatever else comes: a typed statement, a script's statement, the
assistant's calls ("The rows of the statement before are still being read
on this session."). The keep-alive passes over a reserved session. No
statement is queued or replayed; the toolbar's Commit and Rollback are the
one exception, below.

**Commit and Rollback during a fetch.** They wait for the fetch, and the
wait is shown; the user interface is never blocked and no second command is
sent to the session.

- Pressed while the state is `Reading`, or in `Finishing` before step 5 of
  the end of a fetch has chosen its action, Commit or Rollback is remembered
  as the one request of that session, and the line under the result says
  so: "Commit waits for the rows still being read", with **Cancel** beside
  it. A second request while one waits is refused. Once step 5 has chosen,
  under the session's lock, a request is refused and says that the
  transaction is being ended; Cancel is disabled from that moment.
- When the fetch ends `Complete` or `Partial`, the request runs once, in
  step 5 of the end of a fetch, before the reservation ends, and its real
  result is part of the one outcome. When nothing is left to commit or
  roll back, that is said.
- When the fetch ends `Stopped` or `Failed`, or the session is lost, or the
  result is replaced or closed: the request is dropped, visibly ("Commit
  was not run: ..."), earlier work is kept as the end of a fetch keeps it,
  and the user decides again. A request is never carried over to another
  statement.
- A statement typed and run meanwhile is refused as above, not remembered.
- Pressed while the state is `Paused` (a statement that may have written,
  at a limit), TOra asks for the choice that is still open, naming what was
  pressed: the choices of the table under "Limits", each followed by the
  commit or rollback, and **Cancel** to do neither. A choice that reads on
  remembers the request as above.
- **A Rollback that waits goes before auto commit**, however the statement
  ends. When the fetch of a statement that changes rows ends `Complete` or
  `Partial` with a Rollback waiting, the rollback runs and auto commit does
  not. A Rollback asked for while rows are being skipped is remembered like
  any other: skipping goes on to the statement's end (or is paused and
  decided as the table above says), and then the rollback runs in place of
  auto commit. It does not turn the skipping into a cancel.

## The grid

### What it shows

The state and the count belong to the result and stay with it: `Reading`,
`Paused`, `Skipping`, `Finishing`, `Complete`, `Partial`, `Stopped`,
`Failed`, and rows received.

- SQL Editor: one line under the result. "2,000 rows shown; 418,000
  received, still reading" - "1,250,000 rows" - "Stopped: 418,000 rows
  received; not complete" - the pause text with Read Remaining Rows and
  Cancel and Undo - the failure text. While reading inside a
  transaction that will stay open it says so. Stop is the existing button;
  **Close Result** on the line ends the fetch and empties the grid. Read
  All is the existing action.
- Other grids: the same text in the main window's status line while the
  grid has the keyboard; their existing Stop.

### Memory, in two stages

The first draft left the grid's model as it is: every row scrolled to or
read with Read All sits in memory, for every database. The review asks for
a grid whose memory is bounded too. That is right as the end state and it
is a different size of work, because the model is shared by all four
databases and by the Data tab's editing:

- **Stage 2, export.** "All rows" exports stop going through the model.
  They open their own reader on the completed store and write row by row.
- **Stage 3, the model.** For a kept result the model holds a bounded
  window of rows read from the store by number, not the rows themselves.

Both are described below. **Decided: stages 1 and 2 are in 4.0, stage 3
after it.** Until stage 3 these limits remain and are stated in the help
and the release notes: a grid holds in memory every row scrolled to or read
with Read All; sorting and filtering work on those rows in memory; a
sorted, filtered or edited grid exports from memory. What is bounded from
stage 1 on is the fetch, and from stage 2 the export of a plain result.

### Export of all rows (stage 2)

- Only from a `Complete` store. `Reading`: the export waits for the end
  with its progress window and Cancel, as it waits for Read All today.
  `Stopped` or `Failed`, or a row that does not check: refused; no file is
  written and a file of that name stays as it was.
- The refusal says why and what to do: "This result is not complete: it
  was stopped at 1 GiB of stored rows (4,812,000 rows). Nothing was
  written. To export all rows, raise "Disk space for one result" in
  Preferences, Database, and run the statement again, or let the server write the file: COPY (your query) TO STDOUT
  with psql's \copy." The rows received can still be exported as "rows
  shown", which says that it is a part.
- **Known limit, for the help and the release notes:** a result larger
  than the limit cannot be exported whole from the grid. TOra has no
  export that writes from the server straight to a file; that is proposed
  in `docs/IDEAS-4.1.md`.
- A reader of its own on the store, with the columns of the grid as shown.
  The store is used only when it is exactly what the grid shows: rows in
  the order received, none filtered, none edited. A grid that is sorted or
  filtered, and every editable grid (the Data tab, with its pending
  changes), exports through the model as today, with the same rule: only a
  complete result, every row and the count checked, a staged file. That
  path holds all rows in memory, and the export says so when the result is
  large.
- Written to a staged file and moved into place only when every row was
  read, checked and written and the count is the store's final count.
- Text formats: written as they are produced, not built as one text first.
- Workbook: rows streamed to the writer; the sheet's limits (rows, cell
  length, the 16,384 bytes of a binary cell) are checked as they are met
  and reported as today; where a format would lose data for "all rows" the
  export refuses before it replaces anything.
- Clipboard: an estimate first; over the limit it refuses and the clipboard
  keeps what it had.
- Results that never left memory, and other databases: the present path.

### Stage 2 as it is to be built

Written after stage 1 was accepted, for review before the code.

- **When the store is used.** An export or copy of "all rows" from a grid
  whose model is a kept result (`toEventQuery::fetch()` is not `None`),
  shown unsorted (`toResultModel::unsorted()`), and not an editable model
  (`toResultModelEdit`). Every other case, and "selected" or "shown" rows,
  takes the present path unchanged.
- **Waiting.** `Reading`: a progress window with Cancel waits for the
  fetch to end, as Read All does, but pulls nothing into the model.
  `Complete` goes on. `Stopped`, `Failed`, `Paused` or a store with gaps
  (rows skipped) is refused with the text above; Cancel writes nothing.
- **A model over the store.** `toResultStoreModel`, read only: the grid's
  columns and headings, and rows read in order from a reader of its own.
  Each value is made a `toQValue` (`toQValue::fromVariant`, as the fetch
  does) and presented by the same code as the grid's model: that code
  moves out of `toResultModel::data` into one function both call. Column
  0 is the row number as the grid shows it. A row that does not read or
  check fails the export; the count read must equal the store's rows.
  The formatters and the workbook writer take it as they take the grid's
  model, so what is written is what the grid would show.
- **Writing as it goes.** `toListViewFormatter` gets
  `write(settings, model, sink)`; `getFormattedString` becomes that with a
  sink that collects a string (the clipboard and every present caller).
  The file sink writes to a `QSaveFile` in pieces of about 1 MiB: line
  ends set as `toWriteFile` sets them (a `\r` at a piece's end is held
  for the next), the encoding through one `QStringEncoder` for the whole
  file. When the encoding cannot hold a character the file is begun again
  from the first row as UTF-8 with a byte order mark (the store is read a
  second time), which is what `toWriteFile` does for a text in one piece.
  Committed only when every row was written and the count checked; any
  failure or Cancel gives up the staged file and the old file stays.
- **Workbook.** `toXlsxWriter::write` with the store's model: it already
  writes row by row in constant memory and stages its file.
- **Clipboard.** "All rows" of a stored result: an estimate from the
  store's size first; above 256 MiB of text it refuses and the clipboard
  keeps what it had. Below, the present path.
- **Tests.** On PostgreSQL, a result past the memory limit (on disk):
  each text format and the workbook, every row and the count checked
  against the server, while the grid's model holds only the rows it
  showed (the point of stage 2); the store read while `Reading` (waits),
  Cancel while waiting (nothing written); `Stopped` and a corrupted middle
  record (refused, the old file and the clipboard as they were); a sorted
  grid and the Data tab (present path); a value the file encoding cannot
  hold (begun again as UTF-8, the whole file checked); a write that fails
  half way (old file kept).

### Stage 2 as built

- **The choice.** `toResultTableView::exportStore()`: "all rows", a model
  that is a kept result (`fetch()` not `None`) and not a
  `toResultModelEdit`, no view filter, and never sorted. A sort sets
  `toResultModel::reordered()`, which nothing clears: `unsorted()` only
  forgets the last sort, and is called after every append, so a page that
  was sorted and then read on would have passed. A kept result held in
  memory takes the store path too (it has a store); "results that never
  left memory" above means results that are not kept at all.
- **The store held.** `toResultModel::keptStore()` takes the store from
  the query at its first fetch state, so the export reads it after the
  query is gone. The grid's columns are copied when the export starts.
- **Waiting.** `toResultTableView::exportFromStore()`: `Reading` waits
  behind a window-modal progress window parented to the main window, with
  Cancel; the grid or its result going meanwhile ends the export without
  touching either. Then `Complete` only, and `toResultStoreModel::usable()`
  (sealed, no failure, no gaps, at most `INT_MAX` rows, the grid's
  columns). `Stopped` with the stage 1 text adds: "A result larger than
  the limits can be written by the server itself: COPY (your query) TO
  STDOUT, with psql's \copy".
- **The model.** `widgets/toresultstoremodel`: read only, a reader of its
  own, one row cached, values made `toQValue::fromVariant` and presented by
  `toResultModel::present()` (moved out of `toResultModel::data`, which
  now calls it). Column 0 is the row's place from 1. A row that does not
  read or check makes the model failed for good; `verified()` counts the
  rows read and checked from the first on, so a format that reads rows
  twice (fixed-width text, the workbook's column widths) counts each once.
- **Writing.** `toListViewFormatter::write(settings, model, sink)` in all
  six formats; `getFormattedString()` is that with `toExportText`. Each
  format gives the sink its headings, then each row. `core/toexportsink`:
  `toExportText` (a limit in bytes of UTF-16, checked before each piece
  without overflow) and `toExportFile` (a `QSaveFile` without direct-write
  fallback, pieces of 1 MiB of characters, a long value cut into pieces
  too, line ends with a `\r` held over, one stateful encoder, the leading
  U+FEFF rule). `tools/toresultstoreexport` runs a job: on an encoding
  failure the staged file is given up and everything begins again with a
  new model, reader, formatter and settings, as UTF-8 with one mark. The
  file is committed only when the formatter took every row, the model
  never failed, `verified()` is the store's count, and the format wrote
  every value (`notWritten`).
- **Workbook.** `toXlsxWriter::write()` takes all rows as a range (the
  sheet's row limit checked before anything is listed), a check called
  after each row and once more before the rename, and `exact`: for "all
  rows" a value a cell cannot hold (control characters, more than 32,767
  characters, binary of more than 16,383 bytes) stops the workbook, as the
  section above says. On the present path a binary value cut to fit is now
  among the notes; before, it was cut without a word, and a value of
  exactly 16,384 bytes became 32,768 hexadecimal characters, which the
  cell limit then cut to an odd number.
- **Clipboard.** 256 MiB of UTF-16, checked exactly before each piece; the
  clipboard is given the text only when every row was read and checked.
  No refusal from the store's size before reading: the size kept does not
  bound the text either way (a number kept in eight bytes may be one
  character; binary is written as twice its bytes), and the exact check
  stops at the limit with no more than the limit held.
- **Found on the way.** A result whose rows were not all shown, replaced by
  the next statement, ended its reading as it went, and the worksheet took
  that for the end of the new statement: Stop was greyed while the new
  rows were read. The grid now passes on the reading state of its current
  result only.
- **Found on the way, too.** A read of the grid's next rows that threw (a
  kept row that does not check) was said and ended the reading, but the
  model did not count it a failure: an export of all rows from a sorted
  grid read on to that row and wrote the rows before it as the whole
  result. Such a read now sets the model's failure, as an error from the
  server already did.
- **After review.** A workbook left out a row whose cells were all empty
  (the library writes no row without a cell): such a row gets one blank
  cell. Cancel pressed in the moment the last row came is honored. The
  format dialog, a child of the grid, ends before the export waits or
  writes, and the store chosen with the format is the one written: when
  the grid shows another result by then, the export is refused. Smoke
  steps for the three, each seen failing without its fix (the dialog kept
  through the wait ended the program when the tab closed). A second round:
  the format dialog and the question whether to replace a file are made on
  the heap and watched, since the grid that owns them may go while they are
  open; a dialog gone that way ends the export, and the file chooser's
  owner is checked before any question follows it.
- **Tests.** `tests/exportsinktest.cpp` (ctest `exportsink`): 420 cases of
  text written in pieces against `toWriteFile`'s bytes (four line-end
  rules, UTF-8, Latin-1, the system's; pieces cut inside `\r\n` and
  between surrogates; a lone `\r` at the end; a character Latin-1 lacks at
  the end; a leading mark), one mark after a restart, Cancel and a dropped
  sink keep the old file, the clipboard's limit at and one character over
  it. Smoke, PostgreSQL (`TORA_SMOKE_ONLY=storeexport`): an 80,000-row
  result on disk exported in all seven formats with every row checked
  while the grid holds 50; row numbers, a hidden column, a chosen column;
  the clipboard at its limit and over it; a full disk half way and Cancel
  while writing a text and a workbook; a grid sorted and read on (present
  path, its own order); waiting while `Reading`, Cancel while waiting,
  refused after Stop (file and clipboard as they were); a damaged record
  in the middle (text and workbook refused); a character Latin-1 lacks in
  the last row with Windows line ends; a workbook with 32,768 characters,
  a control character, 16,384 bytes (refused) and the largest that fit
  (written); Stop on for a statement after a partly shown result. Test
  switches, read only with `--smoke-test`: `TORA_TEST_CLIPBOARD_LIMIT`,
  `TORA_TEST_EXPORT_FAIL_AT_BYTE`, `TORA_TEST_EXPORT_ROW_MS`.

### The model reads from the store (stage 3)

- A kept result's model knows the store's row count and keeps a window of
  rows around what is shown. `rowCount` follows the rows received, so the
  scroll bar reflects the result, and "Read All" has nothing left to do
  but wait for `Complete`.
- Sorting: not in memory. An external merge sort over the store writes an
  order file (one row number for each row), counted against the limits;
  only for a `Complete` result. Rows keep their store number as identity
  for selection.
- Find, copy of a selection, the assistant's `read_results`: through
  readers, with their existing caps.
- **Editable results (the Data tab) stay in memory**: `toResultModelEdit`
  changes rows in place and keys pending changes by them. They use the
  store only to free the session, and load rows as today. Paging them
  needs an overlay of edits and is not proposed here.
- Budget across grids: each window is bounded, the page caches share one
  process-wide budget (64 MiB), least recently used first.

## Stages

Each stage is complete in itself, with its tests, and is reviewed before
the next starts.

1. **The store, the fetch with its reader through libpq, the end of a
   fetch, limits, temporary files, the session reservation, the grid
   line.** Fixes the defect: no read-only transaction waits for the user.
   The model still loads what is scrolled to or read. About four weeks
   with the tests on three platforms, one of them for the reader and its
   comparison of values.
2. **Exports from the store.** About one week.
3. **The model reads from the store**, with sorting on disk. About three to
   four weeks; it touches every grid.

The 16 MiB read-ahead draft in the working tree is removed in stage 1.

## Alternatives that were looked at

- **Reading up to 16 MiB when the statement runs** (the draft). The first
  row waits, and a larger result still holds the transaction.
- **Pausing at the limit for every statement.** Holds a read-only
  transaction for the user, which is the defect. Kept only for a statement
  that wrote, whose transaction is open anyway.
- **A cursor declared WITH HOLD.** Every query would have to be one; at the
  commit the server writes the whole result to its own storage before the
  first row; a query that writes cannot be one.
- **A fetch thread inside the provider.** Hands the driver's statement
  between threads.

- **Running a query read-only first and again when it is refused.** A
  `BEGIN READ ONLY` in front of a query-shaped statement, repeated in a
  normal transaction on error 25006, would let TOra cancel at a limit
  without asking. Declined. A read-only transaction stops writes to
  permanent tables only: a function called by the query may advance a
  sequence or change a temporary table before the refusal comes, and the
  second run does it again. `SELECT ... FOR UPDATE` is refused without
  having written. The error says that a restriction was met, not that
  nothing happened, so sending the statement again is not TOra's to do.
  Worksheet statements keep the normal transaction.

## Rules and notes from PostgreSQL's own tools

- **Rows are never limited at the protocol level.** TOra does not ask the
  server for fewer rows (a row limit on the statement, a portal fetched in
  parts) to keep a grid small: a statement run that way gets no parallel
  workers. The statement runs as typed and whole; TOra limits what it
  keeps and shows.
- psql came to the same conclusion about cursors: its `FETCH_COUNT` was
  `DECLARE CURSOR` and `FETCH` and worked only for statements beginning
  with `SELECT`; since PostgreSQL 17 it reads the plain statement through
  libpq's chunked rows mode.
- **Later, a possible speedup:** that chunked mode (`PQsetChunkedRowsMode`,
  libpq 17) hands over many rows in one call where the single-row mode Qt's
  driver uses hands over one. It is reachable only by reading through libpq
  directly in place of Qt's driver for these statements. Not proposed here;
  to be measured when stage 1 shows where the time of a large fetch goes.

## Tests

Unit tests of the store (no database), also under the address and the
thread sanitizer, in separate builds:

- rows in and out by number: memory only, across the spill, with several
  readers at once, after eviction from the cache; a zero-row result;
- every kind of value from the list above, compared with what went in;
- a missing, repeated, out-of-order or changed record or index entry: the
  read fails and says which row;
- write failure at a chosen byte, at the last flush, at close; the limit
  for one result, the total across stores taken concurrently, the reserve;
- files 0600 and folders 0700 from creation (Windows: the access list);
  gone when the last reader lets go, not before;
- cleanup: a folder without a held lock goes; one with a held lock, a link,
  a foreign name, one owned by someone else stay; two starts at once; a
  folder made but not yet locked;
- memory held and queue depth measured while a reader scrolls a result many
  times the cache.

Smoke test, PostgreSQL, with test barriers at the last page, at each step
of the end, at Stop, export and close:

- **ALTER TABLE below and above 16 MiB**: sizes checked; two different
  backend ids recorded; the grid on page one; the reader idle and outside a
  transaction; `ALTER TABLE` succeeds promptly; the new column is there;
  the stored result reads to its end unchanged. Every wait bounded, on the
  session that waits; on failure the blocker is recorded, the reader
  released, then the cleanup run with its own timeout. On the present code
  it fails as a step, not by a hang.
- **Commit and Rollback during a fetch**, fetch held at a barrier: the
  request is shown and the window stays usable; it runs once after
  `Complete` and another session sees its effect; Cancel drops it; a second
  request is refused; after Stop, after a late error with earlier edits and
  after a lost session it is dropped and said, the earlier edits still
  uncommitted; it never runs on the statement after.
- **Session reserved**: fetch held at a barrier; a statement and an
  assistant call on that session are refused and change nothing; another session works; the first result then completes whole.
- **Stop** at the first page, after the spill, in `Finishing` (too late:
  the real outcome), and with the driver blocked in a read (a query that
  sends nothing for seconds): no transaction, no files, no reservation; the
  same with earlier edits on the session (kept) and with a writing query
  (undone alone).
- **Each stop with a statement that only read** (the limit for one result
  and the total limit set small by test switches, the reserve, a write
  failing at a chosen byte and at the seal): canceled and confirmed; the
  outcome text; the session idle and outside a transaction; another
  session's `ALTER TABLE` on the table does not wait; the rows received
  scroll; exports refuse with their text; exactly one outcome; the next
  statement runs.
- **Each of those stops with a statement that writes** (a query calling a
  function that inserts, `INSERT ... RETURNING`, a `WITH` that updates):
  nothing canceled; `Paused` and the choices, Read Remaining Rows offered
  at the limit for one result only; the change still there while the
  question stands; each choice: Read Remaining Rows completes the result
  with the change to commit; Keep Changes, Skip Remaining Rows ends the
  statement with the change there and the result incomplete; Cancel and
  Undo removes that statement's change and keeps an earlier edit, as
  another session sees after Commit.
- **Skipping**: on a large result it shows its progress; Stop pauses it
  and sends no cancel (the statement still runs on the server, checked
  from another session); then each choice: Continue Skipping ends
  `Partial` with every change there, uncommitted and unseen by another
  session until Commit; Cancel and Undo removes them; Read Remaining Rows,
  where there is room, keeps the later rows, and the grid shows the gap
  with its count and the true row numbers after it; the result stays
  incomplete and "all rows" exports stay refused in each case. The session
  refuses other statements through all of it.
- **Earlier work, then a writing statement canceled at the limit**: the
  earlier work is intact and can be committed; the statement's changes are
  gone.
- **Outcomes kept apart**: a `Partial` end is listed as an executed
  statement with an incomplete result, a `Stopped` and a `Failed` one as
  such; auto commit runs after `Partial` and after neither of the others.
- **Not knowing**: the question about the transaction id made to fail and
  made not to answer (test switches): asked, not canceled. A read after
  earlier work in the transaction: asked.
- **The window**: a function that writes at a chosen row, the fetch held
  at a barrier between the second look and the cancel: the write is
  undone, and the outcome text says that changes were undone.
- **Commit and Rollback when paused**: each choice, and Cancel. A Rollback
  waiting at the end of a fetch of a changing statement with auto commit
  on: rolled back, not committed.
- **Memory of the fetch**: a result many times the 16 MiB, with and
  without the grid reading: the process's memory, the store's cache and
  the depth of the queue to the user interface stay within stated bounds
  while it is fetched; measured and compared with a bound in the test.
- **With binds and without**, each: a delayed last row (the first row is
  shown before it), Stop, a late error, a small limit, and an ALTER TABLE
  from a second session while the grid stands on its first page. Memory is
  measured from before the statement is sent.
- **A Rollback that waits and a query without a transaction id**: `select
  pg_notify(...)` with a second session listening; Rollback pressed while
  its rows are read: no notification arrives. The same without the
  Rollback: it arrives. A Rollback pressed while the chosen commit is on
  its way: refused, said, and not run afterwards.
- **The decision point**: a statement from another tool held at a barrier
  between the last row and step 5, for `Complete` and for `Partial`: it is
  refused, and runs after the outcome. A commit made to fail in step 5,
  for auto commit and for a waiting Commit: one outcome, which is the
  failure. A Rollback asked for while skipping: the statement finishes,
  nothing of it is committed.
- **Settle failures**: the question failing, the commit refused, its reply
  lost, the rollback after Stop failing: the four outcomes of the table.
- **A writing query** with rows: not committed before `Complete`; a store
  failure at the last page leaves nothing committed; auto commit runs once,
  after.
- **Crash cleanup**: a second TOra, ended by the system while it writes a
  result; its files are there; the next start removes them and leaves a
  live TOra's folder. Linux, Windows, macOS.
- **Lifetime**: the grid scrolls to the last row and exports twice after
  the worker has gone and the session has run other statements; closing the
  tab, the connection and TOra during a fetch and during an export.
- **Values** through spill, eviction, second read and export, against the
  fixture; a late error; a session closed by the server mid-fetch.
- **Exports** (stage 2): every row and the count checked; a corrupted
  middle record: refused, destination and clipboard as they were.
- **Many grids** at once against the total limit; a stalled user interface
  while a fetch runs (queue depth stays bounded).

Before each stage is handed over: the five database suites, the unit
tests, the PostgreSQL suite under both sanitizers, and the store tests and
PostgreSQL suite on Windows and macOS. What could not be tested is listed.

## Decisions

Taken on 2026-12-16 after two rounds of review.

1. At a limit a statement that only read is canceled and its rows kept; one
   that may have written is never canceled without the user.
2. Limits: 1 GiB for a result, 4 GiB for all results of a running TOra, a
   free-space reserve of 2 GiB, each a setting.
3. Stages 1 and 2 in 4.0; stage 3 after it.
4. Rows on disk in the clear in 4.0, access for the user only, said in the
   help. Encryption in 4.1, failing closed.
5. Commit and Rollback during a fetch: one visible request that can be
   canceled; a Rollback that waits goes before auto commit.
6. PostgreSQL DDL typed in the SQL Editor joins the open transaction when
   auto commit is off. TOra's own tools commit their DDL themselves, since
   a session returned to the pool is rolled back: each tool that runs DDL
   (Security Manager, Statistics Manager, Server Tuning, the Schema
   Browser's actions) is checked by a test that looks from another session
   after the tool's session went back. Its own piece of work, before
   stage 1.
7. What a look from outside cannot see (a write after the look, effects
   without a transaction id) is a stated limit, and every cancel at a limit
   says that changes were undone.
8. A kept result is read through libpq directly, with binds and without;
   Qt's path stays for what is not kept. No statement is sent twice, and
   no result is ever read whole into memory as a way out: where rows
   cannot be read one at a time after the send, the session is given up.
9. No read-only first run. Worksheet statements keep the normal
   transaction.
10. The commit or rollback that belongs to a statement is chosen once,
    before any commit, and runs before the session's reservation ends, for
    `Complete` and `Partial` alike. A waiting Rollback goes before every
    commit, the ending of a read-only transaction included.
11. Giving up a session is the last resort for a result that cannot be
    read within the memory limit, and is reported as a lost session with
    the statement's effects unconfirmed.
12. Skipping, as built: once a row was dropped, **Read Remaining Rows** is
    no longer offered, so the rows kept are always the first ones and the
    only gap is at the end (the line names how many were not kept). The
    grid needs no gap row in stage 1. Stop while skipping pauses TOra's
    reading only (no cancel is sent); **Stop All Queries** does the same
    for a skip and leaves a choice that waits alone. While a result waits
    for a choice or skips, Execute, Run Script, a selection of statements
    and the log's Execute entries in that SQL Editor are refused with the
    reason in the status line; Stop is greyed while a choice waits.
    Closing the SQL Editor while a choice waits still cancels and undoes
    the statement: that is part of Close Result, still to be built.
13. Commit and Rollback during a fetch, as built: the request waits in the
    SQL Editor (one per tab) and runs on the UI thread when the fetch has
    ended `Complete` or `Partial`, on the tab's own session, which no one
    else can borrow meanwhile; it is dropped and said for `Stopped` and
    `Failed`, except when it was asked together with Cancel and Undo and the
    undo was confirmed on the session (a refused undo ends `Failed` and
    drops the request, said). The
    toolbar's Commit and Rollback are lit while the rows of a statement
    that changes rows are read.
14. The reservation, as built: the SQL Editor's own session is borrowed by
    no one else, so the refusal sits in the SQL Editor. While the rows of a
    statement that changes rows are read, while a choice waits and while
    rows are skipped, a new statement there is refused with the reason. A
    query that only reads still gives way to the next statement, which
    stops it as Stop does: nothing is lost by that. The assistant's tools
    that use the SQL Editor's session count the tab as busy meanwhile and
    are refused at once, before anything is set for them.
15. Stop, Stop All Queries and closing the SQL Editor end the reading of a
    statement that may have written by Cancel and Undo in the worker,
    whose end says whether the undo was confirmed; a bare cancel could
    find the last row already read and the statement complete. Closing
    waits for that end before it asks about earlier work, and names a
    refused undo in that question. While rows are skipped the SQL Editor
    does not close: the user chose to keep the statement's changes.
