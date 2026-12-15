# Closing a connection that is still in use

Design note for beta checklist item A5, fourth version after three review rounds, with what the
implementation changed marked "As built".

## The defect

`toConnectionRegistry::removeConnection` deletes the `toConnection`. Its
destructor waits up to three seconds for lent sessions to come back and then
frees the object whatever the answer. Three cases end badly.

1. **A statement that does not return.** A worker sits in a database call
   with a loan. After three seconds the connection is freed. When the call
   returns, the loan's destructor calls `putBackSub` on freed memory, and
   anything the worker reads through `ParentConnection` (traits, cache,
   version) is freed too. Debug builds stop on the assertion instead.
2. **Work that has not borrowed yet.** Several places start a thread with a
   bare `toConnection` pointer or reference and take the loan inside the
   thread. Until that loan exists the connection counts no user, so the
   destructor does not wait at all.
3. **A session returned during a keep-alive ping.** `putBackSub` takes the
   session out of the lent set and parks it; the ping thread later queues a
   call to return it. Between the two the session is in neither the idle nor
   the lent set. The destructor deletes the idle sessions and dies; Qt drops
   the queued call with the object. The session is never rolled back or
   closed and stays open on the server until TOra exits.

Close can also hang without limit today: it joins the ping thread, waits for
the Oracle facts lookup, takes the cache's background lock (held across
database work) and the pool's lock (held across a login and across the
rollback of a returned session).

## Where a connection is used off the interface thread

| Place | Takes its loan | Exposed to |
|---|---|---|
| `toEventQuery` (the local index reads through it too) | constructor, interface thread | 1 |
| Worksheet Run Script, assistant session | interface thread, loan shared with the worker | 1 |
| Debugger window `inBackground` (three starts) | inside the thread | 1, 2 |
| Debugger session: engine thread, then `runTarget` (JDWP, DBMS_DEBUG) | engine thread, before the target runs | 1, 2 |
| Import engine | inside the thread | 1, 2 |
| `toCache` refresh | inside the thread, per request | 1, 2 |
| `toOracleFacts` | global pool thread; `forget()` waits for it; `get()` can start it again after `forget()` | 1, 2 |
| Keep-alive ping | holds sessions, no loan | 3 |

Two more owners delete a connection directly today: the registry when it
refuses a duplicate, and Test in the connection dialog. Both constructors
start background work (keep-alive, facts) before the connection is
registered, so those objects can already have users.

## Design

**A closed connection is not freed while anything uses it.** The whole
`toConnection` object outlives its users, not only its pool: loans and
workers reach well beyond the pool (`ParentConnection`, traits, cache,
provider).

### The life record

Each connection has a small heap object, its *life*, held by
`std::shared_ptr` from the connection, from every use and from every call
queued on its behalf. It holds a mutex, the count of uses, the flags
`Sealed` and `Closed`, and the pointer to the connection (null once
deleted). A thread that drops a use touches only the life record afterwards,
never the connection.

A *use* is held by:

- a `toConnectionSubLoan`, from before `borrowSub` until after `putBackSub`
  has returned and released the pool's lock;
- a `toConnectionUse`: a copyable handle taken on the interface thread
  before a thread starts and carried into the work by value;
- whoever made the connection, from its constructor: the registry once it
  has accepted it, until the end of `retire`.

All three change the count under the life's mutex:

- **Taking a new use** fails once `Sealed` is set.
- **Copying a use** always succeeds: the copy proves the count is above
  zero. Nothing can raise the count from zero.
- **Dropping the last use** of a closed connection claims the deletion in
  the same locked step and posts a call carrying the life record to the
  *dispatcher*, a `QObject` of the interface thread that belongs to no
  connection and is created before the first one. This is the same on every
  thread, the interface thread included.

The dispatcher takes the pointer out of the life record under the mutex,
releases the mutex, and deletes the connection. Nothing is done under the
life's mutex but counting and claiming: no database call, no join, no
deletion.

As built: the dispatcher does not delete while a question or a modal window
is open (it looks again a fifth of a second later), because the code that
opened it may hold the connection without a use. It does not wait for the
outermost event loop, as this note first said: TOra runs loops of its own
for long stretches (Run Script, the smoke test's waits), and a closed
connection would not go for as long.

Because the registry holds a use until `retire` has finished, the last
release is the only deletion path.

Rule for code: no thread other than the interface thread touches a
`toConnection` without a use. `borrowSub` on a sealed connection throws
"connection is closed"; a loan in hand still returns its session.

### Activation

The constructors start nothing. `activate()`, called by the registry after
the connection is accepted, starts keep-alive, facts and cache. A refused
duplicate and a Test connection are never activated; both are retired
through the registry like any other.

### Close

`toConnectionRegistry::retire(connection)` is the only way a connection
ends. On the interface thread:

1. The tools are closed, as today, before anything else. A tool may post an
   edit, commit, roll back and take its first loan while it closes, and the
   user may cancel; a canceled close leaves the connection fully usable.
2. `Sealed` is set. From here nothing new can start: no use, no loan, no
   facts lookup (waiters are woken with "not known"), no cache refresh, no
   follow-on index query.
3. `closing` is emitted, the timer stopped, child objects that hold loans
   (local index, cache) told to stop and release them.
4. The cache is written only if its background lock is free at once.
5. A copy of the registry's use becomes the connection's *cleanup use*,
   and the dispatcher is asked to end its idle and to-return sessions
   (below).
6. The connection leaves the registry's model and goes on its closed list.
   `Closed` is set and the registry drops its use.

`retire` joins no thread and waits on no lock that is held across a
database call. As built it keeps the bounded wait of today (three seconds
at most, for sessions that are lent or on their way back), so the ordinary
Disconnect has ended every session when it returns; after it nothing is
waited for. Objects that belong to the connection and read through it (the
local index) are deleted in step 3. If uses remain, the status line says "Disconnected.
Background work on this connection is still finishing."

### Ending sessions

The pool's lock is held only to move a session between sets, never across
a login, a rollback or a logoff. A session being logged in or returned is
*in transit*: it belongs to the thread doing that work, which holds a use.

The cleanup of step 5 detaches the idle and to-return sessions under the
pool's lock, ends them outside it, and looks again until both sets are
empty and nothing is in transit; if the lock is busy it asks the dispatcher
to call it again. Only then is the cleanup use dropped. So the object
cannot go while a session of it is still to be ended, whichever thread
drops the use before it.

A session returned to a sealed connection is rolled back by the returning
thread, as today, and then put in *to-return* where it would have gone back
to the pool; no borrower can take it from there, and the cleanup ends it on
the interface thread. A session that today is ended by the returning thread
(broken, failed rollback, altered session state, pool full) still is.

**For each session this change makes every database call on the thread
that makes it today.** A returned session is rolled back on the thread that
returns it; a session that would have gone idle is ended on the interface
thread; a session that would have been discarded is ended where it is
returned. See "Thread
affinity of the Qt drivers" below for what that leaves open.

### A session is always in a set

Under the pool's lock every session is in exactly one of: idle, lent, in
transit, to-return, pinged-idle, returned-while-pinged. A lent session that
is pinged stays lent: it belongs to its borrower. An idle session is taken
out of the idle set for its ping, so neither a borrower nor the cleanup can
claim it meanwhile. When the ping thread is done it moves pinged-idle back
to idle (or to *to-return* on a sealed connection) and
returned-while-pinged to *to-return*, and asks the dispatcher to process
that set, with a copy of the round's use. The cleanup, and the exit drain,
process *to-return* as well, so a session whose queued call never runs is
still found and ended.

### Who owns what, and which thread cleans up

| Case | Owner while it waits | Trigger | Cleanup thread |
|---|---|---|---|
| Blocked worker | closed list; the life is held by the worker's loan | the call returns, the loan returns the session and drops its use | session: the worker's thread, as today. Object: interface thread, through the dispatcher |
| Task before its first borrow | closed list; held by the task's `toConnectionUse` | the task runs, `borrowSub` throws, the task ends | interface thread |
| Session returned mid-ping | session: *to-return* set. Object: held by the round's use, then the queued call's copy | the dispatcher's call, or `retire`, or the exit drain | interface thread |

### Exit

Qt destroys the registry's children at static teardown, there is no event
loop then, and a blocked task on the global thread pool keeps the process
from ending. So exit is a sequence of steps on the outermost event loop,
none of which runs a loop of its own (a nested loop would hold back the
deletions it waits for):

1. The first close request, after the tools and the uncommitted-work
   questions have agreed, is not carried out. It starts the sequence:
   quitting on the last window is switched off, no connection can be
   opened and no work started, and every connection is retired.
2. When the closed list is empty, TOra quits. That is the ordinary exit; no
   question is seen.
3. If the list is not empty five seconds later, a question is shown without
   blocking (a window of its own, not modal: a modal one would hold back
   the deletions it waits for):

   > TOra is waiting for the database.
   > Some operations have not finished. Quitting now may leave their
   > outcome unknown.
   > [Wait] [Quit now]

   Wait is the default and changes nothing. The question closes by itself,
   and TOra quits, when the list becomes empty. Quit now saves the
   settings, finishes essential files and ends the process without running
   static destructors (`std::_Exit`).

Quit now is only for exit, never for Disconnect, and only by the user's
choice. What it gives up is said in the question: a statement that has not
answered may or may not have taken effect (a commit already sent is not
undone by quitting), and its locks are held until the server notices the
lost session. The five seconds count only while the interface thread can
run; a driver call that blocks it (ending an idle session of an unreachable
server) delays the question too.

### What changes for callers

Nothing in the public interface of `toConnection`, `toConnectionSubLoan` or
`toEventQuery`. Each thread start in the table takes a use on the interface
thread and carries it. The debugger session takes one when the engine is
made and hands it on to the target. `toOracleFacts::forget` no longer
waits. Test in the connection dialog always makes its own instance.

## Tests

A barrier is a named point where a thread waits on a condition that only
the smoke test can arm (`--smoke-test`); unarmed it costs one atomic read.
The interface thread runs the test and is never held at one.

As built, `tora --smoke-test` with `TORA_SMOKE_ONLY=ownership` runs these
alone; they are part of every full run.

| Step | Barrier | Checked |
|---|---|---|
| Session on its way back (twice) | `session.return`, then `session.rollback` | Disconnect returns within its bound; the object exists; after the barrier one deletion; the session is ended by the interface thread; no session left |
| Task before its first borrow | the test's own | Disconnect returns at once; the task is told "This connection is closed.", opens no session; one deletion |
| Sessions pinged at close | `ping.done` | the pinged idle session is not given to a borrower; the lent one given back meanwhile and the idle one are ended once each, on the interface thread |
| Last use let go by a worker; a question open | `use.last` | no deletion before the worker has said so; none while the question is open; one after |
| Login that has not answered | `session.login` | the new session is ended by the thread that opened it; the borrower is told |
| Login that fails after the close | `session.login`, then the login made to fail | the borrower gets the login's error; the connection is deleted |
| Disconnect canceled at an editor's Save question, then Discard | none | after Cancel the connection is registered and runs a statement; after Discard it is gone |
| Full pool at close | `session.return` | the late session is ended where it is returned, the pool's by the interface thread |
| Session the server has closed (MySQL, MariaDB, PostgreSQL) | `ping.done` | discarded once by the ping, with the connection open and with it closing |
| Refused duplicate; a connection only tried | none | both end their sessions and are deleted |
| Oracle: lookup of what the login can read; the debugger's background read | `facts.start`, `debugger.background` | Disconnect does not wait; nothing is read; the object goes after |
| Object cache's read asked for, not started | `cache.refresh` | Disconnect does not wait; the read holds no session; the object goes after it |

`TORA_SMOKE_ONLY=exit` closes the main window as its user does, in six
cases chosen by `TORA_TEST_EXIT`: `plain` (nothing out: no question),
`wait` (Wait; the question is back five seconds later; the statement then
answers and TOra exits by itself), `waithidden` (the statement answers
while the question is away), `quit` (Wait, then Quit now), `quitescape` and
`quitclose` (the question dismissed by Escape and by its window's close,
then Quit now). In every case but `plain` a worker holds a session; on
PostgreSQL and MySQL the runner has it leave an insert uncommitted. A
runner with a watchdog judges how the process ended and, on those two,
reads the server before and afterwards: the login's sessions are back to
their number and no row of the insert is there. On Oracle only the way the
process ended is judged.

Failure paths not tested, and why:

- a rollback or logoff that blocks the interface thread: the test runs on
  that thread and cannot hold it;
- a cache read, or any statement, already blocked inside the driver and
  never answering: the steps hold a worker before or after its call, not in
  it;
- what an Oracle server holds after exit: the runner has no second login
  there;
- exit during a login, and exit with an editor's question open;
- a network that goes away under an idle session at Disconnect;
- Windows and macOS, and the thread sanitizer.

Each session knows the thread that opened it, as a number no later thread
gets again; with `--smoke-test` the thread that ended it is kept beside it.
The steps above read those.

## Thread affinity of the Qt drivers

Qt documents that a `QSqlDatabase` may be used only from the thread that
created it. TOra has never met that for MySQL, MariaDB and PostgreSQL: a
pooled session is opened by whichever thread borrows first and is then used
by the worker thread of each statement in turn. Those threads live for one
statement, so for most sessions the creating thread is gone long before the
session is ended. There is no owning thread to route cleanup to.

The fix is a lasting thread that opens, uses and ends a session (one per
session, or one serving several in turn): the session-owned executor
already listed for after the beta, with a checklist row of its own for the
Qt providers. It changes how
every statement runs and is not part of A5. A5 therefore keeps every
database call on the kind of thread that makes it today and adds none; it
does not make the affinity question better or worse. The Oracle provider is
not affected (OCI in threaded mode has no such rule).

Consequence kept for the beta: ending idle sessions on the interface thread
can hold Disconnect for the driver's own network timeout when the server is
unreachable, as today.

## Not in this change

- Workers still read traits and cache of a closed connection. Safe now, not
  tidy; a session-owned executor is on the list for after the beta.
- The import window waits for its worker when it is closed. That is a delay
  of the tool, not of the registry; it gets its own checklist row.
- Checklist items A9 and A15 are separate.

## Alternative considered

A pool core held by `std::shared_ptr` from the connection and each loan
(the checklist's first wording). It keeps the pool alive but not what
workers reach through `ParentConnection`, and a task that has not borrowed
holds no loan. Keeping the whole object gives the guarantee with a change
confined to `toConnection`, the registry and the thread starts.

## Decisions needed

1. Exit: the question with Wait and Quit now, as above. It is one small
   new question under the freeze, in place of ending the process unasked.
2. Thread affinity: accept that A5 leaves it as it is, with the executor
   after the beta, or pull the executor into the beta.
