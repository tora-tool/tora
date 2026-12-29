# Import Table Data

**Database > Import > Import Table Data** loads the rows of a CSV file, an
Excel workbook (.xlsx) or the clipboard into a table. It works with
Oracle, MySQL, MariaDB and PostgreSQL.

The **Import Data** button on the Schema Browser's Tables page opens the
same window with the table chosen there filled in.

Everything is on one screen: the file, the table, which file column feeds
which table column, the rows as they will be loaded, and what is wrong
with them. Nothing is sent to the database until you press **Load**.

## The file {#file}
<!-- index: import; CSV import; Excel import; clipboard, import from -->

Type the file's name, press **Browse...**, or press **From Clipboard**
to load rows copied from a spreadsheet.

| Field | Meaning |
|---|---|
| **Sheet** | The sheet of a workbook to load. |
| **Heading row** | The row that holds the column headings, or **none**. TOra proposes it: a first row that holds names of the table's columns is taken for headings. |
| **First data row**, **Last row** | The rows to load. The last row is the end of the file unless you set it. |
| **Delimiter**, **Encoding** | For text files. Both are detected; set them when the detection is wrong. The line under the fields says what was found, and names another delimiter when it would fit the file as well. |

Only .xlsx workbooks are read, not the older .xls. A date in a workbook is
read as a date whatever the cell's format. TOra does not work formulas
out: a formula gives the result that is stored in the workbook beside it,
and that result is taken as it stands only when the workbook confirms it:
a program known to calculate its formulas wrote it (Microsoft Excel or
LibreOffice, by the name the workbook carries), and the workbook says
neither that its formulas are still to be calculated when it is opened
nor that its last calculation was not completed. A workbook written by
another program or by a library may hold a formula without its result,
or with a 0 in place of it, and TOra cannot tell such a 0 from a result.

Where the workbook does not confirm its results, every cell with a
formula fails the check and says why, and so does every cell in the
range of an array formula, where only the first cell holds the formula.
**Formula Results...** then appears beside **Check**. It shows the first
of these results for each column, as they would be loaded. If they are
the values you expect, **Take the Values** has the file checked again
with all of them taken as they stand; that holds for this file and sheet
only, and not for the file once it is saved again. If they are not, open the workbook in Excel or LibreOffice and
save it, and the results are in it. A formula with no result at all in
the workbook stays a failure. Cells without a formula are read from such
a workbook as from any other.

A time written with a zone, such as `2026-07-01T10:00:00Z` or one that
ends in `+02:00`, fails the check, in a text file and in a workbook. The
import carries no zone into the table, and loading the time as if it had
none would store another moment than the file means.

## The table and the mapping {#mapping}
<!-- index: mapping, import -->

Type the table as `SCHEMA.TABLE`, or the name alone for a table of the
connection's own schema. The mapping then lists the table's columns, one
line each:

| Column | Meaning |
|---|---|
| **Column**, **Type** | The table's column as the database defines it. |
| **Required** | **yes** for a NOT NULL column without a default: something has to feed it. |
| **Key** | The columns rows are found by for Update, Merge and Delete. The primary key is ticked to begin with. |
| **Source** | Where the value comes from: nothing, a column of the file (by letter and heading), a constant, or with Oracle and PostgreSQL a sequence. |
| **Constant** | The value, when the source is a constant. |
| **Format** | For dates and times, how the file writes them (`YYYY-MM-DD`, `DD/MM/YYYY HH24:MI`, `DD-MON-YY` and so on; you can type your own). For numbers, the decimal sign and the sign between thousands. TOra proposes the format that reads the file's first rows, and the check then goes by every row: where a later row settles another format than the first rows did, the format shown changes to it. A sign between thousands is taken out only where it has three digits behind it: with `1.234,56` as the format, `10.50` fails the check and is not read as 1050. Nor does one stand behind a lone 0: `0,125` is a decimal, and a column of such values is read with the comma as the decimal sign. Where the file does not settle the format, TOra does not guess. That is so when two formats read every value and not as the same (`03/04/2026` with no day over 12, or `1,234` with nothing in the whole file that says whether it is a thousand), and when values are written in different ways, so that no one format reads them all (`0,125` among amounts like `1,234.50`, `13/04/2026` among dates like `2026-01-31`). A value that no format reads (`n/a`, `00/00/0000`) says nothing of the format: its row fails the check. The status line names the column and one such value with its row, and nothing is loaded, with **good rows only** either, until you choose the format in this list. Choosing the one that is shown confirms it; the values that do not fit it then fail the check. A format you chose stays as you chose it. |
| **Options** | Trim spaces, upper or lower case, cut a text that is too long, whether an empty text is NULL, whether the word NULL is NULL. |
| **Check** | What the check found for this column. |

With a heading row the columns are mapped **by heading**: a file column
goes to the table column of the same name, wherever it stands in the file,
and a file column the table does not have is left out. A heading that is
the column's name is taken before one that only looks like it (spaces,
dots or underscores apart). Where two headings could be one column, or one
heading two columns, none is taken: the column stays without a source and
**Check** says which headings to choose from. Without headings
they are mapped **by position**. The three buttons beside the table name
map again either way, or clear the mapping.

You can mend the file while the window is open: save it and press
**Check**. When its columns or sheets have changed places since, TOra finds
them again by their names; constants, keys, options and the sources you
chose yourself stay. Where a heading is not found again, the status line
names the table's column, and nothing is loaded until you choose its
source. So it is when a file without headings has more or fewer columns
than before, and when the sheet you had chosen is gone.

The table is read again at every check and once more before a load. When
its columns were changed since the window read them (a type, a length, a
column added or dropped), the list shows them as they are now and the
mapping stays with the columns by their names. A load for columns that are
no longer the ones that were checked is refused before a row is sent. When
a column that had a source or a tick as a key is no longer in the table
(dropped, or renamed), the window says which, and nothing is loaded until
you have chosen a source or ticked a key. A key you ticked is not kept
without one of its columns: no column is ticked then, since the rest of the
key would find other rows.

A column mapped to nothing gets its default, or NULL. Columns the database
fills itself (identity and generated columns) take no value.

## The check {#check}
<!-- index: check, import -->

Every change to the file or the mapping starts a check a moment later;
**Check** starts one at once. The check reads the whole file and tests
every value against its column: the type, the length (in characters or
bytes, as the column counts), the precision and scale of numbers, dates
that do not exist, required columns left empty, and key values that
appear twice in the file.

The rows grid shows the first rows as they will be loaded, with the values
that fail colored; **Only failing rows** shows the failing ones instead.
Under it every failure is listed with its row, column, value and reason,
and the line above the list counts them by column and kind. A click on a
failure goes to its row.

The check tests the file against the table's definition. It does not look
at the rows already in the table, so a key that is already there, a
foreign key without its parent or a check constraint is found by the
database during the load.

## Loading {#load}
<!-- index: load, import; reject file; MERGE; update from a file -->

| Choice | Meaning |
|---|---|
| **Mode** | **Insert** adds the rows. **Update** changes the rows whose key matches. **Merge** updates where the key is there and inserts where it is not. **Delete** removes the rows whose key matches. |
| **Load** | **all or nothing**: while a row fails the check nothing is loaded, and a row the database refuses ends the load. **good rows only**: failing rows are left out and written, with the reason, to a reject file beside the source (`name.csv.rejects.csv`), which you can correct and load again. |
| **Commit** | **once at the end**: a failure or Cancel leaves the table as it was. **every N rows**: a failure leaves the rows committed so far, and the message says up to which row of the file. **don't commit**: the rows wait for **Commit** or **Rollback** in this window. |
| **Before** | For Insert: **delete all rows** or **truncate the table** first. DELETE is taken back with the rest when the load fails. TRUNCATE commits at once and cannot be taken back, except on PostgreSQL, where it is part of the transaction and is taken back like DELETE; TOra asks before either. |
| **Output** | **the table**, or **a file of SQL statements**: the statements are written to a file and nothing is sent to the database. |

**Load** is available when the check has run on the settings as they are
and found no failing row, or when **good rows only** is chosen. **Cancel**
stops a check or a load.

What the choices above say of taking a load back - a failure that leaves
the table as it was, a DELETE taken back with the rest, **Rollback** - holds
for a table that keeps transactions. A MySQL or MariaDB table whose storage
engine keeps none (MyISAM, MEMORY, Aria) takes nothing back: every row is in the table for
good as it is stored, a load that fails or is canceled leaves the rows
before that point in it, and rows deleted before the load stay deleted. The
question before the rows are deleted says so, and so does the window when
the load ends.

Where TOra cannot read the storage engine, as for a view, it does not take
transactions for granted: the rows are sent one by one, so that none can go
in twice, and committed or rolled back as you chose. Whether a rollback
then took anything back cannot be confirmed, and the questions before the
rows are deleted, before **Rollback** and when the window is closed, the
choices' tips and the window's last line say that instead of promising it.

With **don't commit** the rows are in a session that belongs to this
window: other windows do not see them until you press **Commit**. Closing
the window rolls them back, after asking. **Commit** and **Rollback** ask
first, naming the table and how many rows wait.

The line at the bottom is colored by what it says: green when a check or a
load went through, amber while rows wait for Commit or Rollback or will be
left out, red for a failure.

Inserts are sent many rows to a statement, which is what makes a large
file quick over a network. When the database refuses such a statement its
rows are sent again one by one: the failing row is named by its row of the
file, and with **good rows only** the others go in. Update, Merge and
Delete are sent row by row.

On MySQL and MariaDB the load asks its session for two things before the
first row, whatever mode the connection was opened with. A value the column
cannot hold as it stands in the file (a text too long, a number too large, a
letter the column's character set does not have, a time outside the type's
range) is refused by the server and is a failing row; it is never stored as
something else. And a 0 for an AUTO_INCREMENT column is stored as the number
0; a row that gives no value for the column still gets the next number. The
session is the load's own and is closed afterward. A file of SQL statements
begins with the same setting and ends by putting back the mode of whoever
runs it.

What the server stores with a warning instead of refusing it is said with
the load's result, for example `3 rows read, 3 inserted and committed in
0.1 s. The server stored them with 2 warnings: Data truncated for column
'THIRD' at row 1; Data truncated for column 'THIRD' at row 3.` The line
gives the number of warnings and the first three that differ, and the result
is shown as one to look at, not as a clean load. In the load's session little
is left that the server only warns about: a computed column it rounds, or
what a trigger of the table signals. Warnings of rows that did not stay in
the table are not counted.

On MySQL and MariaDB a deadlock costs the session the server picks its
whole transaction, and with it every row sent since the last commit. A
load that this happens to stops there, with **good rows only** as well, and
says so: the rows committed before it stay, the others are not in the
table. Load the file again, or the rest of it. TOra asks the server after
every error whether the load's transaction is still there, whatever the
file is loaded into, a table or a view. Where the server does not say, the
load stops at the first row it refuses, since it cannot be confirmed that
the rows before it are still held.

A number of more than 15 digits in a spreadsheet cell fails the check:
the sheet keeps 15 digits, and what follows them in the file is zeros, not
the number that was typed. Format such columns as text in the spreadsheet
before the values are entered. A CHECK constraint that lists the values of
a column (`ACTIVE in ('Y', 'N')`) is checked before the load; other CHECK
constraints are the database's, and a row it refuses is reported with the
database's message.

Merge finds its row by the columns ticked under **Key**, on every
database. A row of the file that would collide with another row of the
table, through a primary or unique key that is not ticked, is refused with
the database's message. PostgreSQL needs a primary key or unique index on
exactly the ticked columns.

A key that several rows of the table have changes or deletes each of them
for one row of the file. The window then counts the rows of the table, not
the rows of the file, and says that the key ticked is in more than one row;
so do the questions of **Commit** and **Rollback**. On MySQL and MariaDB
a text key is compared as the column's collation compares it, which as a
rule finds `José`, `Jose` and `JOSE` alike.

Values are sent as bind variables, never pasted into the statement, so
quotes, ampersands and line ends in the data arrive as they are. A key is
compared as its column compares: on Oracle a CHAR or NCHAR key finds its
row whatever blanks the column pads it with, and on MySQL and MariaDB a
BIT column takes and is found by the number in the file. A year of a YEAR
column is read as those servers read it in a text and shown with four
digits: `98` is 1998, `0` and `00` are 2000, and only `0000` is the year
0000. (TOra's own export of a table writes the year 0000 as `0`.)

## The cleaned copy {#copy}
<!-- index: cleaned copy; import, copy of the rows loaded -->

Once rows of a file are in the table for good, the bottom row has
**Save Cleaned Copy...**: it writes the rows that were loaded, and no
others, to a file of your own to keep.

- It holds exactly the rows that went in. Rows that failed the check or
  that the database refused are not in it (they are in the reject file);
  where a load stopped, the rows after the last commit are not in it.
- The values are the ones that were loaded: in an assisted import, the
  values after the repairs you approved.
- The file is of the kind of the original: a workbook's copy is a
  workbook, with the sheet's name, texts as texts (an account number keeps
  its leading zeros) and numbers as numbers; a text file's copy has its
  delimiter, line ends and encoding. Only where a value does not fit the
  original's encoding (a file in Windows-1252, and a repaired value with a
  character that set lacks) is the copy written as UTF-8 with a byte-order
  mark, which a spreadsheet program reads right; the save dialog says so
  in its file type.
- TOra proposes the name of the original with `_cleaned`, beside it. You
  choose the name and the folder. A file that is there is replaced only
  after you say so, and a file the rows were read from is never written
  over.
- Nothing is written unless you press the button. Rows that wait for
  **Commit** have no copy yet, rows rolled back have none, and neither has
  a load in the mode Delete or one that wrote a file of statements.

In an assisted import you can also ask the assistant for "the file that
was loaded": it writes the copy to a file of the project folder, or opens
the same dialog for you to choose the name in, and answers with a link to
the file. You are asked before a file that is there is replaced.

## Assisted import {#assisted}
<!-- index: assisted import; Pending Changes; work copy; recipe; assistant, files to load -->

With the [assistant](assistant.html) you can hand over files that are not
ready to load: dates in several formats, numbers written as text, total
lines between the rows, names that do not match. Tell it what you want
("fix this file and load it into ORDERS"); it looks at the files with
TOra's tools and proposes changes.

Two rules hold whatever the assistant does, because TOra enforces them
itself:

- **Your files are never changed.** TOra reads them once into a work copy
  of its own and works on that. If a file is changed by anyone while the
  import is open, TOra stops and says so: close the import and begin again
  with the file as it is.
- **Nothing changes without your approval, given here.** What the
  assistant proposes is listed on the tab **Pending Changes**, beside
  **Failures**, with what TOra measured: how many rows, which rows,
  examples before and after. Telling the assistant "yes" approves nothing;
  only your tick on this tab does.

| On Pending Changes | Meaning |
|---|---|
| **Kind** | **Mechanical**: follows from a rule (spaces at the ends, one date format among others it cannot be mistaken for). **Judgment**: someone has to decide (which rows are totals, whether two names are the same customer). |
| **Tick Mechanical** | Ticks the mechanical changes that wait. Judgment changes, and each pair of a list of pairs, are ticked one by one. |
| **Approve Ticked** | Approves what is ticked and makes the work copy again with it. Nothing is ticked until you tick it. |
| **Take Back** | Takes the approval of the highlighted change back: the work copy is made again without that change. A later change that then measures differently waits again, with what it measures now. |
| **Decline** | Declines the highlighted change that waits. It stays on the list as declined, with what it would have done and what the assistant said of it; the assistant is told and can propose it again. |

**Approve Ticked** acts on every ticked row; **Take Back** and **Decline** act on the one highlighted row. Ticking a row highlights it.

The pane on the right shows the selected change in full: what the
assistant said about it, marked as its words, and what TOra measured.
A change that an earlier change has altered waits again, with the reason.

When the work copy is as you want it, the assistant can put it into this
window as what is loaded: the **File** field then reads **(work copy)**,
and the check and the load work as for a file, with the row numbers of
your sheet. **Commit** and **Rollback** are yours to press. **Load** is
yours too, or the assistant's when you ask it: it then loads without
committing, and can show you the rows as this window's session sees
them. On a Test connection TOra asks you first, and on Development when the
load would change rows of a table without transactions; on Production it is
refused. With **don't commit** you can look at the rows in the table first;
the window says how long they have been uncommitted, since other sessions
that need those rows wait meanwhile.

The steps you approved can be saved as a recipe
(`name.tora-recipe.json`) beside the files.

> Note: a recipe holds real values of your files (examples, pairs of names). Whoever is given the recipe is given those. Approvals in a recipe count only in the TOra that recorded them: on another computer every step waits again.

The work copy is a private file in TOra's own data folder, never beside
your files, and is removed when the window closes.
