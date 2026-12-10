# PL/SQL debugger: plan

Status: approved by Mark Williams on 2026-12-06, with design input from Ivan
Brezina (author of the TOra 2 debugger). Work starts with step 1 (the JDWP
spike) and step 3 (the `DBMS_DEBUG` engine). In the 4.0 beta the debugger
is built in but hidden: Preferences, Global, "Enable PL/SQL debugger
(experimental)", off by default. The README's support table lists it as in
progress.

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
5. **Everything the debugger does can be logged.** A "debugger" category of
   `TLOG` records every request, every reply and every change of state of
   the two threads, with a timestamp and the thread's id (see Logging).
6. **While the target runs SQL it cannot be paused**, by either engine. The
   debugger says so while it lasts and offers Stop, which cancels the
   statement (see Long-running SQL).

## Checked on the test database (Oracle AI Database 26ai, 23.26.1)

| Check | Result |
|---|---|
| `SYS.DBMS_DEBUG` exists, valid, executable by PUBLIC | yes |
| `SYS.DBMS_DEBUG_JDWP` exists, valid, executable by PUBLIC | yes |
| `DBMS_DEBUG` with two sessions: `INITIALIZE`, `DEBUG_ON`, `ATTACH_SESSION`, `SYNCHRONIZE`, `CONTINUE` with `BREAK_NEXT_LINE`, `GET_VALUE` | works: an anonymous block was stepped line by line (lines 1, 2, 3) and a local variable read (`n = 1`) |
| `DBMS_DEBUG_JDWP.CONNECT_TCP` to a listener on the same machine, without a `jdwp` ACL entry | refused: `ORA-24247: network access denied by access control list (ACL)`. This is the failure the fallback exists for. |
| The same with the ACL entry | works: see "What the database sends" under The JDWP engine |

Not yet checked: `DBMS_DEBUG` on stored units (breakpoints by line in a
package body, step into another unit, variables of every type).

## Structure

```
 UI thread                         worker threads
 ---------                         --------------
 toDebugger (tool window)
   editors with breakpoint margin
   stack, variables, watches,      toDebugSession (QObject, lives in the
   output, status                    session thread; owns the engine)
        |  queued signals   <------    toDebugEngine (interface)
        |  one request    ------>       toDebugEngineJdwp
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
| Stop | cancel the target call (`OCIBreak`) first, then `VirtualMachine.Resume` if it is paused, so that the call returns with `ORA-01013`; then `DISCONNECT`. Not `Dispose` alone: measured, it detaches the debugger and the code **runs on to its end** | `CONTINUE` with `ABORT_EXECUTION`, then `DETACH_SESSION`; cancel the target call if it has not returned |

Both worker threads are plain `QThread`s with an object living in them, as
`toEventQueryWorker` is. Requests reach them as queued invocations, so the
caller never blocks, but **the session object holds no queue of requests**:
it is either idle (paused, or nothing running) or busy with one request. A
request that arrives while it is busy is refused at once, with a reason,
and the refusal is logged; it is not kept for later (see One request at a
time). Stop is the exception: it is taken in every state.
`DBMS_DEBUG.SET_TIMEOUT` is set short (a few seconds) and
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

### What the database sends (spike, 26ai 23.26.1)

Measured with a scripted listener against a scratch procedure, package,
trigger and anonymous block, and compared with a recording of Oracle SQL
Developer debugging the same procedure (the wire only). Oracle documents
the package, not this mapping, so every line here is an observation, to be
checked again on each database version TOra supports (19c first).

Connection

- The database opens the connection and sends `JDWP-Handshake` first; the
  debugger answers with the same 14 bytes. Then a `VMStart` event arrives
  with suspend policy "all": the debugger must send `Resume` before
  anything runs.
- `Version`: "Oracle Multilanguage Debugger", JDWP 1.0. `IDSizes`: field,
  method, object and reference type 4 bytes, frame 8. `Capabilities`
  answers; `CapabilitiesNew` and a `VMDeath` request are not implemented
  (error 99). One thread, id 1, named `main`.
- `DBMS_DEBUG_JDWP.DISCONNECT` sends a `VMDeath` event and closes the
  socket. Between two calls of the target session the connection stays
  open and requests stay in force (a pending step carries over into the
  next call).

Units, lines, frames

- A unit is a class: `$Oracle.Procedure.<OWNER>.<NAME>`, `.Function.`,
  `.Package.`, `.PackageBody.`, `.Trigger.`, and `$Oracle.Block.<OWNER>.<hash
  of the text>` for an anonymous block. Routines are its methods, by name;
  an anonymous block's is `BLOCK`. `SourceFile` is `<NAME>.pls`.
- `LineTable`: the code index of a location **is** the source line, counted
  as `ALL_SOURCE` counts it (line 1 = the line after `CREATE OR REPLACE`).
- A unit that is not yet loaded has no class. The debugger asks for
  `ClassPrepare` events (suspend "all"; a `ClassMatch` pattern such as
  `$Oracle.Trigger.<OWNER>.*` works) and sets its breakpoints, `Breakpoint`
  with `LocationOnly`, when the unit's class arrives. SQL Developer does the
  same.
- Step: `SingleStep` with size "line" and depth into / over, cleared after
  its event. Stepping follows a call into a private routine, a cursor (a
  method named `<ROUTINE>$<CURSOR>`), through an `UPDATE` into its trigger,
  and into an exception handler. `Exception` events give the place, the
  exception (`$Oracle.Builtin.EXCEPTION_ORA_<n>`) and the handler's place
  or none.
- An anonymous block has a line table only when the target session ran
  `ALTER SESSION SET PLSQL_DEBUG = TRUE` before it.

Values

- `VariableTable` gives slot, name, type and the lines a variable lives in:
  arguments first, `_return` for a function's result, a loop variable with
  its own range.
- Every scalar is an object of a class `$Oracle.Builtin.<TYPE>` with a
  string field `_value` (the null string for NULL; a `DATE` in the session's
  NLS format, a `BOOLEAN` as `true` / `false`) and fields for its
  constraint (`_precision`, `_scale`, `_maxLength`, `_canBeNull`).
- A record is an object with a field per member (static `_type` =
  `record`); `:NEW` and `:OLD` in a trigger are such records. An index-by
  table has `_values`, an array of elements with `_key` and `_value`
  (static `_type` = `indexed table`). Children are read on demand with
  `ObjectReference.GetValues` and `ArrayReference.GetValues`.
- Package state: static fields of the `PackageBody` class (private
  variables) and of the `Package` class (the specification's).
- A value is changed with `VirtualMachine.CreateString` and
  `ObjectReference.SetValues` on `_value`; the code then runs with it.

Pause, cancel, detach

- `VirtualMachine.Suspend` while a PL/SQL loop runs: answered at once, with
  the line and the variables readable. While the target is inside one
  statement of the SQL engine or a built-in sleep, the **reply itself**
  arrives only when that statement returns: no timeout may be put on it.
- `OCIBreak` on the target while it waits for a row lock: `ORA-01013` at
  once, the session usable, the debug connection still open. Given while
  the target is halted at a breakpoint it takes effect when the debugger
  sends `Resume`.
- `VirtualMachine.Dispose` at a breakpoint detaches; the code runs to its
  end.

Two things to keep out of the engine, each found the hard way:

- Only unit classes are asked for methods, line tables and fields. Asking
  `Method.LineTable` of a collection type's class, or
  `ReferenceType.Methods` of an array class, ended the database session
  (`ORA-03114`, once `ORA-00600 [15419]`). The engine recognizes unit
  classes by the name pattern above and treats every other class as data.
- Classes are inspected only while the VM is suspended.

Measured since, with the engine: step out works (`SingleStep` with depth
"out"); a CLOB variable is a scalar whose `_value` is the first 127
characters of its text; a wrapped
unit (`SYS.DBMS_SESSION`) is a class whose routines have no line table, and
a pause can halt in it. Not measured yet: object types, nested tables and
varrays, cursor variables, a database older than 26ai. Breakpoint conditions do not exist in what the
database offers (no expression evaluation); TOra can offer a hit count
(`Count`) and a comparison of one variable that it reads itself at the
stop. `DBMS_DEBUG_JDWP_CUSTOM` is not needed.

What this does to the estimate: the mapping is as regular as hoped, so the
1,500 lines for it stand; of the commands listed about 30 are needed, and
the fake VM for the tests can replay what was recorded. The total for this
engine stays at about 4,500 lines and three to four weeks.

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

## Logging

A threaded debugger that talks to two sessions and a socket can only be
diagnosed from a record of what happened in which order. `TLOG` gets a
dedicated category for it. (Planned as channel 3 of `TLOG`; built as
`toDebugLog`, which writes to the same docklet and exists in release
builds: see step 2 in Order of work.)

What is written, one line each, with a timestamp to the millisecond and the
id of the thread that writes it:

- every request an engine sends and every reply or event it receives:
  for JDWP the command set and command by name, the packet id, the length
  and the decoded fields (the reply names the request it answers and the
  time it took); for `DBMS_DEBUG` the call, its arguments, the return code
  by name and the `runtime_info` it filled in;
- every change of state of the target thread and of the controller thread
  (idle, connecting, running, paused with the reason, stopping, detached,
  failed), with the state before;
- every request the interface puts to the session object and when it was
  taken up, and every request refused because the engine was busy, with
  the request it was busy with;
- connection events: the listener's address and port, the accepted peer,
  the handshake, a closed socket, `OCIBreak`, a timeout.

Values of variables are logged as the engine returned them, cut to a fixed
length. Bind values and source text are not logged; passwords never reach
the debugger.

The category is off by default. It is switched on in Preferences (with the
other debugger settings) and in the Logging docklet, where its lines appear
with those of the other channels, and it takes effect at once, without a
restart: the switch is read when a line is about to be written, and a line
that is not wanted costs one test. Today `TLOG` is compiled out of builds
without `TORA_EXPERIMENTAL` and the Logging docklet exists only with it;
for this category both have to work in a release build, since the reports
that need the log come from users. That is part of step 2 (see Order of
work), together with "Save to file" in the docklet, so that a log can be
attached to a bug report.

## One request at a time

User actions are not queued while the engine is busy. A second Step Over
clicked while the first is still out would otherwise run later, at a line
the user has not seen: the debugger would move by itself.

- As soon as Step Into, Step Over, Step Out, Resume or Run to Cursor is
  given, all five are disabled: toolbar buttons, menu entries and keys
  (the actions themselves are disabled, so a key does nothing and is not
  remembered). They stay disabled until the engine reports the result:
  `stopped`, `finished` or an error. Then they are enabled again as the new
  state allows.
- Meanwhile the status line shows the busy state: **"Waiting for the
  database... (Ns)"**, N counting up each second from the click. After two
  seconds without a result it changes to the wording of Long-running SQL
  below, which keeps the count.
- **Stop is enabled at all times** while a debug run exists, whatever the
  engine is doing.
- Pause (JDWP engine only) is an action for the running state and follows
  its own rule (see Long-running SQL).
- The session object enforces the same rule for every caller, not only the
  buttons: a second request while it is busy is refused with "busy with
  <request>", never queued, and written to the log. The same holds for
  requests that only read (stack, variables, a watch): they are answered
  when the target is paused and refused while it runs; the interface asks
  again when `stopped` arrives.
- Breakpoints may be set and cleared in the editor at any time. One changed
  while the target runs is recorded by the interface and sent when the
  engine next reports a result or, with JDWP, at once on the controller's
  socket, which is not the busy path. That is state held by the interface,
  not a queue of actions.

## Long-running SQL

While the code under debug executes a SQL statement, the target is inside
the SQL engine and no line of PL/SQL is reached: a query that runs for
minutes, a DML statement waiting for a row lock that another session holds,
`DBMS_LOCK.SLEEP`. Neither engine can pause there. JDWP's
`VirtualMachine.Suspend` is answered only when the statement returns
(measured; in a loop of plain PL/SQL it is answered at once), and
`DBMS_DEBUG` has no pause at all. Without a word from the debugger this
looks like a hang.

- When a step or a run has not come back after two seconds, the status line
  changes from "Waiting for the database... (Ns)" (see One request at a
  time) and reads **"Running SQL in the debugged session (Ns)"**, N counting up each
  second. With the JDWP engine the controller's second connection reads
  `V$SESSION` for the target (`STATUS`, `SQL_ID`, `EVENT`,
  `BLOCKING_SESSION`) where the login may, on its own thread, and the line
  then names what it waits for, for example "waiting for a row lock held by
  session 123". Where the login may not read it, or with `DBMS_DEBUG`
  (whose controller is blocked in `CONTINUE`), the line says only that the
  debugged session is running.
- Pause is disabled meanwhile, and its tooltip says why: "The debugged
  session is running SQL. It can be paused at the next line of PL/SQL."
- Stop stays enabled, and before it acts it says what it will do: "The
  debugged session is running a SQL statement. Stop cancels that statement
  and ends the debug run. What the run changed so far stays uncommitted in
  the debugged session." With Stop and Keep Waiting. Stop sends `OCIBreak`
  on the target connection (from the UI thread, as the SQL Editor's cancel
  does: it is the one call that does not block), the target call returns
  with `ORA-01013`, the engine is detached and the run ends as "Stopped by
  the user", not as an error of the user's code.
- If the target does not return within the time limit after the break, the
  session is abandoned as in the failure cases below.
- The log (see Logging) carries the state change to "running SQL", each
  look at `V$SESSION` and the break.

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
- Step Into, Step Over, Step Out, Resume and Run to Cursor disabled from
  the click until the engine reports the result, Stop always enabled, and
  the busy state in the status line (see One request at a time);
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
| | the listener sees no connection while the target call neither returns nor fails (a firewall on the PC that accepts the connection and holds it back, see below) | after the time limit: "The database connected, but a firewall on this computer kept the connection from TOra", with the platform's place to allow it; the target call is canceled |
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

### What a blocked callback looks like (measured)

A listener on a Mac and on a Windows PC, the database on another machine
calling `DBMS_DEBUG_JDWP.CONNECT_TCP`:

| Case | What the listener sees | What the target call returns |
|---|---|---|
| Nothing listens on the port | - | `ORA-30683` with `ORA-30698: connection refused`, at once |
| macOS, firewall on, the listening program signed with a Developer ID or by Apple ("automatically allow signed software" is the default) | the connection, no prompt | success |
| macOS, firewall on, a program macOS does not know (a local build, signed ad hoc) | **nothing**: macOS accepts the connection itself and holds it back while its question "Do you want the application to accept incoming network connections?" is unanswered or denied | **does not return** while the program listens; `ORA-30683` with `ORA-12547: lost contact` when it stops listening |
| The same, the target call canceled (`OCIBreak`) | nothing | `ORA-30683` with `ORA-01013`, but only some 25 seconds after the cancel |
| Windows, Windows Firewall on, network profile Public, no rule for the program | nothing | `ORA-30683` with `ORA-30699: connection timed out` after 20 seconds |
| Windows, over an interface whose own software admits the traffic (a VPN adapter was the case measured) | the connection | success |
| The debugger closes the socket without resuming the VM | - | `ORA-30687: session terminated by debugger`: **the database session is gone** (`ORA-03114` on its next call) |

What follows for the engine:

- The released Mac app is signed and notarized, so its users are not asked;
  someone running their own build is, once. On Windows the system asks
  when TOra first listens ("Windows Defender Firewall has blocked some
  features of this app"), and until the user allows it the callback times
  out. The installers add no firewall rule: the per-user one could not, and
  opening a port is the user's decision. Both questions appear only on the
  desktop and were not seen in this test, which ran over a remote shell:
  to be looked at when the engine first listens from the real application.
- The wait for the handshake has TOra's own time limit (default 30
  seconds, shown counting), since one platform gives no error at all. When
  it passes, the target call is canceled and the diagnosis above is shown;
  the cancel itself may take up to half a minute to come back, during
  which the window stays usable and says so.
- TOra never closes the debug socket on a suspended VM. Ending a run is
  always: cancel, `Resume`, wait for the call to return, `DISCONNECT`. If
  the socket is lost while suspended, the target session is treated as
  gone, closed and not returned to the pool.

## Failure cases during a session

| Case | Behavior |
|---|---|
| The target call ends (normally or with an unhandled exception) | `finished` with the error text and line; engine detached; both connections kept for the next run until the window closes |
| The target session is killed, or the network drops | the target thread reports the error; the controller is told to stop; the window says the session is gone and offers to start a new one |
| The controller connection or the JDWP socket drops while the target is paused | `DBMS_DEBUG`: the target is canceled (`OCIBreak`); if it does not return, the session is abandoned (closed, not returned to the pool). JDWP: the database ends the target session itself (`ORA-30687`); it is closed and replaced |
| The user closes the window, the connection or TOra while paused | Stop is sent, the target canceled, both threads joined with a time limit; nothing waits forever, and a session that does not answer is abandoned |
| A breakpoint cannot be set (line without code, unit without debug information) | shown on the breakpoint with the reason; the run goes on |
| A step lands in a unit without debug information or without a readable source (wrapped) | the stack shows it; stepping out is offered; no empty editor |
| A step, Resume or Run to Cursor is given while the engine is still busy with the last one (a key pressed twice, a caller other than the buttons) | cannot come from the toolbar, menu or keys: those actions are disabled from the click until `stopped`, `finished` or an error, with "Waiting for the database... (Ns)" in the status line. A request that reaches the session object all the same is refused with "busy with <request>", not queued, and logged. Stop is always taken |
| A value cannot be read | "not available", with the engine's reason; never a wrong value |
| The target runs a SQL statement for a long time, or waits for a lock another session holds | neither engine can pause it: the status line reads "Running SQL in the debugged session (Ns)", naming the wait where it can be read; Pause is disabled with the reason; Stop explains that it cancels the statement and ends the run, then sends `OCIBreak` on the target; the run ends as "Stopped by the user" (see Long-running SQL) |
| Code under debug calls `COMMIT` | nothing special: it is the target session's own transaction; the debugger reports "transaction ended" after the step |
| Debugging on a connection marked Production | allowed only after the same confirmation the assistant's changes need |
| The database is older than the minimum | JDWP needs 11.1 for the package and 12.1 for the ACL statement above; the test says what it found |

## Order of work

1. Done. JDWP spike against the test database: the conversation recorded
   for a procedure, a package, an anonymous block and a trigger, and a
   listener tried on Windows and macOS (see "What the database sends" and
   "What a blocked callback looks like").
2. Done. Engine interface, session object, the two threads, with a fake
   engine and tests (`src/debugger`, `tests/debugsessiontest.cpp`). No
   database. With it the debugger's log, switchable at run time and
   present in release builds. As built:
   - `toDebugSession` is the object the interface talks to. It lives in
     the UI thread, never blocks, and holds the rule of one request at a
     time there, because a request already posted to another thread is in
     a queue. The engine (`toDebugEngine`) lives in the controller thread
     and makes the target thread itself.
   - Stop sends the break from the caller's thread at once and then asks
     the engine to end the run. If the run has not ended within the stop
     limit (30 seconds), the target is abandoned and the session takes no
     more requests. Closing a session waits two seconds at most.
   - The log is `toDebugLog` (`debugger/todebuglog.h`), not a `TLOG`
     channel: `TLOG` is compiled out of release builds. Its lines go to the
     store the Logging docklet shows (`core/tolog`), which is in every
     build now, with the switch "Log the PL/SQL debugger" in the docklet
     and File, Save for the file. The switch in Preferences comes with the
     debugger's other settings in step 4.
3. `DBMS_DEBUG` engine (it needs nothing from a DBA, so it can be tested
   first and everywhere). Built (`debugger/todebugenginedbmsdebug`); the
   smoke step "Debugger, DBMS_DEBUG" passes on 26ai (23.26.1): breakpoint,
   stack, values, elements of a collection, steps into and out of a
   package, its variable, a changed value, output, Stop while halted
   (about 1 s), and a run after the stop. As built:
   - The names a frame holds come from its source: `toDebugScopeAt`
     (`debugger/todebugscope`) reads the unit with the PL/SQL grammar and
     lists what is declared where the code stands, because `DBMS_DEBUG`
     gives values only for names the client asks for. The package's codes
     and the texts it returns are in `debugger/todebugdbms`.
   - Values are read in batches: one statement for all the scalars of a
     frame (a `WITH FUNCTION` query, a row each), records by their declared
     fields or the table's columns for `%ROWTYPE`, collections by
     `GET_INDEXES`, 500 elements at most. A record of a query (`FOR r IN
     (SELECT ...)`) is shown as not available: its fields are not known.
   - The target waits a day at a line before going on by itself; the
     controller waits a second at a time, so Stop is seen between waits.
     Stop while halted is `CONTINUE` with `ABORT_EXECUTION` after the
     break. The two sessions stay for the next run and are closed, not
     pooled, when the engine goes, or at once after a failure.
   - DBMS_OUTPUT is read when the call has returned, not at each halt.
   Measured on the database, and built in:
   - `SYNCHRONIZE` and `CONTINUE` give no unit type: the stack, read at
     each halt, has it, and tells a package body from its specification.
   - Step Into first reports "enter" (not shown: the step goes on to the
     first line). The first call of a package halts in its specification,
     where its variables get their values, before the routine. Step Out
     halts at "finish", which is already the caller's next line.
   - An event with no reason means the target is between two programs:
     the controller waits (`SYNCHRONIZE`); `CONTINUE` would answer the
     same at once, for ever.
   - Stop on a halted target is `ABORT_EXECUTION` alone. The break ends the
     call too, but the abort sent after it waits in the session and aborts
     the next run. The break is for a running target only.
   - Breakpoints live in the target session across runs: each run removes
     those of the runs before.
   - `DBMS_DEBUG` works from `WITH FUNCTION` queries (stack, values).
   Not yet checked: triggers.
4. The interface on the `DBMS_DEBUG` engine: first debugger a user can try.
   Built (`debugger/todebugwindow`, `todebugcalldialog`, `todebugcall`,
   `todebugroutines`); the smoke steps "Debugger, DBMS_DEBUG" and "PL/SQL
   Debugger window" pass on 26ai (23.26.1). As built:
   - The tool "PL/SQL Debugger" (Database menu, after the PL/SQL Editor), one
     window per connection. Debug in the PL/SQL Editor opens it at the
     routine under the cursor; Debug on the Schema Browser's Code page opens
     the procedure, function or package chosen (a package asks for its
     routine at Run). Triggers have no entry yet: a trigger needs a block
     that fires it, which the call dialog does not make.
   - The call is made from `ALL_ARGUMENTS`: a variable of each parameter's
     type, set from a bind holding the text the user typed (dates as
     `YYYY-MM-DD HH24:MI:SS`, BOOLEAN as TRUE or FALSE, RAW in hex), named
     notation, defaults left out unless the user unticks them, records,
     collections and objects declared for the user to fill in the block,
     OUT, IN OUT and the function's value read back through out binds and
     listed under the parameter's name when the run ends. The block is
     shown and may be changed; values, defaults and a changed block are
     remembered per routine and overload.
   - Before a unit is opened, `ALL_PLSQL_OBJECT_SETTINGS.PLSQL_DEBUG` says
     whether it was compiled with debug information (measured: FALSE after
     a plain compile, TRUE after `COMPILE DEBUG`). If not, the question of
     "Compiling for debug" above is asked, with the dependent units named
     (ten at most), and `ALTER PACKAGE ... COMPILE DEBUG` (specification and
     body) or the unit's own `ALTER` runs if the user agrees. Debug in the
     PL/SQL Editor on text that is not the compiled one asks the same and
     compiles the editor's text with debug information (in the UI thread,
     as the editor's Compile does).
   - Output is read at every halt (`DBMS_DEBUG.EXECUTE` in the target), so
     it appears as the code writes it. A collection that `GET_VALUE`
     answers with error 18 shows its count. A name `pkg.variable` not
     declared where the code halted is looked up in that package's body,
     then its specification. `ORA-06543` ends a run as stopped. The end of
     a run is seen at once (it came up to a second late).
   - Reads after a halt (stack, the chosen frame's variables, each watch)
     go one after the other, each when the one before is answered; the
     stepping actions stay off meanwhile.
   - After a run that left a transaction open in the target session, the
     window says so and offers Commit and Rollback; closing the window asks
     whether to commit, and the engine rolls back before it closes a
     session, so nothing is committed by a close.
   - Keys: F11 Run, F7 Step Into, F8 Step Over, Shift+F8 Step Out, F4 Run
     to Cursor, F5 breakpoint, Ctrl+F5 watch, as Toad's debugger has them
     to my knowledge (to be checked against Toad by Mark); Stop is
     Shift+F5, which is TOra's own. They apply in the debugger's window
     only.
   - Stop while the code waits in SQL (a row lock another session holds)
     ends the run as stopped in about 50 ms, and the next run in the same
     session completes (smoke step).
   Left for later: breakpoint conditions (only hit counts exist in the
   engine interface), a Preferences page for the debugger (its one setting,
   the log, is switched in the Logging docklet), an icon for Step Out, the
   help page (asked of the help session).
5. Done. JDWP protocol layer: `todebugjdwpwire` (handshake, packets,
   readers that never pass the end of what they were given),
   `todebugjdwpprotocol` (the commands, replies and events),
   `todebugjdwpconnection` (the listener, reply matching, events), with
   tests `jdwpwire`, `jdwpprotocol` and `jdwpconnection`, the last against a
   scripted VM on the loopback interface (`tests/jdwpfakevm.h`). The
   parsers read every packet of the spike's recordings (3,862 from the
   database) as the spike's script had.
   What the port is open to: only what sends the handshake becomes the
   connection; anything else that reaches the port is dropped without a
   byte from TOra and the listener goes on waiting; the listener closes
   once the database is in. A program that speaks the protocol as a
   database would cannot be told from one: it learns the names in the
   requests and can show wrong values, and is given nothing to run. The
   engine listens on the callback address when that is one of this
   computer's, and on every interface only when it is not (NAT, VPN).
6. Done. JDWP engine, connection test and diagnostics, fallback. The engine is
   built (`todebugenginejdwp`) and was run against a 26ai database: a debug
   connection for each run; breakpoints set when a unit's class is
   prepared, on the line asked for or the next that has code; step into,
   over and **out** (the database does step out); run to a line; pause,
   which halts at once in PL/SQL and when the statement returns in SQL; stop
   by the break with the VM resumed (27 ms out of a sleep); the same halts
   on exceptions and the same controls as the other engine, with the
   handler's line known at the halt; variables of every frame, a package's
   own, records, index-by tables, watches, and changing a scalar (a text
   the database cannot take is refused with `ILLEGAL_ARGUMENT`; NULL is set
   with the null string).
   Differences from the DBMS_DEBUG engine, as built: DBMS_OUTPUT is shown
   at the end of the run, not at each halt (see below); of a CLOB longer
   than 127 characters only the start is shown, marked as such; a pause
   that catches the code in the call's own block steps on to the next line
   of a unit.
   A step into the first call of a package in a session halts in the
   package's initialization first (the specification's, then the body's:
   the database calls both `<clinit>`); the stack shows that frame as
   "<PACKAGE> (initialization)".
   The window (`todebugwindow`, `todebugsettings`, `todebugtest`), as built:
   - Engine, in Preferences, PL/SQL Debugger: Automatic (the default), JDWP
     only, DBMS_DEBUG only. The engine in use is at the right of the status
     line, with the reason in its tooltip when it is the fallback.
   - Fallback under Automatic. The engine marks a run that failed because
     the database could not connect back (`toDebugOutcome::callbackFailed`:
     ORA-24247, ORA-30683, ORA-30699, DBMS_DEBUG_JDWP not usable, no port to
     listen on) and whether the user's call had been sent
     (`toDebugOutcome::callRan`). Only a run whose call was **never sent** is
     started again with DBMS_DEBUG by itself; that is said in the status
     line and the Output tab and remembered for the connection until a test
     passes. A debug connection lost **after** the call was sent starts
     nothing: a dialog says the routine may have run in part or whole, what
     became of its changes, and offers "Run Again with DBMS_DEBUG", which
     then holds for that window until Test Debugging is run.
   - Callback: address and port range in Preferences, PL/SQL Debugger; Test
     Debugging can set them for one connection. Empty address: the one the
     database session sees the client as. The listener binds that address
     when it is one of this computer's, otherwise every interface.
   - Test Debugging (toolbar): a run of `begin null; end;` on JDWP, then on
     DBMS_DEBUG, each reported with the error and what to do about it; for
     ORA-24247 the `APPEND_HOST_ACE` statement with host and user filled in.
     No answer in 30 seconds is said to be most likely a firewall holding
     the connection back, and the attempt is ended. A JDWP test that passes
     clears the remembered fallback; one that fails sets it.
   - Pause (JDWP only) and Break on Exceptions as toolbar actions.
   Not built from the table under "Connection test and diagnostics", and
   left for when a case asks for it: the test in Preferences as well as in
   the window (it needs a connection); a separate check of `DEBUG` on a unit
   of another schema before the run; offering another port when the one
   set is in use (the error names the Preferences page); telling "handshake
   not received" from other failures; the platform's own place to allow the
   program through its firewall. The fallback is remembered per connection
   (login and database as TOra names it), not per database.
   The three differences that were open, measured on 26ai and closed as
   far as the database allows:
   - The message of an exception: done. The exception object's class
     extends `$Oracle.Builtin.EXCEPTION_ORA`, whose fields `_sqlcode` and
     `_sqlerrm` hold the number and SQLERRM whole (ORA-00001 with the
     constraint, table and column names). The halt shows it. A RAISE of a
     number without a text gives "ORA-20077: " (shown as the number); a
     user-defined exception without a number is of
     `$Oracle.Builtin.EXCEPTION_USER`, which has no fields: shown as
     "User-defined exception".
   - Long CLOBs: the database's limit. A CLOB's `_value` is its first 127
     characters whatever its length (`_length` has the real one); the class
     has no methods, nothing can be invoked, and a temporary LOB is out of
     another session's reach. TOra shows the start with an ellipsis, the
     length in the type column and a note saying so. A new value for a
     CLOB is refused by the database (`ObjectReference.SetValues`: error
     111), so a CLOB is not offered for a change.
   - DBMS_OUTPUT at each halt: not possible over JDWP. Tried: the fields
     of `SYS.DBMS_OUTPUT`'s classes (none: no debug information),
     `METHOD_ENTRY` and `METHOD_EXIT` requests (accepted, no event ever
     arrives, filtered by class or not), `ClassType.InvokeMethod`
     (NOT_IMPLEMENTED). The lines stay at the end of the run; the Output
     tab says so at the first halt of a JDWP run and names the DBMS_DEBUG
     engine, which shows them at each halt.
7. Help page, smoke-test steps for both engines, the Toad keys.
   Done: the keys, in one table (`toDebugger::keys()`), listed in
   Preferences, PL/SQL Debugger: F11 Run, F7 Step Into, F8 Step Over,
   Shift+F8 Step Out, F4 Run to Cursor, F5 Toggle Breakpoint, Ctrl+F5 Add
   Watch (Toad's, as known to the maintainers); Shift+F5 Stop, Shift+F11
   Pause and Ctrl+Alt+X Break on Exceptions are TOra's own. All of them act
   only while the keyboard is in the debugger window
   (`Qt::WidgetWithChildrenShortcut`): F4, F5 and F8 are Describe and
   Execute in the SQL editors. Resume, Commit, Rollback and Test Debugging
   have no key.
   Done: smoke-test steps (`tora --smoke-test`, Oracle, on units the test
   makes and drops): the DBMS_DEBUG engine and its window; the JDWP engine
   (skipped where the database may not connect back); the engine choice,
   a forced fallback, one INSERT through that fallback leaving one row,
   Test Debugging, Pause in the window; the keys pressed in a SQL Editor and
   in the debugger with no ambiguous shortcut; Stop in a wait for a row
   lock, for each engine; the log category.
   Left: the help page (the text is with the help session); the runs on
   Windows and macOS; the firewall prompts of both, which only show with
   the program on the desktop.

About eleven weeks in all. Step 1 is done and left the figures for the two
engines and the interface as they were: the JDWP mapping turned out regular,
which was the risk. It added about half a week, in step 6, for the cases it
found: the callback that is held back without an error, the session that
dies with the socket, the classes that must not be asked about, and a pass
over the oldest supported database (19c).

## Ivan's rules, checked against the code (2026-12-09)

Each rule from Ivan Brezina's review, with where the code keeps it. All
references are at commit 77bfd8bb.

| Rule | Kept | Where |
|---|---|---|
| The UI thread makes no blocking database call | yes | The window's own reads (source, dependents, debug information, ALL_ARGUMENTS) and its COMPILE DEBUG run through `inBackground()` (`src/debugger/todebugwindow.cpp:326`), a thread of their own whose answer comes back to the window; `rows()` (`:349`) is called only inside it. Test Debugging probes through `toDebugSession` like a run (`src/debugger/todebugtest.cpp`, `probe()`). Debug in the PL/SQL Editor and the Schema Browser only hand the unit to the window (`toPLSQL::debug`, `toBrowser::debugCode`). |
| Two dedicated connections, each on its own thread | yes (DBMS_DEBUG); JDWP: one connection and the socket | DBMS_DEBUG: the target session is taken on the target thread (`runTarget`, made at `src/debugger/todebugenginedbmsdebug.cpp:735`), the controller session on the engine's thread (`m_controller`, `:711`); both are loans of their own, never the worksheet's. JDWP: the target session on its thread (`src/debugger/todebugenginejdwp.cpp:584`); the controller is the JDWP socket, which lives in the engine's thread (`toDebugJdwpConnection`), so no second database session is needed. The engine's thread is made by `toDebugSession` (`src/debugger/todebugsession.cpp:35`). |
| A log category for the debugger, both threads, timestamped, off by default | yes | `TODEBUGLOG` (`src/debugger/todebuglog.h:44`), with "controller" and "target" names per engine (`todebugenginedbmsdebug.cpp:34-35`); switched on by the check box "Log the PL/SQL debugger" in the Logging docklet (`src/docklets/tologging.cpp:82`, off by default). |
| No queue of requests | yes | `toDebugSession::take()` (`todebugsession.cpp:187`): free, or busy with one request; a second one is refused at once through `refuse()` (`:178`), which logs it and emits `refused()`. The window disables the stepping actions while busy; Stop is always enabled. |
| Running SQL shown with the time | yes | `todebugwindow.cpp:849`: "Running SQL in the debugged session (N s)" after two seconds without an answer; the seconds come from `toDebugSession::busySeconds()`. |
| Stop breaks long SQL with OCIBreak | yes | `toDebugSession::stop()` (`todebugsession.cpp:343`) -> `toDebugEngine::requestStop()` -> the target's `breakTarget()` (`todebugenginedbmsdebug.cpp:445`, the same in the JDWP engine) -> `sub->cancel()` -> `OCIBreak` (`extlibs/trotl/src/trotl_conn.cpp:72`). Smoke step "Stop on a row lock" checks it. |

Nothing had to be built for these rules.

## Decided

- The debugger is a tool window of its own.
- It is not offered in the 4.0 beta unless switched on: Preferences,
  Global, "Enable PL/SQL debugger (experimental)", off by default; off,
  neither its tool, nor Debug in the PL/SQL Editor and the Schema Browser,
  nor its Preferences page is shown (`toTool::switchedOff()`; Mark,
  2026-12-09).
- When the JDWP work is over, the `jdwp` host ACEs granted on the
  development test databases for the JDWP tests (host 127.0.0.1, the test
  login) are removed with `DBMS_NETWORK_ACL_ADMIN.REMOVE_HOST_ACE`, same
  arguments as they were appended with, and any host ACL left empty is
  dropped.
- The JDWP spike observes what the database sends: the same scratch
  procedure, package, anonymous block and trigger are debugged with Oracle
  SQL Developer and the traffic captured, as the reference for unit names,
  line numbers and variable types. SQL Developer's code is not inspected.

- Logging through a dedicated `TLOG` category, off by default, switchable
  in Preferences and the Logging docklet (Ivan Brezina).
- No queue of user actions: the stepping actions are disabled while the
  engine is busy, a second request is refused and logged, Stop is always
  enabled (Ivan Brezina).
- SQL running in the debugged session is shown as such, and Stop cancels
  it with `OCIBreak` after saying so (Ivan Brezina).
- Exceptions (Mark, 2026-12-08), the same on both engines:
  - The run halts on the line that raises an exception, handled or not,
    while its values can be read (Toad's "break on exception"). This is the
    default; Preferences, PL/SQL Debugger has "Break on exceptions" to turn
    it off.
  - Errors on an ignore list (ORA numbers; empty by default, NO_DATA_FOUND
    offered as a one-click add) go on without a halt. Each still costs a
    round trip: 10,000 NO_DATA_FOUNDs took 1.85 s with ORA-01403 ignored
    against 0.10 s with exception events off (DBMS_DEBUG, local 26ai).
  - A breakpoint on an error ("Break on ORA-nnnnn" in the Breakpoints tab)
    halts wherever that error is raised, also with the switch off.
    Two user-defined exceptions mapped to the same number cannot be told
    apart, and the tab says so.
  - After a halt for an exception, the handler that takes it is said in the
    status line and in Output ("ORA-01476 handled at line 8").
  - "Halt only on unhandled exceptions, at the line that raised them" is not
    offered: DBMS_DEBUG cannot know at the raise whether a handler will take
    it. The JDWP engine keeps the same behavior and controls, although its
    `Exception` event names the handler's place (or none).
  - DBMS_DEBUG: `break_exception` in every `CONTINUE` when the switch is on
    or a breakpoint on an error is set (without it no exception event comes,
    a breakpoint on an error's neither); `SET_OER_BREAKPOINT` for the
    breakpoints on errors; `break_handler` after a halt for an exception,
    whose `reason_handler` comes at the handler's `WHEN` line (measured).

- Engine and keys (Mark, 2026-12-08):
  - JDWP first, DBMS_DEBUG where the database cannot connect back. The run
    is started again by itself only if the callback failed before any of
    the user's code could have run; otherwise TOra stops, says what
    happened and offers "Run Again with DBMS_DEBUG".
  - A package's initialization is shown when a step lands in it, labeled as
    such in the stack.
  - Pause: Shift+F11, a two-bar icon in both icon sets. Test Debugging:
    the connect icon, no key. Stop stays Shift+F5. Ctrl+Alt+X switches
    Break on Exceptions. Debugger keys only in the debugger window.

## Open questions

- Debugging a session that is not TOra's own (JDWP allows it with
  `DEBUG CONNECT ANY`): left out of the first version.
