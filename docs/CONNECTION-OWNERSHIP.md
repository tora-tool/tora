# Closing a connection that is still in use

Design note for beta checklist item A5, fourth version after three review rounds.
Nothing here is built yet.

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
releases the mutex, and deletes the connection. It does so only at the
outermost event loop: a call that arrives while a question or a script has
its own loop open is put off until that loop has ended, so no code further
down the stack is left holding a deleted connection. Nothing is done under
the life's mutex but counting and claiming: no database call, no join, no
deletion.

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
database call. If uses remain, the status line says "Disconnected.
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
   blocking (`open()`):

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

A barrier is a named point where the code waits on a semaphore that only
the smoke test can arm (`--smoke-test`); unarmed it costs one atomic read.
All steps run in the sanitizer build and on every provider where the code
is shared.

| Step | Barrier | Checked |
|---|---|---|
| Statement that does not return | query worker, after the statement, before the loan is released | Disconnect returns; the object exists; after the barrier it is deleted once and a second login sees none of its sessions |
| Last release, worker not last | worker, before the registry drops its use | the worker posts nothing; one deletion, by the registry's release |
| Last release, worker last | worker, after its decrement and before its post, `retire` already over | one deletion, on the interface thread |
| Last release while a question is open; Disconnect asked twice | as above | no deletion while the question's loop runs; one after it |
| Session opened on the interface thread, lent to a worker, returned clean after the seal | worker, just before its return | rolled back by the worker; ended on the interface thread; never borrowed again |
| Final rollback or logoff blocks on the interface thread (assistant reset, idle session) | inside each | nothing is freed early; after the barrier one deletion |
| Pool lock busy at close | after the cleanup found the lock busy, before the registry drops its use; the rollback of the returning session is blocked | Disconnect returns; the object stays until the cleanup has ended every session |
| Tool closing: unposted first edit, then commit, rollback, cancel | none | each does what it does today; cancel leaves the connection usable |
| Task before its first borrow | start of the debugger's background work; same for engine creation, cache refresh, facts | Disconnect returns at once; the task reports "connection is closed", opens no session; the object is gone |
| Session returned mid-ping | ping thread, after its pings and outside the pool's lock; a second one after the call is queued | for a lent and for an idle session: ended exactly once, seen from a second login; never back in the pool |
| Close while a login, a rollback of a returned session, a cache read is blocked | inside each | Disconnect returns within its bound each time |
| Duplicate refused; Test connection | none | no background work was started; the object is deleted |
| Exit with a blocked facts lookup and a queued return | in each; run as a child process under a watchdog | ordinary exit shows no question; with a barrier held the question appears; released while it shows, it closes and TOra exits; Quit now ends the process; a blocked interface callback is ended by the watchdog and reported |

In the smoke build each session records the thread that opened it, as a
token that is not a reusable thread id, and where it was returned and
ended. The steps above compare those with what the unchanged code does for
the same session.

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
