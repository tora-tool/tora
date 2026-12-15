# Closing a connection that is still in use

Design note for beta checklist item A5, second version after review.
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
- the registry, from registration until the end of `close()`.

All three change the count under the life's mutex:

- **Taking a new use** fails once `Sealed` is set.
- **Copying a use** always succeeds: the copy proves the count is above
  zero. Nothing can raise the count from zero.
- **Dropping the last use** of a closed connection decides the deletion in
  the same locked step. On the interface thread the connection is deleted
  then and there. On any other thread a call carrying the life record is
  posted to the *dispatcher*, a `QObject` of the interface thread that
  belongs to no connection and is created before the first connection. The
  call takes the mutex, finds the pointer still set and deletes; a second
  call finds it null. One deletion, always on the interface thread.

Because the registry holds a use until `close()` has finished, there is one
deletion path: the last release. `close()` never deletes.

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
ends. On the interface thread, after the tools have agreed to close:

1. `Sealed` is set. From here nothing new can start: no use, no loan, no
   facts lookup (waiters are woken with "not known"), no cache refresh, no
   follow-on index query.
2. `closing` is emitted, the timer stopped, the tools closed, child objects
   that hold loans (local index, cache) told to stop and release them.
3. The cache is written only if its background lock is free at once.
4. The idle sessions are taken out of the pool if the pool's lock is free
   within a short bounded wait, and handed to a closer thread that holds a
   use and ends them. If the lock is busy they stay; the holder of the lock
   is a user, and the last release ends them (below).
5. The connection leaves the registry's model and goes on its closed list.
   `Closed` is set and the registry drops its use.

Nothing in these steps joins a thread or waits on a database call. If uses
remain, the status line says "Disconnected. Background work on this
connection is still finishing."

A session returned to a sealed connection is rolled back and ended, never
pooled. The last release ends any session still in the pool before the
object goes.

### A session is always in a set

Under the pool's lock every session is in exactly one of: idle, lent,
pinging, to-return. The ping thread moves a session that was given back
during its ping to *to-return* and then asks the dispatcher to process that
set, with a copy of the round's use. Pinged idle sessions go back to idle,
or are ended if the connection was sealed meanwhile. `retire`, the last
release and the exit drain process *to-return* as well, so a session whose
queued call never runs is still found and ended.

### Who owns what, and which thread cleans up

| Case | Owner while it waits | Trigger | Cleanup thread |
|---|---|---|---|
| Blocked worker | closed list; the life is held by the worker's loan | the call returns, the loan returns the session and drops its use | session: the worker's thread, as today. Object: interface thread, through the dispatcher |
| Task before its first borrow | closed list; held by the task's `toConnectionUse` | the task runs, `borrowSub` throws, the task ends | interface thread |
| Session returned mid-ping | session: *to-return* set. Object: held by the round's use, then the queued call's copy | the dispatcher's call, or `retire`, or the exit drain | interface thread |

### Exit

Qt destroys the registry's children at static teardown, there is no event
loop then, and a blocked task on the global thread pool keeps the process
from ending. So exit has its own step, run while the event loop is alive,
after the tools and the uncommitted-work questions:

1. Every connection is retired.
2. One bounded drain for the whole program (proposed: five seconds) runs the
   event loop until no closed connection is left.
3. If some are still in use, settings are saved and files finished, a line
   is logged naming the connections, and the process ends without running
   static destructors (`std::_Exit`).

Step 3 is only for exit, never for Disconnect. What it gives up: the
sessions still in use are dropped by the operating system, not logged off,
so the server rolls back whatever they had open. Those are statements that
did not answer within the drain; anything the user was asked about has been
committed or rolled back before step 1. Output files are written through
temporary files, so an unfinished one leaves the original intact.
**This is a decision for Mark** (see below).

### What changes for callers

Nothing in the public interface of `toConnection`, `toConnectionSubLoan` or
`toEventQuery`. Each thread start in the table takes a use on the interface
thread and carries it. The debugger session takes one when the engine is
made and hands it on to the target. `toOracleFacts::forget` no longer
waits.

## Tests

A barrier is a named point where the code waits on a semaphore that only
the smoke test can arm (`--smoke-test`); unarmed it costs one atomic read.
All steps run in the sanitizer build and on every provider where the code
is shared.

| Step | Barrier | Checked |
|---|---|---|
| Statement that does not return | query worker, after the statement, before the loan is released | Disconnect returns; the object exists; after the barrier it is deleted once and a second login sees none of its sessions |
| Last release, worker first | worker, between its decrement and its post to the dispatcher, while `retire` runs | one deletion, on the interface thread |
| Last release, `retire` first | worker, before its decrement, until `retire` has returned | one deletion; no object left on the closed list |
| Last release inside a nested event loop (a question is open) | as above | one deletion, after the question's loop |
| Task before its first borrow | start of the debugger's background work; same for engine creation, cache refresh, facts | Disconnect returns at once; the task reports "connection is closed", opens no session; the object is gone |
| Session returned mid-ping | ping thread, after its pings and outside the pool's lock; a second one after the call is queued | for a lent and for an idle session: ended exactly once, seen from a second login; never back in the pool |
| Close while a login, a rollback of a returned session, a cache read is blocked | inside each | Disconnect returns within its bound each time |
| Duplicate refused; Test connection | none | no background work was started; the object is deleted |
| Exit with a blocked facts lookup and a queued return | in each; run as a child process under a watchdog | the process ends; with the barriers released it ends without the forced path |

Qt's SQL drivers are documented as usable only from the thread that opened
them, and TOra already ends sessions on worker threads. Whether that holds
for QMYSQL and QPSQL is tested on its own (a session opened on one thread,
rolled back and closed on another, under the sanitizer). If it does not
hold, sessions of those providers are ended on the interface thread and
Disconnect keeps that one delay.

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

## Decision needed

At exit, when a connection is still in use after the drain: end the process
without static destructors (proposed), or keep waiting with a "TOra is
waiting for the database" window that offers "Quit now". The second is a new
window; under the freeze the first is the smaller change.
