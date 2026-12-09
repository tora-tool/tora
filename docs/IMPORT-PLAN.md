# Importing table data from CSV and Excel: plan

Status: plan only, no code. Waiting for Mark's approval, and his decision
whether it goes into the beta or 4.1. The Excel export work at the end is
small and can ship in the beta on its own either way.

## Goal

A user loads a CSV or Excel file into a table without SQL*Loader, a script
or a round trip through another tool. TOra checks every value against the
table before it writes anything, so the user sees problems before any
change is made. It works with Oracle, MySQL, MariaDB and PostgreSQL, with
each database's own type rules.

File formats: CSV and Excel `.xlsx` only. No `.xls`, `.ods`, Access or
JSON.

## What Toad does

From memory, to be checked on Mark's Toad before the window is built.
Database > Import > Import Table Data is a wizard: choose the table, choose
the file and its options (delimiter, header row, first row to read), map
the file's columns to the table's columns (automatically by name or by
position, then by hand), preview, choose how to load (commit interval,
append or empty the table first), run, read the error log. It can also
save the settings as a template.

TOra does the same work on one screen instead of a sequence of wizard pages.
This is a deliberate difference from Toad. With the mapping, the checks and
the rows side by side, a change to one updates the others at once, with no
paging back and forth.

## The window

Database > Import > Import Table Data, and "Import Data..." on a table in
the Schema Browser (that one fills in the table). One window per import,
like the other tool windows.

```
+-------------------------------------------------------------------------+
| File [/path/accounts.xlsx       ] [Browse]  Sheet [Accounts   v]         |
| Header row [1]  First data row [2]  (CSV: Delimiter [, v] Quote ["]      |
|                                      Encoding [UTF-8 v] Decimal [. v])   |
| Table [HR.EMPLOYEES          v]  [Load into a new table...]              |
+-------------------------------------------------------------------------+
| Map: [By heading] [By position] [Clear]   Saved mapping: [v] [Save]      |
| Column         Type          Req  Source                 Format   Check  |
| EMPLOYEE_ID    NUMBER(6)     yes  sequence EMPLOYEES_SEQ -        ok     |
| FIRST_NAME     VARCHAR2(20)       file B "First"         -        3 long |
| HIRE_DATE      DATE          yes  file D "Hired"   [DD/MM/YYYY]  ok      |
| SALARY         NUMBER(8,2)        file E "Salary"   [1,234.56]   1 bad   |
| DEPARTMENT_ID  NUMBER(4)          constant 50            -        ok     |
| COMMISSION_PCT NUMBER(2,2)        nothing (default)      -        -      |
+-------------------------------------------------------------------------+
| Rows [x] only failing   (grid over the file: status, reason, values)     |
| ...                                                                      |
+-------------------------------------------------------------------------+
| Failures (row, column, value, reason)  first 500 listed, 2,341 more      |
+-------------------------------------------------------------------------+
| Load [all or nothing v]  Commit [once at the end v]  Table [append v]    |
| 1,204 rows read, 1,200 good, 4 failing        [Check] [Load] [Cancel]    |
+-------------------------------------------------------------------------+
```

### Mapping

One row per table column: name, type, whether it is required (NOT NULL
without a default), its source, a format or transform where the type needs
one, and the check result. Each table column takes one of four sources:

- **a file column**, chosen from a list;
- **a constant**, typed in and checked like a file value;
- **a sequence** (Oracle and PostgreSQL sequences, chosen from a list;
  `NEXTVAL` per row, in the statement, not fetched by TOra);
- **nothing**: the column gets its default, or null.

SQL expressions as a source wait for 4.1.

"By heading" maps file columns to table columns by their headings, ignoring
case, spaces and underscores; "By position" maps in order. Columns the
database fills itself (identity GENERATED ALWAYS, virtual columns) are
greyed out and take no source. File columns are chosen, not dragged:
there is no reordering by drag.

Per-column transforms: trim (off by default: spaces are data), case
(upper, lower), the date or number format, and "empty text is null" (on by
default: a blank cell is NULL everywhere, as the database sees it).

### Rows

The grid is a window over the file as it streams: it holds only the rows
in sight, read again from the file when scrolled, so a 1-million-row file
costs no more memory than a small one. Each row shows its status and the
reasons it fails, then the values converted as they will be sent, with the
failing cells marked. "Only failing" filters to the bad rows. There is no
editing in the grid: a value is fixed in the file, or the row goes to the
reject file.

### Failures

A list under the grid: row of the file, column, value as read, reason
("41 characters, the column holds 40"; "not a date in DD/MM/YYYY"; "required,
and the cell is empty"). The first 500 failures are listed; the rest are
counted per column and reason, so nothing is hidden and memory stays flat.
A click on a failure scrolls the grid to its row. The list can be copied
or saved as CSV.

### Load

Enabled once a full check has run with the current settings. If anything
would fail, the button says how many rows and what the Load choice will do
with them.

## Reading the files

Both readers are written fresh for TOra in C++, run on a worker thread and
stream: a file is never held whole in memory, and the UI thread never
waits for them. They give values and their types, never display text.

**.xlsx**, with `QXmlStreamReader` and zlib (no new dependency):
- The zip directory is read by TOra's own code and parts are inflated with
  zlib (raw deflate), streaming straight into the XML reader. Zip64 is
  supported. Qt's own zip reader is private API, so it is not used.
- Sheets are found through `xl/workbook.xml` and its relationships
  (`xl/_rels/workbook.xml.rels`), never by guessing part names.
- Shared strings (`xl/sharedStrings.xml`) are read exactly as stored: no
  trimming, and phonetic runs (`<rPh>`) are left out. Rich text runs are
  joined. Inline strings (`t="inlineStr"`) are read too.
- Cell references (`r` attributes) are optional: a cell or row without one
  follows the one before it, as Excel itself allows.
- Dates: a number whose style has a built-in date format (ids 14-22, 27-36,
  45-47, 50-58) or a custom format with date or time codes. The 1904 date
  system (`date1904` in `workbookPr`) and Excel's 1900 leap-year mistake are
  handled. Times are kept: a date with a fraction of a day keeps its time,
  and a time alone is a time.
- Numbers keep their full stored value. Integers are never rounded;
  nothing is rounded to fit the display format.
- A formula gives the value Excel stored at its last save; TOra never
  calculates. An error value such as `#N/A` is a failure of that cell. A
  true/false cell is a boolean.
- External entities are off (`QXmlStreamReader` never resolves them; a
  DOCTYPE in a part makes it refused).
- Zip-bomb limits: a cap on the inflated size of each part and on its ratio
  to the compressed size. The shared strings have to be held in memory
  (that is how the format works), so they get a cap of their own with a
  clear message when it is reached.

**CSV.** RFC 4180 with the usual variations: fields in quotes may span
lines, a quote inside quotes is doubled. Detected, and changeable on the
screen: encoding (a byte order mark first; otherwise UTF-8 if the bytes are
valid UTF-8, else Windows-1252), delimiter (comma, semicolon, tab or pipe,
whichever splits the first lines into equal counts), decimal separator. A
row with too many or too few fields is a failure of that row, never padded
silently.

## Checks

Each value is converted by TOra and checked against the column, using the
dictionary's own figures:
- Oracle: `ALL_TAB_COLUMNS`, including `CHAR_USED` (length in characters
  or in bytes), `DATA_PRECISION`, `DATA_SCALE`, `NULLABLE`, `DATA_DEFAULT`,
  `IDENTITY_COLUMN`, `VIRTUAL_COLUMN`; sequences from `ALL_SEQUENCES`.
- MySQL and MariaDB: `information_schema.columns`, including enum and set
  values.
- PostgreSQL: `pg_attribute`, `pg_type`, sequences from `pg_class`.

What is checked:
- Required columns: a blank is NULL, so a required column with a blank
  cell fails.
- Length in characters or bytes, as the column counts it. Truncation is a
  failure, never done silently.
- Numbers: whether the text parses with the chosen separators, then
  precision and scale. Digits beyond the scale are a failure too, since the
  database would round them silently.
- Dates and timestamps: the format per column. TOra suggests the format
  that parses most of the rows; DD/MM against MM/DD when every day is 12 or
  less is flagged, never guessed silently. Excel dates need no format.
- Enum values (MySQL), booleans (PostgreSQL).
- Duplicate primary or unique keys within the file. Clashes with rows
  already in the table are found by the load, not before it.

Values are sent bound, never pasted into SQL text. Dates go in one fixed
form with an explicit conversion (for Oracle,
`TO_TIMESTAMP(:v, 'YYYY-MM-DD HH24:MI:SS.FF')`), so the session's NLS
settings cannot change what lands in the table.

## Loading

- **Its own session** from the connection's pool, not the worksheet's, as
  the Data tab does. The load runs on a worker thread with a progress line
  (rows, rows per second, failures so far) and Cancel. Cancel stops the
  statement being run (OCIBreak or the provider's cancel), then rolls back
  what is not committed.
- **Load:** all or nothing (default: one failing row and nothing is
  loaded), or good rows only (failing rows are left out and written to a
  reject file: the source's columns plus an error column, CSV, beside the
  source, so the user can fix them and load that file).
- **Commit:** once at the end (default; a failure or Cancel rolls back
  everything, so the table is loaded or unchanged), or every N rows (a
  failure or Cancel then leaves the rows committed so far, and the message
  says how many and up to which row of the file).
- **Table:** append (default), or empty it first. The confirmation names
  the table, its row count and the statement: DELETE or TRUNCATE. With
  commit once at the end, TOra uses DELETE so emptying rolls back with the
  rest. With commit every N rows, TRUNCATE may be chosen; its confirmation
  says it commits at once, cannot be rolled back and needs the privilege.
- **Bulk load:** Oracle array binding (OCI's iteration count with arrays of
  values per bind; trotl has to learn it), PostgreSQL `COPY ... FROM STDIN`
  (through libpq; constants and sequences go in as column defaults of the
  COPY, or the load falls back to multi-row INSERT), MySQL and MariaDB
  multi-row INSERT sized under `max_allowed_packet`. Triggers and
  constraints stay enabled: TOra never disables them silently.
- With "good rows only" and a row the database rejects during a bulk batch
  (a clash with an existing key), the batch is retried row by row to find
  it, and that row goes to the reject file.

## Saved mappings

Kept in the settings per connection and table, under a name, with a
file-name pattern (`accounts_*.xlsx`). A file that matches a pattern gets
its mapping on opening, and the screen says which one. Toad has templates
too (to be checked).

## Load into a new table

"Load into a new table..." infers a type per column from all the rows
(number with the largest precision and scale seen, date, timestamp, text
with the longest length plus a margin the user can change) and names the
columns from the headings, quoted only where the database needs it. The
user edits names and types in a grid and sees the CREATE TABLE statement
before it runs. Then the mapping fills itself and the import continues as
above. DDL commits at once in Oracle and MySQL: the confirmation says so.

## Assistant integration (TBD)

Mark will send this section.

## Not in this plan

`.xls`, `.ods`, Access and JSON files; SQL expressions as a source (4.1);
editing values in the grid; SQL*Loader and Data Pump front ends (separate
PARITY.md items); data compare and sync; several tables at once; updating
existing rows by key ("merge"), which is the likely next request and fits
as a third Table choice.

## Excel export (beta, independent of the import)

Already done on Linux (`core/toxlsxwriter`, libxlsxwriter): constant-memory
mode, the grid's column labels as the headings, numbers as numbers and
those with more than 15 digits or a leading zero as text, the row and
column limits checked, cells cut at 32,767 characters, and since 6599b838
the grid's hidden columns left out. Left:
1. Windows: libxlsxwriter from vcpkg in `utils/windows/build.ps1` and CI.
2. macOS: Homebrew's `libxlsxwriter` in the iMac build and the macOS CI
   job, its license added by `utils/mac/licenses.sh`.
3. Control characters: stripped before writing (Excel refuses a file with a
   raw one); the export says how many cells were changed.
4. A cell over 32,767 characters: a failure with its row and column,
   not cut silently (as truncation in the import).
5. LICENSING-NOTES.md: libxlsxwriter (BSD 2-clause) and the minizip and
   tmpfileplus code it carries.
6. A smoke step on all three platforms: export, then read the file back.

About two or three days, mostly packaging on the Surface and the iMac.

## Tests

- Reader fixtures (ctest) for every reader case above: inline strings,
  sheets through the relationships, shared strings with spaces and `<rPh>`,
  cells without `r`, both date systems, each date format id, times,
  formulas, error values, Zip64, a damaged file and a zip bomb refused
  cleanly; files made by libxlsxwriter, by Excel (one file Mark saves on
  Windows) and by LibreOffice. CSV: multi-line quoted fields, each encoding,
  each delimiter.
- Check tests per dialect with the dictionary rows given as data, no
  database needed.
- A 1-million-row file: memory stays flat while reading, checking and
  loading; time measured per database for reading, checking and each bulk
  path, and written down here.
- A round trip: a table exported to `.xlsx` and to CSV, imported into a
  copy, compared row by row.
- Smoke steps on Oracle, MySQL, MariaDB and PostgreSQL: a table made by the
  test; CSV and `.xlsx` loads with each source kind (file, constant,
  sequence, nothing); all or nothing with a failure (table unchanged); good
  rows only and its reject file; commit every N with a failure; Cancel
  during a load; empty first with DELETE and with TRUNCATE; a new table
  from a file; everything dropped after.

## Order of work

| Step | What | Estimate |
|---|---|---|
| 1 | Excel export on Windows and macOS (section above) | 2-3 days |
| 2 | `.xlsx` and CSV readers, with their fixtures | 1 week |
| 3 | Dictionary reading and checks per dialect, with tests | 1 week |
| 4 | The window: mapping and sources, transforms, rows grid, failures view | 1 week |
| 5 | Loading: session, thread, choices, Cancel, reject file, smoke steps | 1 week |
| 6 | Bulk paths: Oracle array binds in trotl, COPY, multi-row INSERT; 1M-row timing | 1 week |
| 7 | Saved mappings; load into a new table | 3-4 days |
| 8 | Windows and macOS runs, help request, PARITY.md | 2-3 days |

About six to seven weeks for the import. Steps 5 and 6 are concurrency and
loading: Fable steps under the model rule.

## Open

1. Beta or 4.1? Step 1 (export) can go into the beta either way.
2. The assistant section (Mark sends it).
