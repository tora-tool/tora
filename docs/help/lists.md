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
| **Copy in format** | Copies in a format you choose (CSV, HTML, SQL …). |
| **Select all** | Selects the whole grid. |
| **Send to the assistant** | Puts the selected rows (or the current row), as a table, into the [AI Assistant](window.html#assistant)'s chat; up to 200 rows. |
| **Find data** | Finds a value in the grid, with **Match case** and **Whole cell**. |
| **Count Rows**, **Read All**, **Refresh** | See [Reading rows](#rows); Refresh runs the query again. |
| **Alignment**, **Size columns**, **Reset columns** | Align the text of a column, fit the columns to their contents or headings, and undo your changes of width. |
| **Calculate selected cells** | Count, sum, average, smallest and largest value of the selected cells. |

## Copying {#copy}
<!-- index: copy; Ctrl+C -->

**Ctrl+C** on one cell copies its value. On several cells it copies them as
text, with the column headings, ready to paste into a spreadsheet; whether
headings and row numbers are included follows what you last chose in the
export window.

## Exporting {#export}
<!-- index: export; CSV; Excel; xlsx; HTML; SQL INSERT statements -->

**Export dataset** asks for a format and a file:

| Format | Writes |
|---|---|
| **Text** | Columns lined up with spaces. |
| **Tab delimited**, **CSV** | Values separated by tabs, or by **Separator** (`;` at first) and enclosed in **Delimiter** (`"` at first). |
| **HTML** | A table. |
| **SQL** | `INSERT` statements. |
| **XML spreadsheet (.xml)** | A spreadsheet that Excel and LibreOffice open. |
| **Excel workbook (.xlsx)** | A real Excel workbook (when TOra was built with it). |

You choose which **rows** (all, after fetching every one; only those
displayed; only those selected) and which **columns** (all, or only those
selected), and whether to include **row numbers** and **column headers**.
TOra remembers the last format.

## Known problems in this alpha {#knownproblems}

- The **Excel workbook** export writes only the rows already fetched (use
  **Read All** first), and ignores the choice of rows, columns and row
  numbers.
- The **SQL** export writes `INSERT INTO tablename`: replace `tablename`
  with the table's name.
- Exports of the Data tab include the hidden columns `ROWID` and
  `ORA_ROWSCN`.
