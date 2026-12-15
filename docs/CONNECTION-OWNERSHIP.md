# Closing a connection that is still in use

Design note for beta checklist item A5. Nothing here is built yet.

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
   session out of the lent set and parks it in `ReturnedWhilePinging`; the
   ping thread later queues a call to return it. Between the two the session
   is in neither the idle nor the lent set. The destructor waits for the ping
   thread, deletes the idle sessions and dies; Qt drops the queued call with
   the object. The session is never rolled back or closed and stays open on
   the server until TOra exits. The destructor's wait for the ping thread has
   no limit either: a ping on a dead network holds Disconnect forever.

## Where a thread uses a connection

| Place | Takes its loan | Exposed to |
|---|---|---|
| `toEventQuery` | constructor, interface thread | 1 |
| Worksheet Run Script, assistant session | interface thread, loan shared with the worker | 1 |
| Debugger window `inBackground` (three starts) | inside the thread | 1, 2 |
| Debugger engines (JDWP, DBMS_DEBUG) `runTarget` | inside the thread | 1, 2 |
| Import engine | inside the thread | 1, 2 |
| `toCache` worker, local index | inside the thread | 1, 2 |
| `toOracleFacts` | inside a pool thread; `forget()` waits for it without limit | 1 (hangs instead) |
| Keep-alive ping | holds sessions, no loan | 3 |

## Design

**A closed connection is not freed while anything uses it.** The whole
`toConnection` object outlives its users, not only its pool: loans and
workers reach well beyond the pool (`ParentConnection`, traits, cache,
provider), so keeping only the pool alive would leave the rest dangling.

### Uses

A *use* is counted in one atomic counter, `Uses`. Two things hold a use:

- a `toConnectionSubLoan`, as today (`LoanCnt` stays for the pool's own
  bookkeeping);
- a `toConnectionUse`: a small copyable handle taken **on the interface
  thread before the thread starts** and carried into the work by value. It
  is the answer to case 2: the connection has a user from the moment the
  work is scheduled, whether or not it has borrowed yet.

Rule: no thread other than the interface thread touches a `toConnection`
without a use or a loan that was created on the interface thread. A loan
created inside a thread must sit under a `toConnectionUse`. In builds with
assertions, `borrowSub` called off the interface thread checks `Uses > 0`.

`toConnectionUse` cannot be taken from a closed connection (it throws, as
`borrowSub` then does), so the count of a closed connection only falls.

### Close

`removeConnection` calls a new `toConnection::close()` on the interface
thread instead of deleting. `close()` does what the destructor does today
(emits `closing`, stops the keep-alive timer, writes the cache, closes the
tools, closes the idle sessions), sets `Closed`, and keeps the short bounded
wait so the ordinary case still ends its sessions before Disconnect returns.
It does **not** wait for the ping thread or for `toOracleFacts`: both hold a
use instead.

Then:

- `Uses == 0`: the object is deleted at once, as today.
- otherwise it goes on the registry's list of closed connections. It is out
  of the registry's model, so no tool or dialog can reach it.

### Who owns it, and which thread cleans up

| Case | Owner while it waits | Trigger | Cleanup thread |
|---|---|---|---|
| Blocked worker | registry's closed list | the worker's loan (and use) is released when its call returns | session: the worker's thread, in `putBackSub`, as today. Connection object: interface thread |
| Task before its first borrow | registry's closed list, held by the task's `toConnectionUse` | the task runs, `borrowSub` throws "connection is closed", the task ends and drops its use | interface thread |
| Session returned mid-ping | registry's closed list, held by the ping round's use; the queued return carries a use of its own | the queued return runs on the interface thread | interface thread, for the session and then the object |

Releasing the last use of a closed connection posts one queued call to the
registry (`reap`), which runs on the interface thread, checks `Closed` and
`Uses == 0` again, and deletes the object. Because the count of a closed
connection cannot rise, the check cannot be overtaken. The queued return of
case 3 is posted before the ping round drops its use, so Qt delivers it
before `reap`; it also holds its own use, so the order is not relied on.

A session that comes back to a closed connection is rolled back and closed,
never pooled.

A worker that never returns keeps its connection object for the life of the
process. At exit the registry waits briefly and then leaves what is still in
use allocated; it is never freed under a thread.

### What changes for callers

Nothing in the public interface of `toConnection`, `toConnectionSubLoan` or
`toEventQuery`. The thread starts in the table get one line each (take a use
on the interface thread, capture it). The debugger's three `inBackground`
calls take a `toConnectionUse` in place of the bare pointer.
`toOracleFacts::forget` stops waiting; the pool task holds a use and drops
its result when the connection has closed.

## Tests

Each case gets a smoke step with a barrier, so nothing depends on timing. A
barrier is a named point where the code waits on a semaphore that only the
smoke test can arm (`--smoke-test`); unarmed it costs one atomic read.

| Step | Barrier | Checked |
|---|---|---|
| Statement that does not return | in the query worker, after the statement, before the loan is released | Disconnect returns; the connection object still exists; after the barrier opens the object is gone and a second login sees no session of it left on the server |
| Task before its first borrow | at the start of the debugger's background work | Disconnect returns at once; after the barrier opens the task reports "connection is closed", opens no session, and the object is gone |
| Session returned mid-ping | in the ping thread, after its pings, before the return is queued; the loan is given back while it waits | after Disconnect and the barrier, the session is closed on the server (seen from a second login) and the object is gone |

All three run in the sanitizer build on every provider; "seen failing
without the fix" there means a use-after-free report for the first two and a
session left on the server for the third. One step with a real sleeping
statement (no barrier) checks that the tool's own stop still ends it on
close.

## Not in this change

- Workers still read traits and cache of a connection that has closed. That
  is safe now (the object lives) but not tidy; a session-owned executor is
  on the list for after the beta.
- Sessions are still created and closed on whichever thread borrows or
  returns them.

## Alternative considered

Split the pool into a core held by `std::shared_ptr` from the connection and
each loan (the checklist's first wording). It keeps the pool alive but not
what workers reach through `ParentConnection`, and a task that has not
borrowed holds no loan, so case 2 would still need a second handle. It also
moves every member the providers use. Deferred deletion of the whole object
gives the same guarantee with a change confined to `toConnection`, the
registry and the thread starts.

## Questions for review

1. Should Disconnect say so when a statement is still running after the
   bounded wait ("one statement has not answered; its session ends when it
   does")? Today nothing is said.
2. Is leaving a still-used connection allocated at exit acceptable, or
   should exit wait longer for it?
