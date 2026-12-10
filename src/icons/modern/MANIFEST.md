# Manifest of the modern icons

TOra's modern icon set, in style C (soft gradient), chosen from a pilot of
three styles on 2026-11-28. It goes alongside the classic set in
`../classic`. That set is unchanged, and the user is to be able to choose
between the two in Preferences. Until that is wired up, this directory is
not listed in any `.qrc` file or in CMake, so the app does not load it.

Each icon has the name of the classic icon it replaces, which is also the
name TOra loads it by, so a set can be chosen by directory alone. Each icon
is drawn twice: `<name>.svg` on a 24 pixel grid, used at 24 pixels and every
size other than 16, and `16/<name>.svg` on a 16 pixel grid for 16 pixels.
(For the classic set, `16/` holds bitmaps. Loading a 16 pixel SVG from there
is part of the Preferences work.)

The original icons are drawn by `utils/icons/modern/draw.py`. Every icon is
checked against the Breeze light (#EFF0F1) and dark (#2A2E32) toolbars with
`utils/icons/modern/contrast.py`, which measures the contrast of each
icon's outline against the toolbar. Each one passes on both, so one file serves both themes and there are
no dark-mode variants. `contact-sheet-<batch>.html` and `.png` show each
batch at 16 and 24 pixels on both backgrounds, made by
`utils/icons/modern/sheet.py`.

## Sources and licenses

- **original**: drawn for TOra, not traced from or modeled on any other
  icon set. Licensed like the rest of TOra, under the GNU GPL version 2 only
  (`COPYING` at the top of the repository).
- **Fluent**: from Microsoft's Fluent UI System Icons,
  <https://github.com/microsoft/fluentui-system-icons>, commit
  `a3de63245b4fa49c30e20d9838593a105affe774` (branch `main`, 2026-11-22;
  the repository has no release tags for its icon assets). Files are used
  byte-for-byte unchanged, only renamed. Copyright (c) 2020 Microsoft
  Corporation, MIT License. The full text is in [`LICENSE.fluent`](LICENSE.fluent),
  copied unchanged from
  <https://github.com/microsoft/fluentui-system-icons/blob/a3de63245b4fa49c30e20d9838593a105affe774/LICENSE>.
  The MIT notice must ship with these icons, so `LICENSE.fluent` goes
  wherever they go. MIT is compatible with TOra's GPL-2.0-or-later license.

| SVG (24 px) | 16 px | Source | License | Batch | Notes |
|---|---|---|---|---|---|
| `add.svg` | `16/add.svg` | original | GPL-2.0-or-later | 4 | Add, select all: a green plus. |
| `addfile.svg` | `16/addfile.svg` | original | GPL-2.0-or-later | 5 | Add datafile: a single teal drum (a datafile) with a green plus badge. The badges of batch 5: green plus to add, blue wrench to modify, red cross to drop or cancel, green check to save, teal eye to view or read, orange pencil to write, blue arrow to move, purple pages to copy. |
| `addindex.svg` | `16/addindex.svg` | original | GPL-2.0-or-later | 5 | Add index: `index.svg` with the plus badge. |
| `addproject.svg` | `16/addproject.svg` | original | GPL-2.0-or-later | 5 | Add to project: the code page of `toworksheet.svg` with the plus badge. Not used by the code today. |
| `addrecord.svg` | `16/addrecord.svg` | original | GPL-2.0-or-later | 5 | Add a new record: a table with a highlighted row and the plus badge. |
| `addrole.svg` | `16/addrole.svg` | original | GPL-2.0-or-later | 5 | Add new role: a person in purple (a role) with the plus badge. |
| `addrollback.svg` | `16/addrollback.svg` | original | GPL-2.0-or-later | 5 | Add rollback segment: the arrows of `torollback.svg` with the plus badge. |
| `addtable.svg` | `16/addtable.svg` | original | GPL-2.0-or-later | 5 | Add table: a table with the plus badge. |
| `addtablespace.svg` | `16/addtablespace.svg` | original | GPL-2.0-or-later | 5 | Add tablespace: the drums of `tostorage.svg` with the plus badge. |
| `addtemplate.svg` | `16/addtemplate.svg` | original | GPL-2.0-or-later | 5 | Add template: the briefcase of `totemplate.svg` with the plus badge. Not used by the code today. |
| `adduser.svg` | `16/adduser.svg` | original | GPL-2.0-or-later | 5 | Add user: the person of `tosession.svg` with the plus badge. |
| `addwatch.svg` | `16/addwatch.svg` | original | GPL-2.0-or-later | 6 | Add watch: an eye with the plus badge. Not used by the code today (TOra no longer has a debugger); kept as in the classic set. |
| `alias.svg` | `16/alias.svg` | original | GPL-2.0-or-later | 7 | Table alias (code completion): a quiet steel name tag, like one tag of `synonym.svg`. |
| `argument.svg` | `16/argument.svg` | original | GPL-2.0-or-later | 7 | Argument (code outline): parentheses round three dots. Not used by the code today. |
| `awrtool.svg` | `16/awrtool.svg` | original | GPL-2.0-or-later | 3 | AWR Report: a report page with a bar chart. |
| `axis.svg` | `16/axis.svg` | original | GPL-2.0-or-later | 4 | Chart axes: two blue arrows at a right angle. Not used by the code today; kept as in the classic set. |
| `background.svg` | `16/background.svg` | original | GPL-2.0-or-later | 4 | Run in the background (profiler): a window with a play badge. |
| `breakpoint.svg` | `16/breakpoint.svg` | original | GPL-2.0-or-later | 6 | Breakpoint: a red dot. Not used by the code today (TOra no longer has a debugger); kept as in the classic set. |
| `canceledit.svg` | `16/canceledit.svg` | original | GPL-2.0-or-later | 5 | Cancel edit: the record table with the red cross badge. Not used by the code today. |
| `changeconnect.svg` | `16/changeconnect.svg` | original | GPL-2.0-or-later | 2 | Change connection: database cylinder with a purple swap badge. |
| `changewatch.svg` | `16/changewatch.svg` | original | GPL-2.0-or-later | 6 | Change watch: the eye with the pencil badge. Not used by the code today (TOra no longer has a debugger); kept as in the classic set. |
| `chart.svg` | `16/chart.svg` | original | GPL-2.0-or-later | 4 | Chart windows (line and pie charts): a card with two line series. |
| `checkcode.svg` | `16/checkcode.svg` | original | GPL-2.0-or-later | 6 | Check Code (PL/SQL Editor): the code page of `toworksheet.svg` with the check badge. |
| `clock.svg` | `16/clock.svg` | original | GPL-2.0-or-later | 2 | Timed statistics: stopwatch. |
| `close.svg` | `16/close.svg` | Fluent `Dismiss Circle/SVG/ic_fluent_dismiss_circle_24_color.svg` and `…_16_color.svg` | MIT | 1 | Fluent's color icons already use soft gradients, so this one is kept unchanged. |
| `coalesce.svg` | `16/coalesce.svg` | original | GPL-2.0-or-later | 4 | Coalesce tablespace: the drums of `tostorage.svg` with a purple badge of two arrows meeting. |
| `column.svg` | `16/column.svg` | original | GPL-2.0-or-later | 7 | Column (code completion): one column of the table of `table.svg`. |
| `commit.svg` | `16/commit.svg` | original | GPL-2.0-or-later | 1 | Database cylinder with a green check badge. |
| `compile.svg` | `16/compile.svg` | original | GPL-2.0-or-later | 3 | Compile, and the PL/SQL Editor tool: a lightning bolt. |
| `compilewarning.svg` | `16/compilewarning.svg` | original | GPL-2.0-or-later | 6 | Compile with Warnings: the bolt of `compile.svg` with an amber warning triangle. |
| `connect.svg` | `16/connect.svg` | original | GPL-2.0-or-later | 2 | New connection: a green plug going into a database cylinder. |
| `connections.svg` | `16/connections.svg` | original | GPL-2.0-or-later | 7 | Connections window: two database cylinders, one in front of the other. |
| `copy.svg` | `16/copy.svg` | original | GPL-2.0-or-later | 1 | Two pages. |
| `copyuser.svg` | `16/copyuser.svg` | original | GPL-2.0-or-later | 5 | Copy current user or role: a person with the copy badge. |
| `cut.svg` | `16/cut.svg` | original | GPL-2.0-or-later | 1 | Scissors with red handles. |
| `database.svg` | `16/database.svg` | original | GPL-2.0-or-later | 5 | Database: the cylinder of the database icons on its own. |
| `deindent.svg` | `16/deindent.svg` | original | GPL-2.0-or-later | 4 | Decrease indent: lines of text with a green arrow pointing left. Not used by the code today. |
| `delwatch.svg` | `16/delwatch.svg` | original | GPL-2.0-or-later | 6 | Delete watch: the eye with a red minus badge. Not used by the code today (TOra no longer has a debugger); kept as in the classic set. |
| `describe.svg` | `16/describe.svg` | original | GPL-2.0-or-later | 1 | Column list with an info badge. |
| `directory.svg` | `16/directory.svg` | original | GPL-2.0-or-later | 7 | Directory window: a closed folder, in the colors of `fileopen.svg`. |
| `disbreakpoint.svg` | `16/disbreakpoint.svg` | original | GPL-2.0-or-later | 6 | Disabled breakpoint: the dot, hollow. Not used by the code today (TOra no longer has a debugger); kept as in the classic set. |
| `disconnect.svg` | `16/disconnect.svg` | original | GPL-2.0-or-later | 2 | Close connection: a red plug pulled out of the cylinder. |
| `down.svg` | `16/down.svg` | original | GPL-2.0-or-later | 2 | Next log entry: a rounded triangle pointing down. |
| `droptablespace.svg` | `16/droptablespace.svg` | original | GPL-2.0-or-later | 5 | Drop tablespace: the drums with the red cross badge. |
| `duplicaterecord.svg` | `16/duplicaterecord.svg` | original | GPL-2.0-or-later | 5 | Duplicate a record: the record table with the copy badge. |
| `enablebreak.svg` | `16/enablebreak.svg` | original | GPL-2.0-or-later | 6 | Enable breakpoint: the dot with the check badge. Not used by the code today (TOra no longer has a debugger); kept as in the classic set. |
| `eraselog.svg` | `16/eraselog.svg` | original | GPL-2.0-or-later | 2 | Clear log or output: a page of lines with an eraser. |
| `erschema.svg` | `16/erschema.svg` | original | GPL-2.0-or-later | 3 | ER Schema: two entities joined by a relation line with a crow's foot (at 24 px). |
| `execute.svg` | `16/execute.svg` | original | GPL-2.0-or-later | 1 | Green play triangle. |
| `executeall.svg` | `16/executeall.svg` | original | GPL-2.0-or-later | 1 | Run script: a page with a play badge. |
| `executestep.svg` | `16/executestep.svg` | original | GPL-2.0-or-later | 2 | Step through statements: a play triangle pointing at the current of three statements. |
| `explainplan.svg` | `16/explainplan.svg` | original | GPL-2.0-or-later | 1 | Indented plan tree. |
| `fileopen.svg` | `16/fileopen.svg` | original | GPL-2.0-or-later | 1 | Open folder. |
| `filesave.svg` | `16/filesave.svg` | original | GPL-2.0-or-later | 1 | Floppy disk. |
| `filesaveas.svg` | `16/filesaveas.svg` | original | GPL-2.0-or-later | 2 | Save As: `filesave.svg` with a pencil. |
| `importdata.svg` | `16/importdata.svg` | original | GPL-2.0-or-later | 2 | Import Table Data: the table of `addtable.svg` with the arrow of `insertsaved.svg`. |
| `filter.svg` | `16/filter.svg` | original | GPL-2.0-or-later | 4 | Define a filter: a blue funnel. |
| `findnext.svg` | `16/findnext.svg` | original | GPL-2.0-or-later | 7 | Find next (search bar): a green chevron pointing down. |
| `findprevious.svg` | `16/findprevious.svg` | original | GPL-2.0-or-later | 7 | Find previous: the chevron pointing up. |
| `forward.svg` | `16/forward.svg` | original | GPL-2.0-or-later | 4 | Last column or row: a triangle against a bar. |
| `function.svg` | `16/function.svg` | original | GPL-2.0-or-later | 7 | Function (code outline): a blue tile with the letter f, drawn as strokes. |
| `functioninvalid.svg` | `16/functioninvalid.svg` | original | GPL-2.0-or-later | 7 | Invalid function: `function.svg` with a red warning triangle. The invalid icons all add this triangle. |
| `grid.svg` | `16/grid.svg` | original | GPL-2.0-or-later | 4 | Display charts (worksheet statistics): a pie chart. |
| `indent.svg` | `16/indent.svg` | original | GPL-2.0-or-later | 4 | Increase indent: `deindent.svg` with the arrow pointing right. |
| `index.svg` | `16/index.svg` | original | GPL-2.0-or-later | 5 | Index: a table with an orange pointer at its rows. |
| `insertsaved.svg` | `16/insertsaved.svg` | original | GPL-2.0-or-later | 2 | Insert saved SQL: the saved-SQL page (with a bookmark ribbon) and a green down-arrow badge. |
| `kill.svg` | `16/kill.svg` | original | GPL-2.0-or-later | 4 | Disconnect or cancel the selected session: the person of `tosession.svg` with a red cross badge. |
| `legend.svg` | `16/legend.svg` | original | GPL-2.0-or-later | 4 | Chart legend: a card of colored swatches and labels. Not used by the code today. |
| `lockconnection.svg` | `16/lockconnection.svg` | original | GPL-2.0-or-later | 2 | Lock connection to the worksheet: database cylinder with a padlock. |
| `logging.svg` | `16/logging.svg` | original | GPL-2.0-or-later | 4 | Set tablespace default to logging: a page and the pencil of `tosqledit.svg`. |
| `minus.svg` | `16/minus.svg` | original | GPL-2.0-or-later | 4 | Deselect all: a red bar. |
| `modconstraint.svg` | `16/modconstraint.svg` | original | GPL-2.0-or-later | 5 | Constraint menu: two interlocked links of a chain. |
| `modfile.svg` | `16/modfile.svg` | original | GPL-2.0-or-later | 5 | Modify datafile: the datafile drum with the wrench badge. |
| `modindex.svg` | `16/modindex.svg` | original | GPL-2.0-or-later | 5 | Index menu: `index.svg` with the wrench badge. |
| `modtable.svg` | `16/modtable.svg` | original | GPL-2.0-or-later | 5 | Modify table: a table with the wrench badge. |
| `modtablespace.svg` | `16/modtablespace.svg` | original | GPL-2.0-or-later | 5 | Modify tablespace: the drums with the wrench badge. |
| `movefile.svg` | `16/movefile.svg` | original | GPL-2.0-or-later | 5 | Move datafile: the datafile drum with the arrow badge. |
| `new.svg` | `16/new.svg` | original | GPL-2.0-or-later | 1 | Blank page with a green plus badge. |
| `next.svg` | `16/next.svg` | original | GPL-2.0-or-later | 4 | Next column or row: a blue triangle pointing right. |
| `nextbug.svg` | `16/nextbug.svg` | original | GPL-2.0-or-later | 6 | Next Error (PL/SQL Editor): the beetle of `todebug.svg` with a blue down-arrow badge. |
| `noclock.svg` | `16/noclock.svg` | original | GPL-2.0-or-later | 4 | Disable timed statistics: `clock.svg` struck through. |
| `nofilter.svg` | `16/nofilter.svg` | original | GPL-2.0-or-later | 4 | Remove filters: `filter.svg` struck through. |
| `offline.svg` | `16/offline.svg` | original | GPL-2.0-or-later | 4 | Take offline, disable: an unlit bulb. |
| `online.svg` | `16/online.svg` | original | GPL-2.0-or-later | 4 | Take online, enable: a lit bulb (rays at 24 px). |
| `outline.svg` | `16/outline.svg` | original | GPL-2.0-or-later | 7 | Code outline window: an indented list of colored symbols. |
| `package.svg` | `16/package.svg` | original | GPL-2.0-or-later | 7 | Package (code outline): an amber cube. |
| `packageinvalid.svg` | `16/packageinvalid.svg` | original | GPL-2.0-or-later | 7 | Invalid package: the cube with the red warning triangle. |
| `paste.svg` | `16/paste.svg` | original | GPL-2.0-or-later | 1 | Clipboard: wooden board, metal clip, page. |
| `prevbug.svg` | `16/prevbug.svg` | original | GPL-2.0-or-later | 6 | Previous Error: the beetle with an up-arrow badge. |
| `previous.svg` | `16/previous.svg` | original | GPL-2.0-or-later | 4 | Previous column or row: `next.svg` mirrored. |
| `print.svg` | `16/print.svg` | original | GPL-2.0-or-later | 1 | Printer with paper in and out. |
| `procedure.svg` | `16/procedure.svg` | original | GPL-2.0-or-later | 7 | Procedure (code outline): a green tile with the letter P, drawn as strokes. |
| `procedureinvalid.svg` | `16/procedureinvalid.svg` | original | GPL-2.0-or-later | 7 | Invalid procedure: `procedure.svg` with the red warning triangle. |
| `querymodel.svg` | `16/querymodel.svg` | original | GPL-2.0-or-later | 7 | Query model window: two tables joined. |
| `readtablespace.svg` | `16/readtablespace.svg` | original | GPL-2.0-or-later | 5 | Set tablespace to read only: the drums with the eye badge. |
| `recall.svg` | `16/recall.svg` | original | GPL-2.0-or-later | 2 | Run saved SQL: the saved-SQL page with a play badge. |
| `redo.svg` | `16/redo.svg` | original | GPL-2.0-or-later | 1 | `undo.svg` mirrored. |
| `refresh.svg` | `16/refresh.svg` | Fluent `Arrow Sync/SVG/ic_fluent_arrow_sync_24_color.svg` and `…_16_color.svg` | MIT | 1 | Kept unchanged, like `close.svg`. |
| `replaceall.svg` | `16/replaceall.svg` | original | GPL-2.0-or-later | 7 | Replace all (search bar): two orange chevrons, one after another. |
| `replacenext.svg` | `16/replacenext.svg` | original | GPL-2.0-or-later | 7 | Replace next: an orange chevron pointing down. |
| `return.svg` | `16/return.svg` | original | GPL-2.0-or-later | 4 | Return (Enter key): a hooked arrow. Not used by the code today. |
| `returnfrom.svg` | `16/returnfrom.svg` | original | GPL-2.0-or-later | 6 | Return from: a green arrow coming out of a statement. Not used by the code today (TOra no longer has a debugger); kept as in the classic set. |
| `rewind.svg` | `16/rewind.svg` | original | GPL-2.0-or-later | 4 | First column or row: `forward.svg` mirrored. |
| `rollback.svg` | `16/rollback.svg` | original | GPL-2.0-or-later | 1 | Database cylinder with an orange undo badge. |
| `savelast.svg` | `16/savelast.svg` | original | GPL-2.0-or-later | 2 | Save last SQL: `filesave.svg` with the bookmark ribbon of saved SQL. |
| `saverecord.svg` | `16/saverecord.svg` | original | GPL-2.0-or-later | 5 | Save record: the record table with the check badge. Not used by the code today. |
| `scansource.svg` | `16/scansource.svg` | original | GPL-2.0-or-later | 6 | Scan source: the code page under the magnifier of `search.svg`. |
| `scheduler.svg` | `16/scheduler.svg` | original | GPL-2.0-or-later | 6 | Scheduler: a calendar page with a day marked. Not used by the code today. |
| `schema.svg` | `16/schema.svg` | original | GPL-2.0-or-later | 5 | Schema: blue boxes in a hierarchy. |
| `search.svg` | `16/search.svg` | original | GPL-2.0-or-later | 1 | Find: magnifier, the same lens as `tobrowser.svg`. |
| `sequence.svg` | `16/sequence.svg` | original | GPL-2.0-or-later | 5 | Sequence: a counter card reading 1 2 3, the digits drawn as strokes. |
| `shrink.svg` | `16/shrink.svg` | original | GPL-2.0-or-later | 4 | Shrink: a green bar pressed by two arrows. Not used by the code today. |
| `single.svg` | `16/single.svg` | original | GPL-2.0-or-later | 4 | Toggle single record view: a form of labeled fields. |
| `sql.svg` | `16/sql.svg` | original | GPL-2.0-or-later | 4 | Display SQL: the code page of `toworksheet.svg` with an eye badge. |
| `sqlid.svg` | `16/sqlid.svg` | original | GPL-2.0-or-later | 2 | SQL ID: a card with the letters ID. |
| `stepinto.svg` | `16/stepinto.svg` | original | GPL-2.0-or-later | 6 | Step into: a green arrow going down into a statement. Not used by the code today (TOra no longer has a debugger); kept as in the classic set. |
| `pause.svg` | `16/pause.svg` | original | GPL-2.0-or-later | 2 | Pause in the PL/SQL Debugger: two blue bars. |
| `stepover.svg` | `16/stepover.svg` | original | GPL-2.0-or-later | 6 | Step over: a green arrow arching over a statement. Not used by the code today (TOra no longer has a debugger); kept as in the classic set. |
| `stop.svg` | `16/stop.svg` | original | GPL-2.0-or-later | 2 | Stop: a red octagon with a white bar. |
| `storageextents.svg` | `16/storageextents.svg` | original | GPL-2.0-or-later | 5 | Show extent view: the drums under the magnifier of `search.svg`. |
| `synonym.svg` | `16/synonym.svg` | original | GPL-2.0-or-later | 5 | Synonym: two name tags, one object known by two names. |
| `table.svg` | `16/table.svg` | original | GPL-2.0-or-later | 5 | Table: a grid with a blue header row, as in `tobrowser.svg`. |
| `toalert.svg` | `16/toalert.svg` | original | GPL-2.0-or-later | 6 | Alerts (DBMS_ALERT): database cylinder with an amber bell. Not used by the code today. |
| `toanalyze.svg` | `16/toanalyze.svg` | original | GPL-2.0-or-later | 3 | Statistics Manager: database cylinder with a teal bar-chart badge. |
| `tobackup.svg` | `16/tobackup.svg` | original | GPL-2.0-or-later | 3 | Backup Manager: a lifebuoy. |
| `tobrowser.svg` | `16/tobrowser.svg` | original | GPL-2.0-or-later | 1 | Schema browser: table grid with a magnifier. |
| `tocurrent.svg` | `16/tocurrent.svg` | original | GPL-2.0-or-later | 3 | Current Session: a person on a round blue target. |
| `todebug.svg` | `16/todebug.svg` | original | GPL-2.0-or-later | 6 | Debugger: a red beetle. Used for errors by `nextbug.svg` and `prevbug.svg`. Not used by the code today (TOra no longer has a debugger); kept as in the classic set. |
| `togglebreak.svg` | `16/togglebreak.svg` | original | GPL-2.0-or-later | 6 | Toggle breakpoint: the dot with a plus-minus badge. Not used by the code today (TOra no longer has a debugger); kept as in the classic set. |
| `toinvalid.svg` | `16/toinvalid.svg` | original | GPL-2.0-or-later | 3 | Invalid Objects: database cylinder with the bolt of `compile.svg` (to recompile them). |
| `tolongops.svg` | `16/tolongops.svg` | original | GPL-2.0-or-later | 6 | Long operations: three progress bars at different stages. Not used by the code today. |
| `tooutput.svg` | `16/tooutput.svg` | original | GPL-2.0-or-later | 2 | Enable output (DBMS_OUTPUT): a console window with a prompt. |
| `torollback.svg` | `16/torollback.svg` | original | GPL-2.0-or-later | 3 | Rollback Segments: three orange arrows chasing round a circle. |
| `toscript.svg` | `16/toscript.svg` | original | GPL-2.0-or-later | 3 | DB Extraction/Compare/Search: a script page and a database cylinder. |
| `tosecurity.svg` | `16/tosecurity.svg` | original | GPL-2.0-or-later | 3 | Security Manager: a blue shield with a keyhole. |
| `tosession.svg` | `16/tosession.svg` | original | GPL-2.0-or-later | 1 | Sessions: a person next to a database cylinder. |
| `tosgatrace.svg` | `16/tosgatrace.svg` | original | GPL-2.0-or-later | 3 | SGA Trace: a memory module under the magnifier of `search.svg`. |
| `tosqledit.svg` | `16/tosqledit.svg` | original | GPL-2.0-or-later | 3 | SQL Dictionary Editor: database cylinder with a pencil. |
| `tostorage.svg` | `16/tostorage.svg` | original | GPL-2.0-or-later | 3 | Storage Manager: a stack of three teal drums. The tablespace icons of batch 5 build on it. |
| `totemplate.svg` | `16/totemplate.svg` | original | GPL-2.0-or-later | 3 | Project Manager: a briefcase. |
| `totemporary.svg` | `16/totemporary.svg` | original | GPL-2.0-or-later | 3 | Temporary Objects: an hourglass. |
| `totuning.svg` | `16/totuning.svg` | original | GPL-2.0-or-later | 3 | Server Tuning: a gauge with green, amber and red zones. |
| `toworksheet.svg` | `16/toworksheet.svg` | original | GPL-2.0-or-later | 3 | SQL Editor, also Simple Query and new worksheet: a page of syntax-colored code. |
| `trash.svg` | `16/trash.svg` | original | GPL-2.0-or-later | 4 | Drop, remove, delete: a steel bin. |
| `tree.svg` | `16/tree.svg` | original | GPL-2.0-or-later | 4 | Display execution plans (worksheet statistics): orange nodes of a tree. |
| `type.svg` | `16/type.svg` | original | GPL-2.0-or-later | 7 | Type (code outline): a purple tile with the letter T. |
| `typeinvalid.svg` | `16/typeinvalid.svg` | original | GPL-2.0-or-later | 7 | Invalid type: `type.svg` with the red warning triangle. |
| `undo.svg` | `16/undo.svg` | original | GPL-2.0-or-later | 1 | Arrow pointing left, bending back round the right. |
| `unittest.svg` | `16/unittest.svg` | original | GPL-2.0-or-later | 3 | PL/SQL Unit Tester: a checklist, two tests passed and one failed. |
| `up.svg` | `16/up.svg` | original | GPL-2.0-or-later | 2 | Previous log entry, earlier messages: `down.svg` turned up. |
| `view.svg` | `16/view.svg` | original | GPL-2.0-or-later | 5 | View: a table with the eye badge. |
| `wordwrap.svg` | `16/wordwrap.svg` | original | GPL-2.0-or-later | 4 | Word wrap: a line of text and an orange arrow wrapping to the next. |
| `writetablespace.svg` | `16/writetablespace.svg` | original | GPL-2.0-or-later | 5 | Allow read write access to a tablespace: the drums with the pencil badge. |
| `xmlwrap.svg` | `16/xmlwrap.svg` | original | GPL-2.0-or-later | 7 | XML: a page with a markup tag. Not used by the code today. |
| `LICENSE.fluent` | | Fluent repository `LICENSE` | MIT | 1 | License text for the Fluent icons above. |

## Batches

The set was drawn in seven batches, after those of the classic redraw.

| Batch | Contents | Icons |
|---|---|---|
| 1 | Database actions and generic actions (done) | 20 |
| 2 | The rest of the main and worksheet toolbars (done) | 15 |
| 3 | The Tools toolbar (done) | 18 |
| 4 | Generic actions and result views (done) | 28 |
| 5 | Database objects, storage and security (done) | 31 |
| 6 | Debugger and remaining tools (done) | 19 |
| 7 | Code outline, search bar, XML, docks, alias and column (done) | 20 |
