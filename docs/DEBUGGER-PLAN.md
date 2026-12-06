# PL/SQL debugger: plan

Status: approved by Mark Williams on 2026-12-06, with design input from Ivan
Brezina (author of the TOra 2 debugger). Work starts with step 1 (the JDWP
spike) and step 3 (the `DBMS_DEBUG` engine). The debugger is not part of the
4.0 beta; the README's support table lists it as in progress.

## Goal

Step through stored PL/SQL from TOra 4: breakpoints, step into / over / out,
call stack, local and package variables, watches, changing a value, running
to the cursor. It is the main feature a Toad user misses.

## What the old debugger was, and why it went

TOra 2 had a debugger on `DBMS_DEBUG` (`obsolete/debug/todebug.cpp`, about
3,500 lines; on `master`, removed from `tora4` in `3fe28c0e`, readable with
`git show 3fe28c0e^:obsolete/debug/todebug.cpp`). It was retired at the move
to Qt 5 because it was:

- unfinished and unstable,
- wrong for several data types,
- written against a connection API that no longer exists,
- hanging the window: it made database calls on the main thread
  (`toDebug::sync`, `continueExecution`, `processWatches` all run a query and
  wait).

What is still useful in it: the sequence of `DBMS_DEBUG` calls and their
flags, the mapping of reason and error codes to text (`getErrorText`,
`updateState`), the watch queries (`GET_VALUE`, `GET_INDEXES`, `SET_VALUE`),
and the way an anonymous block is built to call a routine with its parameters
(`constructAnonymousBlock`). The interface and the threading are not reused.

Still built in TOra 4: `src/editor/todebugtext.cpp`, the editor with the
breakpoint margin.

## Rules

1. **The UI thread never makes a blocking database call.** Today the only
   exceptions are testing/opening a connection and the cancel (`OCIBreak`).
   The debugger follows the `toEventQuery` pattern: work runs on background
   threads, results come to the UI through queued signals.
2. **A debug session takes two dedicated connections out of the pool**, the
   target (the session that runs the code) and the controller. Each has its
   own thread. Neither is given to anything else while the session lasts, and
   neither is the worksheet's session: the user's uncommitted work is not
   touched.
3. One debugger interface over an engine interface, with two engines:
   `DBMS_DEBUG_JDWP` first, `DBMS_DEBUG` as the fallback when the database
   cannot connect back to the PC.
4. Nothing commits or rolls back for the user. When a debug run ends the
   target session is left as the code left it, and the debugger says whether
   it holds uncommitted changes, with Commit and Rollback offered as in the
   SQL Editor.

## Checked on the test database (Oracle AI Database 26ai, 23.26.1)

| Check | Result |
|---|---|
| `SYS.DBMS_DEBUG` exists, valid, executable by PUBLIC | yes |
| `SYS.DBMS_DEBUG_JDWP` exists, valid, executable by PUBLIC | yes |
| `DBMS_DEBUG` with two sessions: `INITIALIZE`, `DEBUG_ON`, `ATTACH_SESSION`, `SYNCHRONIZE`, `CONTINUE` with `BREAK_NEXT_LINE`, `GET_VALUE` | works: an anonymous block was stepped line by line (lines 1, 2, 3) and a local variable read (`n = 1`) |
| `DBMS_DEBUG_JDWP.CONNECT_TCP` to a listener on the same machine | refused: `ORA-24247: network access denied by access control list (ACL)`. The login has `DEBUG CONNECT SESSION` but no `jdwp` ACL entry. This is the failure the fallback exists for. |

Not yet checked: `DBMS_DEBUG` on stored units (breakpoints by line in a
package body, step into another unit, variables of every type), and anything
of the JDWP conversation itself, which needs the ACL entry below granted by a
DBA on the test database.

## Structure

```
 UI thread                         worker threads
 ---------                         --------------
 toDebugger (tool window)
   editors with breakpoint margin
   stack, variables, watches,      toDebugSession (QObject, lives in the
   output, status                    session thread; owns the engine)
        |  queued signals   <------    toDebugEngine (interface)
        |  queued requests  ------>      toDebugEngineJdwp
                                         toDebugEngineDbmsDebug
                                    target thread      controller thread
                                    (connection 1)     (connection 2, or the
                                                        JDWP socket)
```

### Engine interface

Requests (asynchronous, each answered by a signal; none blocks the caller):

- `start(unit, arguments)`: run a routine, an anonymous block or a trigger's
  firing statement in the target session.
- `setBreakpoint(unit, line, condition)`, `clearBreakpoint(id)`,
  `enableBreakpoint(id, on)`.
- `resume()`, `stepInto()`, `stepOver()`, `stepOut()`, `runTo(unit, line)`,
  `pause()`, `stop()`.
- `requestStack()`, `requestVariables(frame)`, `requestChildren(variable)`
  (records, collections, objects, expanded on demand), `evaluate(frame,
  name)`, `setValue(variable, text)`.

Events (signals): `started`, `stopped(reason, unit, line, frame count)`,
`resumed`, `finished(outcome, error, uncommitted)`, `stack(frames)`,
`variables(frame, list)`, `output(lines)` (`DBMS_OUTPUT`), `breakpointSet /
breakpointFailed(id, why)`, `engineError(what, hint)`.

Values cross the thread boundary as plain data: name, declared type, a text
form, flags (null, not available, has children, changeable). The UI never
holds an OCI or JDWP handle.

### Threads and connections

| | JDWP engine | DBMS_DEBUG engine |
|---|---|---|
| Target connection (thread 1) | `ALTER SESSION SET PLSQL_OPTIMIZE_LEVEL = 1`; `DBMS_DEBUG_JDWP.CONNECT_TCP(host, port)`; then runs the user's call and blocks in it until it ends; `DISCONNECT` | the same `ALTER SESSION`; `DBMS_DEBUG.INITIALIZE`, `DEBUG_ON`; then runs the user's call and blocks; `DEBUG_OFF` |
| Controller (thread 2) | a TCP listener and one socket, driven by Qt's event loop in its own thread; speaks JDWP as the debugger. The second pooled connection is used for what JDWP does not give well: source of units not open in an editor, `ALL_ERRORS`, compiling with debug information | `ATTACH_SESSION(id)`, then one blocking call at a time: `SYNCHRONIZE`, `CONTINUE`, `GET_VALUE`, `SET_BREAKPOINT`, `PRINT_BACKTRACE`, ... |
| What "paused" means | a `Breakpoint`, `SingleStep` or `Exception` event arrived; the VM's thread is suspended | `SYNCHRONIZE` / `CONTINUE` returned with a reason |
| Pause while running | `VirtualMachine.Suspend` | not possible in `DBMS_DEBUG` (the controller is blocked in `CONTINUE`): the button is disabled and says why |
| Stop | `VirtualMachine.Dispose` or `Exit`, then cancel the target call (`OCIBreak`) if it has not returned | `CONTINUE` with `ABORT_EXECUTION`, then `DETACH_SESSION`; cancel the target call if it has not returned |

Both worker threads are plain `QThread`s with an object living in them, as
`toEventQueryWorker` is. Requests reach them as queued invocations; a request
that arrives while the engine is busy is queued in the session object, not
blocked on. `DBMS_DEBUG.SET_TIMEOUT` is set short (a few seconds) and
`SYNCHRONIZE` retried in a loop, so that Stop and closing the window are
noticed without waiting out Oracle's default of an hour.

Compiling for debug (`ALTER ... COMPILE DEBUG`, or `PLSQL_OPTIMIZE_LEVEL = 1`
with a normal compile) changes the stored unit, and on a shared database it
reaches other people. The debugger never recompiles without asking, and the
question says plainly, with the units named:

- recompiling a package resets its state (package variables, open cursors)
  for **every session that is using it**: the next call of each such session
  fails with `ORA-04068` once, and whatever the package remembered is gone;
- units that depend on a recompiled one are invalidated and recompile at
  their next use;
- the compile may wait on locks while another session is running the unit,
  and others may wait on it;
- on a database other people work on, do this only where that is acceptable.

On a connection marked Production the same confirmation the assistant's
changes need comes first.

## The JDWP engine

The database plays the Java VM and connects out to TOra; TOra is the
debugger and must implement the wire protocol itself (there is no JVM in
TOra and none will be added).

Protocol pieces needed (Java Debug Wire Protocol, as published with the JDK):

- Transport: a TCP listener, the 14-byte handshake `JDWP-Handshake` in both
  directions, then packets with an 11-byte header (length, id, flags,
  command set + command, or error code). IDs have the sizes the VM reports in
  `VirtualMachine.IDSizes`.
- `VirtualMachine`: Version, IDSizes, Capabilities, AllClasses /
  ClassesBySignature, AllThreads, Suspend, Resume, Dispose, Exit.
- `ReferenceType`: Signature, SourceFile, Methods, Fields, GetValues.
- `Method`: LineTable, VariableTable.
- `ThreadReference`: Name, Status, Frames, FrameCount, Suspend, Resume.
- `StackFrame`: GetValues, SetValues, ThisObject.
- `ObjectReference`, `StringReference`, `ArrayReference`: ReferenceType,
  GetValues, Value, Length, GetValues (for records, collections and object
  types).
- `EventRequest`: Set, Clear, ClearAllBreakpoints, with the modifiers
  LocationOnly, Step, ClassMatch, Count, ExceptionOnly.
- `Event.Composite`: VMStart, VMDeath, ClassPrepare, Breakpoint, SingleStep,
  Exception, ThreadStart, ThreadDeath.

Size estimate, C++ on Qt (QTcpServer, QDataStream-like reader):

| Part | Lines | Notes |
|---|---|---|
| Packet framing, handshake, listener, request/reply matching, timeouts | 500 | generic, testable alone |
| Encoders and decoders for the commands above | 1,200 | about 35 commands, most are a few fields |
| Event parsing and the request table | 400 | |
| Mapping to PL/SQL: units to classes, lines, frames, variables and their types to text, breakpoints set before a unit is loaded (ClassPrepare) | 1,500 | the part that depends on how Oracle presents PL/SQL; see the unknowns |
| Tests: a scripted fake VM over a local socket (as `tests/assistantacptest.cpp` does for ACP) | 900 | no database needed in `ctest` |
| **Total** | **about 4,500** | three to four weeks of work before the UI |

Unknowns to settle with a spike before anything else is built (two days,
needs the ACL entry on the test database): how Oracle names units as classes
and routines as methods, how PL/SQL types arrive (scalars, `%ROWTYPE`,
collections, cursors, object types), whether line numbers are those of
`ALL_SOURCE`, how an anonymous block appears, what the VM sends when the
call ends, and whether `DBMS_DEBUG_JDWP_CUSTOM` hooks are needed. Oracle
documents the package, not this mapping; SQL Developer's behavior is the
reference, observed on the wire. The estimate above holds if the mapping is
as regular as it is said to be; the spike says so or corrects it.

Settings: callback host (default: the address the database session sees the
client as, from `SYS_CONTEXT('USERENV','IP_ADDRESS')`, which is what the
database has to reach), callback port or port range (default: any free
port), both in Preferences and overridable for a connection (a VPN or NAT
address is per network).

## The DBMS_DEBUG engine

Ported call by call from the old code, on the new threads. Differences from
the old one that answer Ivan's list:

- no call on the UI thread, ever;
- values read with `GET_VALUE` for scalars and `GET_INDEXES` plus one
  `GET_VALUE` per element for collections, fetched lazily when a node is
  expanded, with a cap, so a 100,000-element table does not stall a step;
- types `DBMS_DEBUG` cannot show (object types, some cursors, LOBs beyond
  its buffer) are listed as "not available with this engine" instead of
  wrong;
- a full test pass over data types in the smoke test (a scratch package
  made and dropped by the test).

Limits to state in the interface and the help: no pause of running code, no
debugging of code that runs in another session (jobs, the application's own
sessions), values of some types not shown. Oracle has declared `DBMS_DEBUG`
deprecated; it is present and working in 26ai.

Estimate: 1,500 lines with its tests, two weeks.

## Interface

One tool, "PL/SQL Debugger", opened from the PL/SQL Editor and the Schema
Browser (Debug on a procedure, function, package routine or trigger):

- the source in editors with the breakpoint margin (`toDebugText`), the
  current line marked; units opened as the stack reaches them, read-only
  while running;
- Stack, Variables (locals and parameters of the chosen frame, package
  variables below), Watches, Breakpoints (all, with enable and condition),
  Output (`DBMS_OUTPUT`);
- a parameter dialog for the call, remembered per routine (the old
  `constructAnonymousBlock`, on the current parser);
- toolbar and keys as Toad's, with every difference named when the keys
  are assigned; the debugger's keys apply only in its window (F9 is taken
  in the editor);
- a status line that always says which engine is in use and why.

Estimate: 2,500 lines, three weeks, with the smoke-test steps.

## Connection test and diagnostics

"Test debugging" (in the debugger and in Preferences) runs on a worker
thread and reports each step with what to do about it:

| Step | Failure | Shown as |
|---|---|---|
| Privileges | no `DEBUG CONNECT SESSION` | "The login may not debug: a DBA runs `GRANT DEBUG CONNECT SESSION TO <user>`" |
| | unit of another schema without the `DEBUG` privilege on it | names the unit and `GRANT DEBUG ON <owner>.<unit> TO <user>`; `DEBUG ANY PROCEDURE` is mentioned only as the broad alternative, and called that |
| Unit | not compiled with debug information | offers to recompile, names what changes |
| Listener | port in use, or no permission to listen | names the port, offers another |
| Callback | `ORA-24247` | "The database has no network ACL that lets <user> connect to <host>: a DBA runs the `DBMS_NETWORK_ACL_ADMIN.APPEND_HOST_ACE` statement below" (the statement is shown filled in and can be copied) |
| | `ORA-30677` session is already connected to a debugger | "Another debugger holds this session" |
| | `ORA-30683` / `ORA-12535` / timeout: failure establishing the connection | "The database server could not reach <host>:<port>. A firewall, NAT or VPN is in the way. Callback host and port can be set in Preferences; if the network does not allow it, use the DBMS_DEBUG engine" |
| | handshake not received after connect | names what arrived |
| Result | JDWP not usable | switches to `DBMS_DEBUG` for this connection after saying so, remembered per database until tested again |

The JDWP ACL statement the help page and the dialog give (12c and later):

```sql
BEGIN
  DBMS_NETWORK_ACL_ADMIN.APPEND_HOST_ACE(
    host => '<the PC, or * for any>',
    ace  => XS$ACE_TYPE(privilege_list => XS$NAME_LIST('jdwp'),
                        principal_name => '<USER>',
                        principal_type => XS_ACL.PTYPE_DB));
END;
/
GRANT DEBUG CONNECT SESSION TO <user>;
-- for code in another schema, unit by unit (recommended):
GRANT DEBUG ON <owner>.<unit> TO <user>;
```

`GRANT DEBUG ANY PROCEDURE TO <user>` is the broad alternative: it lets the
user debug, and so read the variables of, any PL/SQL in the database. The
help page and the diagnostics recommend the grant on the unit first and
name this one only as the alternative, flagged as broad. A user's own code
needs neither.

A help page ("Debugging PL/SQL: what the DBA grants") carries these with an
explanation of the callback, for the help session to add.

## Failure cases during a session

| Case | Behavior |
|---|---|
| The target call ends (normally or with an unhandled exception) | `finished` with the error text and line; engine detached; both connections kept for the next run until the window closes |
| The target session is killed, or the network drops | the target thread reports the error; the controller is told to stop; the window says the session is gone and offers to start a new one |
| The controller connection or the JDWP socket drops while the target is paused | the target is canceled (`OCIBreak`); if it does not return, the session is abandoned (closed, not returned to the pool) |
| The user closes the window, the connection or TOra while paused | Stop is sent, the target canceled, both threads joined with a time limit; nothing waits forever, and a session that does not answer is abandoned |
| A breakpoint cannot be set (line without code, unit without debug information) | shown on the breakpoint with the reason; the run goes on |
| A step lands in a unit without debug information or without a readable source (wrapped) | the stack shows it; stepping out is offered; no empty editor |
| A value cannot be read | "not available", with the engine's reason; never a wrong value |
| Code under debug calls `COMMIT` | nothing special: it is the target session's own transaction; the debugger reports "transaction ended" after the step |
| Debugging on a connection marked Production | allowed only after the same confirmation the assistant's changes need |
| The database is older than the minimum | JDWP needs 11.1 for the package and 12.1 for the ACL statement above; the test says what it found |

## Order of work

1. JDWP spike against the test database (needs the ACL entry): record the
   conversation for a procedure, a package, an anonymous block and a
   trigger; settle the unknowns; correct the estimates.
2. Engine interface, session object, the two threads, with a fake engine and
   tests. No database.
3. `DBMS_DEBUG` engine (it needs nothing from a DBA, so it can be tested
   first and everywhere).
4. The interface on the `DBMS_DEBUG` engine: first debugger a user can try.
5. JDWP protocol layer with the scripted fake VM.
6. JDWP engine, connection test and diagnostics, fallback.
7. Help page, smoke-test steps for both engines, the Toad keys.

About ten to eleven weeks in all on these estimates; step 1 can change that.

## Decided

- The debugger is a tool window of its own.
- It is not part of the 4.0 beta.
- The JDWP spike observes what the database sends: the same scratch
  procedure, package, anonymous block and trigger are debugged with Oracle
  SQL Developer and the traffic captured, as the reference for unit names,
  line numbers and variable types. SQL Developer's code is not inspected.

## Open questions

- Debugging a session that is not TOra's own (JDWP allows it with
  `DEBUG CONNECT ANY`): left out of the first version.
