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
| **Delimiter**, **Encoding** | For text files. Both are detected; set them when the detection is wrong. The line under the fields says what was found. |

Only .xlsx workbooks are read, not the older .xls. A date in a workbook is
read as a date whatever the cell's format; a formula gives the value
Excel last stored for it.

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
| **Format** | For dates and times, how the file writes them (`YYYY-MM-DD`, `DD/MM/YYYY HH24:MI`, `DD-MON-YY` and so on; you can type your own). For numbers, the decimal sign and the sign between thousands. TOra proposes the format that reads the file's first rows. |
| **Options** | Trim spaces, upper or lower case, cut a text that is too long, whether an empty text is NULL, whether the word NULL is NULL. |
| **Check** | What the check found for this column. |

With a heading row the columns are mapped **by heading**: a file column
goes to the table column of the same name, wherever it stands in the file,
and a file column the table does not have is left out. Without headings
they are mapped **by position**. The three buttons beside the table name
map again either way, or clear the mapping.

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
| **Before** | For Insert: **delete all rows** or **truncate the table** first. DELETE is taken back with the rest when the load fails. TRUNCATE commits at once and cannot be taken back; TOra asks before either. |
| **Output** | **the table**, or **a file of SQL statements**: the statements are written to a file and nothing is sent to the database. |

**Load** is available when the check has run on the settings as they are
and found no failing row, or when **good rows only** is chosen. **Cancel**
stops a check or a load.

With **don't commit** the rows are in a session that belongs to this
window: other windows do not see them until you press **Commit**. Closing
the window rolls them back, after asking.

With MySQL and MariaDB, Merge goes by the table's own primary and unique
keys, whatever is ticked under **Key**.

Values are sent as bind variables, never pasted into the statement, so
quotes, ampersands and line ends in the data arrive as they are.
