# Using lists

Query results, and most lists of the tools, are shown in grids. They all
work the same way.

## Reading rows {#rows}
<!-- index: fetch rows; Read All; Count Rows -->

A grid shows the first 50 rows of a result and fetches more as you scroll
down. The number is set by **Initial rows to fetch in query** under
**Preferences > Database Settings**. **Read All** in the right-click menu
fetches every row; **Count Rows** fetches them all and tells how many there
are.

Click a column heading to sort by that column. Only the rows already
fetched are sorted; to sort the whole result, use `ORDER BY` or read all
rows first.

## The right-click menu {#menu}
<!-- index: grid menu; copy; find data; send to the assistant -->

| Entry | Does |
|---|---|
| **Display in editor** | Shows the cell in the [Memo editor](memoeditor.html). Double-clicking a cell does the same. |
| **Single record viewer** | Shows one row at a time as a form; **Previous** and **Next** move through the rows. |
| **Export dataset** | Writes the rows to a file; see [Exporting](#export). |
| **Copy** | Copies the selected cells; see [Copying](#copy). |
| **Copy As** | Copies to the clipboard in a format you choose (text, CSV, HTML, SQL …), with or without headings and row numbers. The same window as **Export dataset**, opened with the clipboard as its destination. |
| **Select all** | Selects the whole grid. |
| **Send to the assistant** | Puts the selected rows (or the current row), as a table, into the [AI Assistant](window.html#assistant)'s chat; up to 200 rows. |
| **Find data** | Finds a value in the grid, with **Match case** and **Whole cell**. |
| **Count Rows**, **Read All**, **Refresh** | See [Reading rows](#rows); Refresh runs the query again, in the SQL Editor in the tab's own session. After a statement that is no query it is gray there. |
| **Alignment**, **Size columns**, **Reset columns** | Align the text of a column, fit the columns to their contents or headings, and undo your changes of width. |
| **Calculate selected cells** | Count, sum, average, smallest and largest value of the selected cells. |

## Copying {#copy}
<!-- index: copy; Ctrl+C -->

**Ctrl+C** on one cell copies its value. On several cells it copies them as
text, with the column headings, ready to paste into a spreadsheet; whether
headings and row numbers are included follows what you last chose in
**Copy As**.

## Exporting {#export}
<!-- index: export; CSV; Excel; xlsx; HTML; SQL INSERT statements -->

**Export dataset** and **Copy As** open the same window. **Destination**
says where the data goes: **File** (what **Export dataset** starts with;
the file's name is asked next) or **Clipboard** (what **Copy As** starts
with). You can change it there. The formats:

| Format | Writes |
|---|---|
| **Text** | Columns lined up with spaces. |
| **Tab delimited**, **CSV** | Values separated by tabs, or by **Separator** (a comma at first) and enclosed in **Delimiter** (`"` at first). |
| **HTML** | A table. |
| **SQL** | `INSERT` statements. |
| **XML spreadsheet (.xml)** | A spreadsheet that Excel and LibreOffice open. To a file only. |
| **Excel workbook (.xlsx)** | An Excel workbook, on Linux, Windows and macOS. To a file only. See [Excel workbooks](#xlsx). |

You choose which **rows** (**All (Full Fetch)**, after fetching every one;
**Displayed Only**; **Selected Only**) and which **columns** (**All in
Row**, or **Selected Only**), and whether to **Include Row Numbers** and
**Include Column Headers**. TOra remembers the format, the headings and
the row numbers for each destination on its own: what you choose for a
file does not change your copies. A file starts with all rows and columns,
a copy with those selected.

Columns the grid keeps out of sight are left out of every format: the Data
tab of the Schema Browser, for one, holds each row's key in hidden columns.

**All rows of a PostgreSQL result** are not read into the grid first: TOra
keeps every row of such a result while it runs (see
[how a result is read](worksheet.html#results)), and the export writes from what it
kept, so the grid holds only the rows you looked at. While rows are still
coming, the export waits for them, with **Cancel**. A result that was
stopped, or failed, or whose reading is paused for your choice, is not
complete and is not exported as all rows; export **Displayed Only** for the
part you have. The file takes the place of one of that name only when
every row was written; **Cancel**, a full disk or a row that cannot be read
leave the old file as it was. A copy of all rows to the clipboard stops at
256 MiB of text and leaves the clipboard as it was: export to a file
instead.

A grid you sorted is exported in its own order, by reading every row into
it first, and is then written as for the other databases, without the
promises above: a copy to the clipboard has no size limit, a workbook
changes a value that does not fit and says so, and where no file can be
made in the folder beside the old one, the old file is written over
directly.

The **SQL** format writes `INSERT` statements with every value as a
literal the database reads back. From the Data tab they name the table,
with its schema; from any other grid they say `INSERT INTO tablename`,
because a query's result has no one table: replace `tablename` yourself.
For Oracle a long statement is written on several lines, none longer than
SQL*Plus takes.

### Excel workbooks {#xlsx}
<!-- index: Excel; xlsx; workbook -->

In a workbook the headings are bold and stay in sight as you scroll, and
the columns are as wide as what they hold. Numbers are written as numbers;
a number with leading zeros, or with more digits than a cell keeps, is
written as text so that nothing of it is lost. Binary values are written
in hexadecimal, as the grid shows them, and a large text (CLOB) as its
text.

A sheet cannot hold everything a database can:

- Control characters, which a cell may not hold, are left out.
- A text longer than 32,767 characters is cut at that length.
- A sheet holds 1,048,575 rows and 16,384 columns; a larger result is
  refused.

- A binary value is written as at most its first 16,383 bytes.

When a value was changed to fit, the status bar says how many cells and
names the first of them. An export of all rows of a PostgreSQL result,
from a grid you have not sorted, is not written at all when a value would
have to change: export it as CSV, which keeps every value whole.

To read an Excel or CSV file into a table, see
[Import Table Data](importdata.html).
