# Debugging a block from the SQL Editor

Design note, to be reviewed before code. It adds one way to start the
PL/SQL Debugger: the PL/SQL block or CALL at the cursor in the SQL Editor
is run in the debugger window, which halts where the block enters the
stored code it calls. The debugger changes only to take temporary
breakpoints with the call; see `docs/DEBUGGER-PLAN.md`.

## Why

A tester coming from another Oracle IDE looked for the debugger where
they had typed the block that calls their procedure, and did not find
it. The PL/SQL Editor and the Schema Browser start the debugger at a
stored routine and build the calling block for you. A user who already
has the block, with its own values, debug lines and calls to several
routines, has no way to run that block under the debugger.

## What the user sees

- **SQL Editor toolbar:** a **Debug** button after Execute, with the
  debugger's icon and the tooltip "Debug the PL/SQL block at the cursor".
- **Editor right-click menu:** **Debug** after Execute.
- **Key:** F11, the key of Run in the debugger window, so F11 means
  "debug this" in both places. F11 is free in the SQL Editor today.
- **Schema Browser:** a **Debug** entry on the right-click menu of a
  procedure, function or package on the Code page, beside the button
  that is already there.
- **Hints:**
  - In the empty debugger window: one line saying where a run starts
    (Debug in the SQL Editor, the PL/SQL Editor or the Schema Browser).
  - In the SQL Editor's status line, when F9 runs a PL/SQL block: no
    hint. The button is enough, and status-line hints that come back on
    every run become noise.

The action is shown only for an Oracle connection with the debugger
switched on, as the other Debug actions are. It is enabled only when
the statement at the cursor is a PL/SQL block (`DECLARE` or `BEGIN`) or
a `CALL`. For a query or DML it is greyed out, with a tooltip that says
why. `EXEC proc(...)` (SQL*Plus) is taken as `BEGIN proc(...); END;`,
as F9 takes it.

## What it debugs

- **The text, taken once:** the same rule as F9. That is the selection if
  there is one, else the statement at the cursor from the editor's
  published statement list (`docs/STATEMENT-SPLITTING.md`); before the
  list is known, the action waits, as F9 does. F9's logic is not changed.
  The text is a snapshot: what the user types afterwards does not change
  the run. It must be exactly one statement; a selection of several is
  refused with a message.
- **Substitution variables (`&name`):** asked for and applied as F9 does
  (`toWorksheet::substitute`). The result is checked again: still one
  statement, and still a PL/SQL block or a CALL. If not, nothing runs
  and the message says why.
- **Bind variables (`:name`):** found in the text by the Oracle token
  ranges (`toSqlTokens`), so binds inside strings, q-quoted strings
  (`q'[don't]'`), quoted names and comments are not binds, and a bind
  after such a string is found. Each name is listed once, and its
  directions are merged: read anywhere means in, written anywhere
  (`:x :=`, an OUT argument) means out, both means in/out. The values are
  asked for with F9's dialog (`toParamGet`), with the values F9 remembers,
  and passed to the run as the call's values (`toDebugCall::values`),
  in the debugger's bind form `:name<char[4000],in|out|inout>`. Both
  engines get the same values. An out or in/out bind's value is shown in
  the Output tab at the end, as an OUT parameter is now.
  The debugger's existing `toDebugBinds` (the call dialog's) has the same
  two defects: it keeps the first use's direction only, and a quote in
  a q-quoted string hides the binds after it. It is rewritten on the
  token ranges and used by both.
- **The schema:** the SQL Editor runs in its effective schema: its loan
  is taken with the tab's schema, so `CURRENT_SCHEMA` may differ from the
  login. Both engines' target sessions take their loans without one
  today. The call carries the schema (`toDebugCall::schema`), and the
  target session is switched to it before the block runs. The same
  schema is used to resolve the units the block calls for the
  compile-for-debug question, so the question and the run agree.
- **The source tab:** shows the text that runs, after substitution and
  in the bind form, with its own line numbers. The window looks up
  source only for named units today; a block's source is given with the
  call instead of being looked up.
- **Where it halts: in the stored code, not in the block.** The block is
  only the entry point. Oracle does not step through an anonymous
  block's own lines reliably, so the design does not depend on it. The
  run halts where the block enters a stored unit it calls:
  - Before the run, TOra sets a temporary breakpoint on the header line
    of each routine the block calls that was identified without doubt
    and has debug information (the same list as the compile-for-debug
    question below): line 1 of a standalone procedure or function, and
    the line of the routine's `PROCEDURE` or `FUNCTION` in a package body
    (found in the body's source with `toDebugScope`; every overload of the
    name gets one). Measured below: the header line halts before the
    routine's declarations run, the first line after `BEGIN` only after
    them.
  - Debug information is checked in the dictionary
    (`ALL_PLSQL_OBJECT_SETTINGS.PLSQL_DEBUG`) right before the run, after
    the compile-for-debug question. A unit without it is not an entry
    point: neither engine can be trusted to refuse its breakpoint in
    time (measured below).
  - The user's own breakpoints in any unit work as usual.
  - The temporary breakpoints are removed when the run ends; they are not
    shown as the user's.
  - When the block calls nothing that can halt (no stored unit found, or
    every one lacks debug information and the user said No), TOra says so
    before the run, with "Run Anyway" and Cancel: the block then runs to
    its end and the Output tab shows its output and binds.
  - Halting on the block's own lines is not promised. With DBMS_DEBUG a
    Step Out from a unit halts on the block's next line; with JDWP it
    runs on to the next breakpoint (measured below). The help says so,
    as a difference of the engines, not as a feature.
- **`CALL`** is run as a block: `CALL p(...)` as `BEGIN p(...); END;`,
  and `CALL f(...) INTO :b` as `BEGIN :b := f(...); END;`, on the same
  lines. Both engines refuse a bare `CALL` today ("Unknown statement
  type", from TOra's query layer). The source tab shows the block that
  runs.
- **A run that ends without a halt** although entry breakpoints were
  set (a unit recompiled without debug information between the check
  and the run, or a call that was not taken) ends with a line saying
  that it did not halt and naming the entry points it had. The block is
  never run a second time to retry.
- **Measured** (2026-12-19, both engines on 26ai, DBMS_DEBUG also on 19c;
  JDWP was not measured on 19c, which has no callback permission for the
  test login; a block, a `DECLARE` block and `CALL`; `EXEC` is a block by
  construction):

  | Case | DBMS_DEBUG | JDWP |
  |------|------------|------|
  | Breakpoint on a procedure's header line, its declaration calls a function with an effect | halts on the header, before the effect | the same |
  | Breakpoint on the declaration's line | halts there, before the effect | the same |
  | Breakpoint on the first line after `BEGIN` | halts there, after the declaration's effect | the same |
  | Package routine, header line and first body line, first call of the package in the session | halts there, before the body's effect (the package measured has no initialization part, so a halt in one is not measured) | the same |
  | `CALL p(...)` | refused, nothing runs | the same |
  | The same text twice in one debug session | halts the same way both times | the same |
  | Step Out from the first of two calls | halts on the block's next line; Resume halts in the second call | does not halt in the block; runs on to the second call's breakpoint |
  | Step Into from a halt on the routine's first line after `BEGIN` (the probe did not start at a header) | the routine's next line | the same |
  | Unit compiled without debug information | breakpoint reported as set, never halts, the block runs to its end | breakpoint reported as failed only when the unit loads, after the block started; the block runs to its end |

  The stack at an entry halt is the routine over the block's line, on
  both. The failed `ALTER SESSION SET PLSQL_DEBUG` of the JDWP target
  matters only for the block's own lines, which are not promised.

  Runs started from the PL/SQL Editor and the Schema Browser keep their
  behavior: they run to the first breakpoint. The temporary breakpoints
  are kept by the window for the run of a block only.

## How it behaves

- **Handed to the debugger window** of the connection, which is opened or
  brought to the front. It runs the block there, with its source tab
  showing the block. Stepping, Variables, Watches, the Stack, the
  Output tab, Stop, the end of the run, and the Commit / Rollback of the
  debugged session all work as they do today. There is no debugging
  inside the SQL Editor tab.
- **Units not compiled for debug:** before the run, TOra lists the
  stored units the block names. It reads the block with the PL/SQL
  grammar for `name(`, `schema.name(`, `package.routine(`, and
  `schema.package.routine(`, leaves out names the block declares itself
  (a local procedure named like a stored one), and resolves each name the
  way the database would, in the run's schema: that schema's objects,
  then private synonyms, then public synonyms. Only a unit identified
  without doubt is offered. Units without debug information are offered
  in the existing
  compile-for-debug question, which lists them with the package-state
  warning (ORA-04068) and can be answered No. No runs the block anyway:
  stepping then goes over those units. Units called only through other
  units are not found this way; the question says that.
- **The SQL Editor's own transaction:** the run uses the debugger's own
  session. When the SQL Editor tab has uncommitted changes, TOra says
  before the run that the block will not see them, with "Debug Anyway"
  and Cancel. Without such changes it asks nothing.
- **The assistant:** the action is refused to it (`actionRefused`), as
  the debugger's run actions are. The user presses it.
- **MySQL, MariaDB, PostgreSQL:** the action is hidden, as the other
  Debug actions are.

## Out of scope

- Debugging inside the SQL Editor tab itself (its own margin, stepping
  there).
- Debugging several statements of a script at once. Only the one block or
  CALL runs; a selection of several statements is refused, with a
  message.
- Triggers fired by DML in the SQL Editor. Those are debugged by running
  the DML inside a block, which this action then covers.

## Tests

Smoke steps on Oracle, both engines (JDWP where the callback works, else
skipped with the reason), on the test's own `TORA_DBG_SMOKE*` units:

1. The action's state: enabled on an Oracle block and CALL; disabled on
   an Oracle query or DML; hidden on MySQL, MariaDB and PostgreSQL, and
   with the debugger switched off.
2. A block calling `TORA_DBG_SMOKE` and a routine of
   `TORA_DBG_SMOKE_PKG`, with comments and declarations before its first
   statement: the run halts on the procedure's header line, before its
   declarations run (one of them sets `DBMS_APPLICATION_INFO` client info,
   which another session reads as unchanged at the halt); Variables show its parameters; Resume halts again in the package
   routine; at the end the Output tab has the block's `DBMS_OUTPUT` lines
   and the value of an in/out bind, and no temporary breakpoint is left in
   the list. The same block run twice halts the same way. A `CALL` and an
   `EXEC` are run as well.
2a. A unit recompiled without debug information after the check (a
   test switch runs the recompile between the check and the run): the
   run ends without a halt, and the end line says so and names the entry
   point. The block ran once.
2b. A block that calls no stored unit: TOra says so before the run; Run
   Anyway runs it to the end with its output; Cancel runs nothing.
3. The selection rule: with part of the editor selected, that part runs.
4. A `&name` and a `:name` are asked for, and the values reach the run;
   a bind read before it is written comes back as in/out; a bind after
   `q'[don't]'` is found; a substitution that makes two statements is
   refused.
4a. The tab's schema set to another schema: the block runs there, and
   the compile question names that schema's units.
5. A unit without debug information: the question lists it; No runs the
   block and the step goes over the unit; Yes compiles it and the step
   goes into it. A block declaring a local procedure with a stored
   procedure's name: the stored one is not offered.
6. Uncommitted changes in the tab: the warning shows; Cancel runs nothing.
7. The assistant's `trigger_action` on it is refused.
8. The key: F11 in the SQL Editor starts it, and F11 in the debugger
   window is still Run.
9. Schema Browser: the right-click Debug opens the debugger at the
   routine, as the button does.

Each is seen failing without its part of the change. Windows and Mac are
run before the next release, as usual.

## Size

About 3 days (the measuring is done): the
action, its enabling and the text snapshot half a day; binds on the
token ranges (with the call dialog's helper) and substitution half a
day; the run's schema and the block as the source tab half a day; the
list of called units half a day; tests and help the rest.

## Order

1. Done: the halt on entry measured on both engines (table above).
2. Done: review of this note with the results (accepted, with the
   decisions on the dictionary check, `CALL` and overloads written in).
3. Done: build, test, help; see "As built".

## As built

- `debugger/todebugblock`: the statement taken as F9 cuts it (one
  statement, no SQL*Plus command, no open string or comment); a block
  gets its `;`; `CALL name(...) [INTO :b]` becomes a block, other `CALL`
  forms are refused. Binds are read by the lexer's tokens and written
  `:NAME<char[4000],inout>`: every bind is passed in and read back (the
  Oracle query layer did not accept an in/out bind before; now it does).
- `debugger/todebugscope`: the called names from the grammar
  (`toDebugCalledNames`: calls and outermost name chains, names declared
  in the block left out; built-ins such as `NVL` are not names there),
  and the header lines of a package's routines (`toDebugRoutineHeaders`,
  package level only: no forward declarations, no nested routines). Known
  limit: declarations are collected over the whole block, not by scope,
  so a name declared anywhere (an inner block's variable, a loop index)
  hides a call of the same name elsewhere in the block; the help says so.
  The header lookup compares the stored spelling exactly (a quoted
  member is not normalized twice).
- The window (`toDebugger::debugBlock`): names resolved in the run's
  schema (own object, private synonym, public synonym; `schema.unit`;
  package members through `ALL_PROCEDURES`); debug information checked
  with a positive `PLSQL_DEBUG = 'TRUE'` (the body for a package) right
  before the run (Oracle-maintained units are not offered for compiling;
  they still get an entry when they have debug information); one
  question for units to compile; Run Anyway / Cancel when no entry is
  left; temporary breakpoints not listed, a user's breakpoint on the same
  line left as it is, and taking the entry's place only when it halts at
  its first hit (enabled, no later hit count; otherwise a temporary goes
  beside it, and the DBMS_DEBUG engine counts one stop for every
  breakpoint of the line); one run prepared at a time (lookups,
  questions, compiles: another request, a stored routine's Run included,
  is refused, and a step of a run no longer being prepared does nothing);
  the missed-halt line at the
  end. An indirect call to another overload of an entry routine halts
  too: every overload's header is an entry.
- The SQL Editor: `worksheetDebug` (F11), lit by the statement's first
  word (`DECLARE`, `BEGIN`, `CALL`, `EXEC`, `EXECUTE`) or a selection;
  other text is refused in the status line with the reason. Refused to
  the assistant.
- Tests: unit tests in `debugcall` and `debugscope`; smoke steps "SQL
  Editor, Debug: ..." (DBMS_DEBUG, and JDWP where its callback works) and
  the F11 key step.
