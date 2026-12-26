# PL/SQL Debugger

The PL/SQL Debugger runs a stored procedure, function or package routine a
line at a time: it halts at breakpoints, steps, and shows the call stack
and the values of variables. It works with Oracle only.

## What you need {#needs}
<!-- index: debugger; DEBUG CONNECT SESSION; debugging, privileges -->

- The privilege `DEBUG CONNECT SESSION`. Your own code needs nothing more;
  code of another schema needs `DEBUG` on that unit.
- The code compiled with debug information. TOra checks this and offers to
  compile it for you; see [Compiling for debugging](#compile).
- For the JDWP engine only: an entry in the database's network access
  list, and a network path from the database server to your computer; see
  [The two engines](#engines).

What a DBA has to grant, statement by statement, is on the page
[For administrators](administrators.html#debugger). **Test Debugging** in
the debugger's toolbar tells you what is missing for your connection.

## Starting {#starting}
<!-- index: Debug button; debugging a procedure -->

- In the [PL/SQL Editor](plsqleditor.html): **Debug** on the toolbar opens
  the debugger at the routine the cursor is in.
- In the [Schema Browser](browser.html), on the **Code** page: choose a
  procedure, function or package and press **Debug**.
- In the [SQL Editor](worksheet.html#debug): **Debug** (F11) runs the
  PL/SQL block or `CALL` at the cursor, or the selection, and halts in the
  stored code it calls; see [A block from the SQL Editor](#block).
- **Database > PL/SQL Debugger** opens the window by itself.

There is one debugger window for each connection.

### Compiling for debugging {#compile}
<!-- index: debug information; compile for debug; ORA-04068 -->

The debugger can halt in a unit and read its variables only if the unit
was compiled with debug information. When it was not, or when the text in
the PL/SQL Editor is not the one compiled in the database, TOra asks
before it compiles: **Compile with Debug Information and Continue**.

Compiling changes the stored unit for everyone who uses it:

- sessions that have used the package lose its state (its variables, its
  open cursors) and get ORA-04068 once;
- code that depends on the unit is marked invalid and compiles again when
  it is next used;
- the compile waits while another session is running the unit.

So debug on a development database. On a connection marked Production, or
whose type is not set, TOra asks once more before it compiles.

## A block from the SQL Editor {#block}
<!-- index: debugging a block; anonymous block, debugging; CALL, debugging; F11 -->

In a SQL Editor tab, put the cursor in a PL/SQL block (`BEGIN ... END;` or
`DECLARE ... END;`) or a `CALL`, or select the text, and press **Debug**
(F11, also on the editor's context menu). The statement is cut as **F9**
cuts it.

The block is only the way in: the debugger halts in the stored procedures,
functions and package routines the block calls. Before the run TOra looks
up each routine named in the block and sets a breakpoint on its first line
for this run only: the `PROCEDURE` or `FUNCTION` line, which halts before
the routine's declarations run. For a package routine with overloads every
one of them gets such a breakpoint, and the database stops in the one it
calls. These breakpoints are not listed with yours and are gone after the
run; a breakpoint of yours on the same line stays as it is.

From the first halt you step, watch and set breakpoints as in any run. The
block's own text is shown on the **Block** tab, read only: breakpoints go
in the stored routines. Halting on the block's own lines is not promised:
with DBMS_DEBUG **Step Out** of a routine goes back to the block's next
line; with JDWP it runs on to the next breakpoint.

Before the run:

- Routines without debug information are named, and TOra offers to compile
  them (see [Compiling for debugging](#compile)). **Run Without Compiling**
  runs the block, but it halts only where the code has debug information.
- When no routine of the block can be halted in, TOra says so and asks:
  **Run Anyway** runs the whole block, with everything it changes, without
  stopping; **Cancel** (the default) runs nothing.
- Bind variables (`:name`) are asked for as **F9** asks for them, and
  [substitution variables](worksheet.html#substitution) are replaced. Every
  bind is passed in and read back: the values it holds after the run are
  listed in **Output**.
- The block runs in a session of the debugger's own, in the tab's schema.
  It does not see changes the tab has not committed; TOra says so when the
  tab holds some.

A block can run to its end, with all it changes, before any stop: a branch
that does not reach the call, a routine compiled again without debug
information after TOra looked, or a call TOra could not name (dynamic SQL,
a routine called through another one). When the run ends without stopping,
the status line and **Output** say so and name the routines where it was to
halt. TOra never runs the block again by itself. At the end you commit or
roll back the debugger's session, as after any run.

`CALL name(...)` runs as `BEGIN name(...); END;`, and
`CALL f(...) INTO :b` as `BEGIN :b := f(...); END;`; the block that runs is
shown. Other `CALL` forms are refused before anything runs.

Not taken: queries and other statements (Debug stays grey), and SQL*Plus
commands. A routine whose name the block builds at run time cannot be found
before the run. A name the block declares anywhere in it (a variable of an
inner block, a loop's index) is taken for that declaration everywhere in
the block, so a stored routine of the same name called elsewhere in the
block gets no breakpoint: set one in it yourself.

## The window {#window}
<!-- index: breakpoints; call stack; watches; variables, debugger -->

At the top is the source of each unit the run reaches, a tab for each,
read-only. The line the run is halted at is marked.

Click in the left margin of a line, or press **F5**, to set a breakpoint or
clear it. A breakpoint may be set before the run or while it is halted.

The tabs underneath:

| Tab | Shows |
|---|---|
| **Stack** | The calls that led here, the innermost first. Click a frame to see its line and its variables. |
| **Variables** | The parameters and variables of the frame chosen, with value and type. Expand a record or a collection to see its parts. Double-click a value to change it. |
| **Watches** | Names you chose, read again at each halt: a variable, a parameter, a record field or `package.variable`. **Ctrl+F5** adds one; **Delete** removes the one chosen. |
| **Breakpoints** | All breakpoints. Untick one to switch it off; double-click shows its line. |
| **Output** | What the run wrote with `DBMS_OUTPUT`, and at the end the OUT parameters and the return value. |

A value of several lines is shown on one line, each line break as ↵; its
tooltip shows the lines. Hold the mouse over a name in the source to see
its value.

The status line says what the debugger is doing, and at its right which
engine is in use.

## Running {#running}
<!-- index: Run, debugger; parameters, debugger; step into; step over; step out -->

**Run** (**F11**) asks for the parameters of the routine: each with its
mode and type, and a field for its value. An empty field is NULL; write
dates as `YYYY-MM-DD HH24:MI:SS`, a BOOLEAN as `TRUE` or `FALSE`, a RAW in
hexadecimal. **Default** leaves a parameter to its default. Underneath is
the PL/SQL block that will be run; you may change it, and **Make the Block
Again** undoes that. The values are remembered for each routine.

For a package, Run first asks which of its routines to call.

| Button | Key | Does |
|---|---|---|
| **Run** | F11 | Starts the routine, asking for its parameters. |
| **Step Into** | F7 | Runs one line; goes into a routine the line calls. |
| **Step Over** | F8 | Runs one line, the routines it calls with it. |
| **Step Out** | Shift+F8 | Runs to the line after the call of this routine. |
| **Run to Cursor** | F4 | Runs to the line the cursor is on. |
| **Resume** | F9 | Runs to the next breakpoint or to the end. |
| **Pause** | Shift+F11 | Halts running code at its next line (JDWP engine only). |
| **Stop** | Shift+F5 | Ends the run. |
| **Toggle Breakpoint** | F5 | Sets or clears a breakpoint on the line. |
| **Add Watch** | Ctrl+F5 | Adds a name to the Watches. |
| **Break on Exceptions** | Ctrl+Alt+X | See [Exceptions](#exceptions). |
| **Commit**, **Rollback** | | See [What a run changes](#changes). |
| **Test Debugging** | | See [Test Debugging](#test). |

The keys act only while the keyboard is in the debugger window: in the SQL
Editor F4, F5 and F8 keep their own meaning. Some desktops take F11 for
"full screen" before a program sees it; use the button then.

While the database has not answered, the stepping buttons are off, and the
status line counts the seconds: "Waiting for the database...", and when
the code is inside a SQL statement, "Running SQL in the debugged session".
**Stop** is always available; while a statement runs it cancels the
statement first.

The first call of a package in a session runs the package's own set-up
first (the initial values of its variables, the BEGIN block of its body).
**Step Into** halts there before it reaches the routine, and the Stack
names that frame "*PACKAGE* (initialization)". **Step Out** goes on to the
routine.

### Exceptions {#exceptions}
<!-- index: exceptions, debugger; break on exceptions -->

With **Break on Exceptions** on, the run halts on the line that raises an
exception, handled or not, while the values can still be read. The status
line shows the database's message, and after the halt names the handler
that takes the error ("ORA-01476 handled at line 8"). A change of the
switch applies from the next run.

**Preferences > PL/SQL Debugger** has the same switch and a list of
**Errors that never halt**, for code that raises an error as a matter of
course: add one by its ORA number, or **Add NO_DATA_FOUND (ORA-01403)**.
Each error that is passed over still takes a round trip to the database,
so a loop that raises thousands of them runs slower under the debugger,
and much slower over a distant network: 10,000 took over two minutes from
a computer a dozen milliseconds from the database. Turn **Break on
Exceptions** off for such a run, or set a breakpoint after the loop.

### What a run changes {#changes}
<!-- index: commit, debugger; rollback, debugger -->

The routine runs in a session of its own, apart from your SQL Editor's.
What it changes is not committed, unless the code commits itself.
**Commit** and **Rollback** on the debugger's toolbar act on that session.
Closing the window with changes not committed asks which you want; closing
never commits by itself, and closing during a run rolls back.

## The two engines {#engines}
<!-- index: JDWP; DBMS_DEBUG; debugger engine -->

Oracle offers two ways to debug PL/SQL, and TOra has both.

| | JDWP | DBMS_DEBUG |
|---|---|---|
| How it works | For each run the database opens a network connection back to TOra. | Two sessions of your connection; nothing connects back. |
| Needs | `DEBUG CONNECT SESSION`, an entry in the network access list with the privilege `jdwp`, and a path from the database server to your computer. | `DEBUG CONNECT SESSION`. |
| Pause running code | yes | no |
| `DBMS_OUTPUT` in the Output tab | at the end of the run | at each halt |
| CLOB variables | the first 127 characters; cannot be changed | whole |

**Preferences > PL/SQL Debugger**, **Engine** chooses: **DBMS_DEBUG** (the
setting at first: it needs nothing of the network), **JDWP, or DBMS_DEBUG
where the database cannot connect back**, or **JDWP only**. The right end of the
window's status line says which is in use: "Engine: JDWP", "Engine:
DBMS_DEBUG", or "Engine: DBMS_DEBUG (the database cannot connect back)",
whose tooltip gives the reason.

**Which to choose.** Start with DBMS_DEBUG: it works wherever you can log
in. JDWP is the better engine (it can pause code that is running, and it
is the way Oracle maintains; Oracle lists DBMS_DEBUG as deprecated), but
it works only when the database server can open a connection to your
computer. Often it cannot, and nothing tells you in advance:

- a firewall between the database and your desk (most company networks
  block connections that start on the server side);
- a VPN or a home router that hides your computer's address;
- a database in a cloud or a data center that may not reach office
  computers;
- the firewall on your own computer (Windows asks the first time; macOS
  may hold the connection without asking);
- no network access list entry for your login (the DBA adds one).

Run **[Test Debugging](#test)** before switching: it says whether each
engine works for the connection and what is missing. If you choose
**JDWP, or DBMS_DEBUG where the database cannot connect back**, a blocked
run costs a wait of up to about half a minute once, and TOra then goes on
with DBMS_DEBUG by itself. With **JDWP only**, every blocked run ends in
that wait and an error.

Three things are limits of the database's JDWP interface, not settings:

- `DBMS_OUTPUT` lines are shown when the run ends. The Output tab says so
  at the first halt of a run.
- Of a CLOB the database gives the first 127 characters only. TOra shows
  them followed by …, with the real length in the Type column ("CLOB,
  40,000 characters") and a tooltip that says so. A CLOB cannot be changed
  from the debugger.
- A pause can land in the block that makes the call; TOra then steps on to
  the next line of stored code by itself.

None of them applies to DBMS_DEBUG.

### When the database cannot connect back {#fallback}

Under **JDWP, or DBMS_DEBUG where the database cannot connect back**, a
run for which the database could not connect back is
started again with DBMS_DEBUG by TOra itself, and only if the routine had
not started: nothing runs twice. The status line and the Output tab say
so, with the database's error and what to do about it. TOra then uses
DBMS_DEBUG for that connection until a test in **Test Debugging** passes.

If the debug connection is lost while the routine is running, nothing is
run again. A message says that the routine may have run in part or to its
end and what became of its changes, and offers **Run Again with
DBMS_DEBUG**.

## Test Debugging {#test}
<!-- index: Test Debugging; ORA-24247; ORA-30683; firewall, debugger -->

**Test Debugging** on the toolbar tries both engines with a call that does
nothing, and says for each whether it works, with the database's error and
what to do when it does not. Its last line says which engine the debugger
will use for the connection.

| Message | Means |
|---|---|
| ORA-01031 | The login lacks `DEBUG CONNECT SESSION`. Both engines need it. |
| ORA-24247 | No entry in the network access list lets the database connect to your computer for debugging. The window shows the statement for a DBA, with the address and the user filled in, ready to copy. |
| ORA-30683, ORA-30699 | The database server could not reach your computer at the address and port: a firewall is in the way, or the address is not one the server can reach. |
| No answer after 30 seconds | Most likely a firewall on your computer or on the way holds the connection back without refusing it. |

The window also sets where the database connects to:

- **Address the database connects to**: leave it empty, and TOra uses the
  address the database sees your computer as. Fill it in only when a VPN,
  a tunnel or address translation is in between.
- **Ports**: the first and last port TOra may listen on; "any free" when
  empty. A firewall has to let exactly these in. A range allows several
  debug runs at once.
- **For this connection only**: otherwise the values are those of
  **Preferences > PL/SQL Debugger**, which has the same fields.

### Firewalls {#firewall}

With JDWP your computer accepts a connection from the database server, and
the firewall of your system may be in the way.

- **Windows** blocks the first such connection and asks afterwards whether
  to allow TOra (an administrator has to answer). That first run or test
  fails; click **Allow**, then try again. If Windows did not ask, or the
  question was canceled: **Windows Security > Firewall & network
  protection > Allow an app through firewall**, find TOra and tick the box
  of the network in use (Private or Public). The installer for all users
  can add the rule itself; see [For administrators](administrators.html#firewall).
- **macOS**: **System Settings > Network > Firewall > Options**, and allow
  incoming connections for TOra.
- **Linux**: open the port range set in **Preferences > PL/SQL Debugger**
  in firewalld or ufw.

## Preferences {#preferences}

**Preferences > PL/SQL Debugger**:
the **Engine**; **Address the database connects to** and **Ports**;
**Break on exceptions** and the **Errors that never halt**; and the list of
the debugger's keys.

The debugger writes what it does to its **Log** tab, beside **Output**,
when **Log the PL/SQL debugger** is checked there. The same lines, among
the program's others, are in the **Logging** panel (**View > Logging**),
which has the same check box: useful when
you report a problem.
