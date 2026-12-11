# Importing table data from CSV and Excel: plan

Status: going ahead (Mark, 2026-12-10). Step 1 (Excel export on Windows
and macOS) and step 2 (the readers) are done; the table under "Order of
work" says what is. No release is named for it: it lands when it is done.

## Goal

A user loads a CSV or Excel file into a table without SQL*Loader, a script
or a round trip through another tool. TOra checks every value against the
table before it writes anything, so the user sees problems before any
change is made. It works with Oracle, MySQL, MariaDB and PostgreSQL, with
each database's own type rules.

Sources: CSV, Excel `.xlsx`, and the clipboard (rows copied from a
spreadsheet arrive as tab-separated text and go through the CSV reader). No
`.xls`, `.ods`, dBase, Access or JSON.

## What Toad does

Seen in Mark's Toad for Oracle on 2026-12-09 (Database > Import > Import
Table Data, a tab beside the Editor). It is a wizard of seven pages, then
Execute:

1. **Select Destination.** Schema, object type, object name; "Show Data"
   shows the table's rows read-only.
   Beside it a toolbar: a split button with "Disable Constraints..." and
   "Enable Constraints..." (dialogs of their own, usable before and after
   an import, apart from the page 7 check boxes), and a second split
   button with "Disable Triggers..." and "Enable Triggers...", and a
   button with an axe icon, "Truncate Table": the table named, Storage Reuse or Drop
   (default Drop), "Remember my selection", OK and Cancel.
2. **Select Source.** Import from a dBase file, a text file, an Excel file
   (`.xls`, `.xlsx`), an Access database, or the Windows clipboard. File;
   table name (for Access); "Log Errors" with a rejected record output
   file.
3. **Specify Source Data Details.** First row and last row. Dates, times
   and numbers for the whole file: date order (MDY), four-digit years,
   leading zeros in dates, date and time delimiters, "apply format to
   timestamp fields", decimal symbol, thousand separator, currency symbol,
   trim spaces. The word NULL in a string field: the word itself or an
   empty field (default). Data too large for a string field: Trim or
   Prompt/Abort (default).
4. **Preview File and Define Fields.** Sheets to import (the visible sheet
   only, or all checked sheets); the file in a grid with the table column
   chosen in each column's heading; AutoMap; column widths to names or to
   data.
5. **Verify Mappings and Specify Primary Key.** Column in table, column in
   file (as a letter), and a Key Field check box per column (the primary
   key ticked).
6. **Preview Results.** The rows converted, failing cells shown as
   `<error>`, and a count ("49 errors detected!"), with no reason given.
7. **Specify Import Mode.**
   - Output: apply changes to the table, with "Use Array DML" and an array
     size (500); or create a file with SQL statements instead.
   - Before import: truncate the table, delete all rows, disable
     constraints, disable triggers.
   - Import mode: Insert; Update (rows matching the key); Merge (update if
     the key exists, otherwise add); Delete (rows matching the key). The
     last three need a key and exclude truncate/delete.
   - Commit mode, default "Don't commit".
   - After import (these force a commit): enable constraints, enable
     triggers.

Also learned from Quest's support articles: the mapping takes expressions;
auto-mapping by name once failed when the file lacked some table columns;
Excel files with several sheets have been mapped one column off.

During Execute, a value too long stops the load with a dialog "Data is too
Large for Field": the data, its size, the column and its size, and Abort,
Trim, "Trim and don't ask again". In Mark's run it asked for "BKADMIN" (7)
in REPRICING_SW (1): a CRE_BY value in a switch column. His previews show
why. The file has no ACCT_DATA_AREA column (a CLOB the export left out), the
mapping went by position (column letters), and from that column on every
table column took the file column to its right: EC_EXPIRY_SCHEDULE_CD got
BILL_LEAD_DAYS, REPRICING_SW got CRE_BY. Toad offered to cut the wrong data
to fit rather than saying the mapping was off. A value that does not convert
stops the load the same way: "Error parsing data in row # 2: "N" is not a
valid date value. Continue?" with Yes, No, Yes to All (again a switch value
slid into a date column).

What else Mark's run shows as a trap: First Row 1 is the heading row, so Toad
loaded the headings as data, cut them to the column sizes ("BILL", "CUR")
and counted them among its 49 errors. TOra keeps a heading row apart from
the first data row and detects it.

### TOra against Toad

TOra does the same work on one screen instead of seven pages. With the
mapping, the checks and the rows side by side, a change to one updates the
others at once, with no paging back and forth. Taken from Toad: every
choice of page 7, the key fields, Last Row, the clipboard as a source,
several sheets, the NULL word choice, currency and thousand symbols, the
SQL file instead of a load, "Don't commit". Different from Toad, on
purpose:

| Toad | TOra | Why |
|---|---|---|
| Seven wizard pages | One screen | Mark's design: see the effect of a change at once |
| One date order and number format for the whole file | A format per column, suggested from the data | Files mix formats; DD/MM against MM/DD is flagged, not guessed |
| Too large: Trim, or Prompt/Abort | A failure, or a per-column "cut to fit" transform the user turns on | Nothing is cut without the user naming the column |
| `<error>` and a count | Failures view with row, column, value and reason | The user sees why |
| Asks per value during the load, "Trim and don't ask again" | Every value checked before the load; the load never stops to ask | A question mid-load holds locks and the transaction open |
| Mapping by position slid silently after a missing column | Mapping by heading whenever the file has headings; a mapped heading that does not match its column's name is flagged ("heading CRE_BY feeds REPRICING_SW") | The shift in Mark's run |
| First Row includes the heading unless changed | Heading row and first data row apart, detected | The trap above |
| dBase, Access, `.xls` | Not offered | Old formats; CSV and `.xlsx` cover today's files |
| Expressions in the mapping | Later | Mark, 2026-12-09 |

## The window

Database > Import > Import Table Data, and "Import Data..." on a table in
the Schema Browser (that one fills in the table). One window per import,
like the other tool windows.

```
+-------------------------------------------------------------------------+
| File [/path/accounts.xlsx       ] [Browse]  Sheet [Accounts   v]         |
| Header row [1]  First data row [2]  Last row [ ]  (CSV: Delimiter [, v] |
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
| Mode [Insert v]  Load [all or nothing v]  Commit [once at the end v]    |
| Before [nothing v]  Output [the table v]                                 |
| 1,204 rows read, 1,200 good, 4 failing        [Check] [Load] [Cancel]    |
+-------------------------------------------------------------------------+
```

### Mapping

One row per table column: name, type, whether it is required (NOT NULL
without a default), a Key check box (the primary key ticked at first; used
by Update, Merge and Delete), its source, a format or transform where the type needs
one, and the check result. Each table column takes one of four sources:

- **a file column**, chosen from a list;
- **a constant**, typed in and checked like a file value;
- **a sequence** (Oracle and PostgreSQL sequences, chosen from a list;
  `NEXTVAL` per row, in the statement, not fetched by TOra);
- **nothing**: the column gets its default, or null.

SQL expressions as a source come later.

"By heading" maps file columns to table columns by their headings, ignoring
case, spaces and underscores; "By position" maps in order. Columns the
database fills itself (identity GENERATED ALWAYS, virtual columns) are
greyed out and take no source. A file column whose heading
matches another table column's name better than the one it feeds is
flagged before any check runs; mapped columns sliding one place (Toad's
trap above) show as a run of such flags. File columns are chosen, not dragged:
there is no reordering by drag.

Per-column transforms: trim (off by default: spaces are data), case
(upper, lower), the date or number format (currency symbol and thousand
separator included), "cut to fit" (off by default: text too long is a
failure), "empty text is null" (on by default: a blank cell is NULL, as the
database sees it), and "the word NULL is null" (off by default, as Toad).

Sheets: one, or several checked sheets with the same headings loaded one
after another into the table (Toad's "all checked sheets").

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

As built (`src/core/tozipreader`, `toxlsxreader`, interface
`toimportreader.h`):
- A part that inflates to more than its directory entry says is refused,
  so the caps are checked against a figure the file cannot lie about; a
  part packed over 300 times its size (past 8 MiB) is refused before a byte
  is inflated; each part's checksum is verified at its end.
- Shared strings: 256 million characters by default; the message says to
  save the sheet as CSV, which is read without being held.
- A format of time passed (`[h]:mm:ss`, built-in 46) gives the number, not
  a time of day: 30 hours is not a time.
- A date format on the number 60 in the 1900 calendar is a failure of that
  cell ("29 February 1900"), and so is day 0 with a date format.
- `_xHHHH_` escapes in texts are decoded (Excel writes a carriage return
  in a cell as `_x000D_`).
- `.xlsb` and password-protected or `.xls` files are named as what they
  are in the refusal.
- Rows the sheet leaves out are not made up: each row carries its number.

**CSV.** RFC 4180 with the usual variations: fields in quotes may span
lines, a quote inside quotes is doubled. Detected, and changeable on the
screen: encoding (a byte order mark first; otherwise UTF-8 if the bytes are
valid UTF-8, else Windows-1252), delimiter (comma, semicolon, tab or pipe,
whichever splits the first lines into equal counts), decimal separator. A
row with too many or too few fields is a failure of that row, never padded
silently.

As built (`src/core/tocsvreader`): UTF-16 with a byte order mark is read
too. The encoding is judged on the first megabyte; bytes that are not UTF-8
further on are said on the record where they show. A field of over 16
million characters stops the reading with its record named (a quote never
closed). An empty field and one written `""` are told apart. The decimal
separator is a matter of a column's values, so it is detected with the
formats in step 3, not by the reader.

Measured on this machine (one million rows of ten columns, release build):

| File | Size | Read | Memory |
|---|---|---|---|
| `.xlsx`, texts inline | 49 MB | 8.0 s | 13 MB, flat |
| `.xlsx`, 2 million shared strings | 50 MB | 0.8 s to open, 7.2 s | 272 MB, flat after opening |
| CSV | 111 MB | 0.6 s | 15 MB, flat |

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
- **Mode** (Toad's four): Insert (default); Update the rows whose key
  matches; Merge (update where the key exists, insert otherwise; a MERGE
  statement on Oracle, `INSERT ... ON DUPLICATE KEY UPDATE` on MySQL and
  MariaDB, `INSERT ... ON CONFLICT` on PostgreSQL); Delete the rows whose
  key matches. The last three need at least one key column, and leave the
  table's other rows alone. A key value found twice in the file is a
  failure. Update and Delete say at the end how many rows matched nothing.
- **Load:** all or nothing (default: one failing row and nothing is
  loaded), or good rows only (failing rows are left out and written to a
  reject file: the source's columns plus an error column, CSV, beside the
  source, so the user can fix them and load that file).
- **Commit:** once at the end (default; a failure or Cancel rolls back
  everything, so the table is loaded or unchanged); every N rows (a failure
  or Cancel then leaves the rows committed so far, and the message says how
  many and up to which row of the file); or don't commit (Toad's default):
  the window keeps its session open with Commit and Rollback buttons, the
  table can be queried from it, and closing the window asks, as the Data
  tab does.
- **Before:** nothing (default), or empty the table first (Insert only). The confirmation names
  the table, its row count and the statement: DELETE or TRUNCATE. With
  commit once at the end, TOra uses DELETE so emptying rolls back with the
  rest. With commit every N rows, TRUNCATE may be chosen; its confirmation
  says it commits at once, cannot be rolled back and needs the privilege.
  On Oracle it offers Toad's storage choice, DROP STORAGE (default) or
  REUSE STORAGE. The Schema Browser's existing "Truncate table" (a plain
  `TRUNCATE TABLE` after a yes/no question) gets the same choice.
- **Constraints and triggers** (Toad's check boxes): disable before and
  enable after, each only when ticked. The confirmation names what will be
  disabled, and says that both steps are DDL and commit. If enabling a
  constraint fails afterwards (rows that break it), the window says which
  constraint and leaves it disabled, never dropped. Oracle only at first
  (MySQL has no per-table equivalent; PostgreSQL triggers via
  `ALTER TABLE ... DISABLE TRIGGER`, a later step).
- **Constraint and trigger dialogs** (Toad's split buttons on the
  destination): list the table's constraints (and the foreign keys of other
  tables pointing at it) or triggers with their state, tick, Enable or
  Disable, see the statements first. The same dialogs serve the Schema
  Browser, whose "Enable constraint or trigger" and "Disable constraint or
  trigger" buttons exist in upstream code but only in TORA_EXPERIMENTAL
  builds and connected to nothing (`tobrowser.cpp`, the old
  `toBrowserTableWidget::enableConstraints` commented out): they are revived
  on the new dialogs, not deleted.
- **Output:** the table (default), or a file of SQL statements instead
  (INSERT, UPDATE, MERGE or DELETE per row, values written as literals by
  `core/tosqlliteral`), nothing sent to the database.
- **Bulk load:** Oracle array binding (OCI's iteration count with arrays of
  values per bind; trotl has to learn it), PostgreSQL `COPY ... FROM STDIN`
  (through libpq, Insert only; a sequence source makes it use multi-row
  INSERT), MySQL and MariaDB multi-row statements sized under
  `max_allowed_packet`. Array size settable (default 500, as Toad).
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

`.xls`, `.ods`, Access and JSON files; SQL expressions as a source (later);
editing values in the grid; SQL*Loader and Data Pump front ends (separate
PARITY.md items); data compare and sync; several tables at once.

## Excel export (independent of the import)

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

### Toad's Export Dataset, as seen (2026-12-09)

Toad's dialog has two tabs. **Dataset** holds the query (`select * from
ci_acct`): the export runs it again and writes every row, whatever the grid
has fetched. **Options**:
- Export format: Access database file, Delimited Text, Excel File, Excel
  Instance, Fixed Field Spacing, HTML Table, Insert Statements, Merge
  Statements, SQL Loader, XML (plain), XML (with XSL).
- Output: a file (encoding, compress in a zip, Unix line ends, allow empty
  files, launch after creation, one file for all tables) or the clipboard.
- Data Substitution; display all results in the grid; export only the
  selected rows; include null text; include the SQL statement; cell
  borders; only "General" cell formatting; hide the time of a date when it
  is zero; auto column width.
- Columns to exclude, by type (BFILE, BLOB, CLOB, LONG, user-defined by
  default).
- Include column headers, lowercase, quoted; match cell fonts to the grid.
- Date format (Mm/Dd/Yyyy Hh:mm:ss) with "Set Locality"; number format:
  decimal precision, no precision for integers.
- Paper size; sheet name.

TOra's export dialog today: format (text, tab-delimited, CSV, HTML, SQL,
Excel XML, Excel workbook), rows (all with a full fetch, displayed,
selected), columns (all, selected), row numbers, column headers, CSV
separator and delimiter.

Proposed, following Toad:

| Toad option | TOra | Note |
|---|---|---|
| Dataset: export runs the query again | Add | "All (Full Fetch)" holds every row in the grid first; running the query again on a worker thread streams it to the file instead |
| Clipboard as output | Add | |
| Encoding, Unix line ends | Add for text formats | UTF-8 default |
| Launch after creation | Add | Opens with the system's program |
| Include null text | Add | A text such as `(null)` instead of an empty cell |
| Include the SQL statement | Add | Workbook: a second sheet; text formats: a comment line where the format allows |
| Hide the time of a date when it is zero | Add | |
| Date format | Add, with real dates | Workbook: dates written as Excel dates with this display format, not as text |
| Number format: decimal precision | Add | Display format only; the stored value stays whole |
| Columns to exclude by type | Add, LOBs excluded by default as Toad | |
| Headers lowercase, quoted | Add | |
| Sheet name | Add | The writer takes one already |
| Merge Statements | Add | Beside the SQL (INSERT) format, by the primary key |
| Fixed Field Spacing | Add | The text format is close |
| Auto column width | Always on | The workbook sizes its columns already |
| Cell borders, match fonts to grid, only "General" formatting | Later | Looks |
| Compress in a zip, one file for all tables, allow empty files | Later | One table at a time today |
| Data Substitution | Later | Not opened in Mark's run |
| SQL Loader | Later | With the SQL*Loader front end (PARITY.md) |
| Access, Excel Instance, XML with XSL, paper size | No | Windows-only or old formats; paper size is for printing |

About one to two weeks, after step 1 below; most of it is the Dataset
re-run on a worker thread and real dates in the workbook.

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
| 1 | Excel export on Windows and macOS (section above) | done |
| 1a | Export options from Toad's dialog (table above) | 1-2 weeks |
| 2 | `.xlsx` and CSV readers, with their fixtures | done; a file saved by Excel itself still to add (`tests/import/excel.xlsx`) |
| 3 | Dictionary reading and checks per dialect, with tests | done (`core/toimportcheck`, test `importcheck`) |
| 4 | The window: mapping and sources, transforms, rows grid, failures view | done (`tools/toimportdata`, Database > Import, and the Schema Browser's Import Data button); unseen by Mark |
| 5 | Loading: session, thread, choices, Cancel, reject file, smoke steps | done (`core/toimportsql`, `tools/toimportengine`; smoke steps on all four databases) |
| 6 | Bulk paths: Oracle array binds in trotl, COPY, multi-row INSERT; 1M-row timing | first part done: inserts go many rows to a statement (a multi-row INSERT on MySQL, MariaDB and PostgreSQL, 500 rows; on Oracle an INSERT of a query of the rows, 100 rows; setting `Import/BatchRows`). A statement the database refuses is sent again row by row, so the failing row is named and with "good rows only" the others go in. Update, Merge and Delete still go row by row. Measured against local databases, 20,000 rows: PostgreSQL, MySQL and MariaDB about 56,000 to 63,000 rows a second (were 15,000, 15,000 and 6,600), Oracle about 36,000 (was 18,000). Not done: Oracle array binds or direct path, COPY, LOAD DATA, the 1M-row timing, a timing over a network |
| 7 | Saved mappings; load into a new table | not started |
| 7a | Update, Merge, Delete by key; SQL file output; constraints and triggers (with the dialogs and the browser buttons); don't commit; clipboard; several sheets | done: the four modes, SQL file output, don't commit, clipboard, choosing one sheet. Not started: the constraint and trigger dialogs, loading several sheets in one run |
| 8 | Windows and macOS runs, help request, PARITY.md | 2-3 days |

As built, where it differs from the text above:

- The rows grid shows the first 500 rows of the file and, with "Only
  failing rows", the first 500 failing rows; it is not a window that
  scrolls through the whole file. The failure counts by column and kind
  cover the whole file.
- Generated statements always quote the table and column names.
- MySQL and MariaDB Merge is `INSERT ... ON DUPLICATE KEY UPDATE`, so it
  goes by the table's own primary and unique keys, not by the Key ticks.
- The check tests the file against the table's definition only; rows
  already in the table (a key that is there, a missing parent) are found
  by the database during the load.
- A MERGE with bind variables crashed the Oracle layer (trotl set up no
  bind arrays for that statement kind): fixed on the way.

About seven to eight weeks for the import. Steps 5 and 6 are concurrency and
loading: Fable steps under the model rule.

## Open

1. The assistant section (Mark sends it).
