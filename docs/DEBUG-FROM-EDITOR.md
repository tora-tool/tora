# Debugging a block from the SQL Editor

Design note, to be reviewed before code. It adds one way to start the
PL/SQL Debugger: the PL/SQL block or CALL at the cursor in the SQL Editor
is run in the debugger window, halted on its first line. The debugger
itself does not change; see `docs/DEBUGGER-PLAN.md`.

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

- **The text:** the same rule as F9. That is the selection if there is
  one, else the statement at the cursor from the editor's published
  statement list (`docs/STATEMENT-SPLITTING.md`). Before the list is
  known, the action waits, as F9 does.
- **Substitution variables (`&name`):** asked for and applied as F9 does
  (`toWorksheet::substitute`), before anything is sent.
- **Bind variables (`:name`):** asked for with F9's dialog
  (`toParamGet`), with the values F9 remembers. They are passed to the
  run as the values of the debugger's call (`toDebugCall::values`); the
  block is turned into the debugger's bind form, `:name<char[4000],in>`.
  A bind written to by the block (`:x := ...`) is in/out, and its value
  is shown in the Output tab at the end, as an OUT parameter is now.
- **The first halt:** on the block's first executable line, so that F7
  steps straight into the procedure it calls. This needs measuring on
  both engines before code:
  - DBMS_DEBUG: the target is halted after `SYNCHRONIZE`. The engine
    resumes there today; for this action it reports the halt instead.
  - JDWP: the block's class is `$Oracle.Block.<OWNER>.<hash>`, with
    method `BLOCK`. The engine asks for `ClassPrepare` on
    `$Oracle.Block.*` for the target session and sets a breakpoint on the
    first line of the line table when the class arrives. Whether the
    hash can be known beforehand does not matter that way. The plan
    notes that an anonymous block has a line table only after
    `ALTER SESSION SET PLSQL_DEBUG = TRUE` in the target session: the
    engine already does that.

  The stored routines' runs started from the PL/SQL Editor keep their
  behavior: they run to the first breakpoint. A new field
  `toDebugCall::haltAtStart` (false by default) tells the engine which.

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
  `schema.package.routine(`, and resolves each name the way the database
  would: the login's own objects, then private synonyms, then public
  synonyms. Units without debug information are offered in the existing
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

1. The action's state: enabled on a block and on a CALL; greyed out on a
   query, on DML and in a MySQL or PostgreSQL tab; hidden with the
   debugger switched off.
2. A block calling `TORA_DBG_SMOKE`: the run halts on the block's line 1;
   F7 enters the procedure; Variables show its parameters; at the end
   the Output tab has the block's `DBMS_OUTPUT` lines and the value of an
   in/out bind.
3. The selection rule: with part of the editor selected, that part runs.
4. A `&name` and a `:name` are asked for, and the values reach the run.
5. A unit without debug information: the question lists it; No runs the
   block and the step goes over the unit; Yes compiles it and the step
   goes into it.
6. Uncommitted changes in the tab: the warning shows; Cancel runs nothing.
7. The assistant's `trigger_action` on it is refused.
8. The key: F11 in the SQL Editor starts it, and F11 in the debugger
   window is still Run.
9. Schema Browser: the right-click Debug opens the debugger at the
   routine, as the button does.

Each is seen failing without its part of the change. Windows and Mac are
run before the next release, as usual.

## Size

About 2 to 3 days: the action and its enabling half a day, the bind and
substitution handling half a day, the first halt on both engines a day
with measuring, the list of called units half a day, tests and help the
rest.
