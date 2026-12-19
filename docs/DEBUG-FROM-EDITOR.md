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
  - Before the run, TOra sets a temporary breakpoint on the first
    executable line of each routine the block calls that was identified
    without doubt and has debug information (the same list as the
    compile-for-debug question below). For a package routine the line is
    found in the package body's source (`toDebugScope`).
  - The user's own breakpoints in any unit work as usual.
  - The temporary breakpoints are removed when the run ends; they are not
    shown as the user's.
  - When the block calls nothing that can halt (no stored unit found, or
    every one lacks debug information and the user said No), TOra says so
    before the run, with "Run Anyway" and Cancel: the block then runs to
    its end and the Output tab shows its output and binds.
  - Halting on the block's own lines is not promised. If an engine gives a
    usable halt there (DBMS_DEBUG stepped a block line by line in the
    spike), Step Into from the first unit's halt may come back to the
    block; that is a bonus, said as such in the help.
- **To measure before code**, on both engines (DBMS_DEBUG, JDWP), for a
  block, a `CALL` and an `EXEC`:
  - the temporary breakpoint on a procedure's and on a package routine's
    first executable line halts there, before the routine's first effect;
  - the same block run twice halts the same way (the block's class or
    unit differs per text and per run);
  - a halt in the stored unit and Step Out: where it comes back to, and
    whether a second call in the block halts again;
  - a failed `PLSQL_DEBUG` in the target session: the run must not start
    as if armed. If the breakpoints cannot be set, the run does not start
    and the message says so. The block is never run silently to its end
    when the user asked to debug it, and never run a second time to retry.

  Runs started from the PL/SQL Editor and the Schema Browser keep their
  behavior: they run to the first breakpoint. The temporary breakpoints
  are a list in the call (`toDebugCall::entries`), empty for those runs.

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
   statement: the run halts on the procedure's first executable line,
   before that procedure's first effect (it sets `DBMS_APPLICATION_INFO`
   client info first, which another session reads as unchanged at the
   halt); Variables show its parameters; Resume halts again in the package
   routine; at the end the Output tab has the block's `DBMS_OUTPUT` lines
   and the value of an in/out bind, and no temporary breakpoint is left in
   the list. The same block run twice halts the same way. A `CALL` and an
   `EXEC` are run as well.
2a. The breakpoints cannot be set (a test switch): nothing of the block
   runs, and the message says so.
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

About 3 to 4 days: measuring the halt on entry on both engines a day; the
action, its enabling and the text snapshot half a day; binds on the
token ranges (with the call dialog's helper) and substitution half a
day; the run's schema and the block as the source tab half a day; the
list of called units half a day; tests and help the rest.

## Order

1. Measure the halt on entry to the called units on both engines
   (DBMS_DEBUG, JDWP), for a block, a `CALL` and an `EXEC`, as listed
   under "To measure before code", and write down what each gives.
2. Settle this note with the results, before the action is wired.
3. Build, test, help.
